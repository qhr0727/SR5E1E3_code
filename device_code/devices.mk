# 网络接口通过父仓 SPI 驱动访问总线，板上存储使用片内 Flash。
TC6_DIR := device_code/lan8651/oa_tc6
DEVICE_SRCS := device_code/devices.c \
               device_code/lan8651/lan8651.c device_code/lan8651/lan8651_t1s.c \
               $(TC6_DIR)/oa_tc6_port.c $(TC6_DIR)/libtc6/tc6.c $(TC6_DIR)/libtc6/tc6-regs.c \
               device_code/flash/flash_backend.c
DEVICE_INCS := device_code device_code/lan8651 $(TC6_DIR) $(TC6_DIR)/libtc6 \
               device_code/flash \
               $(addprefix $(COMMON_ROOT)/,drivers/include app bsp/hal/include common)
