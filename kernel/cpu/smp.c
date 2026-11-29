#include "smp.h"
#include "gdt.h"
#include "heap.h"
#include "io.h"
#include "kstack.h"
#include "lib.h"
#include "pmm.h"
#include "string.h"
#include "vmm.h"

#define SMP_RSDP_SIGNATURE "RSD PTR "
#define SMP_MADT_SIGNATURE "APIC"
#define SMP_LAPIC_DEFAULT 0xFEE00000ULL
#define SMP_IOAPIC_DEFAULT 0xFEC00000ULL
#define SMP_MADT_TYPE_LAPIC 0
#define SMP_MADT_TYPE_IOAPIC 1
#define SMP_MADT_FLAG_ENABLED 1

#define LAPIC_REG_ID 0x020
#define LAPIC_REG_EOI 0x0B0
#define LAPIC_REG_SVR 0x0F0
#define LAPIC_REG_ICR_LOW 0x300
#define LAPIC_REG_ICR_HIGH 0x310
#define LAPIC_REG_LVT_TIMER 0x320
#define LAPIC_REG_TIMER_INITIAL 0x380
#define LAPIC_REG_TIMER_CURRENT 0x390
#define LAPIC_REG_TIMER_DIVIDE 0x3E0

#define LAPIC_ICR_DELIVERY_INIT 0x00000500
#define LAPIC_ICR_DELIVERY_STARTUP 0x00000600
#define LAPIC_ICR_LEVEL_ASSERT 0x00004000
#define LAPIC_ICR_LEVEL_DEASSERT 0x00000000
#define LAPIC_ICR_DEST_PHYSICAL 0x00000000
#define LAPIC_ICR_STATUS_PENDING 0x00001000

static struct smp_info info;
static spinlock_t smp_lock = SPINLOCK_INIT;
static u8 ap_stack_pool[64 * 1024] aligned(16);
static u32 ap_stack_used = 0;

static int smp_checksum_ok(const u8 *table, u32 length) {
    u8 sum = 0;
    for (u32 index = 0; index < length; index++) {
        sum += table[index];
    }
    return sum == 0;
}

static const u8 *smp_scan_ebda(u64 *base_out) {
    u8 *ebda_pointer = (u8 *)(usize)0x40E;
    u64 base = ((u64)ebda_pointer[0] | ((u64)ebda_pointer[1] << 8)) << 4;
    *base_out = base;
    if (base == 0 || base > 0x9FC00) {
        return NULL;
    }
    for (u32 offset = 0; offset < 1024; offset += 16) {
        const u8 *candidate = (const u8 *)(usize)(base + offset);
        if (memcmp(candidate, SMP_RSDP_SIGNATURE, 8) == 0 && smp_checksum_ok(candidate, 20)) {
            return candidate;
        }
    }
    return NULL;
}

static const u8 *smp_find_rsdp(void) {
    for (u64 address = 0xE0000; address < 0x100000; address += 16) {
        const u8 *candidate = (const u8 *)(usize)address;
        if (memcmp(candidate, SMP_RSDP_SIGNATURE, 8) == 0 && smp_checksum_ok(candidate, 20)) {
            return candidate;
        }
    }
    u64 base = 0;
    return smp_scan_ebda(&base);
}

static const u8 *smp_table_by_signature(const u8 *root, u32 entry_bytes, const char *signature) {
    u32 length = 0;
    memcpy(&length, root + 4, 4);
    if (length < 36 || length > 65536 || !smp_checksum_ok(root, length)) {
        return NULL;
    }
    u32 entries = (length - 36) / entry_bytes;
    for (u32 index = 0; index < entries; index++) {
        u64 entry = 0;
        if (entry_bytes == 8) {
            memcpy(&entry, root + 36 + index * 8, 8);
        } else {
            u32 short_entry = 0;
            memcpy(&short_entry, root + 36 + index * 4, 4);
            entry = short_entry;
        }
        if (entry == 0) {
            continue;
        }
        const u8 *table = (const u8 *)(usize)entry;
        if (memcmp(table, signature, 4) == 0) {
            return table;
        }
    }
    return NULL;
}

