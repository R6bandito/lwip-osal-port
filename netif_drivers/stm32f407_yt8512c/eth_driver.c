#include "eth_driver.h"
#include "mw_osal.h"
#include <string.h>

/*
 * STM32F407 ETH MAC/DMA + YT8512C PHY low-level driver.
 * - Uses HAL_ETH_Init() once for clock/RMII/MAC/DMA base setup.
 * - Runtime MDIO, MAC start, scatter-gather TX/RX DMA, and IRQ flag handling
 *   operate directly on CMSIS ETH->xxx registers.
 */

#define INTERNET_PACK_LENGTH        (1536u)
#define PHY_ADDR                    (0x00u)

static ETH_HandleTypeDef heth;
static uint8_t mac_addr[6] = { 0x02, 0x00, 0x25, 0xac, 0xfa, 0xe3 };
static uint8_t tx_idx = 0U;
static uint8_t rx_idx = 0U;

/* ETH DMA descriptor rings (must stay in DMA-accessible Main SRAM, never CCM RAM) */
static ETH_DMADescTypeDef DMARxDscrTab[ETH_RX_DESC_CNT] ETH_DMA_SECTION;
static ETH_DMADescTypeDef DMATxDscrTab[ETH_TX_DESC_CNT] ETH_DMA_SECTION;

/* ETH DMA RX/TX packet buffers */
static uint8_t Rx_Buff[ETH_RX_DESC_CNT][INTERNET_PACK_LENGTH] ETH_DMA_SECTION;
static uint8_t Tx_Buff[ETH_TX_DESC_CNT][INTERNET_PACK_LENGTH] ETH_DMA_SECTION;

static void eth_io_initial(void)
{
    ETH_RMII_RXD_PORT_CLK_EN();
    ETH_RMII_TXD_PORT_CLK_EN();
    ETH_MDC_PORT_CLK_EN();
    ETH_MDIO_PORT_CLK_EN();
    ETH_REF_CLK_PORT_EN();
    ETH_RMII_TX_EN_PORT_CLK_EN();
    ETH_RMII_CRS_DV_CLK_EN();
    ETH_RESET_CLK_EN();

    GPIO_InitTypeDef io_initstructure;
    io_initstructure.Alternate = GPIO_AF11_ETH;
    io_initstructure.Pin       = ETH_RMII_RXD0_PIN | ETH_RMII_RXD1_PIN;
    io_initstructure.Mode      = GPIO_MODE_AF_PP;
    io_initstructure.Pull      = GPIO_NOPULL;
    io_initstructure.Speed     = GPIO_SPEED_FREQ_VERY_HIGH;
    HAL_GPIO_Init(ETH_RMII_RXD_PORT, &io_initstructure);

    io_initstructure.Pin = ETH_RMII_TXD0_PIN | ETH_RMII_TXD1_PIN;
    HAL_GPIO_Init(ETH_RMII_TXD_PORT, &io_initstructure);
    io_initstructure.Pin = ETH_RMII_TX_EN_PIN;
    HAL_GPIO_Init(ETH_RMII_TX_EN_PORT, &io_initstructure);
    io_initstructure.Pin = ETH_RMII_CRS_DV_PIN;
    HAL_GPIO_Init(ETH_RMII_CRS_DV_PORT, &io_initstructure);

    io_initstructure.Pin = ETH_MDC_PIN;
    HAL_GPIO_Init(ETH_MDC_PORT, &io_initstructure);
    io_initstructure.Pin = ETH_MDIO_PIN;
    HAL_GPIO_Init(ETH_MDIO_PORT, &io_initstructure);
    io_initstructure.Pin = ETH_REF_CLK_PIN;
    HAL_GPIO_Init(ETH_REF_CLK_PORT, &io_initstructure);

    /* PHY hardware reset pin (active low) */
    io_initstructure.Alternate = 0;
    io_initstructure.Mode      = GPIO_MODE_OUTPUT_PP;
    io_initstructure.Pin       = ETH_RESET_PIN;
    io_initstructure.Pull      = GPIO_NOPULL;
    io_initstructure.Speed     = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(ETH_RESET_PORT, &io_initstructure);
}

