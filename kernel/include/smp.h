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

#define SMP_IRQ_BASE 0x20
#define SMP_IRQ_COUNT 24
#define SMP_LAPIC_TIMER_VECTOR 0xFE
#define SMP_LAPIC_SPURIOUS_VECTOR 0xFF
#define SMP_IOAPIC_REG_SELECT 0x00
#define SMP_IOAPIC_REG_WINDOW 0x10
#define SMP_IOAPIC_REG_VERSION 0x01
#define SMP_IOAPIC_REG_REDIRECT 0x10

#define SMP_TIMER_MODE_ONESHOT 0
#define SMP_TIMER_MODE_PERIODIC 1

struct smp_irq_route {
    u32 irq;
    u32 vector;
    u32 destination_apic;
    u32 masked;
    u32 programmed;
};

void smp_init(void);
void smp_start_aps(void);
u32 smp_ioapic_version(void);
u32 smp_ioapic_max_redirection(void);
int smp_ioapic_set_route(u32 irq, u32 apic_id, u32 vector, bool masked);
int smp_ioapic_mask_irq(u32 irq);
int smp_ioapic_route_to_cpu(u32 irq, u32 cpu_index);
u32 smp_ioapic_read_route(u32 irq);
u32 smp_irq_affinity(u32 irq);
u32 smp_irq_routed_count(void);
u32 smp_lapic_timer_frequency(void);
int smp_lapic_timer_start(u32 hertz, u32 mode);
int smp_lapic_timer_init(u32 hertz);
int smp_lapic_timer_stop(void);
u32 smp_lapic_timer_ticks(void);
void smp_lapic_timer_tick(void);
void smp_lapic_eoi(void);
u64 smp_lapic_window_base(void);
u64 smp_lapic_timer_calibrate(void);
void smp_timer_report(void);
const struct smp_info *smp_query(void);
u32 smp_cpu_count(void);
u32 smp_started_count(void);
bool smp_lapic_ready(void);
u32 smp_lapic_id(void);
u32 smp_current_index(void);
struct smp_cpu_state *smp_current_state(void);
void smp_ap_entry(void);

#endif
