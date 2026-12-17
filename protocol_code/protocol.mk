# lwIP 的 sys_msleep 由 FreeRTOS 移植层提供，省略 core/sys.c 的默认实现。
PROTOCOL_INCS := protocol_code protocol_code/lwip/port protocol_code/lwip/src/include
PROTOCOL_SRCS := \
	protocol_code/t1s_protocol.c \
	protocol_code/spi_protocol.c \
	protocol_code/can_protocol.c \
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
	protocol_code/lwip/src/core/ipv4/ip4_frag.c
