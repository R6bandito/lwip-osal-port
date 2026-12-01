#include "ethernetif.h"
#include "eth_driver.h"
#include "mw_osal.h"
#include "lwip/opt.h"
#include "lwip/def.h"
#include "lwip/mem.h"
#include "lwip/pbuf.h"
#include "lwip/etharp.h"
#include "lwip/tcpip.h"
#include <string.h>

#define IFNAME0                     'e'
#define IFNAME1                     'n'

#define SYS_RX_THREAD_PRIORITY      (MW_PRIO_HIGH)
#define SYS_RX_THREAD_STACKSIZE     (1024u)
#define SYS_PHY_LINK_POLL_PERIOD_MS (500u)

static mw_sem_t    sys_rx_sem;
static mw_thread_t sys_rx_thread;

static void lwip_netpacket_receive_thread(void *parameter);

/* ==================== Hardware & RX Thread Initialization ==================== */
static err_t low_level_init(struct netif *netif)
{
    HAL_StatusTypeDef stat;
    bool is100M = true, duplex = true;
    mw_err_t ret;
    const mw_thread_attr_t attr = {
        .name       = "eth_rx",
        .priority   = SYS_RX_THREAD_PRIORITY,
        .stack_buf  = NULL,
        .stack_size = SYS_RX_THREAD_STACKSIZE
    };

    /* Set 6-byte MAC address (must match eth_driver.c MACA0 configuration) */
    netif->hwaddr_len = ETHARP_HWADDR_LEN;
    netif->hwaddr[0]  = 0x02;
    netif->hwaddr[1]  = 0x00;
    netif->hwaddr[2]  = 0x25;
    netif->hwaddr[3]  = 0xAC;
    netif->hwaddr[4]  = 0xFA;
    netif->hwaddr[5]  = 0xE3;
    netif->mtu        = 1500;
    netif->flags      = NETIF_FLAG_BROADCAST | NETIF_FLAG_ETHARP;

    /* Initialize ETH MAC/DMA before starting RX thread; enable IRQ last in ETH_mac_start */
    stat = HX_ETH_Init();
    if (stat != HAL_OK) {
        return ERR_IF;
    }

    ret = mw_osal_sem_create(&sys_rx_sem, "rx_sem", 0u);
    if (ret != MW_OK) {
        return ERR_MEM;
    }
    ret = mw_osal_thread_create(&sys_rx_thread, &attr, lwip_netpacket_receive_thread, netif);
    if (ret != MW_OK) {
        mw_osal_sem_destroy(sys_rx_sem);
        sys_rx_sem = NULL;
        return ERR_MEM;
    }

    bool link_up = false;
    if (ETH_phy_linkstate_get(&link_up, &is100M, &duplex) == HAL_OK && link_up) {
        netif->flags |= NETIF_FLAG_LINK_UP;
    }
    ETH_mac_start(is100M, duplex);

    return ERR_OK;
}

/* ==================== Scatter-Gather TX Path ==================== */
static err_t low_level_output(struct netif *netif, struct pbuf *p)
{
    (void)netif;
    uint8_t idx = 0U;
    struct pbuf *q = p;
    eth_buf_seg_t seg[ETH_BUF_SEG_COUNT];

    while ((q != NULL) && (idx < ETH_BUF_SEG_COUNT)) {
        seg[idx].length = q->len;
        seg[idx].data   = (uint8_t *)q->payload;
        q = q->next;
        idx++;
    }
    if (q != NULL) {
        return ERR_BUF;
    }
    return (ETH_TxFrame(seg, idx) == HAL_OK) ? ERR_OK : ERR_USE;
}

/* ==================== Scatter-Gather RX Path ==================== */
static struct pbuf *low_level_input(struct netif *netif)
{
    (void)netif;
    uint16_t len = 0U;
    eth_buf_seg_t seg[ETH_BUF_SEG_COUNT];
    uint8_t i = 0U;
    struct pbuf *q;

    if (ETH_RxPeekLen(&len) != HAL_OK) {
        return NULL;
    }

    struct pbuf *p = pbuf_alloc(PBUF_RAW, len, PBUF_POOL);
    if (p == NULL) {
        /* Pool exhausted: release RX descriptor without copying to avoid RBUS lockup */
        ETH_RxFrame(NULL, 0U);
        return NULL;
    }

    for (q = p; (q != NULL) && (i < ETH_BUF_SEG_COUNT); q = q->next) {
        seg[i].data   = (uint8_t *)q->payload;
        seg[i].length = q->len;
        i++;
    }
    if (q != NULL || ETH_RxFrame(seg, i) != HAL_OK) {
        if (q != NULL) {
            ETH_RxFrame(NULL, 0U);
        }
        pbuf_free(p);
        return NULL;
    }
    return p;
}

/* ==================== Frame Dispatch to lwIP ==================== */
void ethernetif_input(struct netif *netif)
{
    struct pbuf *p;
    while ((p = low_level_input(netif)) != NULL) {
        if (netif->input(p, netif) != ERR_OK) {
            pbuf_free(p);
        }
    }
}

/* ==================== Netif Registration Entry ==================== */
err_t ethernetif_init(struct netif *netif)
{
    LWIP_ASSERT("netif != NULL", (netif != NULL));
    netif->name[0]    = IFNAME0;
    netif->name[1]    = IFNAME1;
    netif->output     = etharp_output;
    netif->linkoutput = low_level_output;
    return low_level_init(netif);
}

/* ==================== Thread-Safe Link Callbacks (tcpip_thread) ==================== */
static void eth_link_up_cb(void *arg)
{
    netif_set_link_up((struct netif *)arg);
}

static void eth_link_down_cb(void *arg)
{
    netif_set_link_down((struct netif *)arg);
}

/* ==================== OSAL RX Thread (with 500ms PHY Hot-Plug Poll) ==================== */
static void lwip_netpacket_receive_thread(void *parameter)
{
    struct netif *pnetif = (struct netif *)parameter;
    bool link_up = false;
    bool last_link = netif_is_link_up(pnetif);
    bool is100M = true, full_duplex = true;
    uint32_t last_check = mw_osal_tick_ms();

    for (;;) {
        if (mw_osal_sem_take(sys_rx_sem, SYS_PHY_LINK_POLL_PERIOD_MS) == MW_OK) {
            ethernetif_input(pnetif);
        }
        if (MW_TIME_ELAPSED(mw_osal_tick_ms(), last_check) < SYS_PHY_LINK_POLL_PERIOD_MS) {
            continue;
        }
        last_check = mw_osal_tick_ms();

        if (ETH_phy_linkstate_get(&link_up, &is100M, &full_duplex) != HAL_OK) {
            continue;
        }
        if (link_up && !last_link) {
            ETH_mac_set_mode(is100M, full_duplex);
            tcpip_callback(eth_link_up_cb, pnetif);
            last_link = true;
        } else if (!link_up && last_link) {
            tcpip_callback(eth_link_down_cb, pnetif);
            last_link = false;
        }
    }
}

void ETH_IRQHandler(void)
{
    if (ETH_IRQClearFlag() == HAL_OK) {
        if (sys_rx_sem != NULL) {
            mw_osal_sem_give_isr(sys_rx_sem);
        }
    }
}
