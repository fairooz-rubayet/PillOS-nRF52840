/*
 * PillOS legacy UART0 driver (nRF52840) - P0.06 = TXD, P0.08 = RXD
 *
 * TX: polling via TXDRDY event. RX: interrupt + ring buffer.
 * Baud: Nordic uses fixed datasheet constants, not a divider formula;
 * only 115200 is wired up here (that is the console default). Change
 * UART0_BAUDRATE in uart_init to another datasheet constant if needed.
 * Pins are config constants below - rewire with two numbers.
 */
#include "uart.h"
#include "board.h"
#include "config.h"
#include "ringbuf.h"
#include "nrf52840_regs.h"

#define UART_TX_PIN 6u    /* P0.06 */
#define UART_RX_PIN 8u    /* P0.08 */

static ringbuf_t rx_ring;
static uint8_t rx_storage[CONFIG_UART_RX_BUF_SIZE];

static void nvic_enable_irq(uint32_t irq, uint32_t prio)
{
    NVIC_IPR(irq) = (uint8_t)(prio << 4);
    NVIC_ISER(irq) |= (1u << (irq % 32u));
}

void uart_init(uint32_t baud)
{
    (void)baud; /* nRF baudrate is a table constant; see UART0_BAUD_115200 */

    ringbuf_init(&rx_ring, rx_storage, CONFIG_UART_RX_BUF_SIZE);

    /* Pin configs: TXD push-pull out, RXD input with pull-up. */
    GPIO_P0_PIN_CNF(UART_TX_PIN) = PIN_CNF_OUTPUT_PP;
    GPIO_P0_PIN_CNF(UART_RX_PIN) = PIN_CNF_PULL_PULLUP; /* DIR=0, INPUT=0 (buffer on) */

    UART0_ENABLE = UART0_ENABLE_VALUE;
    UART0_PSELTXD = UART_TX_PIN;
    UART0_PSELRXD = UART_RX_PIN;
    UART0_PSELRTS = UART_PIN_DISCONNECTED;
    UART0_PSELCTS = UART_PIN_DISCONNECTED;
    UART0_BAUDRATE = UART0_BAUD_115200;
    UART0_CONFIG = 0; /* no parity, no hardware flow control */

    UART0_TASKS_STARTTX = 1;
    UART0_TASKS_STARTRX = 1;
    UART0_INTENSET = UART_INTEN_RXDRDY;

    nvic_enable_irq(IRQ_UART0, 5);
}

/* Shared UART0/UARTE0 vector on nRF52840 (handler name per CMSIS). */
void UARTE0_UART0_IRQHandler(void)
{
    if (UART0_EVENTS_RXDRDY != 0u) {
        UART0_EVENTS_RXDRDY = 0;
        uint8_t byte = (uint8_t)(UART0_RXD & 0xFFu);
        (void)ringbuf_push(&rx_ring, byte); /* drop on overrun, by design */
    }
    if (UART0_EVENTS_ERROR != 0u) {
        UART0_EVENTS_ERROR = 0; /* overrun/framing: drop and carry on */
    }
}

void uart_putc(char c)
{
    UART0_EVENTS_TXDRDY = 0;
    UART0_TXD = (uint32_t)(uint8_t)c;
    while (UART0_EVENTS_TXDRDY == 0u) {
        /* spin until the byte has been shifted out */
    }
}

void uart_puts(const char *s)
{
    while (*s != '\0') {
        uart_putc(*s++);
    }
}

int uart_getc_nowait(void)
{
    return ringbuf_pop(&rx_ring);
}

int uart_getc_blocking(void)
{
    int c;
    while ((c = uart_getc_nowait()) < 0) {
        /* spin */
    }
    return c;
}

uint32_t uart_rx_pending(void)
{
    return ringbuf_count(&rx_ring);
}

/* newlib write(): UART console. Expands \n to \r\n for terminals. */
int _write(int fd, const char *buf, int len)
{
    (void)fd;
    for (int i = 0; i < len; i++) {
        if (buf[i] == '\n') {
            uart_putc('\r');
        }
        uart_putc(buf[i]);
    }
    return len;
}
