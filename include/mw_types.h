#ifndef MW_TYPES_H
#define MW_TYPES_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

/* Unified status and error codes */
typedef enum {
    MW_OK               =  0,

    /* General errors (-1 ~ -19) */
    MW_ERR_FAIL         = -1,
    MW_ERR_INVALID_ARG  = -2,
    MW_ERR_NO_MEM       = -3,
    MW_ERR_NOT_INIT     = -4,
    MW_ERR_BUSY         = -5,
    MW_ERR_TIMEOUT      = -6,   /* Operation timed out */
    MW_ERR_WOULD_BLOCK  = -7,   /* Non-blocking call would block */
    MW_ERR_OVERFLOW     = -8,   /* Buffer or queue is full */
    MW_ERR_NOT_FOUND    = -9,

    /* Network / transport errors (-20 ~ -39) */
    MW_ERR_NET_DOWN     = -20,
    MW_ERR_DNS_FAIL     = -21,
    MW_ERR_CONNECT_FAIL = -22,
    MW_ERR_PEER_CLOSED  = -23,  /* Remote peer closed the connection */
    MW_ERR_IO           = -24   /* Underlying socket / I/O error */
} mw_err_t;

#endif /* MW_TYPES_H */