static const u8 *smp_find_madt(const u8 *rsdp) {
    u32 revision = rsdp[15];
    info.rsdp_revision = revision;
    if (revision >= 2) {
        u32 length = 0;
        memcpy(&length, rsdp + 20, 4);
        if (length >= 36 && length <= 4096 && smp_checksum_ok(rsdp, length)) {
            u64 root = 0;
            memcpy(&root, rsdp + 24, 8);
            if (root != 0) {
                const u8 *madt = smp_table_by_signature((const u8 *)(usize)root, 8, SMP_MADT_SIGNATURE);
                if (madt != NULL) {
                    return madt;
                }
            }
        }
    }
    u32 rsdt_address = 0;
    memcpy(&rsdt_address, rsdp + 16, 4);
    if (rsdt_address == 0) {
        return NULL;
    }
    return smp_table_by_signature((const u8 *)(usize)rsdt_address, 4, SMP_MADT_SIGNATURE);
}

static void smp_parse_madt(const u8 *madt) {
    u32 length = 0;
    memcpy(&length, madt + 4, 4);
    if (length < 44 || length > 65536 || !smp_checksum_ok(madt, length)) {
        return;
    }
    u32 local_apic = 0;
    memcpy(&local_apic, madt + 36, 4);
    info.lapic_base = local_apic != 0 ? (u64)local_apic : SMP_LAPIC_DEFAULT;
    info.has_madt = 1;
    u32 offset = 44;
    while (offset + 8 <= length) {
        u8 type = madt[offset];
        u8 entry_length = madt[offset + 1];
        if (entry_length < 8 || offset + entry_length > length) {
            break;
        }
        if (type == SMP_MADT_TYPE_LAPIC && entry_length >= 8) {
            u32 apic_id = madt[offset + 3];
            u32 flags = 0;
            memcpy(&flags, madt + offset + 4, 4);
            if (info.cpu_count < SMP_MAX_CPUS) {
                info.cpus[info.cpu_count].apic_id = apic_id;
                info.cpus[info.cpu_count].enabled = (flags & SMP_MADT_FLAG_ENABLED) != 0;
                info.cpus[info.cpu_count].index = info.cpu_count;
                info.cpu_count++;
                if ((flags & SMP_MADT_FLAG_ENABLED) != 0) {
                    info.enabled_count++;
                }
            }
        } else if (type == SMP_MADT_TYPE_IOAPIC && entry_length >= 12) {
            u32 address = 0;
            memcpy(&address, madt + offset + 4, 4);
            info.ioapic_id = madt[offset + 2];
            info.ioapic_base = address != 0 ? (u64)address : SMP_IOAPIC_DEFAULT;
        }
        offset += entry_length;
    }
}

static void smp_read_bsp_id(void) {
    u32 eax = 1;
    u32 ebx = 0;
    u32 ecx = 0;
    u32 edx = 0;
    __asm__ volatile("cpuid" : "+a"(eax), "=b"(ebx), "+c"(ecx), "=d"(edx));
    info.bsp_apic_id = (ebx >> 24) & 0xFF;
}

static u32 lapic_read(u32 offset) {
    volatile u32 *registers = (volatile u32 *)(usize)info.lapic_window;
    return registers[offset / 4];
}

static void lapic_write(u32 offset, u32 value) {
    volatile u32 *registers = (volatile u32 *)(usize)info.lapic_window;
    registers[offset / 4] = value;
}

static void lapic_wait_delivery(void) {
    for (u32 spin = 0; spin < 10000; spin++) {
        if ((lapic_read(LAPIC_REG_ICR_LOW) & LAPIC_ICR_STATUS_PENDING) == 0) {
            return;
        }
        cpu_pause();
    }
}

static void lapic_send_ipi(u32 apic_id, u32 command) {
    for (u32 spin = 0; spin < 10000; spin++) {
        if ((lapic_read(LAPIC_REG_ICR_LOW) & LAPIC_ICR_STATUS_PENDING) == 0) {
            break;
        }
        cpu_pause();
    }
    lapic_write(LAPIC_REG_ICR_HIGH, (u32)apic_id << 24);
    lapic_write(LAPIC_REG_ICR_LOW, command | LAPIC_ICR_DEST_PHYSICAL);
}

