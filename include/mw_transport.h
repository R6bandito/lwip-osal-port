#ifndef MW_TRANSPORT_H
#define MW_TRANSPORT_H

#include "mw_types.h"

/*
 * Portable stream transport abstraction (TCP / TLS / AT-modem compatible).
 * Return value contract:
 *   send()          : >0 bytes sent | MW_ERR_TIMEOUT | <0 fatal/disconnected error
 *   recv()          : >0 bytes read | MW_ERR_TIMEOUT (still connected) | MW_ERR_PEER_CLOSED | <0 error
 *   poll_readable() : 1 readable/closed | 0 timed out | <0 error
 */
typedef struct mw_transport mw_transport_t;

typedef struct {
    mw_err_t (*connect)(mw_transport_t *self, const char *host, uint16_t port, uint32_t timeout_ms);
    int32_t  (*send)(mw_transport_t *self, const uint8_t *buf, size_t len, uint32_t timeout_ms);
    int32_t  (*recv)(mw_transport_t *self, uint8_t *buf, size_t len, uint32_t timeout_ms);
    int32_t  (*poll_readable)(mw_transport_t *self, uint32_t timeout_ms);
    void     (*disconnect)(mw_transport_t *self);
    void     (*destroy)(mw_transport_t *self);
    bool     (*is_connected)(const mw_transport_t *self);
} mw_transport_ops_t;

struct mw_transport {
    const mw_transport_ops_t *ops;
    void                     *impl;
};

static inline mw_err_t mw_tr_connect(mw_transport_t *t, const char *host, uint16_t port, uint32_t to)
{
    return (t && t->ops && t->ops->connect) ? t->ops->connect(t, host, port, to) : MW_ERR_INVALID_ARG;
}

static inline int32_t mw_tr_send(mw_transport_t *t, const uint8_t *buf, size_t len, uint32_t to)
{
    return (t && t->ops && t->ops->send) ? t->ops->send(t, buf, len, to) : MW_ERR_INVALID_ARG;
}

static inline int32_t mw_tr_recv(mw_transport_t *t, uint8_t *buf, size_t len, uint32_t to)
{
    return (t && t->ops && t->ops->recv) ? t->ops->recv(t, buf, len, to) : MW_ERR_INVALID_ARG;
}

static inline int32_t mw_tr_poll_readable(mw_transport_t *t, uint32_t to)
{
    return (t && t->ops && t->ops->poll_readable) ? t->ops->poll_readable(t, to) : MW_ERR_INVALID_ARG;
}

static inline void mw_tr_disconnect(mw_transport_t *t)
{
    if (t && t->ops && t->ops->disconnect) {
        t->ops->disconnect(t);
    }
}

static inline void mw_tr_destroy(mw_transport_t *t)
{
    if (t && t->ops && t->ops->destroy) {
        t->ops->destroy(t);
    }
}

static inline bool mw_tr_is_connected(const mw_transport_t *t)
{
    return (t && t->ops && t->ops->is_connected) ? t->ops->is_connected(t) : false;
}

/* Raw TCP transport configuration and factory */
typedef struct {
    bool     tcp_nodelay;
    bool     keepalive_enable;
    uint16_t keepalive_idle_s;
    uint16_t keepalive_intvl_s;
    uint8_t  keepalive_cnt;
} mw_tcp_cfg_t;

mw_transport_t *mw_tcp_transport_create(const mw_tcp_cfg_t *cfg);

#endif /* MW_TRANSPORT_H */
