#ifndef MW_OSAL_H
#define MW_OSAL_H

#include "mw_types.h"

/* Opaque OSAL object handles */
typedef void *mw_thread_t;
typedef void *mw_mutex_t;
typedef void *mw_sem_t;
typedef void *mw_mq_t;

typedef void (*mw_thread_fn_t)(void *arg);

/* Semantic thread priority levels (higher value = higher priority) */
#ifndef MW_PRIO_LOW
#define MW_PRIO_LOW      1U
#endif
#ifndef MW_PRIO_NORMAL
#define MW_PRIO_NORMAL   2U
#endif
#ifndef MW_PRIO_HIGH
#define MW_PRIO_HIGH     3U
#endif

typedef struct {
    const char *name;
    uint32_t    stack_size;
    void       *stack_buf;    /* Static stack buffer if non-NULL; heap-allocated if NULL */
    uint8_t     priority;     /* MW_PRIO_LOW / MW_PRIO_NORMAL / MW_PRIO_HIGH */
} mw_thread_attr_t;

#define MW_WAIT_FOREVER  0xFFFFFFFFUL

/* Thread management */
mw_err_t mw_osal_thread_create(mw_thread_t *handle, const mw_thread_attr_t *attr,
                               mw_thread_fn_t entry, void *arg);
void     mw_osal_thread_destroy(mw_thread_t handle);

/* Mutex (priority inheritance recommended) */
mw_err_t mw_osal_mutex_create(mw_mutex_t *handle, const char *name);
mw_err_t mw_osal_mutex_lock(mw_mutex_t handle, uint32_t timeout_ms);
mw_err_t mw_osal_mutex_unlock(mw_mutex_t handle);
void     mw_osal_mutex_destroy(mw_mutex_t handle);

/* Counting semaphore */
mw_err_t mw_osal_sem_create(mw_sem_t *handle, const char *name, uint32_t init_cnt);
mw_err_t mw_osal_sem_take(mw_sem_t handle, uint32_t timeout_ms);
mw_err_t mw_osal_sem_give(mw_sem_t handle);
void     mw_osal_sem_destroy(mw_sem_t handle);

/* Fixed-size message queue */
mw_err_t mw_osal_mq_create(mw_mq_t *handle, const char *name, size_t item_size, size_t max_items);
mw_err_t mw_osal_mq_send(mw_mq_t handle, const void *item, uint32_t timeout_ms);
mw_err_t mw_osal_mq_recv(mw_mq_t handle, void *item, uint32_t timeout_ms);
void     mw_osal_mq_destroy(mw_mq_t handle);

/* Monotonic millisecond clock and delay */
uint32_t mw_osal_tick_ms(void);
void     mw_osal_delay_ms(uint32_t ms);

/* 32-bit wrap-safe millisecond time comparison helpers */
#define MW_TIME_AFTER(now, target)   ((int32_t)((now) - (target)) >= 0)
#define MW_TIME_ELAPSED(now, start)  ((uint32_t)((now) - (start)))

/* Heap, critical section, and ISR-safe primitives (used by lwIP sys_arch and NIC ISR) */
void    *mw_osal_malloc(size_t size);
void     mw_osal_free(void *ptr);
uint32_t mw_osal_enter_critical(void);
void     mw_osal_exit_critical(uint32_t saved_state);
mw_err_t mw_osal_sem_give_isr(mw_sem_t handle);
mw_err_t mw_osal_mq_send_isr(mw_mq_t handle, const void *item);

#endif /* MW_OSAL_H */