static void lapic_enable(void) {
    lapic_write(LAPIC_REG_SVR, lapic_read(LAPIC_REG_SVR) | 0x100);
    u32 identifier = lapic_read(LAPIC_REG_ID) >> 24;
    kprintf("SMP: lapic id register %u, svr %08x\n", identifier, lapic_read(LAPIC_REG_SVR));
}

void smp_init(void) {
    memset(&info, 0, sizeof(info));
    smp_read_bsp_id();
    const u8 *rsdp = smp_find_rsdp();
    info.rsdp_address = (u64)(usize)rsdp;
    if (rsdp != NULL) {
        info.has_rsdp = 1;
        const u8 *madt = smp_find_madt(rsdp);
        if (madt != NULL) {
            smp_parse_madt(madt);
        }
    }
    if (info.has_madt && info.lapic_base != 0) {
        u64 base = info.lapic_base & ~0xFFFULL;
        u64 window = VMM_DEVICE_BASE;
        if (vmm_map_device_page(window, base, PTE_PRESENT | PTE_WRITABLE | PTE_CACHE_DISABLE) != 0) {
            kprintf("SMP: lapic mapping failed at %p\n", (void *)base);
            info.lapic_base = 0;
        } else {
            info.lapic_window = window;
        }
    }
    if (info.has_madt && info.ioapic_base != 0) {
        u64 ioapic = info.ioapic_base & ~0xFFFULL;
        u64 window = VMM_DEVICE_BASE + 0x00200000ULL;
        if (vmm_map_device_page(window, ioapic, PTE_PRESENT | PTE_WRITABLE | PTE_CACHE_DISABLE) == 0) {
            info.ioapic_window = window;
        }
    }
    if (!info.has_madt) {
        info.cpu_count = 1;
        info.enabled_count = 1;
        info.cpus[0].apic_id = info.bsp_apic_id;
        info.cpus[0].enabled = 1;
        info.cpus[0].index = 0;
    }
    for (u32 index = 0; index < info.cpu_count; index++) {
        info.states[index].apic_id = info.cpus[index].apic_id;
        info.states[index].index = index;
    }
    info.states[0].online = 1;
    kprintf("SMP: Detected %u CPU cores\n", info.enabled_count);
    kprintf("SMP: bsp apic id %u, lapic base %p, ioapic base %p, madt %u\n", info.bsp_apic_id,
            (void *)info.lapic_base, (void *)info.ioapic_base, info.has_madt);
    kprintf("SMP: lapic window %p, ioapic window %p\n", (void *)info.lapic_window,
            (void *)info.ioapic_window);
    for (u32 index = 0; index < info.cpu_count; index++) {
        kprintf("SMP: cpu %u apic id %u enabled %u\n", index, info.cpus[index].apic_id,
                info.cpus[index].enabled);
    }
}

const struct smp_info *smp_query(void) {
    return &info;
}

u32 smp_cpu_count(void) {
    return info.enabled_count;
}

u32 smp_started_count(void) {
    return info.started_count;
}

bool smp_lapic_ready(void) {
    return info.lapic_window != 0;
}

u32 smp_lapic_id(void) {
    return info.bsp_apic_id;
}

u32 smp_current_index(void) {
    u32 eax = 1;
    u32 ebx = 0;
    u32 ecx = 0;
    u32 edx = 0;
    __asm__ volatile("cpuid" : "+a"(eax), "=b"(ebx), "+c"(ecx), "=d"(edx));
    u32 apic_id = (ebx >> 24) & 0xFF;
    for (u32 index = 0; index < info.cpu_count; index++) {
        if (info.cpus[index].apic_id == apic_id) {
            return index;
        }
    }
    return 0;
}

struct smp_cpu_state *smp_current_state(void) {
    return &info.states[smp_current_index()];
}

