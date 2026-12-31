# CH592D Firefly BLE firmware
# Toolchain: riscv-none-elf-gcc (xPack) or riscv64-unknown-elf-gcc

TARGET      := firefly
BUILD_DIR   := build
SRC_DIR     := src
SDK         := sdk

PREFIX      ?= $(shell command -v riscv-none-elf-gcc >/dev/null 2>&1 && echo riscv-none-elf- || \
                 (command -v riscv64-unknown-elf-gcc >/dev/null 2>&1 && echo riscv64-unknown-elf- || \
                  echo riscv-none-elf-))

# xPack ships nano.specs. Ubuntu gcc-riscv64-unknown-elf often only has picolibc.
NANO_SPECS  := $(shell $(PREFIX)gcc -print-file-name=nano.specs 2>/dev/null)
SPECS       := $(if $(wildcard $(NANO_SPECS)),--specs=nano.specs --specs=nosys.specs,--specs=picolibc.specs)

CC          := $(PREFIX)gcc
OBJCOPY     := $(PREFIX)objcopy
OBJDUMP     := $(PREFIX)objdump
SIZE        := $(PREFIX)size

ARCH        := -march=rv32imac_zicsr_zifencei -mabi=ilp32 -mcmodel=medany

C_SRCS := \
  $(SRC_DIR)/main.c \
  $(SRC_DIR)/peripheral.c \
  $(SRC_DIR)/rgb_profile.c \
  $(SRC_DIR)/led.c \
  $(SRC_DIR)/isp.c \
  $(SRC_DIR)/shutdown.c \
  $(SRC_DIR)/watchdog.c \
  $(SDK)/BLE/HAL/MCU.c \
  $(SDK)/BLE/HAL/RTC.c \
  $(SDK)/BLE/HAL/SLEEP.c \
  $(SDK)/StdPeriphDriver/CH59x_adc.c \
  $(SDK)/StdPeriphDriver/CH59x_clk.c \
  $(SDK)/StdPeriphDriver/CH59x_flash.c \
  $(SDK)/StdPeriphDriver/CH59x_gpio.c \
  $(SDK)/StdPeriphDriver/CH59x_pwr.c \
  $(SDK)/StdPeriphDriver/CH59x_sys.c \
  $(SDK)/StdPeriphDriver/CH59x_timer0.c \
  $(SDK)/RVMSIS/core_riscv.c

S_SRCS := \
  $(SDK)/BLE/LIB/ble_task_scheduler.S \
  $(SDK)/Startup/startup_CH592.S

OBJS := $(patsubst %.c,$(BUILD_DIR)/%.o,$(C_SRCS)) \
        $(patsubst %.S,$(BUILD_DIR)/%.o,$(S_SRCS))

INCLUDES := \
  -I$(SRC_DIR) \
  -I$(SDK)/StdPeriphDriver/inc \
  -I$(SDK)/RVMSIS \
  -I$(SDK)/BLE/LIB \
  -I$(SDK)/BLE/HAL/include

DEFS := \
  -DCLK_OSC32K=1 \
  -DDCDC_ENABLE=FALSE \
  -DHAL_SLEEP=TRUE \
  -DCENTRAL_MAX_CONNECTION=0 \
  -DPERIPHERAL_MAX_CONNECTION=1 \
  -DHAL_LED=FALSE \
  -DHAL_KEY=FALSE \
  -DINT_SOFT \
  -DBLE_SNV=FALSE

CFLAGS := $(ARCH) -msmall-data-limit=8 -mno-save-restore -Os \
          -fmessage-length=0 -fsigned-char -ffunction-sections -fdata-sections \
          -std=gnu99 -Wall -Wno-unused $(INCLUDES) $(DEFS) $(SPECS) -g

LDFLAGS := $(ARCH) -T $(SDK)/Ld/Link.ld -nostartfiles \
           -Xlinker --gc-sections -Xlinker --print-memory-usage \
           -Wl,-Map,$(BUILD_DIR)/$(TARGET).map \
           $(SPECS)

LIBS := -L$(SDK)/StdPeriphDriver -lISP592 -L$(SDK)/BLE/LIB -lCH59xBLE

GLOW_TARGET := firefly_glow
GLOW_C_SRCS := \
  glow/main.c \
  $(SDK)/StdPeriphDriver/CH59x_clk.c \
  $(SDK)/StdPeriphDriver/CH59x_gpio.c \
  $(SDK)/StdPeriphDriver/CH59x_pwr.c \
  $(SDK)/StdPeriphDriver/CH59x_sys.c \
  $(SDK)/StdPeriphDriver/CH59x_timer0.c \
  $(SDK)/RVMSIS/core_riscv.c
GLOW_S_SRCS := $(SDK)/Startup/startup_CH592.S
GLOW_OBJS := $(patsubst %.c,$(BUILD_DIR)/glow/%.o,$(GLOW_C_SRCS)) \
             $(patsubst %.S,$(BUILD_DIR)/glow/%.o,$(GLOW_S_SRCS))
