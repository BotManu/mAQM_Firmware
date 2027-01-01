CROSS_COMPILE ?= arm-none-eabi-
CC := $(CROSS_COMPILE)gcc
OBJCOPY := $(CROSS_COMPILE)objcopy
SIZE := $(CROSS_COMPILE)size

BUILD := build
TARGET := $(BUILD)/mAQM_Firmware
HAL := Drivers/STM32F4xx_HAL_Driver
CMSIS := Drivers/CMSIS
CPU := -mcpu=cortex-m4 -mthumb -mfpu=fpv4-sp-d16 -mfloat-abi=hard

CPPFLAGS += -DSTM32F411xE -DUSE_HAL_DRIVER \
            -ICore/Inc -IBoard -IApp -IDrivers -I$(HAL)/Inc \
            -I$(CMSIS)/Include -I$(CMSIS)/Device/ST/STM32F4xx/Include
CFLAGS += $(CPU) -std=c11 -Os -g3 -Wall -Wextra -ffunction-sections -fdata-sections
LDFLAGS += $(CPU) -TSTM32F411RETX_FLASH.ld --specs=nano.specs --specs=nosys.specs \
           -Wl,--gc-sections,-Map=$(TARGET).map

HAL_MODULES := hal hal_adc hal_cortex hal_dma hal_gpio hal_i2c hal_pwr hal_rcc hal_rtc hal_rtc_ex hal_spi hal_uart
SOURCES := Core/Src/main.c Core/Src/system_stm32f4xx.c Board/board.c \
           App/product.c App/product_display.c Drivers/product_flash.c Drivers/product_radio.c \
           App/station.c App/telemetry.c App/debug_log.c App/presence.c App/display.c \
           App/font16.c App/font24.c Drivers/panel.c Drivers/scd4x.c Drivers/sen55.c Drivers/sensirion_bus.c \
           $(addprefix $(HAL)/Src/stm32f4xx_,$(addsuffix .c,$(HAL_MODULES)))
STARTUP := Core/Startup/startup_stm32f411retx.s
OBJECTS := $(addprefix $(BUILD)/,$(SOURCES:.c=.o) $(STARTUP:.s=.o))

.PHONY: all
all: $(TARGET).elf $(TARGET).hex $(TARGET).bin

$(TARGET).elf: $(OBJECTS) STM32F411RETX_FLASH.ld
	$(CC) $(LDFLAGS) $(OBJECTS) -o $@
	$(SIZE) $@

$(TARGET).hex: $(TARGET).elf
	$(OBJCOPY) -O ihex $< $@

$(TARGET).bin: $(TARGET).elf
	$(OBJCOPY) -O binary $< $@

$(BUILD)/%.o: %.c Makefile
	$(CC) $(CPPFLAGS) $(CFLAGS) -MMD -MP -c $< -o $@

$(BUILD)/%.o: %.s Makefile
	$(CC) $(CPU) -g3 -c $< -o $@

# Create each parent before its children, including with make -j.
DIRECTORIES := $(sort $(dir $(OBJECTS)))
$(OBJECTS): | $(DIRECTORIES)
$(DIRECTORIES): | $(BUILD)/
$(BUILD)/Drivers/STM32F4xx_HAL_Driver/Src/: | $(BUILD)/Drivers/

$(BUILD)/ $(DIRECTORIES):
ifeq ($(OS),Windows_NT)
	if not exist "$(subst /,\,$(@:/=))" mkdir "$(subst /,\,$(@:/=))"
else
	mkdir -p "$@"
endif

-include $(OBJECTS:.o=.d)
