#ifndef Z_OS_SMP_H
#define Z_OS_SMP_H

#include "types.h"

#define SMP_MAX_CPUS 32

struct smp_cpu {
    u32 apic_id;
    u32 enabled;
};

struct smp_info {
    u32 cpu_count;
    u32 enabled_count;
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
};

void smp_init(void);
const struct smp_info *smp_query(void);
u32 smp_cpu_count(void);
bool smp_lapic_ready(void);
u32 smp_lapic_id(void);

#endif
