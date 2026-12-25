/**
 * @file    landtower_hal_spi.h
 * @brief   同步 SPI 硬件抽象层（HAL）公开接口
 * @details 提供 SPI 设备句柄、配置、数据收发和多阶段事务接口。
 *          公开接口不暴露物理总线注册或 BSP 控制器结构。
 * @note    阻塞接口的超时参数使用 FreeRTOS TickType_t。可用
 *          pdMS_TO_TICKS() 将毫秒转换为 tick，使用 portMAX_DELAY 表示永久等待。
 *          收发传入 0 时只尝试获取锁，锁忙返回 BUSY，锁空闲也不启动传输并返回 TIMEOUT。
 *          禁止在 ISR 或调度器挂起时调用。启动前仅允许单线程操作，
 *          此时系统节拍可能静止，硬件等待以轮询次数为限。
 * @note    长度和完成计数均以字节为单位。16 位帧要求每段长度为偶数，
 *          缓冲区按两字节对齐并以本机字节序存放 uint16_t。
 */
#ifndef HAL_LANDTOWER_HAL_SPI_H_
#define HAL_LANDTOWER_HAL_SPI_H_

#include <FreeRTOS.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief HAL 管理的 SPI 设备句柄
 * @details 句柄内容由 HAL 维护，调用者不得自行构造或修改。
 */
typedef struct hal_spi hal_spi_t;

/**
 * @brief SPI 消息段描述符
 */
typedef struct hal_spi_message hal_spi_message_t;

/**
 * @brief SPI HAL 操作结果
 */
typedef enum
{
    HAL_SPI_OK = 0,                    /**< 操作成功 */
    HAL_SPI_ERROR_INVALID = -1,        /**< 参数非法或空指针 */
    HAL_SPI_ERROR_STATE = -2,          /**< 当前设备状态不允许该操作 */
    HAL_SPI_ERROR_BUSY = -3,           /**< SPI 控制器或资源忙 */
    HAL_SPI_ERROR_TIMEOUT = -4,        /**< 操作超时 */
    HAL_SPI_ERROR_NOT_SUPPORTED = -5,  /**< 当前实例不支持请求的配置或功能 */
    HAL_SPI_ERROR_IO = -6              /**< 硬件或底层传输失败 */
} hal_spi_result_t;

/**
 * @brief HAL 管理的逻辑 SPI 设备编号
 * @details 编号由平台映射到具体 SPI 控制器及片选，不表示寄存器地址。
 */
typedef enum
{
    HAL_SPI_INSTANCE_0 = 0, /**< 第一个逻辑 SPI 设备 */
    HAL_SPI_INSTANCE_1,     /**< 第二个逻辑 SPI 设备 */
    HAL_SPI_INSTANCE_COUNT  /**< SPI 设备实例数量 */
} hal_spi_instance_t;

/**
 * @brief SPI 时钟模式
 */
typedef enum
{
    HAL_SPI_MODE_0 = 0, /**< CPOL = 0，CPHA = 0 */
    HAL_SPI_MODE_1,     /**< CPOL = 0，CPHA = 1 */
    HAL_SPI_MODE_2,     /**< CPOL = 1，CPHA = 0 */
    HAL_SPI_MODE_3      /**< CPOL = 1，CPHA = 1 */
} hal_spi_mode_t;

/**
 * @brief SPI 主从角色
 */
typedef enum
{
    HAL_SPI_ROLE_MASTER = 0, /**< 主机 */
    HAL_SPI_ROLE_SLAVE       /**< 从机，是否支持由平台决定 */
} hal_spi_role_t;

/**
 * @brief SPI 数据搬运后端策略
 * @details AUTO 由 HAL 按段长、实际 SCK 和 BSP 能力选择。IRQ 在首版保留，
 *          BSP 尚未实现独立 SPI 数据中断后端。
 */
