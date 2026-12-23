# ZFEVB-SR5E1E3 平台构建配置。SDK、启动、链接、FreeRTOS 移植和板级引脚由本文件接入。
SDK_DIR_NAME := ZFEVB_SR5E1E3
PROJECT_ROOT_DIR := $(CURDIR)

# 使用仓库内裁剪后的 SDK，编译器和 Make 由构建环境提供。
STELLAR_E_SDK_RELATIVE_PATH ?= $(PROJECT_ROOT_DIR)/SDK/$(SDK_DIR_NAME)
TEST_ROOT_DIR := $(STELLAR_E_SDK_RELATIVE_PATH)
PROJECT_COMMON_DIR := $(STELLAR_E_SDK_RELATIVE_PATH)/Projects/SDKTests/CommonBuild
CONFIG_BOARD := Config

ifeq ($(wildcard $(PROJECT_COMMON_DIR)/make/test_defs.mk),)
$(error Project-local SDK build files missing: $(PROJECT_COMMON_DIR))
endif
include $(PROJECT_COMMON_DIR)/make/test_defs.mk

# Windows 上优先使用显式工具链目录，否则查找与 CoreUtils 配套的 GCC。
ifeq ($(OS)-$(TOOLCHAIN),Windows_NT-ARM)
PATH_SEPARATOR := ;
ST_ARM_BIN := $(abspath $(dir $(MAKE_COMMAND))/../../../Toolchain/ARM/MINGW64_NT/10.3-2021.10/bin)
ifneq ($(wildcard $(ST_ARM_BIN)/arm-none-eabi-gcc.exe),)
STELLAR_E_SDK_TOOLCHAIN_PATH ?= $(ST_ARM_BIN)
endif
ifdef STELLAR_E_SDK_TOOLCHAIN_PATH
# toolchain_arm_m7.mk 会重新赋值，保留选中的目录供 SDK 设置构建进程的 PATH。
override STELLAR_E_SDK_TOOLCHAIN_PATH := $(subst \,/,$(STELLAR_E_SDK_TOOLCHAIN_PATH))
endif
endif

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
BUILD_DRIVERS_FLASH            := 1

# Board-level peripheral instance ownership. Override any switch on the make
# command line. Signal pins are described by BSP/bsp_board_pinmux.h. Device
# endpoints select an instance and their own CS/IRQ/reset pins separately.
LANDTOWER_NET_SPI_INSTANCE ?= 4
BSP_SPI1_INSTANCE_ENABLE ?= 1
BSP_SPI2_INSTANCE_ENABLE ?= $(if $(filter 2,$(LANDTOWER_NET_SPI_INSTANCE)),1,0)
BSP_SPI3_INSTANCE_ENABLE ?= 0
BSP_SPI4_INSTANCE_ENABLE ?= $(if $(filter 4,$(LANDTOWER_NET_SPI_INSTANCE)),1,0)
BSP_CAN1_INSTANCE_ENABLE ?= 1
BSP_UART3_INSTANCE_ENABLE ?= 1
BSP_SPI1_DMA_ENABLE ?= 0
BSP_SPI2_DMA_ENABLE ?= $(if $(filter 2,$(LANDTOWER_NET_SPI_INSTANCE)),1,0)
BSP_SPI3_DMA_ENABLE ?= 0
BSP_SPI4_DMA_ENABLE ?= $(if $(filter 4,$(LANDTOWER_NET_SPI_INSTANCE)),1,0)
C_OPTS += -DBSP_SPI1_DMA_ENABLE=$(BSP_SPI1_DMA_ENABLE)U \
	-DLANDTOWER_NET_SPI_INSTANCE=$(LANDTOWER_NET_SPI_INSTANCE)U \
	-DBSP_SPI1_INSTANCE_ENABLE=$(BSP_SPI1_INSTANCE_ENABLE)U \
	-DBSP_SPI2_INSTANCE_ENABLE=$(BSP_SPI2_INSTANCE_ENABLE)U \
	-DBSP_SPI3_INSTANCE_ENABLE=$(BSP_SPI3_INSTANCE_ENABLE)U \
	-DBSP_SPI4_INSTANCE_ENABLE=$(BSP_SPI4_INSTANCE_ENABLE)U \
	-DBSP_CAN1_INSTANCE_ENABLE=$(BSP_CAN1_INSTANCE_ENABLE)U \
	-DBSP_UART3_INSTANCE_ENABLE=$(BSP_UART3_INSTANCE_ENABLE)U \
	-DBSP_SPI2_DMA_ENABLE=$(BSP_SPI2_DMA_ENABLE)U \
	-DBSP_SPI3_DMA_ENABLE=$(BSP_SPI3_DMA_ENABLE)U \
	-DBSP_SPI4_DMA_ENABLE=$(BSP_SPI4_DMA_ENABLE)U

BUILD_DRIVERS_TIM              := 1
BUILD_DRIVERS_HRTIM            := 1
BUILD_DRIVERS_TIM_TS           := 1

APP_NAME := $(PROJECTNAME)
TARGET_BUILD_DIR := $(TARGET_BUILD_DIR)$(BUILD_VARIANT)

PLATFORM_SRCS := driver_code/board.c driver_code/system_boot.c \
	driver_code/uart_config.c \
	driver_code/flash_config.c \
	driver_code/hrtim_pwm.c \
	driver_code/sradc_sample.c \
	driver_code/timts_pit.c \
	driver_code/system_init.c \
	driver_code/can_config.c \
	driver_code/motor_exti_config.c \
	BSP/bsp_spi_port.c

C_SRCS += $(PLATFORM_SRCS) $(PORTABLE_SRCS)
# BSP 目录对 HAL 实现可见：landtower_hal_spi.c 包含 BSP 提供的 bsp_spi_port.h。
C_INCS += src-gen src-gen/sr5e1 driver_code protocol_code BSP $(HAL_INCS)
# SDK FreeRTOS.h 优先引用自身目录下的默认配置，预包含项目配置覆盖其默认值。
C_OPTS += -include driver_code/FreeRTOSConfig.h
LIBS = -lm

include $(STELLAR_E_SDK_BUILD_SYSTEM_DIR)/StellarESDK.mk

# SDK 默认将头文件目录开放给所有目标。按层限制可见范围，避免重新引入跨层依赖。
RTOS_INCS := $(filter $(STELLAR_E_SDK_ROOT_DIR)/$(OS_FREERTOS_PATH)/%,$(C_INCS))
$(TARGET_BUILD_DIR)/protocol_code/%.o: private C_INCS := $(PROTOCOL_INCS) $(RTOS_INCS)
$(TARGET_BUILD_DIR)/device_code/%.o: private C_INCS := $(PROTOCOL_INCS) $(DEVICE_INCS) $(RTOS_INCS)
$(TARGET_BUILD_DIR)/device_code/devices.o: private C_DEFS += $(PORTABLE_DEFS)
$(TARGET_BUILD_DIR)/src/%.o $(TARGET_BUILD_DIR)/user_code/%.o: private C_INCS := $(PROTOCOL_INCS) device_code user_code $(RTOS_INCS)

# 修改本地编译选项后强制重新构建项目文件，避免沿用旧对象。
$(addprefix $(TARGET_BUILD_DIR)/,$(PLATFORM_SRCS:.c=.o) $(PORTABLE_SRCS:.c=.o)): Makefile $(PLATFORM_MK) protocol_code/protocol.mk device_code/devices.mk

all: default-all
