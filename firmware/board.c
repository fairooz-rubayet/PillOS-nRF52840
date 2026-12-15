/*
 * PillOS board support + newlib glue (nRF52840)
 *
 * The nRF52840 core clock is the 64 MHz HFCLK domain. Nordic's UART
 * datasheet is explicit: the external 32 MHz crystal (HFXO) must run
 * for in-spec baud rates, so board_init starts it and waits (bounded).
 * Boards without a crystal still boot; baud may drift a few percent —
 * the console usually still works at 115200.
 */
#include "board.h"
#include "nrf52840_regs.h"

#include <stddef.h>
#include <sys/stat.h>
#include <errno.h>

uint32_t SystemCoreClock = 64000000u;

/* PCA10056 LED1. Active-low (lit when the pin is driven low). */
#define LED_PIN 13u

void board_led_write(int on)
{
    if (on) {
        GPIO_P0_OUTCLR = (1u << LED_PIN);
    } else {
        GPIO_P0_OUTSET = (1u << LED_PIN);
    }
}

void board_led_on(void)  { board_led_write(1); }
void board_led_off(void) { board_led_write(0); }
void board_led_toggle(void)
{
    GPIO_P0_OUT ^= (1u << LED_PIN);
}

void board_reset(void)
{
    SCB->AIRCR = SCB_AIRCR_VECTKEY | SCB_AIRCR_SYSRESETREQ;
    for (;;) { /* never reached in practice */ }
}

void board_init(void)
{
    /* LED pin: push-pull output, LED initially off (pin high). */
    GPIO_P0_OUTSET = (1u << LED_PIN);
    GPIO_P0_PIN_CNF(LED_PIN) = PIN_CNF_OUTPUT_PP;

    /* Start HFXO for accurate UART baud. Bounded wait: if this board
     * lacks a 32 MHz crystal we proceed on the internal oscillator
     * clock domain anyway (baud may be a few percent off). */
    CLOCK_EVENTS_HFCLKSTARTED = 0;
    CLOCK_TASKS_HFCLKSTART = 1;
    uint32_t wait = 500000u;
    while (CLOCK_EVENTS_HFCLKSTARTED == 0u && wait > 0u) {
        wait--;
    }
    SystemCoreClock = 64000000u;
}

/* ------------------------------------------------------------------ */
/* Minimal newlib syscall stubs (printf over UART; _write in uart.c)  */
/* ------------------------------------------------------------------ */

extern char _ebss[];
extern char _estack[];

static char *heap_ptr;

void *_sbrk(int incr)
{
    if (heap_ptr == NULL) {
        heap_ptr = _ebss;
    }
    char *prev = heap_ptr;
    /* Keep at least 4 KiB of RAM free below the initial stack top. */
    uintptr_t limit = (uintptr_t)_estack - 4096u;
    if ((uintptr_t)(heap_ptr + incr) > limit) {
        return (void *)-1;
    }
    heap_ptr += incr;
    return prev;
}

int _close(int fd)               { (void)fd; return -1; }
int _fstat(int fd, struct stat *st)
{
    (void)fd;
    if (st == NULL) { errno = EINVAL; return -1; }
    st->st_mode = S_IFCHR;
    return 0;
}
int _isatty(int fd)              { (void)fd; return 1; }
int _lseek(int fd, int off, int whence)
{
    (void)fd; (void)off; (void)whence; return 0;
}
int _read(int fd, char *buf, int len)
{
    (void)fd; (void)buf; (void)len; errno = EIO; return -1;
}
int _kill(int pid, int sig)      { (void)pid; (void)sig; errno = EINVAL; return -1; }
int _getpid(void)                { return 1; }
void _exit(int status)           { (void)status; for (;;) { __asm volatile("wfi"); } }