typedef enum
{
    HAL_SPI_BACKEND_AUTO = 0,
    HAL_SPI_BACKEND_POLLING,
    HAL_SPI_BACKEND_IRQ,
    HAL_SPI_BACKEND_DMA
} hal_spi_backend_t;

/**
 * @brief SPI 设备配置
 */
typedef struct
{
    hal_spi_mode_t mode;       /**< SPI 时钟模式 */
    hal_spi_role_t role;       /**< SPI 主从角色 */
    uint8_t data_width;        /**< 数据位宽，支持 8 或 16 bit */
    bool lsb_first;            /**< true 为低位先行，false 为高位先行 */
    bool cs_active_high;       /**< true 为高电平片选有效，false 为低电平有效 */
    uint32_t max_hz;           /**< SPI 时钟频率上限，单位 Hz，必须非 0 */
    hal_spi_backend_t backend; /**< 设备默认后端策略 */
    uint16_t dummy_data;       /**< 单收或只产生时钟时发送的帧填充值 */
    bool allow_sck_gap;        /**< 从机是否允许帧间或段间停钟 */
} hal_spi_config_t;

/**
 * @brief SPI 消息段
 * @details 多个消息段通过 next 组成链表。HAL 按链表顺序传输，并遵守每段的
 *          cs_take 与 cs_release 标志。transferred 由 HAL 写入实际传输字节数。
 */
struct hal_spi_message
{
    const void *send_buf;      /**< 发送缓冲区，NULL 时发送填充值以产生时钟 */
    void *recv_buf;            /**< 接收缓冲区，NULL 时丢弃接收内容 */
    size_t length;             /**< 请求传输字节数，必须非 0 */
    size_t transferred;        /**< HAL 输出的实际传输字节数 */
    hal_spi_message_t *next;   /**< 下一消息段，NULL 表示链表结束 */
    bool cs_take;              /**< 本段传输前使能片选 */
    bool cs_release;           /**< 本段传输后释放片选 */
    hal_spi_backend_t backend; /**< HAL 输出本段实际选择的后端 */
};

/**
 * @brief 获取由 HAL 管理的逻辑 SPI 设备句柄
 * @param[in]  instance 逻辑 SPI 设备编号
 * @param[out] spi      SPI 句柄输出指针，不可为 NULL
 * @retval HAL_SPI_OK 获取成功
 * @retval HAL_SPI_ERROR_INVALID instance 或 spi 参数非法
 * @retval HAL_SPI_ERROR_NOT_SUPPORTED 当前平台没有该 SPI 实例
 */
hal_spi_result_t hal_spi_open(hal_spi_instance_t instance, hal_spi_t **spi);

/**
 * @brief 初始化 SPI 设备
 * @details HAL 复制配置并初始化设备。控制器和引脚细节由 BSP 管理。
 * @param[in] spi    由 hal_spi_open() 返回的 SPI 句柄
 * @param[in] config SPI 配置，调用返回后 HAL 不保留该指针
 * @retval HAL_SPI_OK 初始化成功
 * @retval HAL_SPI_ERROR_INVALID 句柄或配置为空，或配置参数非法
 * @retval HAL_SPI_ERROR_STATE 句柄状态不允许初始化
 * @retval HAL_SPI_ERROR_NOT_SUPPORTED 当前实例不支持请求的配置
 * @return 其余错误码表示硬件初始化或资源准备失败
 * @see hal_spi_open
 * @see hal_spi_deinit
 */
hal_spi_result_t hal_spi_init(hal_spi_t *spi, const hal_spi_config_t *config);

/**
 * @brief 更新已初始化 SPI 设备的配置
 * @details 片选有效时禁止改配置。配置失败时保留上次成功的配置供后续传输使用。
 * @param[in] spi    已初始化的 SPI 句柄
 * @param[in] config 新配置
 * @retval HAL_SPI_OK 配置成功
 * @retval HAL_SPI_ERROR_INVALID 句柄或配置非法
 * @retval HAL_SPI_ERROR_STATE SPI 尚未初始化或当前状态不允许配置
 * @retval HAL_SPI_ERROR_NOT_SUPPORTED 当前实例不支持请求的配置
 * @return 其余错误码表示硬件配置失败
 * @see hal_spi_init
 */
