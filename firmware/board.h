/*
 * PillOS board support - nRF52840 (PCA10056 DK / XIAO BLE / generic)
 *   - HFXO 32 MHz crystal started for UART accuracy (64 MHz HFCLK core)
 *   - P0.13 LED (PCA10056 LED1, active-low)
 *   - newlib syscall stubs (_sbrk etc.)
 */
#ifndef PILLOS_BOARD_H
#define PILLOS_BOARD_H

#include <stdint.h>

/* Core clock: nRF52840 HFCLK is fixed at 64 MHz. */
extern uint32_t SystemCoreClock;

/* Start the high-frequency crystal (needed for in-spec UART baud),
 * configure the LED pin. Safe to call once at boot. */
void board_init(void);

/* P0.13 LED helpers (active-low on PCA10056). */
void board_led_on(void);
void board_led_off(void);
void board_led_toggle(void);
void board_led_write(int on);

/* Reboot the chip via SCB AIRCR SYSRESETREQ. */
void board_reset(void);

#endif /* PILLOS_BOARD_H */
