# 各层独立维护源码清单。切换平台时只需替换 driver_code 或指定 PLATFORM_MK。
PROJECTNAME := fireware
PLATFORM_MK ?= driver_code/platform.mk

# The standalone checkout historically lived at SOC/SR5E1E3_code. In the
# parent workspace it is one level below the repository root instead.
COMMON_ROOT ?= $(if $(wildcard $(abspath ../bsp/hal/include/hal_uart.h)),$(abspath ..),$(abspath ../..))
vpath APP/%.c $(COMMON_ROOT)
vpath BSP/%.c $(COMMON_ROOT)
# Use the parent repository application entry point while keeping the object
# inside this board's build directory.
vpath main.c $(COMMON_ROOT)/src

HAL_SRCS := HAL/landtower_hal_spi.c
HAL_INCS := HAL

include protocol_code/protocol.mk
include device_code/devices.mk

APP_SRCS := main.c user_code/rtos_demo.c user_code/net_stack.c \
            user_code/cli.c user_code/cli_tcp.c

PORTABLE_SRCS := $(HAL_SRCS) $(PROTOCOL_SRCS) $(DEVICE_SRCS) $(APP_SRCS)
PORTABLE_INCS := $(PROTOCOL_INCS) $(DEVICE_INCS) user_code
PORTABLE_DEFS := $(DEVICE_DEFS)

include $(PLATFORM_MK)
