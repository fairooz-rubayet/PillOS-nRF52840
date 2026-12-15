# PillOS architecture

How the kernel works, why it's shaped this way, and how to extend it.
Companion to the [README](../README.md).

## Layer cake

```
┌──────────────────────────────────────────────────────────────┐
│ apps        LED task · OLED dashboard task        (apps.c)   │
├──────────────────────────────────────────────────────────────┤
│ shell       line editor (Tab/history) · commands  (shell.c)  │
├──────────────────────────────────────────────────────────────┤
│ drivers     UART1 console · SSD1306 OLED · bit I2C           │
├──────────────────────────────────────────────────────────────┤
│ kernel      round-robin policy, delays, ticks   (kernel.c)   │
├──────────────────────────────────────────────────────────────┤
│ port        PendSV switch, SysTick, PRIMASK     (port.c)     │
├──────────────────────────────────────────────────────────────┤
│ board       clocks (HSE→PLL 72 MHz), PC13 LED   (board.c)    │
└──────────────────────────────────────────────────────────────┘
        startup + linker script place it all in flash/RAM
```

The kernel/port split is deliberate: `kernel.c` is *policy* (who runs next,
who is awake), `port.c` is *mechanism* (how the CPU actually switches).
Porting PillOS to another Cortex-M is mostly rewriting `port.c`.

## Scheduling, in one page

- **SysTick** fires every 1 ms (`CONFIG_TICK_HZ`). `kernel_on_tick()`:
  increments the tick, flips `BLOCKED → READY` for tasks whose wake time
  passed (signed comparison, so the ~49-day tick wrap is harmless), and
  counts down the running task's quantum (`CONFIG_TIME_SLICE_MS`, 10 ms).
  On quantum expiry it pends **PendSV**.
- **PendSV** is the context switch. Hardware entry pushes
  `r0-r3, r12, lr, pc, xPSR` on the task's **PSP** stack; the handler
  additionally saves `r4-r11` (`stmdb`), stores the PSP in the outgoing
  TCB (sp is TCB word 0 — `port.c` relies on this), calls
  `kernel_pick_next()` (C), restores the next task's `r4-r11`, loads its
  PSP, sets `CONTROL.SPSEL`, and `bx lr` (the exception return pops the
  hardware frame and lands in the new task).
- **Blocking delays:** `kernel_delay_ms(n)` sets `wake_tick = now + n`,
  marks the task `BLOCKED`, and pends PendSV. Waking is tick-driven.
  `kernel_delay_ms(0)` / `kernel_yield()` just offers up the rest of the
  quantum.
- **Round-robin:** `kernel_pick_next()` scans from the slot after the
  current task and takes the first `READY` one, resetting its quantum.
  The idle task (slot 0, `WFI` loop) is always `READY`, so selection
  never fails.
- **Priorities (the subtle bit):** PendSV and SysTick are both set to the
  lowest priority (`0xFF`). Equal priorities don't preempt each other, so
  a PendSV pended from inside SysTick only executes *after* SysTick
  returns to thread mode — meaning PendSV always interrupts a thread
  (PSP) context, never a handler context. That keeps exactly one
  `EXC_RETURN` shape (Thread/PSP) in play.
- **The first switch** is the one exception: boot code runs on MSP and
  PSP is meaningless, so `kernel_start()` sets `g_first_switch`; that
  PendSV path skips the save and forces `EXC_RETURN = 0xFFFFFFFD`
  (return-to-thread-on-PSP) so the first user task starts cleanly on its
  pre-built stack frame. User-visible effect: boot log lines come from
  `main`, the banner+prompt come from the shell task.

### New-task stack frames

`kernel_create_task()` builds the frame a preempted task would have left:

```
high addr ┌─────────────────────┐
          │ xPSR (Thumb bit)    │
          │ pc = task entry     │
          │ lr = exit trampoline│
          │ r12 r3 r2 r1        │
          │ r0 = arg            │
          │ r4..r11 = 0  ← sp   │
low addr  └─────────────────────┘
```

### Stack accounting