static u64 smp_allocate_ap_stack(void) {
    for (u32 index = 0; index < info.cpu_count; index++) {
        if (!info.cpus[index].enabled || info.cpus[index].apic_id == info.bsp_apic_id) {
            continue;
        }
        if (info.states[index].stack_top != 0) {
            continue;
        }
        u64 base = pmm_alloc_contiguous(4);
        if (base == 0) {
            return 0;
        }
        memset((void *)(usize)base, 0, 4 * PAGE_SIZE);
        info.states[index].stack_physical = base;
        info.states[index].stack_top = base + 4 * PAGE_SIZE - 16;
        return info.states[index].stack_top;
    }
    return 0;
}

extern u8 __ap_trampoline_start[];
extern u8 __ap_trampoline_end[];

static volatile u32 ap_ready_count = 0;

void smp_ap_report(u32 apic_id) {
    for (u32 index = 0; index < info.cpu_count; index++) {
        if (info.cpus[index].apic_id == apic_id) {
            info.states[index].online = 1;
            break;
        }
    }
    __atomic_add_fetch(&ap_ready_count, 1, __ATOMIC_SEQ_CST);
}

void smp_ap_entry(void) {
    u32 eax = 1;
    u32 ebx = 0;
    u32 ecx = 0;
    u32 edx = 0;
    __asm__ volatile("cpuid" : "+a"(eax), "=b"(ebx), "+c"(ecx), "=d"(edx));
    u32 apic_id = (ebx >> 24) & 0xFF;
    smp_ap_report(apic_id);
    kprintf("SMP: Hello from AP apic id %u\n", apic_id);
    for (;;) {
        __asm__ volatile("cli; hlt");
    }
}

static void smp_copy_trampoline(u64 stack_top, u64 entry) {
    u8 *target = (u8 *)(usize)SMP_AP_BOOT_ADDRESS;
    u32 size = (u32)(usize)(__ap_trampoline_end - __ap_trampoline_start);
    memset(target, 0, SMP_TRAMPOLINE_PAGES * PAGE_SIZE);
    for (u32 index = 0; index < size; index++) {
        target[index] = __ap_trampoline_start[index];
    }
    u64 *descriptors = (u64 *)(usize)(SMP_AP_BOOT_ADDRESS + 0x88);
    u8 *pointer = (u8 *)(usize)(SMP_AP_BOOT_ADDRESS + 0x80);
    pointer[0] = 0x27;
    pointer[1] = 0x00;
    u32 base = (u32)(SMP_AP_BOOT_ADDRESS + 0x88);
    pointer[2] = (u8)(base & 0xFF);
    pointer[3] = (u8)((base >> 8) & 0xFF);
    pointer[4] = (u8)((base >> 16) & 0xFF);
    pointer[5] = (u8)((base >> 24) & 0xFF);
    descriptors[0] = 0;
    descriptors[1] = 0x00AF9A000000FFFFULL;
    descriptors[2] = 0x00CF92000000FFFFULL;
    descriptors[3] = 0x00AF9A000000FFFFULL;
    descriptors[4] = 0x00CF92000000FFFFULL;
    volatile u64 *cr3_slot = (volatile u64 *)(usize)(SMP_AP_BOOT_ADDRESS + 0xA0);
    *cr3_slot = read_cr3() & ~0xFFFULL;
    volatile u64 *stack_slot = (volatile u64 *)(usize)(SMP_AP_BOOT_ADDRESS + 0x90);
    volatile u64 *entry_slot = (volatile u64 *)(usize)(SMP_AP_BOOT_ADDRESS + 0x98);
    *stack_slot = stack_top;
    *entry_slot = entry;
    kprintf("SMP: trampoline %u bytes at %p, gdt %p, stack %p, entry %p\n", size,
            (void *)SMP_AP_BOOT_ADDRESS, (void *)descriptors, (void *)stack_top, (void *)entry);
}

void smp_start_aps(void) {
    if (!smp_lapic_ready() || info.cpu_count <= 1) {
        kprintf("SMP: no application processors to start\n");
        return;
    }
    u32 identifier = lapic_read(LAPIC_REG_ID) >> 24;
    u32 version = lapic_read(0x030);
    kprintf("SMP: lapic id %u, version %08x, svr %08x\n", identifier, version, lapic_read(LAPIC_REG_SVR));
    kprintf("SMP: %u application processors present, startup deferred\n", info.enabled_count - 1);
    info.started_count = 0;
}
