/*
 * PillOS - minimal nRF52840 register map
 *
 * Only what PillOS touches: CLOCK (HFXO), GPIO P0, legacy UART0.
 * Note Nordic quirks: UART baud comes from datasheet constants (the
 * register is NOT a computed divider), and GPIO pins are configured
 * per-pin through PIN_CNF registers.
 */
#ifndef PILLOS_NRF52840_REGS_H
#define PILLOS_NRF52840_REGS_H

#include <stdint.h>

/* --- Core (Cortex-M4, same SCB/SysTick/NVIC layout as STM32 M4) ---------- */
#define SCB_BASE     0xE000ED00u
#define NVIC_BASE    0xE000E100u
#define SYSTICK_BASE 0xE000E010u

typedef struct {
    volatile uint32_t CPUID;
    volatile uint32_t ICSR;
    volatile uint32_t VTOR;
    volatile uint32_t AIRCR;
    volatile uint32_t SCR;
    volatile uint32_t CCR;
    volatile uint32_t SHPR1;
    volatile uint32_t SHPR2;   /* 0x1C: byte2=PendSV, byte3=SysTick prio */
    volatile uint32_t SHPR3;
} SCB_Type;
#define SCB ((SCB_Type *)SCB_BASE)

#define SCB_ICSR_PENDSVSET      (1u << 28)
#define SCB_AIRCR_VECTKEY       (0x05FAu << 16)
#define SCB_AIRCR_SYSRESETREQ   (1u << 2)

typedef struct {
    volatile uint32_t CTRL;
    volatile uint32_t LOAD;
    volatile uint32_t VAL;
    volatile uint32_t CALIB;
} SysTick_Type;
#define SYSTICK ((SysTick_Type *)SYSTICK_BASE)

#define SYSTICK_CTRL_ENABLE     (1u << 0)
#define SYSTICK_CTRL_TICKINT    (1u << 1)
#define SYSTICK_CTRL_CLKSOURCE  (1u << 2)

#define NVIC_ISER(irq)      (*(volatile uint32_t *)(NVIC_BASE + 0x00u + ((uint32_t)(irq) / 32u) * 4u))
#define NVIC_IPR(irq)       (*(volatile uint8_t  *)(NVIC_BASE + 0x300u + (uint32_t)(irq)))

/* --- CLOCK (offset here) -------------------------------------------------- */
#define CLOCK_BASE 0x40000000u
#define CLOCK_TASKS_HFCLKSTART    (*(volatile uint32_t *)(CLOCK_BASE + 0x000u))
#define CLOCK_EVENTS_HFCLKSTARTED (*(volatile uint32_t *)(CLOCK_BASE + 0x100u))
#define CLOCK_TASKS_HFCLKSTOP     (*(volatile uint32_t *)(CLOCK_BASE + 0x004u))

/* --- GPIO port 0 ---------------------------------------------------------- */
#define GPIO_P0_BASE 0x50000000u

#define GPIO_P0_OUT    (*(volatile uint32_t *)(GPIO_P0_BASE + 0x504u))
#define GPIO_P0_OUTSET (*(volatile uint32_t *)(GPIO_P0_BASE + 0x508u))
#define GPIO_P0_OUTCLR (*(volatile uint32_t *)(GPIO_P0_BASE + 0x50Cu))
#define GPIO_P0_IN     (*(volatile uint32_t *)(GPIO_P0_BASE + 0x510u))
#define GPIO_P0_DIR    (*(volatile uint32_t *)(GPIO_P0_BASE + 0x514u))
#define GPIO_P0_DIRSET (*(volatile uint32_t *)(GPIO_P0_BASE + 0x518u))
#define GPIO_P0_DIRCLR (*(volatile uint32_t *)(GPIO_P0_BASE + 0x51Cu))
#define GPIO_P0_PIN_CNF(pin) (*(volatile uint32_t *)(GPIO_P0_BASE + 0x700u + (uint32_t)(pin) * 4u))

/* PIN_CNF bits: DIR(0), INPUT(1), PULL(3:2), DRIVE(6:4) */
#define PIN_CNF_DIR_OUT       (1u << 0)
#define PIN_CNF_INPUT_DISC    (1u << 1)
#define PIN_CNF_PULL_PULLUP   (3u << 2)
#define PIN_CNF_DRIVE_S0D1    (2u << 4)   /* standard low, disconnect high */
#define PIN_CNF_OUTPUT_PP     (PIN_CNF_DIR_OUT | PIN_CNF_INPUT_DISC)

/* --- Legacy UART0 ---------------------------------------------------------- */
#define UART0_BASE 0x40002000u

/* Explicit-offset macros (datasheet offsets). A packed struct for
 * UART0 is error-prone due to the sparse register layout, so the
 * driver uses these directly. */
#define UART0_TASKS_STARTRX  (*(volatile uint32_t *)(UART0_BASE + 0x000u))
#define UART0_TASKS_STOPRX   (*(volatile uint32_t *)(UART0_BASE + 0x004u))
#define UART0_TASKS_STARTTX  (*(volatile uint32_t *)(UART0_BASE + 0x008u))
#define UART0_TASKS_STOPTX   (*(volatile uint32_t *)(UART0_BASE + 0x00Cu))
#define UART0_EVENTS_RXDRDY  (*(volatile uint32_t *)(UART0_BASE + 0x108u))
#define UART0_EVENTS_ERROR   (*(volatile uint32_t *)(UART0_BASE + 0x110u))
#define UART0_EVENTS_TXDRDY  (*(volatile uint32_t *)(UART0_BASE + 0x114u))
#define UART0_INTENSET       (*(volatile uint32_t *)(UART0_BASE + 0x304u))
#define UART0_ENABLE         (*(volatile uint32_t *)(UART0_BASE + 0x500u))
#define UART0_PSELRTS        (*(volatile uint32_t *)(UART0_BASE + 0x508u))
#define UART0_PSELCTS        (*(volatile uint32_t *)(UART0_BASE + 0x50Cu))
#define UART0_RXD            (*(volatile uint32_t *)(UART0_BASE + 0x518u))
#define UART0_TXD            (*(volatile uint32_t *)(UART0_BASE + 0x51Cu))
#define UART0_BAUDRATE       (*(volatile uint32_t *)(UART0_BASE + 0x524u))
#define UART0_PSELRXD        (*(volatile uint32_t *)(UART0_BASE + 0x534u))
#define UART0_PSELTXD        (*(volatile uint32_t *)(UART0_BASE + 0x538u))
#define UART0_CONFIG         (*(volatile uint32_t *)(UART0_BASE + 0x56Cu))

#define UART0_ENABLE_VALUE   4u
#define UART0_BAUD_115200    0x01D7E000u   /* legacy UART datasheet constant */
#define UART_INTEN_RXDRDY    (1u << 2)
#define UART_PIN_DISCONNECTED 0xFFFFFFFFu

/* IRQ2 = UARTE0/UART0 (shared vector on nRF52840). */
#define IRQ_UART0 2

#endif /* PILLOS_NRF52840_REGS_H */