hal_spi_result_t hal_spi_configure(hal_spi_t *spi,
                                   const hal_spi_config_t *config);

/**
 * @brief 同步全双工传输
 * @details 默认自动占用控制器并完成一个片选周期。手动选中设备后，单段收发、
 *          单帧收发和两段复合收发均沿用已有片选，成功后保持选中。
 *          send_buf 或 recv_buf 可为 NULL。两者同时为 NULL 时只产生时钟。
 * @param[in]  spi            已初始化的 SPI 句柄
 * @param[in]  send_buf       发送缓冲区，可为 NULL
 * @param[out] recv_buf       接收缓冲区，可为 NULL
 * @param[in]  length         请求传输的字节数
 * @param[in]  timeout_ticks  最长等待时间，单位为 FreeRTOS tick
 * @param[out] transferred    实际传输字节数，不可为 NULL
 * @retval HAL_SPI_OK 全部数据传输完成
 * @retval HAL_SPI_ERROR_INVALID 参数非法或 length 为 0
 * @retval HAL_SPI_ERROR_STATE SPI 尚未初始化
 * @retval HAL_SPI_ERROR_BUSY 控制器忙且无法获取
 * @retval HAL_SPI_ERROR_TIMEOUT 操作超时，transferred 可能小于 length
 * @return 其余错误码表示传输失败
 * @note 出错时可能已有部分数据传输，HAL 不会回滚
 * @see hal_spi_send
 * @see hal_spi_recv
 * @see hal_spi_transfer_message
 */
hal_spi_result_t hal_spi_transfer(hal_spi_t *spi,
                                  const void *send_buf,
                                  void *recv_buf,
                                  size_t length,
                                  TickType_t timeout_ticks,
                                  size_t *transferred);

/**
 * @brief 发送 SPI 数据
 * @details 接收内容被丢弃。send_buf 不可为 NULL。
 * @param[in]  spi            已初始化的 SPI 句柄
 * @param[in]  send_buf       发送缓冲区，不可为 NULL
 * @param[in]  length         请求发送的字节数
 * @param[in]  timeout_ticks  最长等待时间，单位为 FreeRTOS tick
 * @param[out] transferred    实际发送字节数，不可为 NULL
 * @retval HAL_SPI_OK 全部数据发送完成
 * @retval HAL_SPI_ERROR_INVALID 参数非法或 length 为 0
 * @retval HAL_SPI_ERROR_STATE SPI 尚未初始化
 * @retval HAL_SPI_ERROR_TIMEOUT 操作超时
 * @return 其余错误码表示发送失败
 * @see hal_spi_transfer
 */
hal_spi_result_t hal_spi_send(hal_spi_t *spi,
                              const void *send_buf,
                              size_t length,
                              TickType_t timeout_ticks,
                              size_t *transferred);

/**
 * @brief 接收 SPI 数据
 * @details HAL 发送填充值以产生时钟。recv_buf 不可为 NULL。
 * @param[in]  spi            已初始化的 SPI 句柄
 * @param[out] recv_buf       接收缓冲区，不可为 NULL
 * @param[in]  length         请求接收的字节数
 * @param[in]  timeout_ticks  最长等待时间，单位为 FreeRTOS tick
 * @param[out] transferred    实际接收字节数，不可为 NULL
 * @retval HAL_SPI_OK 全部数据接收完成
 * @retval HAL_SPI_ERROR_INVALID 参数非法或 length 为 0
 * @retval HAL_SPI_ERROR_STATE SPI 尚未初始化
 * @retval HAL_SPI_ERROR_TIMEOUT 操作超时
 * @return 其余错误码表示接收失败
 * @see hal_spi_transfer
 */
