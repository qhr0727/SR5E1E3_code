/**
 * @file    bsp_spi_port.h
 * @brief   SR5E1E3 BSP SPI 端口接口
 * @details 由 BSP 提供给 HAL 实现（landtower_hal_spi.c）包含的硬件访问边界。
 *          本头文件不依赖公开 HAL 头文件，也不暴露 SDK 寄存器类型；
 *          HAL 负责参数检查、控制器互斥、配置切换、后端选择和消息编排；
 *          BSP 只负责引脚复用、时钟、寄存器/DMA 编程、片选 GPIO、搬运及硬件收尾。
 *          分层约定见主仓 docs/spi-hal-modification-plan.md。
 * @note    所有接口均须在任务或启动上下文调用，不得从 ISR 调用。
 *          超时参数单位为毫秒。0 立即超时，UINT32_MAX 表示无限等待。
 *          调度器启动前无节拍，轮询无进展时仍有迭代次数保护。
 */
#ifndef BSP_SPI_PORT_H_
#define BSP_SPI_PORT_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief 本板逻辑 SPI 设备数量
 * @details 设备 0 为存储端点，设备 1 为网络端点。设备到控制器、CS、
 *          IRQ 和复位的映射见 bsp_board_devices.h，SPI 信号引脚见
 *          bsp_board_pinmux.h。
 */
#define BSP_SPI_PORT_DEVICE_COUNT      2U

/**
 * @brief 本板 SPI 物理控制器数量
 * @details HAL 按此数量静态分配控制器互斥量。当前每个逻辑设备独占
 *          一个控制器；共享控制器的设备返回相同的 controller 编号。
 */
#define BSP_SPI_PORT_CONTROLLER_COUNT  2U

/**
 * @brief BSP SPI 端口操作结果
 * @details 取值与 HAL 公开结果码一一对应，便于 HAL 直接映射。
 */
typedef enum
{
    BSP_SPI_PORT_OK = 0,                   /**< 操作成功 */
    BSP_SPI_PORT_ERROR_INVALID = -1,       /**< 参数非法或空指针 */
    BSP_SPI_PORT_ERROR_STATE = -2,         /**< 设备未配置或状态不允许该操作 */
    BSP_SPI_PORT_ERROR_BUSY = -3,          /**< 硬件资源忙 */
    BSP_SPI_PORT_ERROR_TIMEOUT = -4,       /**< 操作超时 */
    BSP_SPI_PORT_ERROR_NOT_SUPPORTED = -5, /**< 不支持请求的配置或功能 */
    BSP_SPI_PORT_ERROR_IO = -6             /**< 硬件或底层传输失败 */
} bsp_spi_port_result_t;

/**
 * @brief BSP 支持的数据搬运后端
 */
typedef enum
{
    BSP_SPI_PORT_BACKEND_POLLING = 0,
    BSP_SPI_PORT_BACKEND_DMA
} bsp_spi_port_backend_t;

/**
 * @brief 单个 SPI 端口的后端能力与 AUTO 初始参数
 */
typedef struct
{
    uint32_t actual_hz;          /**< 当前分频实际 SCK */
    uint32_t dma_min_length;     /**< DMA 候选最小字节数 */
    uint32_t poll_budget_us;     /**< AUTO 轮询纯线时长预算 */
    size_t dma_max_length;       /**< DMA 单段最大字节数 */
    bool polling_supported;
    bool dma_supported;
} bsp_spi_port_capabilities_t;

/**
 * @brief BSP SPI 设备配置
 * @details 由 HAL 从公开配置转换而来，字段语义与 hal_spi_config_t 对应。
 */
typedef struct
{
    uint8_t mode;           /**< SPI 时钟模式，0~3 对应 CPOL/CPHA 组合 */
    bool master;            /**< true 为主机；本板仅支持主机 */
    uint8_t data_width;     /**< 数据位宽，单位 bit，支持 8 或 16 */
    bool lsb_first;         /**< true 为低位先行，false 为高位先行 */
    bool cs_active_high;    /**< true 为高电平片选有效，false 为低电平有效 */
    uint32_t max_hz;        /**< SPI 时钟频率上限，单位 Hz，必须非 0 */
} bsp_spi_port_config_t;

/**
 * @brief BSP SPI 设备信息
 * @details HAL 用 controller 编号决定哪些设备共享同一把控制器锁。
 */
typedef struct
{
    uint32_t controller;    /**< 物理控制器编号，小于 BSP_SPI_PORT_CONTROLLER_COUNT */
} bsp_spi_port_device_info_t;

/**
 * @brief 查询逻辑设备的物理控制器映射
 * @param[in]  device 逻辑设备编号，小于 BSP_SPI_PORT_DEVICE_COUNT
 * @param[out] info   设备信息输出指针，不可为 NULL
 * @retval BSP_SPI_PORT_OK 查询成功
 * @retval BSP_SPI_PORT_ERROR_INVALID device 越界或 info 为空
 */
bsp_spi_port_result_t bsp_spi_port_device_info(uint32_t device,
                                               bsp_spi_port_device_info_t *info);

