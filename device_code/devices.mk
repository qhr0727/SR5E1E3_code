# 开关同时控制初始化、编译文件和头文件搜索路径。默认保持原工程启动行为。
WITH_LAN8651 ?= 1
WITH_FRAM    ?= 0
ifneq ($(WITH_LAN8651),0)
ifneq ($(WITH_LAN8651),1)
$(error WITH_LAN8651 must be 0 or 1)
endif
endif
ifneq ($(WITH_FRAM),0)
ifneq ($(WITH_FRAM),1)
$(error WITH_FRAM must be 0 or 1)
endif
endif

DEVICE_SRCS := device_code/devices.c
DEVICE_INCS := device_code
DEVICE_DEFS := WITH_LAN8651=$(WITH_LAN8651) WITH_FRAM=$(WITH_FRAM)

ifeq ($(WITH_LAN8651),1)
TC6_DIR := device_code/lan8651/oa_tc6
DEVICE_SRCS += device_code/lan8651/lan8651.c device_code/lan8651/lan8651_t1s.c \
               $(TC6_DIR)/oa_tc6_port.c $(TC6_DIR)/libtc6/tc6.c $(TC6_DIR)/libtc6/tc6-regs.c
DEVICE_INCS += device_code/lan8651 $(TC6_DIR) $(TC6_DIR)/libtc6
endif

ifeq ($(WITH_FRAM),1)
DEVICE_SRCS += device_code/fram/spi_fram.c device_code/fram/fram_storage.c
DEVICE_INCS += device_code/fram
endif

# 不同组合使用独立的中间产物，防止切换开关后链接到旧的 devices.o。
ifneq ($(WITH_LAN8651)$(WITH_FRAM),10)
BUILD_VARIANT := -net$(WITH_LAN8651)-storage$(WITH_FRAM)
endif
