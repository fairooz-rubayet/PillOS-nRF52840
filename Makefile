# PillOS - Makefile (GNU Arm Embedded Toolchain assumed on PATH)
#
#   make            build build/PillOS.elf/.bin/.hex
#   make flash      flash via OpenOCD + ST-Link (adjust if needed)
#   make clean
#
# No make on Windows? Use `python tools/build.py` instead - it finds the
# compiler in the usual install locations for you.

TARGET    := PillOS
BUILD_DIR := build
FIRMWARE  := firmware

CROSS_COMPILE ?= arm-none-eabi-
CC      := $(CROSS_COMPILE)gcc
OBJCOPY := $(CROSS_COMPILE)objcopy
SIZE    := $(CROSS_COMPILE)size

CFLAGS := -mcpu=cortex-m4 -mthumb -mabi=aapcs -mfloat-abi=soft \
          -std=c11 -O2 -g3 -Wall -Wextra \
          -ffunction-sections -fdata-sections \
          -I$(FIRMWARE)
# Extra flags you can pass: make CFLAGS_EXTRA="-DPILLOS_DEBUG=1"

LDFLAGS := -mcpu=cortex-m4 -mthumb -mabi=aapcs -mfloat-abi=soft \
           -T$(FIRMWARE)/nrf52840.ld \
           -specs=nano.specs \
           -Wl,--gc-sections -Wl,--no-warn-rwx-segments \
           -Wl,-Map=$(BUILD_DIR)/$(TARGET).map \
           -Wl,--print-memory-usage \
           -lc -lm

SRCS := $(wildcard $(FIRMWARE)/*.c)
OBJS := $(patsubst $(FIRMWARE)/%.c,$(BUILD_DIR)/%.o,$(SRCS))

ELF := $(BUILD_DIR)/$(TARGET).elf
BIN := $(BUILD_DIR)/$(TARGET).bin
HEX := $(BUILD_DIR)/$(TARGET).hex

all: $(ELF) $(BIN) $(HEX)
	@$(SIZE) $(ELF)

$(BUILD_DIR)/%.o: $(FIRMWARE)/%.c | $(BUILD_DIR)
	$(CC) $(CFLAGS) $(CFLAGS_EXTRA) -c $< -o $@

$(ELF): $(OBJS) $(FIRMWARE)/nrf52840.ld
	$(CC) $(OBJS) $(LDFLAGS) -o $@

$(BIN): $(ELF)
	$(OBJCOPY) -O binary $< $@

$(HEX): $(ELF)
	$(OBJCOPY) -O ihex $< $@

$(BUILD_DIR):
	mkdir -p $(BUILD_DIR)

flash: $(ELF)
	pyocd flash --target nrf52840_xxaa $(ELF)

clean:
	rm -rf $(BUILD_DIR)

.PHONY: all clean flash
