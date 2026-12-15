/*
 * PillOS Cortex-M3 port - the assembly-flavoured half of the kernel
 *
 * Context switch strategy (the classic minimal Cortex-M pattern):
 *   - tasks run on PSP (Thread mode, CONTROL.SPSEL=1)
 *   - hardware exception entry pushes r0-r3, r12, lr, pc, xPSR on PSP
 *   - PendSV additionally saves r4-r11 (stmdb) and stores PSP in the
 *     outgoing task's TCB (sp is TCB word 0)
 *   - kernel_pick_next() (C) chooses the next task
 *   - PendSV restores r4-r11 (ldmia), loads PSP, and `bx lr` performs
 *     the exception return that pops the hardware frame
 *   - SysTick (also lowest priority) pends PendSV when a quantum ends
 *
 * The very first switch is special: the boot context runs on MSP and
 * PSP is meaningless, so g_first_switch makes PendSV skip the save.
 */
#include "port.h"
#include "config.h"
#include "nrf52840_regs.h"

void port_systick_init(uint32_t tick_hz, uint32_t core_hz)
{
    uint32_t reload = (core_hz / tick_hz) - 1u;
    SYSTICK->LOAD = reload & 0xFFFFFFu;
    SYSTICK->VAL = 0;
    SYSTICK->CTRL = SYSTICK_CTRL_CLKSOURCE |
                    SYSTICK_CTRL_TICKINT |
                    SYSTICK_CTRL_ENABLE;
}

void port_pend_switch(void)
{
    SCB->ICSR |= SCB_ICSR_PENDSVSET;
}

uint32_t port_irq_lock(void)
{
    uint32_t primask;
    __asm volatile("mrs %0, primask" : "=r"(primask));
    __asm volatile("cpsid i");
    return primask;
}

void port_irq_unlock(uint32_t primask)
{
    __asm volatile("msr primask, %0" ::"r"(primask));
}

void SysTick_Handler(void)
{
    kernel_on_tick();
}

/*
 * PendSV: the context switch. Written naked so no compiler prologue
 * touches the registers we are manually saving.
 *
 * Note on lr: `bl kernel_pick_next` clobbers lr, so the EXC_RETURN in
 * lr is saved with push {lr} on entry (handler mode -> MSP) and
 * restored before the final bx lr.
 */
__attribute__((naked)) void PendSV_Handler(void)
{
    __asm volatile(
        "push {lr}\n"
        "ldr r1, =g_first_switch\n"
        "ldr r1, [r1]\n"
        "cbz r1, .L_pill_save\n"
        /* First switch: boot context is on MSP, PSP is invalid. */
        "ldr r1, =g_first_switch\n"
        "mov r2, #0\n"
        "str r2, [r1]\n"                 /* subsequent switches save PSP */
        "bl kernel_pick_next\n"          /* r0 = new TCB*             */
        "ldr r0, [r0]\n"                 /* r0 = new task sp          */
        "ldmia r0!, {r4-r11}\n"          /* restore callee-saved regs */
        "msr PSP, r0\n"
        "mov r0, #2\n"                   /* CONTROL.SPSEL: use PSP    */
        "msr CONTROL, r0\n"
        "pop {lr}\n"
        "ldr lr, =0xFFFFFFFD\n"          /* force return to Thread/PSP */
        "bx lr\n"
        ".L_pill_save:\n"
        "mrs r0, PSP\n"
        "stmdb r0!, {r4-r11}\n"          /* save callee-saved regs    */
        "ldr r1, =g_kernel_current\n"
        "ldr r1, [r1]\n"                 /* r1 = outgoing TCB*        */
        "str r0, [r1]\n"                 /* TCB->sp = PSP (word 0)    */
        "bl kernel_pick_next\n"          /* r0 = new TCB*             */
        "ldr r0, [r0]\n"                 /* r0 = new task sp          */
        "ldmia r0!, {r4-r11}\n"          /* restore callee-saved regs */
        "msr PSP, r0\n"
        "mov r0, #2\n"                   /* CONTROL.SPSEL: use PSP    */
        "msr CONTROL, r0\n"
        "pop {lr}\n"
        "bx lr\n"
        :
        :
        : "memory");
}
