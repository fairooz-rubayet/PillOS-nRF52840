/*
 * PillOS Cortex-M3 port layer (implemented in port.c)
 *
 * The split is deliberate: kernel.c holds portable scheduling policy,
 * port.c holds everything that touches the CPU (PendSV context switch,
 * SysTick, PRIMASK critical sections).
 */
#ifndef PILLOS_PORT_H
#define PILLOS_PORT_H

#include <stdint.h>
#include "kernel.h"

/* Pointer to the currently running TCB. Defined in kernel.c; the
 * PendSV handler in port.c reads/writes it. sp MUST be offset 0. */
extern tcb_t *volatile g_kernel_current;

/* Set to 1 by kernel_start() so the very first PendSV skips saving
 * the (not yet valid) PSP of the boot/main context. */
extern volatile uint32_t g_first_switch;

/* Called from PendSV_Handler. Picks the next ready task (round-robin)
 * and returns its TCB. */
tcb_t *kernel_pick_next(void);

/* Called from SysTick_Handler. Advances the tick, wakes delayed tasks,
 * expires the running task's time slice. */
void kernel_on_tick(void);

/* Start SysTick periodic interrupts at tick_hz for core clock core_hz. */
void port_systick_init(uint32_t tick_hz, uint32_t core_hz);

/* Request a context switch at the next PendSV. */
void port_pend_switch(void);

/* Disable interrupts, return previous PRIMASK state for restore. */
uint32_t port_irq_lock(void);
void port_irq_unlock(uint32_t primask);

#endif /* PILLOS_PORT_H */