static void eth_desc_bind_buffer(void)
{
    for (uint8_t i = 0U; i < ETH_RX_DESC_CNT; i++) {
        DMARxDscrTab[i].BackupAddr0 = (uint32_t)Rx_Buff[i];
        DMARxDscrTab[i].DESC0       = ETH_DMARXDESC_OWN;
        DMARxDscrTab[i].DESC1       = INTERNET_PACK_LENGTH | ETH_DMARXDESC_RCH;
        DMARxDscrTab[i].DESC2       = (uint32_t)Rx_Buff[i];
    }

    for (uint8_t i = 0U; i < ETH_TX_DESC_CNT; i++) {
        DMATxDscrTab[i].BackupAddr0 = (uint32_t)Tx_Buff[i];
        DMATxDscrTab[i].DESC0       = ETH_DMATXDESC_TCH;
        DMATxDscrTab[i].DESC2       = (uint32_t)Tx_Buff[i];
    }
    tx_idx = 0U;
    rx_idx = 0U;
}

static HAL_StatusTypeDef eth_mdio_wait_idle(uint32_t timeout_ms)
{
    uint32_t start = mw_osal_tick_ms();
    if (timeout_ms == 0U) {
        timeout_ms = 10U;
    }
    while (ETH->MACMIIAR & ETH_MACMIIAR_MB) {
        if (MW_TIME_ELAPSED(mw_osal_tick_ms(), start) > timeout_ms) {
            return HAL_TIMEOUT;
        }
    }
    return HAL_OK;
}

void HAL_ETH_MspInit(ETH_HandleTypeDef *eth)
{
    if (!eth) {
        return;
    }
    __HAL_RCC_SYSCFG_CLK_ENABLE();
    eth_io_initial();

    /* Hard-reset YT8512C and wait for 50MHz RMII REF_CLK to stabilize on PA1 */
    ETH_RESET_HOLD();
    mw_osal_delay_ms(20U);
    ETH_RESET_RELEASE();
    mw_osal_delay_ms(50U);

    __HAL_RCC_ETH_CLK_ENABLE();
}

HAL_StatusTypeDef HX_ETH_Init(void)
{
    heth.Instance            = ETH;
    heth.Init.MACAddr        = mac_addr;
    heth.Init.MediaInterface = HAL_ETH_RMII_MODE;
    heth.Init.RxBuffLen      = INTERNET_PACK_LENGTH;
    heth.Init.RxDesc         = DMARxDscrTab;
    heth.Init.TxDesc         = DMATxDscrTab;

    /* HAL_ETH_Init clears descriptor DESC2; bind RX/TX buffers afterwards */
    HAL_StatusTypeDef rc = HAL_ETH_Init(&heth);
    if (rc != HAL_OK) {
        return rc;
    }
    eth_desc_bind_buffer();
    return HAL_OK;
}

HAL_StatusTypeDef ETH_phy_read(uint8_t regAddr, uint16_t *out, uint32_t timeouts_ms)
{
    if (!out || regAddr > 0x1Fu) {
        return HAL_ERROR;
    }
    if (eth_mdio_wait_idle(timeouts_ms) != HAL_OK) {
        return HAL_TIMEOUT;
    }
    ETH->MACMIIAR = ((uint32_t)PHY_ADDR << ETH_MACMIIAR_PA_Pos)
                  | ((uint32_t)regAddr  << ETH_MACMIIAR_MR_Pos)
                  | ETH_MACMIIAR_CR_Div102
                  | ETH_MACMIIAR_MB;
    if (eth_mdio_wait_idle(timeouts_ms) != HAL_OK) {
        return HAL_TIMEOUT;
    }
    *out = (uint16_t)(ETH->MACMIIDR & 0xFFFFu);
    return HAL_OK;
}

HAL_StatusTypeDef ETH_phy_write(uint8_t regAddr, uint16_t in)
{
    if (regAddr > 0x1Fu) {
        return HAL_ERROR;
    }
    if (eth_mdio_wait_idle(10U) != HAL_OK) {
        return HAL_TIMEOUT;
    }
    ETH->MACMIIDR = (uint32_t)(in & 0xFFFFu);
    ETH->MACMIIAR = ((uint32_t)PHY_ADDR << ETH_MACMIIAR_PA_Pos)
                  | ((uint32_t)regAddr  << ETH_MACMIIAR_MR_Pos)
                  | ETH_MACMIIAR_CR_Div102
                  | ETH_MACMIIAR_MW
                  | ETH_MACMIIAR_MB;
    return eth_mdio_wait_idle(10U);
}