hal_spi_result_t hal_spi_recv(hal_spi_t *spi,
                              void *recv_buf,
                              size_t length,
                              TickType_t timeout_ticks,
                              size_t *transferred);

/**
 * @brief 发送并接收一个 8 位数据帧
 * @param[in]  spi           已初始化且配置为 8 位帧的 SPI 句柄
 * @param[in]  send_data     待发送的数据
 * @param[out] recv_data     接收数据输出指针，不可为 NULL
 * @param[in]  timeout_ticks 最长等待时间，单位为 FreeRTOS tick
 * @retval HAL_SPI_OK 数据帧收发完成
 * @retval HAL_SPI_ERROR_INVALID 参数非法
 * @retval HAL_SPI_ERROR_STATE SPI 尚未初始化或帧宽不匹配
 * @retval HAL_SPI_ERROR_TIMEOUT 操作超时
 * @return 其余错误码表示收发失败
 */
hal_spi_result_t hal_spi_sendrecv8(hal_spi_t *spi,
                                   uint8_t send_data,
                                   uint8_t *recv_data,
                                   TickType_t timeout_ticks);

/**
 * @brief 发送并接收一个 16 位数据帧
 * @details 位序按设备配置处理。
 * @param[in]  spi           已初始化且配置为 16 位帧的 SPI 句柄
 * @param[in]  send_data     待发送的数据
 * @param[out] recv_data     接收数据输出指针，不可为 NULL
 * @param[in]  timeout_ticks 最长等待时间，单位为 FreeRTOS tick
 * @retval HAL_SPI_OK 数据帧收发完成
 * @retval HAL_SPI_ERROR_INVALID 参数非法
 * @retval HAL_SPI_ERROR_STATE SPI 尚未初始化或帧宽不匹配
 * @retval HAL_SPI_ERROR_TIMEOUT 操作超时
 * @return 其余错误码表示收发失败
 */
hal_spi_result_t hal_spi_sendrecv16(hal_spi_t *spi,
                                    uint16_t send_data,
                                    uint16_t *recv_data,
                                    TickType_t timeout_ticks);

/**
 * @brief 先发送一段数据，再接收一段数据
 * @details 两段共用一次控制器占用和超时预算。段间保持片选，成功后恢复原片选状态。
 * @param[in]  spi            已初始化的 SPI 句柄
 * @param[in]  send_buf       发送缓冲区，不可为 NULL
 * @param[in]  send_length    发送字节数，必须非 0
 * @param[out] recv_buf       接收缓冲区，不可为 NULL
 * @param[in]  recv_length    接收字节数，必须非 0
 * @param[in]  timeout_ticks  整个复合操作的最长等待时间
 * @retval HAL_SPI_OK 两段数据均传输完成
 * @retval HAL_SPI_ERROR_INVALID 参数非法或长度为 0
 * @retval HAL_SPI_ERROR_STATE SPI 尚未初始化
 * @retval HAL_SPI_ERROR_TIMEOUT 操作超时
 * @return 其余错误码表示配置、片选或传输失败
 * @see hal_spi_transfer_message
 */
hal_spi_result_t hal_spi_send_then_recv(hal_spi_t *spi,
                                        const void *send_buf,
                                        size_t send_length,
                                        void *recv_buf,
                                        size_t recv_length,
                                        TickType_t timeout_ticks);

