# 各层独立维护源码清单。切换平台时只需替换 driver_code 或指定 PLATFORM_MK。
PROJECTNAME := fireware
PLATFORM_MK ?= driver_code/platform.mk

# The standalone checkout historically lived at SOC/SR5E1E3_code. In the
# parent workspace it is one level below the repository root instead.
COMMON_ROOT ?= $(if $(wildcard $(abspath ../bsp/hal/include/hal_uart.h)),$(abspath ..),$(abspath ../..))
# Use the parent repository application entry point while keeping the object
# inside this board's build directory.
vpath main.c $(COMMON_ROOT)/src
vpath app/%.c $(COMMON_ROOT)

include protocol_code/protocol.mk
include device_code/devices.mk

PARENT_APP_SRCS := main.c \
                  app/cybergear/cybergear.c app/cybergear/cybergear_app.c app/cybergear/cybergear_cli.c \
                  app/jy901s/jy901s.c app/jy901s/jy901s_parse.c app/jy901s/jy901s_protocol.c \
                  app/sbus/sbus.c app/sbus/sbus_parse.c app/sbus/sbus_protocol.c \
                  app/protocol/board_can.c app/labs/sensor_report.c \
                  app/can_bench.c app/labs/lab_test.c app/labs/uart_lab_protocol.c \
                  app/labs/lan8651_spi_test.c
PARENT_APP_INCS := $(addprefix $(COMMON_ROOT)/,common app app/jy901s app/sbus app/labs \
                  bsp/hal/include drivers/include data_struct/ringbuffer)

# rtos_demo.c also supplies the kernel's static allocation and overflow hooks.
APP_SRCS := $(PARENT_APP_SRCS) user_code/rtos_demo.c \
            user_code/net_stack.c user_code/cli.c user_code/cli_tcp.c

PORTABLE_SRCS := $(PROTOCOL_SRCS) $(DEVICE_SRCS) $(APP_SRCS)

include $(PLATFORM_MK)
