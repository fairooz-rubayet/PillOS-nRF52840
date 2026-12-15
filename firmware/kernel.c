/*
 * PillOS kernel - scheduling policy
 *
 * Preemptive round-robin:
 *   - every task has a CONFIG_TIME_SLICE_MS quantum
 *   - SysTick (1 ms) counts down the quantum and wakes delayed tasks;
 *     on expiry it pends PendSV
 *   - PendSV (port.c) saves/restores r4-r11 + hardware frame on PSP and
 *     calls kernel_pick_next() here to choose who runs next
 *   - tasks block via kernel_delay_ms() (state = BLOCKED + wake tick)
 *
 * All storage is static: fixed TCB table and a bump-allocated stack pool
 * painted with 0xA5A5A5A5 so the shell can report stack high-water marks.
 */
#include "kernel.h"
#include "port.h"
#include "config.h"
#include "nrf52840_regs.h"

#include <stddef.h>
#include <string.h>

#define STACK_PAINT 0xA5A5A5A5u

/* The saved stack pointer MUST be the first member: port.c does
 * `ldr r0, [r0]` to get the new task's sp from its TCB pointer. */
struct tcb {
    uint32_t *sp;
    task_fn_t entry;
    void *arg;
    const char *name;
    uint32_t *stack_base;
    uint32_t stack_words;
    task_state_t state;
    uint32_t wake_tick;
    uint32_t timeslice_left;
};

static tcb_t tasks[CONFIG_MAX_TASKS];
static int task_count;
static volatile uint32_t tick_ms_count;

/* Static stack pool (12 KiB at default config). Tasks carve from the
 * bottom up; stacks grow down from the top of each carved slice. */
static uint32_t stack_pool[CONFIG_STACK_POOL_WORDS];
static uint32_t stack_pool_used_words;

tcb_t *volatile g_kernel_current;
volatile uint32_t g_first_switch;

/* Extern from board.c (72 MHz after clock setup, or 8 MHz fallback). */
extern uint32_t SystemCoreClock;

/* ------------------------------------------------------------------ */
/* Idle task: always exists, always ready, so pick_next never fails.  */
/* ------------------------------------------------------------------ */
static void idle_fn(void *arg)
{
    (void)arg;
    for (;;) {
        /* Sleep until the next tick; SysTick wakes us to re-evaluate. */
        __asm volatile("wfi");
    }
}

/* A task function that returns lands here via its initial stack frame.
 * Parking forever is the only sane option: exited tasks cannot be
 * restarted in this simple kernel. */
static void task_exit_trampoline(void)
{
    (void)kernel_delay_ms(0xFFFFFFFFu); /* ~49 days, then reschedule   */
    for (;;) {
        __asm volatile("wfi");
    }
}

/* ------------------------------------------------------------------ */
/* Stack initialisation: lay down the hardware exception frame plus  */
/* the r4-r11 area PendSV will restore, exactly as a preempted task  */
/* would have left them.                                             */
/*                                                                     */
/* stack grows down: sp -> [r4..r11 | r0 r1 r2 r3 r12 lr pc xpsr]    */
/* ------------------------------------------------------------------ */
static uint32_t *build_initial_stack(uint32_t *top, task_fn_t fn, void *arg)
{
    uint32_t *sp = top;

    /* xPSR (Thumb bit set), pc, lr, r12, r3, r2, r1, r0 */
    *--sp = 0x01000000u;                    /* xPSR: T=1                 */
    *--sp = (uint32_t)(uintptr_t)fn;        /* pc                        */
    *--sp = (uint32_t)(uintptr_t)task_exit_trampoline; /* lr            */
    *--sp = 0u;                             /* r12                       */
    *--sp = 0u;                             /* r3                        */
    *--sp = 0u;                             /* r2                        */
    *--sp = 0u;                             /* r1                        */
    *--sp = (uint32_t)(uintptr_t)arg;       /* r0 = argument             */

    /* r4..r11 callee-saved (PendSV restores these first) */
    for (int i = 0; i < 8; i++) {
        *--sp = 0u;
    }
    return sp;
}

static uint32_t stack_used_words(const tcb_t *t)
{
    uint32_t unused = 0;
    while (unused < t->stack_words &&
           t->stack_base[unused] == STACK_PAINT) {
        unused++;
    }
    return t->stack_words - unused;
}

/* ------------------------------------------------------------------ */
/* Public API                                                          */
/* ------------------------------------------------------------------ */
void kernel_init(void)
{
    memset(tasks, 0, sizeof(tasks));
    task_count = 0;
    tick_ms_count = 0;
    stack_pool_used_words = 0;
    g_kernel_current = NULL;
    g_first_switch = 0;

    /* Slot 0 is always the idle task. */
    if (kernel_create_task("idle", idle_fn, NULL, CONFIG_IDLE_STACK_WORDS) != 0) {
        /* Cannot happen with sane config; hang loudly rather than run
         * a scheduler with no fallback task. */
        for (;;) { __asm volatile("wfi"); }
    }
    g_kernel_current = &tasks[0];
}

