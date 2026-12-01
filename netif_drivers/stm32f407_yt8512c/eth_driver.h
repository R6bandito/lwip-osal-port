#ifndef __ETH_DRIVER_H__
#define __ETH_DRIVER_H__

#include "stm32f4xx_hal.h"
#include <stdbool.h>

/* ==================== STM32F407 RMII + YT8512C Pin Definitions ==================== */
#define ETH_RMII_RXD_PORT               (GPIOC)
#define ETH_RMII_RXD0_PIN               (GPIO_PIN_4)
#define ETH_RMII_RXD1_PIN               (GPIO_PIN_5)
#define ETH_RMII_RXD_PORT_CLK_EN()      do { __HAL_RCC_GPIOC_CLK_ENABLE(); } while (0)

#define ETH_RMII_TXD_PORT               (GPIOG)
#define ETH_RMII_TXD0_PIN               (GPIO_PIN_13)
#define ETH_RMII_TXD1_PIN               (GPIO_PIN_14)
#define ETH_RMII_TXD_PORT_CLK_EN()      do { __HAL_RCC_GPIOG_CLK_ENABLE(); } while (0)

#define ETH_MDC_PORT                    (GPIOC)
#define ETH_MDC_PIN                     (GPIO_PIN_1)
#define ETH_MDC_PORT_CLK_EN()           do { __HAL_RCC_GPIOC_CLK_ENABLE(); } while (0)

#define ETH_MDIO_PORT                   (GPIOA)
#define ETH_MDIO_PIN                    (GPIO_PIN_2)
#define ETH_MDIO_PORT_CLK_EN()          do { __HAL_RCC_GPIOA_CLK_ENABLE(); } while (0)

#define ETH_REF_CLK_PORT                (GPIOA)
#define ETH_REF_CLK_PIN                 (GPIO_PIN_1)
#define ETH_REF_CLK_PORT_EN()           do { __HAL_RCC_GPIOA_CLK_ENABLE(); } while (0)

#define ETH_RMII_TX_EN_PORT             (GPIOG)
#define ETH_RMII_TX_EN_PIN              (GPIO_PIN_11)
#define ETH_RMII_TX_EN_PORT_CLK_EN()    do { __HAL_RCC_GPIOG_CLK_ENABLE(); } while (0)

#define ETH_RMII_CRS_DV_PORT            (GPIOA)
#define ETH_RMII_CRS_DV_PIN             (GPIO_PIN_7)
#define ETH_RMII_CRS_DV_CLK_EN()        do { __HAL_RCC_GPIOA_CLK_ENABLE(); } while (0)

#define ETH_RESET_PORT                  (GPIOD)
#define ETH_RESET_PIN                   (GPIO_PIN_3)
#define ETH_RESET_CLK_EN()              do { __HAL_RCC_GPIOD_CLK_ENABLE(); } while (0)

#define ETH_RESET_HOLD()                HAL_GPIO_WritePin(ETH_RESET_PORT, ETH_RESET_PIN, GPIO_PIN_RESET)
#define ETH_RESET_RELEASE()             HAL_GPIO_WritePin(ETH_RESET_PORT, ETH_RESET_PIN, GPIO_PIN_SET)

/* Optional linker section attribute to lock ETH DMA descriptors/buffers in Main SRAM (non-CCM) */
#ifndef ETH_DMA_SECTION
  #if defined(__GNUC__)
    #define ETH_DMA_SECTION             __attribute__((aligned(4)))
  #else
    #define ETH_DMA_SECTION
  #endif
#endif

/* Scatter-gather buffer segment descriptor (lwIP-independent) */
#define ETH_BUF_SEG_COUNT               (8u)
typedef struct {
    uint8_t *data;
    uint16_t length;
} eth_buf_seg_t;

HAL_StatusTypeDef HX_ETH_Init(void);
HAL_StatusTypeDef ETH_phy_read(uint8_t regAddr, uint16_t *out, uint32_t timeouts_ms);
HAL_StatusTypeDef ETH_phy_write(uint8_t regAddr, uint16_t in);
HAL_StatusTypeDef ETH_phy_linkstate_get(bool *link_up, bool *is100Mb, bool *full_duplex);

void              ETH_mac_start(bool is100M, bool full_duplex);
void              ETH_mac_set_mode(bool is100M, bool full_duplex);
HAL_StatusTypeDef ETH_TxFrame(const eth_buf_seg_t *seg, uint8_t seg_cnt);
HAL_StatusTypeDef ETH_RxPeekLen(uint16_t *peekLen);
HAL_StatusTypeDef ETH_RxFrame(const eth_buf_seg_t *seg, uint8_t seg_cnt);
HAL_StatusTypeDef ETH_IRQClearFlag(void);

#endif /* __ETH_DRIVER_H__ */
