#ifndef LWIP_ARCH_CC_H
#define LWIP_ARCH_CC_H

#include <stdint.h>
#include <stdlib.h>

/* Little-endian architecture (e.g. ARM Cortex-M) */
#ifndef BYTE_ORDER
#define BYTE_ORDER              LITTLE_ENDIAN
#endif

/* Use lwIP internal struct timeval to avoid conflicts with libc <sys/time.h> */
#define LWIP_TIMEVAL_PRIVATE    1

/* Reuse standard <errno.h> provided by the toolchain */
#define LWIP_ERRNO_STDINCLUDE   1

/* Pseudo-random number generator hook for lwIP */
#define LWIP_RAND()             ((u32_t)rand())

/* GCC packed structure macros for network protocol headers */
#define PACK_STRUCT_FIELD(x)    x
#define PACK_STRUCT_STRUCT      __attribute__((packed))
#define PACK_STRUCT_BEGIN
#define PACK_STRUCT_END

/* Diagnostic and assertion hooks */
#define LWIP_PLATFORM_DIAG(x)   do { } while (0)
#define LWIP_PLATFORM_ASSERT(x) do { while (1) { } } while (0)

#endif /* LWIP_ARCH_CC_H */
