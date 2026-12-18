# PillOS for nRF52840

![License: MIT](https://img.shields.io/badge/License-MIT-yellow.svg)
![Platform: nRF52840](https://img.shields.io/badge/Platform-nRF52840-blue.svg)
![Language: C11](https://img.shields.io/badge/Language-C11-orange.svg)
![Kernel: preemptive round-robin](https://img.shields.io/badge/Kernel-preemptive%20round--robin-green.svg)

**PillOS on the Nordic nRF52840 (PCA10056 DK, XIAO BLE Sense, …).**
A bare-metal mini OS — no SoftDevice, no Zephyr, no SDK — with a
preemptive kernel, interactive UART shell, heartbeat LED, and optional
SSD1306 OLED dashboard. One port in the
[PillOS family](https://github.com/fairooz-rubayet/PillOS); the kernel/shell
core is shared, only the board layer differs. See
[`docs/ARCHITECTURE.md`](docs/ARCHITECTURE.md).

```
[boot] PillOS 1.0.0 starting
[boot] core clock: 64 MHz
[boot] UART1 console ready (115200 baud, 8N1)
[boot] kernel ready (1 ms tick, 10 ms time slice)
[boot] shell task created
[boot] led task created (P0.13 LED1, blinking)
[boot] no OLED found (optional - continuing without)
[boot] oled task created
[boot] 4 tasks ready - starting scheduler

   ____  _ _ _    ___  ____   ___
  |  _ \ (_) | |  / _ \/ ___| / _ \
  | |_) | | | | | | | \___ \| | | |
  |  __/ | | | |_| |_| |___) | |_| |
  |_|    |_|_|_|  \___/|____/ \___/

PillOS 1.0.0 - tiny OS for nRF52840 (PCA10056 DK / XIAO BLE) (Cortex-M4F @ 64 MHz)
Type 'help' for commands.

pill>
```

## Features

- **Preemptive round-robin kernel** (Cortex-M4F): SysTick slices, PendSV
  switches on PSP, blocking delays, yield. Static stacks with paint-based
  high-water marks in the `tasks` command.
- **Interactive UART shell:** Tab completion, arrow-key history,
  backspace editing; commands `help about version info tasks mem uptime
  led echo calc clear oled reboot`.
- **Demo tasks:** P0.13 heartbeat LED + SSD1306 OLED dashboard over
  bit-banged I2C (P0.26/P0.27, S0D1 open-drain trick). No display? Driver
  probes and idles quietly.
- **Bare metal, no Nordic SDK:** legacy UART0 with datasheet baud
  constants, HFXO started for in-spec baud rates, soft-float build.
- **Host-tested portable modules** (calc + ring buffer): 52 checks.

### Size (measured reference build)

| Region | Used | Total | |
|---|---|---|---|
| Flash | 18,360 B | 1 MiB | 1.8% |
| RAM | 14,740 B | 256 KiB | 5.6% (incl. 12 KiB stack-pool reservation) |

## Hardware & wiring

| Part | Notes |
|---|---|
| nRF52840 board | PCA10056 DK, Seeed XIAO BLE Sense, generic xxAA module |
| Debug probe | DK's onboard CMSIS-DAP, or any SWD probe (XIAO) |
| USB-TTL adapter (3.3 V) | console pins below |
| SSD1306 OLED (optional) | I2C addr `0x3C` |

**Console:** legacy UART0 on **P0.06 (TX) / P0.08 (RX)** → USB-TTL
adapter RX/TX, GND common, **115200 8N1**. (On the PCA10056 DK these pins
are on the edge/header connectors; check your board's pinout.)

**OLED (optional):** VCC→3.3 V, GND→GND, SCL→P0.26, SDA→P0.27.

> **No SoftDevice/MBR:** PillOS links at flash `0x0` as a bare-metal app.
> On a DK/XIAO that shipped with Nordic firmware, erase the chip fully
> first (`pyocd erase --chip` or nRF Connect Programmer → Erase all),
> then flash. Nordic's DFU/SoftDevice flows don't apply to this port.

## Quick start

1. Toolchain: `winget install Arm.GnuArmEmbeddedToolchain` (Windows) /
   `apt install gcc-arm-none-eabi` / `brew install --cask gcc-arm-embedded`.
   Or grab `PillOS.bin`/`.hex` from the
   [latest GitHub Release](../../releases) — no build needed.
2. Build: `python tools/build.py` | `make` |
   `cmake -S . -B build && cmake --build build`.
3. Flash: `powershell .\tools\flash.ps1` (pyOCD, target `nrf52840_xxaa`,
   erases first) or `make flash`.
4. Serial terminal **115200 8N1** on P0.06/P0.08, reset, type `help`.

Try: `calc (2+3)*4-10/3`, `led blink 200`, `tasks`, `info`.

## Configuration

All tunables in [`firmware/config.h`](firmware/config.h). UART pins are
`UART_TX_PIN`/`UART_RX_PIN` in `uart.c`; OLED pins in `i2c_bitbang.c`;
LED pin in `board.c`. To use **UARTE with EasyDMA** instead of legacy
UART0, that's a driver swap behind the same `uart_*` API.

## Project structure

```
firmware/
├── config.h            tunables + chip identity
├── main.c              boot: HFXO → UART → tasks → scheduler
├── kernel.c/.h         scheduling policy (shared across ports)
├── port.c/.h           Cortex-M PendSV/SysTick port
├── board.c/.h          HFXO start, P0.13 LED, newlib stubs
├── uart.c/.h           legacy UART0 (P0.06/P0.08), RX ring, printf
├── shell.c/.h          interactive shell + commands
├── calc.c/.h ringbuf.h portable, host-tested modules
├── apps.c/.h           LED task + OLED dashboard task
├── oled.c/.h           SSD1306 driver + 3×5 font
├── i2c_bitbang.c/.h    software I2C (S0D1 open-drain trick)
├── nrf52840_regs.h     minimal register offsets (no Nordic SDK)
├── startup_nrf52840.c  vector table (IRQ2 = UARTE0/UART0), reset
└── nrf52840.ld         linker script (1 MiB / 256 KiB, bare metal)
tests/host_test.c       PC tests (52 checks)
docs/ARCHITECTURE.md    how it works + how to extend
```

## Limitations (honest list)

- Bare-metal at `0x0`: incompatible with SoftDevice/MBR-based Nordic
  stacks by design (erase-all required on stock boards).
- Legacy UART only (datasheet baud constants; 115200 wired). HFXO crystal
  needed for in-spec baud — boards without one may drift a few percent.
- No heap/filesystem/networking in the kernel; shell owns the console;
  tasks that return park forever. Details in
  [`docs/ARCHITECTURE.md`](docs/ARCHITECTURE.md).

## Testing

```sh
gcc -std=c11 -Wall -Wextra -I firmware tests/host_test.c firmware/calc.c -o host_test
./host_test
```

## License

MIT — see [LICENSE](LICENSE).