void ETH_mac_start(bool is100M, bool full_duplex)
{
    uint32_t maccr = heth.Instance->MACCR;
    maccr &= ~(ETH_MACCR_FES_Msk | ETH_MACCR_DM_Msk);
    if (is100M) {
        maccr |= ETH_MACCR_FES_Msk;
    }
    if (full_duplex) {
        maccr |= ETH_MACCR_DM_Msk;
    }
    maccr |= (ETH_MACCR_TE_Msk | ETH_MACCR_RE_Msk);
    heth.Instance->MACCR = maccr;

    /* Clear stale DMA status flags before enabling RX interrupt */
    heth.Instance->DMASR   = 0xFFFFFFFFu;
    heth.Instance->DMAOMR |= (ETH_DMAOMR_RSF | ETH_DMAOMR_TSF | ETH_DMAOMR_ST | ETH_DMAOMR_SR);
    heth.Instance->DMAIER  = (ETH_DMAIER_NISE | ETH_DMAIER_RIE);

    HAL_NVIC_SetPriority(ETH_IRQn, 5, 0);
    HAL_NVIC_EnableIRQ(ETH_IRQn);
}

void ETH_mac_set_mode(bool is100M, bool full_duplex)
{
    uint32_t maccr = heth.Instance->MACCR;
    maccr &= ~(ETH_MACCR_FES_Msk | ETH_MACCR_DM_Msk);
    if (is100M) {
        maccr |= ETH_MACCR_FES_Msk;
    }
    if (full_duplex) {
        maccr |= ETH_MACCR_DM_Msk;
    }
    heth.Instance->MACCR = maccr;
}

HAL_StatusTypeDef ETH_phy_linkstate_get(bool *link_up, bool *is100Mb, bool *full_duplex)
{
    if (!link_up) {
        return HAL_ERROR;
    }
    uint16_t bsr = 0U, ssr = 0U;
    HAL_StatusTypeDef stat;

    /* IEEE 802.3 BSR bit 2 is Latch-Low; read twice for live link status */
    ETH_phy_read(0x01u, &bsr, 20U);
    stat = ETH_phy_read(0x01u, &bsr, 20U);
    if (stat != HAL_OK) {
        return stat;
    }
    if ((bsr & 0x0004u) == 0U) {
        *link_up = false;
        return HAL_OK;
    }

    *link_up = true;

    /* YT8512C PHY Specific Status Register (Reg 0x11): bit[15:14]=speed, bit13=duplex */
    if (is100Mb || full_duplex) {
        stat = ETH_phy_read(0x11u, &ssr, 20U);
        if (stat != HAL_OK) {
            return stat;
        }
        if (is100Mb) {
            *is100Mb = (((ssr >> 14) & 0x03u) == 0x01u);
        }
        if (full_duplex) {
            *full_duplex = ((ssr & (0x01u << 13)) != 0x00u);
        }
    }
    return HAL_OK;
}

HAL_StatusTypeDef ETH_TxFrame(const eth_buf_seg_t *seg, uint8_t seg_cnt)
{
    if (!seg || seg_cnt == 0U || seg_cnt > ETH_BUF_SEG_COUNT) {
        return HAL_ERROR;
    }

    /* Wait up to 5 ms if all TX descriptors are currently owned by DMA */
    uint32_t start = mw_osal_tick_ms();
    while (DMATxDscrTab[tx_idx].DESC0 & ETH_DMATXDESC_OWN) {
        if (MW_TIME_ELAPSED(mw_osal_tick_ms(), start) > 5U) {
            return HAL_TIMEOUT;
        }
        mw_osal_delay_ms(1U);
    }

    uint16_t offset = 0U;
    for (uint8_t idx = 0U; idx < seg_cnt; idx++) {
        if (!seg[idx].data || ((uint32_t)offset + seg[idx].length) > INTERNET_PACK_LENGTH) {
            return HAL_ERROR;
        }
        memcpy(Tx_Buff[tx_idx] + offset, seg[idx].data, seg[idx].length);
        offset = (uint16_t)(offset + seg[idx].length);
    }

    DMATxDscrTab[tx_idx].DESC1 = (uint32_t)(offset & 0x1FFFU);
    DMATxDscrTab[tx_idx].DESC0 = ETH_DMATXDESC_OWN | ETH_DMATXDESC_LS
                               | ETH_DMATXDESC_FS  | ETH_DMATXDESC_TCH;
    __DSB();
    heth.Instance->DMATPDR = 0U;
    tx_idx = (uint8_t)((tx_idx + 1U) % ETH_TX_DESC_CNT);
    return HAL_OK;
}

