#ifndef __ETHERNETIF_H__
#define __ETHERNETIF_H__

#include "lwip/err.h"
#include "lwip/netif.h"

/* Netif initialization callback passed to netif_add() */
err_t ethernetif_init(struct netif *netif);

/* Drain all received Ethernet frames from hardware into lwIP */
void ethernetif_input(struct netif *netif);

#endif /* __ETHERNETIF_H__ */
