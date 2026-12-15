/*
 * PillOS bit-banged I2C (nRF52840) - P0.26 = SCL, P0.27 = SDA
 *
 * nRF GPIO trick: configure both pins S0D1 (drive-standard-low /
 * disconnect-high) with the internal pull-up enabled. Writing OUT=1
 * then truly releases the line and the pull-up makes it high;
 * writing OUT=0 drives it low. Perfect open-drain emulation.
 * Change pins here if your OLED is wired elsewhere.
 */
#include "i2c_bitbang.h"
#include "nrf52840_regs.h"

#define SCL_PIN 26u
#define SDA_PIN 27u

static void scl_low(void)  { GPIO_P0_OUTCLR = (1u << SCL_PIN); }
static void scl_high(void) { GPIO_P0_OUTSET = (1u << SCL_PIN); }
static void sda_low(void)  { GPIO_P0_OUTCLR = (1u << SDA_PIN); }
static void sda_high(void) { GPIO_P0_OUTSET = (1u << SDA_PIN); }

static void i2c_delay(void)
{
    volatile uint32_t n = 32u;
    while (n > 0u) {
        n--;
    }
}

void i2c_init(void)
{
    uint32_t cnf = PIN_CNF_OUTPUT_PP | PIN_CNF_PULL_PULLUP | PIN_CNF_DRIVE_S0D1;
    GPIO_P0_PIN_CNF(SCL_PIN) = cnf;
    GPIO_P0_PIN_CNF(SDA_PIN) = cnf;
    scl_high();
    sda_high();
    i2c_delay();
}

void i2c_start(void)
{
    sda_high();
    scl_high();
    i2c_delay();
    sda_low();
    i2c_delay();
    scl_low();
}

void i2c_stop(void)
{
    sda_low();
    scl_high();
    i2c_delay();
    sda_high();
    i2c_delay();
}

/* Clock out one byte MSB-first, then read the ACK bit. 1 = ACKed. */
int i2c_write_byte(uint8_t byte)
{
    for (int i = 7; i >= 0; i--) {
        if ((byte & (uint8_t)(1u << (uint32_t)i)) != 0u) {
            sda_high();
        } else {
            sda_low();
        }
        i2c_delay();
        scl_high();
        i2c_delay();
        scl_low();
    }
    sda_high();
    i2c_delay();
    scl_high();
    i2c_delay();
    int ack = ((GPIO_P0_IN & (1u << SDA_PIN)) == 0u) ? 1 : 0;
    scl_low();
    return ack;
}

int i2c_write(const uint8_t *data, uint32_t len)
{
    i2c_start();
    int ok = 1;
    for (uint32_t i = 0; i < len; i++) {
        if (!i2c_write_byte(data[i])) {
            ok = 0;
            break;
        }
    }
    i2c_stop();
    return ok;
}