GLOW_CFLAGS := $(ARCH) -msmall-data-limit=8 -mno-save-restore -Os \
          -fmessage-length=0 -fsigned-char -ffunction-sections -fdata-sections \
          -std=gnu99 -Wall -Wno-unused \
          -I$(SDK)/StdPeriphDriver/inc -I$(SDK)/RVMSIS \
          -DCLK_OSC32K=1 -DDCDC_ENABLE=FALSE -DINT_SOFT $(SPECS) -g
GLOW_LDFLAGS := $(ARCH) -T $(SDK)/Ld/Link.ld -nostartfiles \
           -Xlinker --gc-sections -Xlinker --print-memory-usage \
           -Wl,-Map,$(BUILD_DIR)/$(GLOW_TARGET).map \
           $(SPECS)
GLOW_LIBS := -L$(SDK)/StdPeriphDriver -lISP592

.PHONY: all ble glow purple clean flash-help size

all: ble glow

# Historical alias: the standalone bring-up image is now firefly_glow.
purple: glow

ble: $(BUILD_DIR)/$(TARGET).elf $(BUILD_DIR)/$(TARGET).hex $(BUILD_DIR)/$(TARGET).bin size
	@mkdir -p ../../public/firmware/ch592d-v1 ../../public/firmware
	@cp -f $(BUILD_DIR)/$(TARGET).hex $(BUILD_DIR)/$(TARGET).bin ../../public/firmware/ch592d-v1/
	@cp -f $(BUILD_DIR)/$(TARGET).hex $(BUILD_DIR)/$(TARGET).bin ../../public/firmware/
	@cp -f $(BUILD_DIR)/$(TARGET).hex $(BUILD_DIR)/$(TARGET).bin ./
	@echo "Built $(BUILD_DIR)/$(TARGET).hex and $(BUILD_DIR)/$(TARGET).bin"

glow: $(BUILD_DIR)/$(GLOW_TARGET).elf $(BUILD_DIR)/$(GLOW_TARGET).hex $(BUILD_DIR)/$(GLOW_TARGET).bin
	@mkdir -p ../../public/firmware/ch592d-v1 ../../public/firmware
	@cp -f $(BUILD_DIR)/$(GLOW_TARGET).hex $(BUILD_DIR)/$(GLOW_TARGET).bin ../../public/firmware/ch592d-v1/
	@cp -f $(BUILD_DIR)/$(GLOW_TARGET).hex $(BUILD_DIR)/$(GLOW_TARGET).bin ../../public/firmware/
	@rm -f ../../public/firmware/ch592d-v1/purple_breath.hex ../../public/firmware/ch592d-v1/purple_breath.bin
	@rm -f ../../public/firmware/purple_breath.hex ../../public/firmware/purple_breath.bin
	@$(SIZE) --format=berkeley $(BUILD_DIR)/$(GLOW_TARGET).elf
	@$(OBJDUMP) -f $(BUILD_DIR)/$(GLOW_TARGET).elf | head -8
	@echo "Built $(BUILD_DIR)/$(GLOW_TARGET).hex and $(BUILD_DIR)/$(GLOW_TARGET).bin"

$(BUILD_DIR)/$(TARGET).elf: $(OBJS)
	$(CC) $(LDFLAGS) -o $@ $(OBJS) $(LIBS)

$(BUILD_DIR)/$(TARGET).hex: $(BUILD_DIR)/$(TARGET).elf
	$(OBJCOPY) -O ihex $< $@

$(BUILD_DIR)/$(TARGET).bin: $(BUILD_DIR)/$(TARGET).elf
	$(OBJCOPY) -O binary -S $< $@

$(BUILD_DIR)/$(GLOW_TARGET).elf: $(GLOW_OBJS)
	$(CC) $(GLOW_LDFLAGS) -o $@ $(GLOW_OBJS) $(GLOW_LIBS)

$(BUILD_DIR)/$(GLOW_TARGET).hex: $(BUILD_DIR)/$(GLOW_TARGET).elf
	$(OBJCOPY) -O ihex $< $@

$(BUILD_DIR)/$(GLOW_TARGET).bin: $(BUILD_DIR)/$(GLOW_TARGET).elf
	$(OBJCOPY) -O binary -S $< $@

$(BUILD_DIR)/glow/%.o: %.c
	@mkdir -p $(dir $@)
	$(CC) $(GLOW_CFLAGS) -MMD -MP -MF $(@:.o=.d) -c $< -o $@

$(BUILD_DIR)/glow/%.o: %.S
	@mkdir -p $(dir $@)
	$(CC) $(GLOW_CFLAGS) -x assembler-with-cpp -MMD -MP -MF $(@:.o=.d) -c $< -o $@

$(BUILD_DIR)/%.o: %.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -MMD -MP -MF $(@:.o=.d) -c $< -o $@

$(BUILD_DIR)/%.o: %.S
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -x assembler-with-cpp -MMD -MP -MF $(@:.o=.d) -c $< -o $@

size: $(BUILD_DIR)/$(TARGET).elf
	$(SIZE) --format=berkeley $<
	$(OBJDUMP) -h $< | head -20
	@echo "---- entry / sections ----"
	$(OBJDUMP) -f $< | head -8

clean:
	rm -rf $(BUILD_DIR)

-include $(OBJS:.o=.d)
-include $(GLOW_OBJS:.o=.d)
