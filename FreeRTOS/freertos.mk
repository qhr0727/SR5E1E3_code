# Board-local FreeRTOS V11.1.0 kernel integration for SR5E1E3.
# The GCC ARM_CM4F port is used on the Cortex-M7 r1p0 core.

ifeq ($(filter ARM HIGHTEC,$(TOOLCHAIN)),)
$(error SR5E1E3 FreeRTOS V11.1.0 integration requires the ARM or HIGHTEC GCC toolchain)
endif

FREERTOS_SOURCE_DIR := FreeRTOS/Source
FREERTOS_INCS := \
	$(FREERTOS_SOURCE_DIR)/include \
	$(FREERTOS_SOURCE_DIR)/portable/GCC/ARM_CM4F \
	FreeRTOS/config

C_SRCS += \
	$(FREERTOS_SOURCE_DIR)/croutine.c \
	$(FREERTOS_SOURCE_DIR)/event_groups.c \
	$(FREERTOS_SOURCE_DIR)/list.c \
	$(FREERTOS_SOURCE_DIR)/queue.c \
	$(FREERTOS_SOURCE_DIR)/stream_buffer.c \
	$(FREERTOS_SOURCE_DIR)/tasks.c \
	$(FREERTOS_SOURCE_DIR)/timers.c \
	$(FREERTOS_SOURCE_DIR)/portable/MemMang/heap_4.c \
	$(FREERTOS_SOURCE_DIR)/portable/GCC/ARM_CM4F/port.c

C_INCS += $(FREERTOS_INCS)
C_DEFS += BUILD_OS_FREERTOS