/**
 * @brief 连续发送两段数据
 * @details 两段共用一次控制器占用和超时预算。段间保持片选，成功后恢复原片选状态。
 * @param[in] spi            已初始化的 SPI 句柄
 * @param[in] send_buf1      第一段发送缓冲区，不可为 NULL
 * @param[in] send_length1   第一段字节数，必须非 0
 * @param[in] send_buf2      第二段发送缓冲区，不可为 NULL
 * @param[in] send_length2   第二段字节数，必须非 0
 * @param[in] timeout_ticks  整个复合操作的最长等待时间
 * @retval HAL_SPI_OK 两段数据均发送完成
 * @retval HAL_SPI_ERROR_INVALID 参数非法或长度为 0
 * @retval HAL_SPI_ERROR_STATE SPI 尚未初始化
 * @retval HAL_SPI_ERROR_TIMEOUT 操作超时
 * @return 其余错误码表示配置、片选或传输失败
 * @see hal_spi_transfer_message
 */
hal_spi_result_t hal_spi_send_then_send(hal_spi_t *spi,
                                        const void *send_buf1,
                                        size_t send_length1,
                                        const void *send_buf2,
                                        size_t send_length2,
                                        TickType_t timeout_ticks);

/**
 * @brief 按链表顺序传输一组 SPI 消息
 * @details 整链在一次控制器占用内完成。片选无效时本段须置 cs_take，有效时不得
 *          重复置位。仅在显式占用总线时允许以选中状态结束。传输失败会尝试撤选。
 *          HAL 在发送前检查所有段，预检失败不会发送任何数据。
 * @param[in]      spi             已初始化的 SPI 句柄
 * @param[in,out]  message         消息链表头，HAL 写入本次完成的字节数，未执行段为 0
 * @param[in]      timeout_ticks   整个消息链的最长等待时间
 * @param[out]     failed_message  可为 NULL。成功时输出 NULL，失败时输出失败段，
 *                                 等锁失败、配置失败或链表成环时输出链表头
 * @retval HAL_SPI_OK 全部消息段传输完成
 * @retval HAL_SPI_ERROR_INVALID 参数非法、链表为空、成环或消息段不合法
 * @retval HAL_SPI_ERROR_STATE SPI 尚未初始化
 * @retval HAL_SPI_ERROR_BUSY 控制器忙且无法获取
 * @retval HAL_SPI_ERROR_TIMEOUT 操作超时
 * @return 其余错误码表示配置、片选或传输失败
 * @note 出错时可能已有部分数据传输，HAL 不会回滚
 * @see hal_spi_message_t
 */
hal_spi_result_t hal_spi_transfer_message(hal_spi_t *spi,
                                          hal_spi_message_t *message,
                                          TickType_t timeout_ticks,
                                          hal_spi_message_t **failed_message);

/**
 * @brief 按指定后端同步执行一组 SPI 消息
 * @details 后端选择对整笔消息链生效。POLLING、DMA 和 IRQ 不可用时直接返回
 *          NOT_SUPPORTED 或 BUSY，不切换到其他后端。
 */
hal_spi_result_t hal_spi_transfer_message_backend(
    hal_spi_t *spi, hal_spi_message_t *message, hal_spi_backend_t backend,
    TickType_t timeout_ticks, hal_spi_message_t **failed_message);

/**
 * @brief 将消息段追加到消息链表尾部
 * @details message 为 NULL 时不执行操作。调用者须保证 list 可写且链表无环。
 * @param[in,out] list 消息链表头，可为 NULL
 * @param[in,out] message 待追加消息段，可为 NULL
 */
static inline void hal_spi_message_append(hal_spi_message_t *list,
                                          hal_spi_message_t *message)
{
    if ((list == NULL) || (message == NULL))
    {
        return;
    }

    while (list->next != NULL)
    {
        list = list->next;
    }

    list->next = message;
    message->next = NULL;
}

/**
 * @brief 独占 SPI 物理控制器
 * @details 成功后调用者可连续执行多个 SPI 操作。必须在同一任务中配对调用
 *          hal_spi_release_bus()。只能用同一设备句柄嵌套获取，须逐层释放。
 *          同一控制器的其他设备共享此互斥状态，启动前的占用须在调度器启动前释放。
 * @param[in] spi           已初始化的 SPI 句柄
 * @param[in] timeout_ticks 最长等待时间，单位为 FreeRTOS tick
 * @retval HAL_SPI_OK 控制器获取成功
 * @retval HAL_SPI_ERROR_INVALID spi 为空
 * @retval HAL_SPI_ERROR_STATE SPI 尚未初始化或调用上下文非法
 * @retval HAL_SPI_ERROR_TIMEOUT 等待控制器超时
 * @return 其余错误码表示获取失败
 * @see hal_spi_release_bus
 */
