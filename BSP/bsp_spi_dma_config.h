/**
 * @file    bsp_spi_dma_config.h
 * @brief   SR5E1E3 board-level SPI1-4 DMA resource mapping
 * @details DMA enable switches may be supplied by the platform build. Stream
 *          identifiers are SDK absolute IDs and each enabled controller uses
 *          one RX and one TX stream.
 */
#ifndef BSP_SPI_DMA_CONFIG_H_
#define BSP_SPI_DMA_CONFIG_H_

#include <dma.h>

#define BSP_SPI_DMA_CONTROLLER_COUNT    4U

/* Standalone builds default to no DMA. The project platform.mk supplies its
 * selected controller enables while board-specific stream assignments remain
 * overridable here or from the compiler command line. */
#ifndef BSP_SPI1_DMA_ENABLE
#define BSP_SPI1_DMA_ENABLE              0U
#endif
#ifndef BSP_SPI1_DMA_RX_STREAM_ID
#define BSP_SPI1_DMA_RX_STREAM_ID        DMA2_STREAM2_ID
#endif
#ifndef BSP_SPI1_DMA_TX_STREAM_ID
#define BSP_SPI1_DMA_TX_STREAM_ID        DMA2_STREAM3_ID
#endif
#ifndef BSP_SPI1_DMA_RX_REQUEST
#define BSP_SPI1_DMA_RX_REQUEST          DMAMUX1_SPI1_RX
#endif
#ifndef BSP_SPI1_DMA_TX_REQUEST
#define BSP_SPI1_DMA_TX_REQUEST          DMAMUX1_SPI1_TX
#endif

#ifndef BSP_SPI2_DMA_ENABLE
#define BSP_SPI2_DMA_ENABLE              0U
#endif
#ifndef BSP_SPI2_DMA_RX_STREAM_ID
#define BSP_SPI2_DMA_RX_STREAM_ID        DMA2_STREAM4_ID
#endif
#ifndef BSP_SPI2_DMA_TX_STREAM_ID
#define BSP_SPI2_DMA_TX_STREAM_ID        DMA2_STREAM5_ID
#endif
#ifndef BSP_SPI2_DMA_RX_REQUEST
#define BSP_SPI2_DMA_RX_REQUEST          DMAMUX1_SPI2_RX
#endif
#ifndef BSP_SPI2_DMA_TX_REQUEST
#define BSP_SPI2_DMA_TX_REQUEST          DMAMUX1_SPI2_TX
#endif

#ifndef BSP_SPI3_DMA_ENABLE
#define BSP_SPI3_DMA_ENABLE              0U
#endif
#ifndef BSP_SPI3_DMA_RX_STREAM_ID
#define BSP_SPI3_DMA_RX_STREAM_ID        DMA2_STREAM6_ID
#endif
#ifndef BSP_SPI3_DMA_TX_STREAM_ID
#define BSP_SPI3_DMA_TX_STREAM_ID        DMA2_STREAM7_ID
#endif
#ifndef BSP_SPI3_DMA_RX_REQUEST
#define BSP_SPI3_DMA_RX_REQUEST          DMAMUX1_SPI3_RX
#endif
#ifndef BSP_SPI3_DMA_TX_REQUEST
#define BSP_SPI3_DMA_TX_REQUEST          DMAMUX1_SPI3_TX
#endif

#ifndef BSP_SPI4_DMA_ENABLE
#define BSP_SPI4_DMA_ENABLE              0U
#endif
#ifndef BSP_SPI4_DMA_RX_STREAM_ID
#define BSP_SPI4_DMA_RX_STREAM_ID        DMA2_STREAM0_ID
#endif
#ifndef BSP_SPI4_DMA_TX_STREAM_ID
#define BSP_SPI4_DMA_TX_STREAM_ID        DMA2_STREAM1_ID
#endif
#ifndef BSP_SPI4_DMA_RX_REQUEST
#define BSP_SPI4_DMA_RX_REQUEST          DMAMUX1_SPI4_RX
#endif
#ifndef BSP_SPI4_DMA_TX_REQUEST
#define BSP_SPI4_DMA_TX_REQUEST          DMAMUX1_SPI4_TX
#endif

#if ((BSP_SPI1_DMA_ENABLE != 0U) && (BSP_SPI1_DMA_ENABLE != 1U)) || \
    ((BSP_SPI2_DMA_ENABLE != 0U) && (BSP_SPI2_DMA_ENABLE != 1U)) || \
    ((BSP_SPI3_DMA_ENABLE != 0U) && (BSP_SPI3_DMA_ENABLE != 1U)) || \
    ((BSP_SPI4_DMA_ENABLE != 0U) && (BSP_SPI4_DMA_ENABLE != 1U))
#error "BSP_SPIx_DMA_ENABLE must be 0 or 1"
#endif

#endif /* BSP_SPI_DMA_CONFIG_H_ */