Every carved stack is painted `0xA5A5A5A5` at creation. The `tasks`
command scans from the stack base counting surviving paint words —
everything below the first overwritten word is "used". It's a high-water
estimate, not a proof, but it catches 90% of stack overflows while
developing. (Tasks that return are parked in the trampoline forever:
static kernels don't do task teardown.)

## Memory map (nRF52840)

| Region | Address | Size | Contents |
|---|---|---|---|
| Flash | `0x08000000` | 1 MiB | vector table, `.text`, `.rodata`, `.data` image |
| RAM | `0x20000000` | 256 KiB | `.data`/`.bss` (TCBs, 12 KiB stack pool, ring buffers, OLED framebuffer), `_sbrk` heap, initial stack (`_estack = 0x20040000`) |

Measured reference build: **18,360 B flash (1.8%)**, 14,740 B RAM
reserved statically (5.6% — ~12 KiB of that is the stack-pool
*reservation*; actual carved stacks at boot are ~3.8 KiB). Run the shell
`mem` command for the live numbers on your build.

This build targets the nRF52840-xxAA (1 MiB flash / 256 KiB RAM), bare
metal at flash `0x0` with no SoftDevice/MBR. PillOS needs ~19 KiB.

## Why no heap in the kernel?

`malloc` failure modes (fragmentation, exhaustion) are miserable to debug
over a blinking LED. Static TCBs + a bump stack pool make worst-case RAM
computable at link time, and the `tasks`/`mem` commands surface the real
usage. newlib's `printf` may still `_sbrk` a few hundred bytes — bounded,
and capped with a 1 KiB stack guard in `board.c`.

## Why polling TX, IRQ RX?

The console is a human typing at 115200 baud: TX polling keeps
`printf` trivially correct from any context, while RX interrupts into a
ring buffer mean keystrokes are never lost even while a task prints.
Ring buffer: single-producer (ISR) / single-consumer (shell), which is
lock-free safe on Cortex-M3 for naturally-aligned 32-bit head/tail.

## Why bit-banged I2C?

The STM32F1 hardware I2C has a list of errata longer than this paragraph,
and the only device on the bus is an OLED. Two GPIO pins, open-drain,
~100 kHz-ish, zero errata exposure, trivially portable. If you fork for
real I2C peripherals, that's the place to upgrade.

## Adding a task

```c
/* myapp.c */
#include "kernel.h"

void my_task_fn(void *arg)
{
    (void)arg;
    for (;;) {
        do_something();
        kernel_delay_ms(100);   /* block politely; don't spin */
    }
}
```

```c
/* main.c, before kernel_start(): */
kernel_create_task("mine", my_task_fn, NULL, 128);  /* 128 words = 512 B */
```

Then watch it in the shell: `tasks` shows state and stack usage.

## Adding a shell command

```c
/* shell.c */
static void cmd_hello(int argc, char **argv)
{
    (void)argc; (void)argv;
    printf("hello from PillOS\n");
}

/* command_table[] */
{"hello", "say hello", cmd_hello},
```

`help` lists it, Tab-completion finds it, history recalls it. Done.

## Module map

| File | Responsibility | Target-specific? |
|---|---|---|
| `firmware/kernel.c` | TCBs, tick/delay logic, round-robin choice | No (except `wfi`) |
| `firmware/port.c` | PendSV/SysTick/PRIMASK assembly & glue | **Yes — Cortex-M only** |
| `firmware/board.c` | Clocks, LED pin, newlib stubs | F103-specific |
| `firmware/uart.c` | USART1, RX ring, `_write` | F103-specific |
| `firmware/shell.c` | Editor state machine, commands | No |
| `firmware/calc.c`, `ringbuf.h` | Pure logic, host-tested | No |
| `firmware/apps.c` | LED + OLED demo tasks | Board-specific pins |
| `firmware/oled.c`, `i2c_bitbang.c` | SSD1306 + software I2C | Pins in `i2c_bitbang.c` |
| `firmware/nrf52840_regs.h` | Register offsets/bit defines | nRF52840-specific |
| `firmware/startup_nrf52840.c` | Vector table (IRQ2 = UARTE0/UART0), reset, faults | nRF52840-specific |

## Known limitations & roadmap

- Single console owner; no locking around `printf` (retargeted UART is
  shared if several tasks print — lines may interleave).
- No priorities beyond round-robin; no semaphores/mutexes (yet).
- Cooperative output of demo tasks is fine; hard-RT guarantees are not
  claimed at 1 kHz tick / 10 ms slices.
- Roadmap: counting semaphores, per-task CPU accounting, RTC `date`,
  SD/FatFS behind a tiny VFS, USB-CDC console. PRs welcome.
