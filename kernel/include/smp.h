#ifndef Z_OS_SMP_H
#define Z_OS_SMP_H

#include "types.h"
#include "spinlock.h"

#define SMP_MAX_CPUS 32
#define SMP_AP_BOOT_ADDRESS 0x8000
#define SMP_TRAMPOLINE_PAGES 1

struct smp_cpu {
    u32 apic_id;
    u32 enabled;
    u32 started;
    u32 index;
};

struct smp_cpu_state {
    volatile u32 online;
    volatile u32 apic_id;
    volatile u32 index;
    u64 stack_physical;
    u64 stack_top;
    u64 gdt_physical;
    u64 tss_physical;
    u32 ticks;
    u32 handled;
};

struct smp_info {
    u32 cpu_count;
    u32 enabled_count;
    u32 started_count;
    u64 lapic_base;
    u64 ioapic_base;
    u64 lapic_window;
    u64 ioapic_window;
    u32 bsp_apic_id;
    u32 ioapic_id;
    u32 has_madt;
    u32 has_rsdp;
    u32 rsdp_revision;
    u64 rsdp_address;
    struct smp_cpu cpus[SMP_MAX_CPUS];
    struct smp_cpu_state states[SMP_MAX_CPUS];
};

void smp_init(void);
void smp_start_aps(void);
const struct smp_info *smp_query(void);
u32 smp_cpu_count(void);
u32 smp_started_count(void);
bool smp_lapic_ready(void);
u32 smp_lapic_id(void);
u32 smp_current_index(void);
struct smp_cpu_state *smp_current_state(void);
void smp_ap_entry(void);

#endif
