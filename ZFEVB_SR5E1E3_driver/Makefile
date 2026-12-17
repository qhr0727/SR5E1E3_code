################################################################################
# Project makefile.
################################################################################

# 'Stellar SDK' project values
PROJECTNAME := fireware
SDKID := StellarESDK-1.5.0

# Please Update it if you move your workspace
# 工程已移动到当前目录 原相对路径 ../../../SDKS 失效 这里直接指向 StellarStudio 安装目录下的 SDK
STELLAR_E_SDK_RELATIVE_PATH := C:/StellarStudio-7.0/SDKS/$(SDKID)
TEST_ROOT_DIR := $(STELLAR_E_SDK_RELATIVE_PATH)
PROJECT_COMMON_DIR := $(STELLAR_E_SDK_RELATIVE_PATH)/Projects/SDKTests/CommonBuild
CONFIG_BOARD := Config

include $(PROJECT_COMMON_DIR)/make/test_defs.mk

################################################################################
# Project builds
################################################################################
BUILD_OS_OSAL                  := 1
BUILD_OS_FREERTOS              := 1

BUILD_DRIVERS_GPIO             := 1
BUILD_DRIVERS_EXTI             := 1
BUILD_DRIVERS_SARADC           := 1
BUILD_DRIVERS_CORDIC           := 1

BUILD_DRIVERS_DMA              := 1
BUILD_DRIVERS_UART             := 1
BUILD_DRIVERS_SPI              := 1
BUILD_DRIVERS_CAN              := 1

BUILD_DRIVERS_TIM              := 1
BUILD_DRIVERS_HRTIM            := 1
BUILD_DRIVERS_TIM_TS           := 1

################################################################################
# Add project files
################################################################################

# Application name
APP_NAME := $(PROJECTNAME)

# lwIP 的 sys_msleep 由 FreeRTOS 移植层 port/sys_arch.c 提供，省略 core/sys.c 的默认实现。
# C sources
C_SRCS += \
	src/main.c \
	\
	driver_code/debug_uart.c \
	driver_code/hrtim_pwm.c \
	driver_code/sradc_sample.c \
	driver_code/timts_pit.c \
	driver_code/system_init.c \
	driver_code/spi_config.c \
	driver_code/can_config.c \
	driver_code/motor_exti_config.c \
	\
	device_code/zf_device_wireless_uart.c \
	device_code/zf_device_ips200.c \
	device_code/zf_device_imu660ra.c \
	device_code/zf_device_spi_encoder.c \
	device_code/lan8651/zf_device_lan8651.c \
	device_code/lan8651/lan8651_t1s.c \
	device_code/fram/zf_device_spi_fram.c \
	device_code/fram/fram_storage.c \
	\
	protocol_code/t1s_protocol.c \
	protocol_code/spi_protocol.c \
	protocol_code/can_protocol.c \
	protocol_code/oa_tc6/libtc6/tc6.c \
	protocol_code/oa_tc6/libtc6/tc6-regs.c \
	protocol_code/oa_tc6/oa_tc6_port.c \
	protocol_code/lwip/port/sys_arch.c \
	protocol_code/lwip/src/api/api_lib.c \
	protocol_code/lwip/src/api/api_msg.c \
	protocol_code/lwip/src/api/err.c \
	protocol_code/lwip/src/api/netbuf.c \
	protocol_code/lwip/src/api/tcpip.c \
	protocol_code/lwip/src/netif/ethernet.c \
	protocol_code/lwip/src/core/def.c \
	protocol_code/lwip/src/core/inet_chksum.c \
	protocol_code/lwip/src/core/init.c \
	protocol_code/lwip/src/core/ip.c \
	protocol_code/lwip/src/core/mem.c \
	protocol_code/lwip/src/core/memp.c \
	protocol_code/lwip/src/core/netif.c \
	protocol_code/lwip/src/core/pbuf.c \
	protocol_code/lwip/src/core/raw.c \
	protocol_code/lwip/src/core/stats.c \
	protocol_code/lwip/src/core/tcp.c \
	protocol_code/lwip/src/core/tcp_in.c \
	protocol_code/lwip/src/core/tcp_out.c \
	protocol_code/lwip/src/core/timeouts.c \
	protocol_code/lwip/src/core/udp.c \
	protocol_code/lwip/src/core/ipv4/etharp.c \
	protocol_code/lwip/src/core/ipv4/icmp.c \
	protocol_code/lwip/src/core/ipv4/ip4.c \
	protocol_code/lwip/src/core/ipv4/ip4_addr.c \
	protocol_code/lwip/src/core/ipv4/ip4_frag.c \
	\
	seekfree_assistant/zf_common_fifo.c \
	seekfree_assistant/seekfree_assistant.c \
	seekfree_assistant/seekfree_assistant_interface.c \
	\
	user_code/rtos_demo.c \
	user_code/net_stack.c \
	user_code/cli.c \
	user_code/cli_tcp.c \
	user_code/system_boot.c \
	\

# Add entries to the files in user_code, as if they were files above
	
# C includes
# PLEASE UPDATE IT FOR GENERATED CODE
# Open when an .gpio file has been added to open this include
# Add src-gen/... when an .Sr5e1_clk file has been added to open this include
# Add cfg/ when any driver config file has been added to open this include
C_INCS += \
	src-gen/ \
	src-gen/sr5e1 \
	\
	driver_code/ \
	device_code/lan8651/ \
	device_code/ \
	device_code/fram/ \
	protocol_code/ \
	protocol_code/oa_tc6/ \
	protocol_code/oa_tc6/libtc6/ \
	protocol_code/lwip/port/ \
	protocol_code/lwip/src/include/ \
	seekfree_assistant/ \
	user_code/ \

# 强制预包含工程级 FreeRTOS 配置 覆盖 SDK 默认配置 (详见 user_code/FreeRTOSConfig.h 头部说明)
C_OPTS += -include user_code/FreeRTOSConfig.h

LIBS = -lm

################################################################################
# Include 'Stellar SDK' top level makefile
################################################################################
include $(STELLAR_E_SDK_BUILD_SYSTEM_DIR)/StellarESDK.mk

################################################################################
# Define 'Stellar E SDK' compiling target
################################################################################
all: default-all


