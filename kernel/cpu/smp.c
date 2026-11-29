#include "smp.h"
#include "io.h"
#include "lib.h"
#include "string.h"
#include "vmm.h"

#define SMP_RSDP_SIGNATURE "RSD PTR "
#define SMP_MADT_SIGNATURE "APIC"
#define SMP_LAPIC_DEFAULT 0xFEE00000ULL
#define SMP_IOAPIC_DEFAULT 0xFEC00000ULL
#define SMP_MADT_TYPE_LAPIC 0
#define SMP_MADT_TYPE_IOAPIC 1
#define SMP_MADT_FLAG_ENABLED 1

static struct smp_info info;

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
                const u8 *xsdt = (const u8 *)(usize)root;
                u32 xsdt_length = 0;
                memcpy(&xsdt_length, xsdt + 4, 4);
                if (xsdt_length >= 36 && xsdt_length <= 65536 && smp_checksum_ok(xsdt, xsdt_length)) {
                    u32 entries = (xsdt_length - 36) / 8;
                    for (u32 index = 0; index < entries; index++) {
                        u64 entry = 0;
                        memcpy(&entry, xsdt + 36 + index * 8, 8);
                        if (entry == 0) {
                            continue;
                        }
                        const u8 *table = (const u8 *)(usize)entry;
                        if (memcmp(table, SMP_MADT_SIGNATURE, 4) == 0) {
                            return table;
                        }
                    }
                }
            }
        }
    }
    u32 rsdt_address = 0;
    memcpy(&rsdt_address, rsdp + 16, 4);
    if (rsdt_address == 0) {
        return NULL;
    }
    const u8 *rsdt = (const u8 *)(usize)rsdt_address;
    u32 rsdt_length = 0;
    memcpy(&rsdt_length, rsdt + 4, 4);
    if (rsdt_length < 36 || rsdt_length > 65536 || !smp_checksum_ok(rsdt, rsdt_length)) {
        return NULL;
    }
    u32 entries = (rsdt_length - 36) / 4;
    for (u32 index = 0; index < entries; index++) {
        u32 entry = 0;
        memcpy(&entry, rsdt + 36 + index * 4, 4);
        if (entry == 0) {
            continue;
        }
        const u8 *table = (const u8 *)(usize)(u64)entry;
        if (memcmp(table, SMP_MADT_SIGNATURE, 4) == 0) {
            return table;
        }
    }
    return NULL;
}

static void smp_parse_madt(const u8 *madt) {
    u32 length = 0;
    memcpy(&length, madt + 4, 4);
    if (length < 44 || length > 65536) {
        return;
    }
    if (!smp_checksum_ok(madt, length)) {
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
        u64 window = VMM_DEVICE_BASE + (base & 0x3FFFFFFFULL);
        if (vmm_map_device_page(window, base, PTE_PRESENT | PTE_WRITABLE | PTE_CACHE_DISABLE) != 0) {
            kprintf("SMP: lapic mapping failed at %p\n", (void *)base);
            info.lapic_base = 0;
        } else {
            info.lapic_window = window;
        }
    }
    if (info.has_madt && info.ioapic_base != 0) {
        u64 ioapic = info.ioapic_base & ~0xFFFULL;
        u64 window = VMM_DEVICE_BASE + (ioapic & 0x3FFFFFFFULL);
        if (vmm_map_device_page(window, ioapic, PTE_PRESENT | PTE_WRITABLE | PTE_CACHE_DISABLE) == 0) {
            info.ioapic_window = window;
        }
    }
    if (!info.has_madt) {
        info.cpu_count = 1;
        info.enabled_count = 1;
        info.cpus[0].apic_id = info.bsp_apic_id;
        info.cpus[0].enabled = 1;
    }
    kprintf("SMP: Detected %u CPU cores\n", info.enabled_count);
    kprintf("SMP: bsp apic id %u, lapic base %p, ioapic base %p, madt %u\n", info.bsp_apic_id,
            (void *)info.lapic_base, (void *)info.ioapic_base, info.has_madt);
    kprintf("SMP: lapic window %p, ioapic window %p\n", (void *)info.lapic_window,
            (void *)info.ioapic_window);
    kprintf("SMP: rsdp %p rev %u found %u\n", (void *)info.rsdp_address, info.rsdp_revision,
            info.has_rsdp);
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

bool smp_lapic_ready(void) {
    return info.lapic_base != 0;
}

u32 smp_lapic_id(void) {
    return info.bsp_apic_id;
}
