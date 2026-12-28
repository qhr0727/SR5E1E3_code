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

LAN8651_DIR := app/lan8651
TC6_DIR := $(LAN8651_DIR)/oa_tc6
LWIP_DIR := $(LAN8651_DIR)/lwip
LWIP_MK := $(COMMON_ROOT)/$(LWIP_DIR)/lwip.mk
include $(LWIP_MK)

LAN8651_SRCS := $(LAN8651_DIR)/lan8651_app.c $(LAN8651_DIR)/lan8651_protocol.c \
                $(LAN8651_DIR)/lan8651_cli.c $(TC6_DIR)/oa_tc6_port.c \
                $(TC6_DIR)/libtc6/tc6.c $(TC6_DIR)/libtc6/tc6-regs.c

PARENT_APP_SRCS := main.c app/app_freertos/app_freertos.c \
                  app/cybergear/cybergear.c app/cybergear/cybergear_app.c app/cybergear/cybergear_cli.c \
                  app/jy901s/jy901s.c app/jy901s/jy901s_parse.c app/jy901s/jy901s_protocol.c \
                  app/sbus/sbus.c app/sbus/sbus_parse.c app/sbus/sbus_protocol.c \
                  app/protocol/board_can.c app/labs/sensor_report.c \
                  app/can_bench.c app/labs/lab_test.c app/labs/uart_lab_protocol.c \
                  $(LAN8651_SRCS)
PARENT_APP_INCS := $(addprefix $(COMMON_ROOT)/,common app app/jy901s app/sbus app/labs \
                  bsp/hal/include drivers/include data_struct/ringbuffer)

PORTABLE_SRCS := $(LWIP_SRCS) $(PARENT_APP_SRCS)

include $(PLATFORM_MK)

# 构建后通过 J-Link (OpenOCD) 烧录，不启动 GDB 服务。OpenOCD 随 StellarStudio 安装，
# 可用 OPENOCD / OPENOCD_SCRIPTS 覆盖；OPENOCD_CFG 可换成 StellarLINK 的 board/sr5e1_evb.cfg。
# 默认烧录校验后复位运行；需要自己复位板子时执行 make install OPENOCD_RESET= 。
STELLAR_OPENOCD ?= C:/StellarStudio-7.0/openocd
OPENOCD ?= $(if $(wildcard $(STELLAR_OPENOCD)/bin/openocd.exe),$(STELLAR_OPENOCD)/bin/openocd.exe,openocd)
# 这版 OpenOCD 不按可执行文件位置查找 scripts，固定目录下显式传入；PATH 中的 openocd 按自身安装查找。
OPENOCD_SCRIPTS ?= $(if $(wildcard $(STELLAR_OPENOCD)/bin/openocd.exe),$(STELLAR_OPENOCD)/scripts,)
OPENOCD_CFG ?= board/sr5e1_evb_jlink.cfg
OPENOCD_RESET ?= reset

.PHONY: install
install: all
	"$(OPENOCD)" $(if $(OPENOCD_SCRIPTS),-s "$(OPENOCD_SCRIPTS)") -f $(OPENOCD_CFG) \
		-c "program $(TARGET_BUILD_DIR)/$(APP_NAME).elf verify $(OPENOCD_RESET) exit"