hal_spi_result_t hal_spi_take_bus(hal_spi_t *spi, TickType_t timeout_ticks);

/**
 * @brief 释放由当前任务获取的 SPI 控制器
 * @details 释放最后一层前自动撤选。若撤选失败则保留占用，调用者可再次尝试释放。
 * @param[in] spi 由当前任务持有控制器的 SPI 句柄
 * @retval HAL_SPI_OK 控制器释放成功
 * @retval HAL_SPI_ERROR_INVALID spi 为空
 * @retval HAL_SPI_ERROR_STATE 当前任务未通过该句柄持有控制器
 * @return 其余错误码表示释放失败
 * @see hal_spi_take_bus
 */
hal_spi_result_t hal_spi_release_bus(hal_spi_t *spi);

/**
 * @brief 使能当前 SPI 设备的片选
 * @details 调用者必须已通过 hal_spi_take_bus() 获取对应控制器。
 * @param[in] spi 已初始化并由当前任务持有总线的 SPI 句柄
 * @retval HAL_SPI_OK 片选使能成功
 * @retval HAL_SPI_ERROR_INVALID spi 为空
 * @retval HAL_SPI_ERROR_STATE 当前任务未持有控制器或设备状态非法
 * @return 其余错误码表示片选操作失败
 * @see hal_spi_release
 */
hal_spi_result_t hal_spi_take(hal_spi_t *spi);

/**
 * @brief 释放当前 SPI 设备的片选
 * @details 调用者必须已通过 hal_spi_take_bus() 获取对应控制器。
 * @param[in] spi 已初始化并由当前任务持有总线的 SPI 句柄
 * @retval HAL_SPI_OK 片选释放成功
 * @retval HAL_SPI_ERROR_INVALID spi 为空
 * @retval HAL_SPI_ERROR_STATE 当前任务未持有控制器或设备状态非法
 * @return 其余错误码表示片选操作失败
 * @see hal_spi_take
 */
hal_spi_result_t hal_spi_release(hal_spi_t *spi);

/**
 * @brief 反初始化 SPI 设备
 * @details 释放 HAL 管理的设备资源。之后可重新调用 hal_spi_init()。
 * @param[in] spi 已初始化且当前未被占用的 SPI 句柄
 * @retval HAL_SPI_OK 反初始化成功
 * @retval HAL_SPI_ERROR_INVALID spi 为空
 * @retval HAL_SPI_ERROR_STATE SPI 尚未初始化或仍在使用
 * @return 其余错误码表示硬件关闭或资源释放失败
 * @see hal_spi_init
 */
hal_spi_result_t hal_spi_deinit(hal_spi_t *spi);

/**
 * @brief 关闭 SPI 设备句柄
 * @details 关闭由 hal_spi_open() 获取的句柄。若设备已初始化，调用者应先
 *          调用 hal_spi_deinit()。
 * @param[in] spi 由 hal_spi_open() 返回的 SPI 句柄
 * @retval HAL_SPI_OK 句柄关闭成功
 * @retval HAL_SPI_ERROR_INVALID spi 为空
 * @retval HAL_SPI_ERROR_STATE 设备仍已初始化或正被使用
 * @return 其余错误码表示关闭失败
 * @see hal_spi_open
 * @see hal_spi_deinit
 */
hal_spi_result_t hal_spi_close(hal_spi_t *spi);

#ifdef __cplusplus
}
#endif

#endif /* HAL_LANDTOWER_HAL_SPI_H_ */
