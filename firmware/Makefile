CROSS   ?= arm-none-eabi-
CC      := $(CROSS)gcc
OBJCOPY := $(CROSS)objcopy
SIZE    := $(CROSS)size

BUILD_DIR ?= build
TARGET    := $(BUILD_DIR)/firmware

MCU_FLAGS := -mcpu=cortex-m3 -mthumb -mfloat-abi=soft

C_SOURCES := \
    $(wildcard Core/*.c) \
    $(wildcard App/*.c) \
    $(wildcard BSP/*.c) \
    $(wildcard Tasks/*.c) \
    Libraries/CMSIS/system_stm32f10x.c \
    $(wildcard Middlewares/FreeRTOS/Source/*.c) \
    Middlewares/FreeRTOS/Source/portable/GCC/ARM_CM3/port.c \
    Middlewares/FreeRTOS/Source/portable/MemMang/heap_4.c \
    $(wildcard Libraries/STM32F10x_StdPeriph_Driver/src/*.c)

ASM_SOURCES := startup_stm32f10x_hd_gcc.s

INCLUDES := \
    -ICore \
    -IApp \
    -IBSP \
    -ITasks \
    -IMiddlewares/FreeRTOS/Source/include \
    -IMiddlewares/FreeRTOS/Source/portable/GCC/ARM_CM3 \
    -ILibraries/CMSIS \
    -ILibraries/STM32F10x_StdPeriph_Driver/inc

DEFINES := -DSTM32F10X_HD -DUSE_STDPERIPH_DRIVER -DHSE_VALUE=8000000

NEWLIB_INCLUDE ?=
NEWLIB_LIB ?=

CFLAGS := $(MCU_FLAGS) -std=c11 -O2 -g3 -Wall -Wextra -Werror \
          -Wno-unused-parameter -ffunction-sections -fdata-sections -fno-common \
          $(if $(NEWLIB_INCLUDE),-isystem $(NEWLIB_INCLUDE)) \
          $(DEFINES) $(INCLUDES)

LDFLAGS := $(MCU_FLAGS) -TSTM32F103ZE_FLASH.ld -nostartfiles \
           $(if $(NEWLIB_LIB),-L$(NEWLIB_LIB)) \
           -Wl,--gc-sections -Wl,-Map=$(BUILD_DIR)/firmware.map \
           -Wl,--print-memory-usage

LDLIBS := -Wl,--start-group -lc -lm -lnosys -lgcc -Wl,--end-group

OBJECTS := $(addprefix $(BUILD_DIR)/,$(C_SOURCES:.c=.o) $(ASM_SOURCES:.s=.o))
DEPS    := $(OBJECTS:.o=.d)

.PHONY: all clean size

all: $(TARGET).elf $(TARGET).hex $(TARGET).bin size

$(BUILD_DIR)/%.o: %.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -MMD -MP -c $< -o $@

$(BUILD_DIR)/%.o: %.s
	@mkdir -p $(dir $@)
	$(CC) $(MCU_FLAGS) -g3 -c $< -o $@

$(TARGET).elf: $(OBJECTS) STM32F103ZE_FLASH.ld
	$(CC) $(LDFLAGS) $(OBJECTS) -o $@ $(LDLIBS)

$(TARGET).hex: $(TARGET).elf
	$(OBJCOPY) -O ihex $< $@

$(TARGET).bin: $(TARGET).elf
	$(OBJCOPY) -O binary $< $@

size: $(TARGET).elf
	$(SIZE) --format=berkeley $<

clean:
	rm -rf $(BUILD_DIR)

-include $(DEPS)
