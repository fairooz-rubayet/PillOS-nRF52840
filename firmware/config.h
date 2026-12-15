/*
 * PillOS - configuration
 *
 * Everything tunable lives here. Change a value, rebuild, done.
 * No heap, no dynamic allocation anywhere in the kernel: all stacks
 * come from a fixed static pool (see kernel.c).
 */
#ifndef PILLOS_CONFIG_H
#define PILLOS_CONFIG_H

#define PILLOS_VERSION        "1.0.0"
#define PILLOS_NAME           "PillOS"

/* Board identity (used by the shell `info`/`mem` commands). */
#define CONFIG_CHIP_NAME      "nRF52840 (PCA10056 DK / XIAO BLE)"
#define CONFIG_CPU_NAME       "Cortex-M4F"
#define CONFIG_FLASH_KIB      1024
#define CONFIG_RAM_BYTES      262144

/* --- Kernel ------------------------------------------------------------- */
/* SysTick frequency. 1000 Hz = 1 ms tick granularity. */
#define CONFIG_TICK_HZ        1000

/* Round-robin time slice given to each ready task, in milliseconds. */
#define CONFIG_TIME_SLICE_MS  10

/* Hard cap on number of tasks (TCBs are statically allocated). */
#define CONFIG_MAX_TASKS      8

/* Static stack pool carved up by kernel_create_task(). 3072 words = 12 KiB.
 * Budget: idle 96 + shell 512 + LED 96 + OLED 256 = 960 words typical,
 * leaving headroom for your own tasks. */
#define CONFIG_STACK_POOL_WORDS 3072

#define CONFIG_IDLE_STACK_WORDS 96

/* --- Console / UART ----------------------------------------------------- */
#define CONFIG_UART_BAUD      115200

/* UART RX ring buffer size. Must be a power of two. */
#define CONFIG_UART_RX_BUF_SIZE 128

/* --- Shell -------------------------------------------------------------- */
#define CONFIG_SHELL_LINE_MAX   96
#define CONFIG_SHELL_HISTORY    4
#define CONFIG_SHELL_MAX_TOKENS 8

/* --- Optional demo tasks / peripherals ---------------------------------- */
/* SSD1306 OLED on pins P0.26 (SCL) / P0.27 (SDA), address 0x3C.
 * If no display is wired up the driver probes for it and idles quietly. */
#define CONFIG_OLED_ENABLED       1
#define CONFIG_OLED_TASK_ENABLED  1

/* P0.13 heartbeat LED task (PCA10056 LED1). */
#define CONFIG_LED_TASK_ENABLED   1

#endif /* PILLOS_CONFIG_H */
