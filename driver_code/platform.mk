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
BUILD_OS_FREERTOS_EXTERNAL     := 1

# FreeRTOS V11.1.0 is maintained with this board, outside the vendor SDK.
include FreeRTOS/freertos.mk

BUILD_DRIVERS_GPIO             := 1
BUILD_DRIVERS_EXTI             := 1
BUILD_DRIVERS_SARADC           := 1
BUILD_DRIVERS_CORDIC           := 1

# UART and CAN are supplied by the parent PORT. The SDK DMA module remains
# enabled for the existing SPI/TIM services. Parent UART DMA is unallocated on
# this Board, so sr5e1_dma_stub.c supplies the public HAL boundary without a
# second DMA vector table.
BUILD_DRIVERS_DMA              := 1
BUILD_DRIVERS_UART             := 0
BUILD_DRIVERS_SPI              := 1
BUILD_DRIVERS_CAN              := 0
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

PLATFORM_SRCS := driver_code/platform_init.c driver_code/board.c driver_code/system_boot.c \
	driver_code/uart_config.c \
	driver_code/sr5e1_dma_stub.c \
	driver_code/flash_config.c \
	driver_code/hrtim_pwm.c \
	driver_code/sradc_sample.c \
	driver_code/timts_pit.c \
	driver_code/system_init.c \
	driver_code/can_config.c \
	driver_code/motor_exti_config.c \
	BSP/bsp_spi_port.c

C_SRCS += $(PLATFORM_SRCS) $(PORTABLE_SRCS)

# Parent PORT and common Drivers. Source basenames are intentional. The SDK
# build system derives object paths from C_SRCS and cannot safely canonicalize
# absolute files outside its checkout. vpath keeps those objects under this
# child build directory while resolving the sources from COMMON_ROOT.
PARENT_HAL_SRCS := sr5e1_port.c \
	sr5e1_uart_config.c sr5e1_uart_manual.c sr5e1_uart_poll.c sr5e1_uart_transfer.c \
	sr5e1_can.c sr5e1_can_config.c sr5e1_can_events.c sr5e1_can_frame.c \
	sr5e1_can_irq.c sr5e1_can_transfer.c
PARENT_UART_SRCS := uart_callbacks.c uart_hw.c uart_registry.c \
	uart_rx.c uart_rx_backend.c uart_rx_frontend.c uart_tx.c
PARENT_CAN_SRCS := can_callbacks.c can_hw.c can_rx.c can_tx.c can.c
PARENT_PORT_SRCS := $(PARENT_HAL_SRCS) $(PARENT_UART_SRCS) $(PARENT_CAN_SRCS)

vpath sr5e1_%.c $(COMMON_ROOT)/bsp/hal/sr5e1
vpath uart_callbacks.c $(COMMON_ROOT)/drivers/uart
vpath uart_hw.c $(COMMON_ROOT)/drivers/uart
vpath uart_registry.c $(COMMON_ROOT)/drivers/uart
vpath uart_rx.c $(COMMON_ROOT)/drivers/uart/rx
vpath uart_rx_backend.c $(COMMON_ROOT)/drivers/uart/rx
vpath uart_rx_frontend.c $(COMMON_ROOT)/drivers/uart/rx
vpath uart_tx.c $(COMMON_ROOT)/drivers/uart/tx
vpath can_callbacks.c $(COMMON_ROOT)/drivers/can
vpath can_hw.c $(COMMON_ROOT)/drivers/can
vpath can_rx.c $(COMMON_ROOT)/drivers/can
vpath can_tx.c $(COMMON_ROOT)/drivers/can
vpath can.c $(COMMON_ROOT)/drivers/can

C_SRCS += $(PARENT_PORT_SRCS)

PARENT_PORT_INCS := \
	$(COMMON_ROOT)/bsp/hal/include \
	$(COMMON_ROOT)/bsp/hal/sr5e1 \
	$(COMMON_ROOT)/bsp/board/include \
	$(COMMON_ROOT)/bsp/board/zfevb_sr5e1e3 \
	$(COMMON_ROOT)/drivers/include \
	$(COMMON_ROOT)/drivers/uart \
	$(COMMON_ROOT)/drivers/uart/rx \
	$(COMMON_ROOT)/drivers/uart/tx \
	$(COMMON_ROOT)/drivers/can \
	$(COMMON_ROOT)/common \
	$(COMMON_ROOT)/data_struct/ringbuffer

# BSP 目录对 HAL 实现可见：landtower_hal_spi.c 包含 BSP 提供的 bsp_spi_port.h。
C_INCS += src-gen src-gen/sr5e1 driver_code protocol_code BSP $(HAL_INCS)
# The V11 kernel includes its project configuration through the board-local path.
C_OPTS += -include FreeRTOS/config/FreeRTOSConfig.h
LIBS = -lm

include $(STELLAR_E_SDK_BUILD_SYSTEM_DIR)/StellarESDK.mk

# SDK 默认将头文件目录开放给所有目标。按层限制可见范围，避免重新引入跨层依赖。
RTOS_INCS := $(FREERTOS_INCS)
$(TARGET_BUILD_DIR)/protocol_code/%.o: private C_INCS := $(PROTOCOL_INCS) $(RTOS_INCS)
$(TARGET_BUILD_DIR)/device_code/%.o: private C_INCS := $(PROTOCOL_INCS) $(DEVICE_INCS) $(RTOS_INCS)
$(TARGET_BUILD_DIR)/device_code/devices.o: private C_DEFS += $(PORTABLE_DEFS)
$(TARGET_BUILD_DIR)/user_code/%.o: private C_INCS := $(PROTOCOL_INCS) device_code user_code $(RTOS_INCS)
PARENT_APP_OBJS := $(addprefix $(TARGET_BUILD_DIR)/,$(PARENT_APP_SRCS:.c=.o))
$(PARENT_APP_OBJS): private C_INCS := $(PARENT_APP_INCS) $(RTOS_INCS)

PARENT_PORT_OBJS := $(addprefix $(TARGET_BUILD_DIR)/,$(PARENT_PORT_SRCS:.c=.o))
$(PARENT_PORT_OBJS): private C_INCS := $(PARENT_PORT_INCS) $(C_INCS)
# The two platform adapters include both SDK board contracts and parent
# Drivers. Give them the same parent-first search order as the PORT objects.
$(TARGET_BUILD_DIR)/driver_code/uart_config.o \
$(TARGET_BUILD_DIR)/driver_code/can_config.o \
$(TARGET_BUILD_DIR)/driver_code/sr5e1_dma_stub.o \
$(TARGET_BUILD_DIR)/driver_code/platform_init.o \
$(TARGET_BUILD_DIR)/driver_code/board.o: private C_INCS := $(PARENT_PORT_INCS) $(C_INCS)

# 修改本地编译选项后强制重新构建项目文件，避免沿用旧对象。
$(addprefix $(TARGET_BUILD_DIR)/,$(PLATFORM_SRCS:.c=.o) $(PORTABLE_SRCS:.c=.o)): Makefile $(PLATFORM_MK) protocol_code/protocol.mk device_code/devices.mk

all: default-all
