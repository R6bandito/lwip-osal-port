#include "mw_transport.h"
#include "lwip/sockets.h"
#include "lwip/netdb.h"
#include <errno.h>
#include <stdio.h>
#include <string.h>

/* Override via compiler flag (e.g. -DMW_TCP_MAX_CONNS=8) as needed */
#ifndef MW_TCP_MAX_CONNS
#define MW_TCP_MAX_CONNS    6U
#endif

typedef struct {
    mw_transport_t base;
    mw_tcp_cfg_t   cfg;
    int            fd;
    uint32_t       last_snd_to;
    uint32_t       last_rcv_to;
    bool           in_use;
    bool           connected;
} lwip_tcp_impl_t;

/* Static zero-malloc instance pool */
static lwip_tcp_impl_t s_tcp_pool[MW_TCP_MAX_CONNS];

static void lwip_tcp_disconnect(mw_transport_t *self);

static mw_err_t lwip_tcp_connect(mw_transport_t *self, const char *host, uint16_t port, uint32_t timeout_ms)
{
    if (!self || !self->impl || !host || port == 0U) {
        return MW_ERR_INVALID_ARG;
    }

    lwip_tcp_impl_t *impl = (lwip_tcp_impl_t *)self->impl;
    if (impl->fd >= 0) {
        lwip_tcp_disconnect(self);
    }

    struct addrinfo hints, *res = NULL;
    char port_str[8];
    memset(&hints, 0, sizeof(hints));
    hints.ai_family   = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    snprintf(port_str, sizeof(port_str), "%u", (unsigned)port);

    if (lwip_getaddrinfo(host, port_str, &hints, &res) != 0 || !res) {
        return MW_ERR_DNS_FAIL;
    }

    int fd = lwip_socket(res->ai_family, res->ai_socktype, res->ai_protocol);
    if (fd < 0) {
        lwip_freeaddrinfo(res);
        return MW_ERR_NO_MEM;
    }

    if (impl->cfg.tcp_nodelay) {
        int one = 1;
        lwip_setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof(one));
    }
    if (impl->cfg.keepalive_enable) {
        int one   = 1;
        int idle  = (impl->cfg.keepalive_idle_s  > 0U) ? (int)impl->cfg.keepalive_idle_s  : 30;
        int intvl = (impl->cfg.keepalive_intvl_s > 0U) ? (int)impl->cfg.keepalive_intvl_s : 5;
        int cnt   = (impl->cfg.keepalive_cnt     > 0U) ? (int)impl->cfg.keepalive_cnt     : 3;
        lwip_setsockopt(fd, SOL_SOCKET,  SO_KEEPALIVE,  &one,   sizeof(one));
        lwip_setsockopt(fd, IPPROTO_TCP, TCP_KEEPIDLE,  &idle,  sizeof(idle));
        lwip_setsockopt(fd, IPPROTO_TCP, TCP_KEEPINTVL, &intvl, sizeof(intvl));
        lwip_setsockopt(fd, IPPROTO_TCP, TCP_KEEPCNT,   &cnt,   sizeof(cnt));
    }

    /* Non-blocking connect + select + SO_ERROR for bounded handshake timeout */
    int flags = lwip_fcntl(fd, F_GETFL, 0);
    lwip_fcntl(fd, F_SETFL, flags | O_NONBLOCK);
    int rc = lwip_connect(fd, res->ai_addr, res->ai_addrlen);
    lwip_freeaddrinfo(res);

    if (rc != 0) {
        if (errno != EINPROGRESS) {
            lwip_close(fd);
            return MW_ERR_CONNECT_FAIL;
        }
        fd_set wfds, efds;
        FD_ZERO(&wfds);
        FD_ZERO(&efds);
        FD_SET(fd, &wfds);
        FD_SET(fd, &efds);

        struct timeval tv;
        tv.tv_sec  = (long)(timeout_ms / 1000U);
        tv.tv_usec = (long)((timeout_ms % 1000U) * 1000U);
        int sel = lwip_select(fd + 1, NULL, &wfds, &efds, &tv);
        if (sel == 0) {
            lwip_close(fd);
            return MW_ERR_TIMEOUT;
        }
        int so_err = 0;
        socklen_t optlen = sizeof(so_err);
        if (sel < 0 || lwip_getsockopt(fd, SOL_SOCKET, SO_ERROR, &so_err, &optlen) != 0 || so_err != 0) {
            lwip_close(fd);
            return MW_ERR_CONNECT_FAIL;
        }
    }

    /* Restore blocking mode and record handle */
    lwip_fcntl(fd, F_SETFL, flags);
    impl->fd          = fd;
    impl->connected   = true;
    impl->last_snd_to = 0U;
    impl->last_rcv_to = 0U;
    return MW_OK;
}

