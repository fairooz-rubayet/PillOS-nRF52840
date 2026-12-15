/*
 * PillOS startup for nRF52840 (no SoftDevice, no MBR: link at 0x0)
 *
 * Erase the chip fully before first flashing on DK/XIAO boards that
 * shipped with Nordic firmware/MBR - see README. Vector table sits at
 * flash 0x0; IRQ2 is the shared UARTE0/UART0 vector.
 */
#include <stdint.h>
#include "nrf52840_regs.h"

extern uint32_t _sidata[];
extern uint32_t _sdata[];
extern uint32_t _edata[];
extern uint32_t _sbss[];
extern uint32_t _ebss[];
extern uint32_t _estack[];

int main(void);

void Reset_Handler(void)
{
    uint32_t *src = _sidata;
    uint32_t *dst = _sdata;
    while (dst < _edata) {
        *dst++ = *src++;
    }

    dst = _sbss;
    while (dst < _ebss) {
        *dst++ = 0u;
    }

    main();

    for (;;) {
        /* main() is not supposed to return (scheduler runs forever). */
    }
}

static void fault_puts(const char *s)
{
    /* Best effort: only works once UART0 has been initialised. */
    while (*s != '\0') {
        uint32_t spin = 100000u;
        UART0_EVENTS_TXDRDY = 0;
        UART0_TXD = (uint32_t)(uint8_t)*s;
        while (UART0_EVENTS_TXDRDY == 0u && spin > 0u) {
            spin--;
        }
        s++;
    }
}

void Default_Handler(void)
{
    fault_puts("\r\n!! PillOS fault (unhandled interrupt) - rebooting\r\n");
    for (volatile uint32_t i = 0; i < 2000000u; i++) {
        __asm volatile("");
    }
    SCB->AIRCR = SCB_AIRCR_VECTKEY | SCB_AIRCR_SYSRESETREQ;
    for (;;) {
        __asm volatile("wfi");
    }
}

/* Handlers provided by other modules. */
extern void PendSV_Handler(void);
extern void SysTick_Handler(void);
extern void UARTE0_UART0_IRQHandler(void);

#define WEAK_HANDLER(name) \
    __attribute__((weak, alias("Default_Handler"))) void name(void)

WEAK_HANDLER(NMI_Handler);
WEAK_HANDLER(HardFault_Handler);
WEAK_HANDLER(MemManage_Handler);
WEAK_HANDLER(BusFault_Handler);
WEAK_HANDLER(UsageFault_Handler);
WEAK_HANDLER(SVC_Handler);
WEAK_HANDLER(DebugMon_Handler);

/* Vector table: core 16 + nRF52840 IRQ0..42 (padded with Default). */
__attribute__((section(".isr_vector"), used))
const void *vector_table[] = {
    &_estack,                          /* 0  initial MSP */
    (const void *)Reset_Handler,       /* 1  Reset */
    (const void *)NMI_Handler,         /* 2  NMI */
    (const void *)HardFault_Handler,   /* 3  HardFault */
    (const void *)MemManage_Handler,   /* 4  MemManage */
    (const void *)BusFault_Handler,    /* 5  BusFault */
    (const void *)UsageFault_Handler,  /* 6  UsageFault */
    0, 0, 0, 0,                        /* 7-10 reserved */
    (const void *)SVC_Handler,         /* 11 SVCall */
    (const void *)DebugMon_Handler,    /* 12 DebugMon */
    0,                                 /* 13 reserved */
    (const void *)PendSV_Handler,      /* 14 PendSV */
    (const void *)SysTick_Handler,     /* 15 SysTick */
    /* IRQ0 POWER_CLOCK, IRQ1 RADIO */
    (const void *)Default_Handler, (const void *)Default_Handler,
    /* IRQ2 UARTE0/UART0 -> uart.c */
    (const void *)UARTE0_UART0_IRQHandler,
    /* IRQ3..42: unused by PillOS, safe fault landing pads. */
    (const void *)Default_Handler, (const void *)Default_Handler,
    (const void *)Default_Handler, (const void *)Default_Handler,
    (const void *)Default_Handler, (const void *)Default_Handler,
    (const void *)Default_Handler, (const void *)Default_Handler,
    (const void *)Default_Handler, (const void *)Default_Handler,
    (const void *)Default_Handler, (const void *)Default_Handler,
    (const void *)Default_Handler, (const void *)Default_Handler,
    (const void *)Default_Handler, (const void *)Default_Handler,
    (const void *)Default_Handler, (const void *)Default_Handler,
    (const void *)Default_Handler, (const void *)Default_Handler,
    (const void *)Default_Handler, (const void *)Default_Handler,
    (const void *)Default_Handler, (const void *)Default_Handler,
    (const void *)Default_Handler, (const void *)Default_Handler,
    (const void *)Default_Handler, (const void *)Default_Handler,
    (const void *)Default_Handler, (const void *)Default_Handler,
    (const void *)Default_Handler, (const void *)Default_Handler,
    (const void *)Default_Handler, (const void *)Default_Handler,
    (const void *)Default_Handler, (const void *)Default_Handler,
    (const void *)Default_Handler, (const void *)Default_Handler,
    (const void *)Default_Handler, (const void *)Default_Handler,
    (const void *)Default_Handler, (const void *)Default_Handler,
    (const void *)Default_Handler, (const void *)Default_Handler,
    (const void *)Default_Handler, (const void *)Default_Handler,
    (const void *)Default_Handler, (const void *)Default_Handler,
    (const void *)Default_Handler, (const void *)Default_Handler,
    (const void *)Default_Handler, (const void *)Default_Handler,
    (const void *)Default_Handler, (const void *)Default_Handler,
    (const void *)Default_Handler, (const void *)Default_Handler,
    (const void *)Default_Handler, (const void *)Default_Handler,
    (const void *)Default_Handler,
};