int kernel_create_task(const char *name, task_fn_t fn, void *arg,
                       uint32_t stack_words)
{
    if (fn == NULL || stack_words < 32u) {
        return -1;
    }
    /* Round the carve up to 8 bytes (stack alignment on Cortex-M). */
    uint32_t words = (stack_words + 1u) & ~1u;

    uint32_t lock = port_irq_lock();

    int slot = -1;
    for (int i = 0; i < CONFIG_MAX_TASKS; i++) {
        if (tasks[i].state == TASK_UNUSED) {
            slot = i;
            break;
        }
    }
    if (slot < 0 || stack_pool_used_words + words > CONFIG_STACK_POOL_WORDS) {
        port_irq_unlock(lock);
        return -1;
    }

    uint32_t *base = &stack_pool[stack_pool_used_words];
    for (uint32_t i = 0; i < words; i++) {
        base[i] = STACK_PAINT;
    }
    stack_pool_used_words += words;

    tcb_t *t = &tasks[slot];
    t->name = name;
    t->entry = fn;
    t->arg = arg;
    t->stack_base = base;
    t->stack_words = words;
    t->wake_tick = 0;
    t->timeslice_left = CONFIG_TIME_SLICE_MS;
    t->state = TASK_READY;
    t->sp = build_initial_stack(base + words, fn, arg);

    task_count++;
    port_irq_unlock(lock);
    return 0;
}

void kernel_delay_ms(uint32_t ms)
{
    if (g_kernel_current == NULL) {
        return; /* before scheduler start */
    }
    uint32_t lock = port_irq_lock();
    tcb_t *cur = g_kernel_current;
    if (ms == 0u) {
        /* Pure yield: stay ready, just switch away now. */
        cur->timeslice_left = 0;
    } else {
        cur->wake_tick = tick_ms_count + ms;
        cur->state = TASK_BLOCKED;
    }
    port_irq_unlock(lock);
    port_pend_switch();
    /* Resumes here when this task is scheduled again. Wake-up itself
     * is handled by kernel_on_tick() flipping BLOCKED -> READY. */
}

void kernel_yield(void)
{
    kernel_delay_ms(0);
}

uint32_t kernel_tick_ms(void)
{
    return tick_ms_count;
}

uint32_t kernel_uptime_s(void)
{
    /* tick_ms_count is in milliseconds (CONFIG_TICK_HZ is 1000). */
    return tick_ms_count / 1000u;
}

void kernel_start(void)
{
    SCB->SHPR2 = (0xFFu << 16) | (0xFFu << 24); /* PendSV + SysTick: lowest prio */
    port_systick_init(CONFIG_TICK_HZ, SystemCoreClock);

    /* First PendSV must not try to save the boot context (PSP invalid):
     * port.c checks g_first_switch and skips the save. pick_next()
     * scans from slot 0 (idle), so the first created user task runs. */
    g_first_switch = 1;
    port_pend_switch();

    for (;;) {
        __asm volatile("wfi");
    }
}

int kernel_task_count(void)
{
    return task_count;
}

int kernel_get_task_info(int index, task_info_t *out)
{
    if (out == NULL || index < 0 || index >= CONFIG_MAX_TASKS) {
        return -1;
    }
    const tcb_t *t = &tasks[index];
    if (t->state == TASK_UNUSED) {
        return -1;
    }
    out->name = t->name;
    out->stack_words = t->stack_words;
    out->stack_used_words = stack_used_words(t);
    if (t == g_kernel_current) {
        out->state = TASK_RUNNING;
    } else {
        out->state = t->state;
    }
    return 0;
}

int kernel_current_task_index(void)
{
    if (g_kernel_current == NULL) {
        return -1;
    }
    return (int)(g_kernel_current - tasks);
}

uint32_t kernel_stack_pool_used_bytes(void)
{
    return stack_pool_used_words * 4u;
}

/* ------------------------------------------------------------------ */
/* Scheduler core (called from exception handlers in port.c)           */
/* ------------------------------------------------------------------ */
tcb_t *kernel_pick_next(void)
{
    int cur_idx = kernel_current_task_index();
    if (cur_idx < 0) {
        cur_idx = 0;
    }

    /* Round-robin: first READY task after the current one. */
    for (int n = 1; n <= CONFIG_MAX_TASKS; n++) {
        int idx = (cur_idx + n) % CONFIG_MAX_TASKS;
        tcb_t *cand = &tasks[idx];
        if (cand->state == TASK_READY || cand->state == TASK_RUNNING) {
            if (g_kernel_current != NULL &&
                g_kernel_current->state == TASK_RUNNING) {
                g_kernel_current->state = TASK_READY;
            }
            cand->state = TASK_RUNNING;
            cand->timeslice_left = CONFIG_TIME_SLICE_MS;
            g_kernel_current = cand;
            return cand;
        }
    }

    /* Nothing ready except possibly current: keep running it. Idle is
     * always READY, so this is unreachable in practice. */
    if (g_kernel_current != NULL) {
        g_kernel_current->state = TASK_RUNNING;
        return g_kernel_current;
    }
    g_kernel_current = &tasks[0];
    g_kernel_current->state = TASK_RUNNING;
    return g_kernel_current;
}

void kernel_on_tick(void)
{
    tick_ms_count++;

    /* Wake tasks whose delay expired (signed compare is wrap-safe). */
    for (int i = 0; i < CONFIG_MAX_TASKS; i++) {
        tcb_t *t = &tasks[i];
        if (t->state == TASK_BLOCKED &&
            (int32_t)(tick_ms_count - t->wake_tick) >= 0) {
            t->state = TASK_READY;
        }
    }

    /* Quantum accounting for the running task. */
    if (g_kernel_current != NULL &&
        g_kernel_current->state == TASK_RUNNING) {
        if (g_kernel_current->timeslice_left > 0u) {
            g_kernel_current->timeslice_left--;
        }
        if (g_kernel_current->timeslice_left == 0u) {
            port_pend_switch();
        }
    }
}