static int32_t lwip_tcp_send(mw_transport_t *self, const uint8_t *buf, size_t len, uint32_t timeout_ms)
{
    if (!self || !self->impl || !buf || len == 0U) {
        return MW_ERR_INVALID_ARG;
    }

    lwip_tcp_impl_t *impl = (lwip_tcp_impl_t *)self->impl;
    if (impl->fd < 0 || !impl->connected) {
        return MW_ERR_FAIL;
    }

    int flags = 0;
    if (timeout_ms == 0U) {
        flags = MSG_DONTWAIT;
    } else if (timeout_ms != impl->last_snd_to) {
        struct timeval tv;
        tv.tv_sec  = (long)(timeout_ms / 1000U);
        tv.tv_usec = (long)((timeout_ms % 1000U) * 1000U);
        lwip_setsockopt(impl->fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
        impl->last_snd_to = timeout_ms;
    }

    int n = lwip_send(impl->fd, buf, len, flags);
    if (n > 0) {
        return (int32_t)n;
    }
    if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == ETIMEDOUT)) {
        return MW_ERR_TIMEOUT;
    }
    impl->connected = false;
    return MW_ERR_IO;
}

static int32_t lwip_tcp_recv(mw_transport_t *self, uint8_t *buf, size_t len, uint32_t timeout_ms)
{
    if (!self || !self->impl || !buf || len == 0U) {
        return MW_ERR_INVALID_ARG;
    }

    lwip_tcp_impl_t *impl = (lwip_tcp_impl_t *)self->impl;
    if (impl->fd < 0 || !impl->connected) {
        return MW_ERR_FAIL;
    }

    int flags = 0;
    if (timeout_ms == 0U) {
        flags = MSG_DONTWAIT;
    } else if (timeout_ms != impl->last_rcv_to) {
        struct timeval tv;
        tv.tv_sec  = (long)(timeout_ms / 1000U);
        tv.tv_usec = (long)((timeout_ms % 1000U) * 1000U);
        lwip_setsockopt(impl->fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
        impl->last_rcv_to = timeout_ms;
    }

    ssize_t n = lwip_recv(impl->fd, buf, len, flags);
    if (n > 0) {
        return (int32_t)n;
    }
    if (n == 0) {
        impl->connected = false;
        return MW_ERR_PEER_CLOSED;
    }
    if (errno == EAGAIN || errno == EWOULDBLOCK || errno == ETIMEDOUT) {
        return MW_ERR_TIMEOUT;
    }
    impl->connected = false;
    return MW_ERR_IO;
}

static int32_t lwip_tcp_poll_readable(mw_transport_t *self, uint32_t timeout_ms)
{
    if (!self || !self->impl) {
        return MW_ERR_INVALID_ARG;
    }

    lwip_tcp_impl_t *impl = (lwip_tcp_impl_t *)self->impl;
    if (impl->fd < 0 || !impl->connected) {
        return MW_ERR_FAIL;
    }

    fd_set rfds;
    FD_ZERO(&rfds);
    FD_SET(impl->fd, &rfds);

    struct timeval tv;
    tv.tv_sec  = (long)(timeout_ms / 1000U);
    tv.tv_usec = (long)((timeout_ms % 1000U) * 1000U);

    int sel = lwip_select(impl->fd + 1, &rfds, NULL, NULL, &tv);
    if (sel > 0) {
        return 1;
    }
    if (sel == 0) {
        return 0;
    }
    return MW_ERR_IO;
}

static void lwip_tcp_disconnect(mw_transport_t *self)
{
    if (!self || !self->impl) {
        return;
    }

    lwip_tcp_impl_t *impl = (lwip_tcp_impl_t *)self->impl;
    if (impl->fd >= 0) {
        /* Send RST to reclaim tcp_pcb immediately without waiting 2*MSL TIME_WAIT */
        struct linger lg;
        lg.l_onoff  = 1;
        lg.l_linger = 0;
        lwip_setsockopt(impl->fd, SOL_SOCKET, SO_LINGER, &lg, sizeof(lg));
        lwip_close(impl->fd);
        impl->fd = -1;
    }
    impl->connected   = false;
    impl->last_snd_to = 0U;
    impl->last_rcv_to = 0U;
}

static void lwip_tcp_destroy(mw_transport_t *self)
{
    if (!self || !self->impl) {
        return;
    }
    lwip_tcp_impl_t *impl = (lwip_tcp_impl_t *)self->impl;
    lwip_tcp_disconnect(self);
    impl->in_use = false;
}

static bool lwip_tcp_is_connected(const mw_transport_t *self)
{
    if (!self || !self->impl) {
        return false;
    }
    const lwip_tcp_impl_t *impl = (const lwip_tcp_impl_t *)self->impl;
    return (impl->fd >= 0) && impl->connected;
}

static const mw_transport_ops_t s_lwip_tcp_ops = {
    .connect       = lwip_tcp_connect,
    .send          = lwip_tcp_send,
    .recv          = lwip_tcp_recv,
    .poll_readable = lwip_tcp_poll_readable,
    .disconnect    = lwip_tcp_disconnect,
    .destroy       = lwip_tcp_destroy,
    .is_connected  = lwip_tcp_is_connected
};

mw_transport_t *mw_tcp_transport_create(const mw_tcp_cfg_t *cfg)
{
    for (size_t idx = 0U; idx < MW_TCP_MAX_CONNS; ++idx) {
        if (!s_tcp_pool[idx].in_use) {
            lwip_tcp_impl_t *slot = &s_tcp_pool[idx];
            memset(slot, 0, sizeof(*slot));
            slot->in_use    = true;
            slot->fd        = -1;
            if (cfg) {
                slot->cfg   = *cfg;
            }
            slot->base.ops  = &s_lwip_tcp_ops;
            slot->base.impl = slot;
            return &slot->base;
        }
    }
    return NULL;
}