static void eth_rx_release_current(void)
{
    DMARxDscrTab[rx_idx].DESC0 = ETH_DMARXDESC_OWN;
    __DSB();
    if (heth.Instance->DMASR & ETH_DMASR_RBUS) {
        heth.Instance->DMASR   = ETH_DMASR_RBUS | ETH_DMASR_AIS;
        heth.Instance->DMARPDR = 0U; /* Resume RX DMA if suspended on RBUS */
    }
    rx_idx = (uint8_t)((rx_idx + 1U) % ETH_RX_DESC_CNT);
}

HAL_StatusTypeDef ETH_RxFrame(const eth_buf_seg_t *seg, uint8_t seg_cnt)
{
    uint32_t desc0 = DMARxDscrTab[rx_idx].DESC0;
    HAL_StatusTypeDef rc = HAL_ERROR;

    if (desc0 & ETH_DMARXDESC_OWN) {
        return HAL_BUSY;
    }

    /* Copy scatter-gather segments if valid; seg == NULL skips copy and only releases descriptor */
    if (seg != NULL && seg_cnt > 0U && !(desc0 & ETH_DMARXDESC_ES) &&
        ((desc0 & (ETH_DMARXDESC_FS | ETH_DMARXDESC_LS)) == (ETH_DMARXDESC_FS | ETH_DMARXDESC_LS))) {
        /* HAL_ETH_Init enables ETH_MACCR_CSTF, so 4-byte FCS is already stripped by hardware */
        uint16_t flength = (uint16_t)((desc0 & ETH_DMARXDESC_FL) >> 16U);
        uint32_t offset = 0U;
        rc = HAL_OK;
        for (uint8_t idx = 0U; idx < seg_cnt; idx++) {
            if (!seg[idx].data || (offset + seg[idx].length) > flength) {
                rc = HAL_ERROR;
                break;
            }
            memcpy(seg[idx].data, Rx_Buff[rx_idx] + offset, seg[idx].length);
            offset += seg[idx].length;
        }
    }

    eth_rx_release_current();
    return rc;
}

HAL_StatusTypeDef ETH_RxPeekLen(uint16_t *peekLen)
{
    if (!peekLen) {
        return HAL_ERROR;
    }

    uint32_t desc0 = DMARxDscrTab[rx_idx].DESC0;
    if (desc0 & ETH_DMARXDESC_OWN) {
        return HAL_BUSY;
    }

    /* Valid frame: return length without advancing rx_idx */
    if (!(desc0 & ETH_DMARXDESC_ES) &&
        ((desc0 & (ETH_DMARXDESC_FS | ETH_DMARXDESC_LS)) == (ETH_DMARXDESC_FS | ETH_DMARXDESC_LS))) {
        uint16_t length = (uint16_t)((desc0 & ETH_DMARXDESC_FL) >> 16U);
        if (length > 0U && length <= INTERNET_PACK_LENGTH) {
            *peekLen = length;
            return HAL_OK;
        }
    }

    /* Invalid frame: drop and release descriptor immediately */
    eth_rx_release_current();
    return HAL_ERROR;
}

HAL_StatusTypeDef ETH_IRQClearFlag(void)
{
    if (heth.Instance->DMASR & ETH_DMASR_RS_Msk) {
        heth.Instance->DMASR = (ETH_DMASR_NIS_Msk | ETH_DMASR_RS);
        return HAL_OK;
    }
    return HAL_ERROR;
}