/**
 * @brief 配置 SPI 控制器并使能设备
 * @details 完成引脚复用、时钟使能、波特率分频和寄存器编程。片选保持
 *          无效电平。重复调用按新配置重新编程控制器。
 * @param[in] device 逻辑设备编号
 * @param[in] config 设备配置，调用返回后 BSP 不保留该指针
 * @retval BSP_SPI_PORT_OK 配置成功
 * @retval BSP_SPI_PORT_ERROR_INVALID 参数非法
 * @retval BSP_SPI_PORT_ERROR_NOT_SUPPORTED 从机角色、非 8/16 位宽或分频无法覆盖
 * @retval BSP_SPI_PORT_ERROR_IO 时钟树查询失败
 */
bsp_spi_port_result_t bsp_spi_port_configure(uint32_t device,
                                             const bsp_spi_port_config_t *config);

/**
 * @brief 查询当前设备的实际 SCK 和后端能力
 */
bsp_spi_port_result_t bsp_spi_port_get_capabilities(
    uint32_t device, bsp_spi_port_capabilities_t *capabilities);

/**
 * @brief 在片选生效前检查指定段的后端可用性
 * @details DMA 检查会按需保留固定 Stream。调用不启动传输，不访问应用缓冲内容。
 */
bsp_spi_port_result_t bsp_spi_port_prepare_transfer(
    uint32_t device, bsp_spi_port_backend_t backend, size_t length);

/**
 * @brief 在片选有效前装载并使能接收端 DMA
 * @details HAL 调用本函数后再拉低 CS，随后调用 transfer 启动发送端。
 */
bsp_spi_port_result_t bsp_spi_port_arm_transfer(
    uint32_t device, bsp_spi_port_backend_t backend, const void *send_buf,
    void *recv_buf, size_t length, uint16_t dummy_data);

/**
 * @brief 取消尚未开始或已中止的传输准备状态
 */
void bsp_spi_port_disarm_transfer(uint32_t device);

/**
 * @brief 使用指定后端全双工传输一段数据
 * @details 不操作片选，片选边界由 HAL 通过 bsp_spi_port_set_cs() 控制。
 *          send_buf 为 NULL 时发送 dummy_data 以产生时钟；recv_buf 为 NULL 时
 *          丢弃接收内容。16 位帧要求 length 为偶数且缓冲区两字节对齐。
 *          DMA 使用 BSP 私有、DMA 可达的中转缓冲。出错时停止后端并复位控制器，
 *          此时仍可释放片选和关闭设备，
 *          须重新 configure 才能再次使能片选和传输。
 * @param[in]  device      逻辑设备编号
 * @param[in]  backend     已由 HAL 选择的轮询或 DMA 后端
 * @param[in]  send_buf    发送缓冲区，可为 NULL
 * @param[out] recv_buf    接收缓冲区，可为 NULL
 * @param[in]  length      请求传输字节数
 * @param[in]  dummy_data  send_buf 为空时每帧发送的填充值
 * @param[in]  timeout_ms  本段传输的最长等待时间，单位 ms，0 立即超时
 * @param[out] transferred 实际传输字节数输出指针，不可为 NULL
 * @retval BSP_SPI_PORT_OK 全部数据传输完成
 * @retval BSP_SPI_PORT_ERROR_INVALID 参数非法或 16 位帧对齐不满足
 * @retval BSP_SPI_PORT_ERROR_STATE 设备未配置或控制器已停止
 * @retval BSP_SPI_PORT_ERROR_TIMEOUT 操作超时，transferred 可能小于 length
 * @retval BSP_SPI_PORT_ERROR_IO 溢出、模式错误或帧错误
 */
bsp_spi_port_result_t bsp_spi_port_transfer(uint32_t device,
                                            bsp_spi_port_backend_t backend,
                                            const void *send_buf,
                                            void *recv_buf,
                                            size_t length,
                                            uint16_t dummy_data,
                                            uint32_t timeout_ms,
                                            size_t *transferred);

/**
 * @brief 设置设备片选电平
 * @details 按 configure 保存的片选极性输出有效/无效电平，不检查总线归属，
 *          调用顺序由 HAL 保证。
 * @param[in] device   逻辑设备编号
 * @param[in] asserted true 输出有效电平，false 输出无效电平
 * @retval BSP_SPI_PORT_OK 片选设置成功
 * @retval BSP_SPI_PORT_ERROR_INVALID device 越界
 * @retval BSP_SPI_PORT_ERROR_STATE 设备未初始化，或复位后尚未重新配置就请求使能片选
 */
bsp_spi_port_result_t bsp_spi_port_set_cs(uint32_t device, bool asserted);

/**
 * @brief 关闭 SPI 设备硬件
 * @details 停止并复位控制器，释放片选并关闭外设时钟。之后可重新 configure。
 * @param[in] device 逻辑设备编号
 * @retval BSP_SPI_PORT_OK 关闭成功
 * @retval BSP_SPI_PORT_ERROR_INVALID device 越界
 * @retval BSP_SPI_PORT_ERROR_STATE 设备未初始化或已经关闭
 */
bsp_spi_port_result_t bsp_spi_port_deinit(uint32_t device);

/**
 * @brief 读取单调毫秒计时
 * @details 供 HAL 拆分复合操作超时预算、BSP 轮询超时使用。低 32 位
 *          无符号差值处理回绕。调度器启动前节拍不走，轮询路径另有
 *          迭代保护计数兜底。
 * @return 系统节拍折算的毫秒数
 */
uint32_t bsp_spi_port_time_ms(void);

#ifdef __cplusplus
}
#endif

#endif /* BSP_SPI_PORT_H_ */
