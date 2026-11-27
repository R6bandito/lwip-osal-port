#include "mw_osal.h"

/*
 * Template OSAL adapter stub.
 * Implement all functions below for your target RTOS (e.g. FreeRTOS, Zephyr,
 * ThreadX, POSIX) and remove the #error directive once completed.
 */
#error "port_osal_stub.c is a placeholder! Implement these OSAL APIs for your target RTOS and remove this line."

/* ==================== Thread Management ==================== */

mw_err_t mw_osal_thread_create(mw_thread_t *handle, const mw_thread_attr_t *attr,
                               mw_thread_fn_t entry, void *arg)
{
    (void)handle;
    (void)attr;
    (void)entry;
    (void)arg;
    return MW_ERR_NOT_INIT;
}

void mw_osal_thread_destroy(mw_thread_t handle)
{
    (void)handle;
}

/* ==================== Mutex ==================== */

mw_err_t mw_osal_mutex_create(mw_mutex_t *handle, const char *name)
{
    (void)handle;
    (void)name;
    return MW_ERR_NOT_INIT;
}

mw_err_t mw_osal_mutex_lock(mw_mutex_t handle, uint32_t timeout_ms)
{
    (void)handle;
    (void)timeout_ms;
    return MW_ERR_NOT_INIT;
}

mw_err_t mw_osal_mutex_unlock(mw_mutex_t handle)
{
    (void)handle;
    return MW_ERR_NOT_INIT;
}

void mw_osal_mutex_destroy(mw_mutex_t handle)
{
    (void)handle;
}

/* ==================== Semaphore ==================== */

mw_err_t mw_osal_sem_create(mw_sem_t *handle, const char *name, uint32_t init_cnt)
{
    (void)handle;
    (void)name;
    (void)init_cnt;
    return MW_ERR_NOT_INIT;
}

mw_err_t mw_osal_sem_take(mw_sem_t handle, uint32_t timeout_ms)
{
    (void)handle;
    (void)timeout_ms;
    return MW_ERR_NOT_INIT;
}

mw_err_t mw_osal_sem_give(mw_sem_t handle)
{
    (void)handle;
    return MW_ERR_NOT_INIT;
}

mw_err_t mw_osal_sem_give_isr(mw_sem_t handle)
{
    (void)handle;
    return MW_ERR_NOT_INIT;
}

void mw_osal_sem_destroy(mw_sem_t handle)
{
    (void)handle;
}

/* ==================== Message Queue ==================== */

mw_err_t mw_osal_mq_create(mw_mq_t *handle, const char *name, size_t item_size, size_t max_items)
{
    (void)handle;
    (void)name;
    (void)item_size;
    (void)max_items;
    return MW_ERR_NOT_INIT;
}

mw_err_t mw_osal_mq_send(mw_mq_t handle, const void *item, uint32_t timeout_ms)
{
    (void)handle;
    (void)item;
    (void)timeout_ms;
    return MW_ERR_NOT_INIT;
}

mw_err_t mw_osal_mq_send_isr(mw_mq_t handle, const void *item)
{
    (void)handle;
    (void)item;
    return MW_ERR_NOT_INIT;
}

mw_err_t mw_osal_mq_recv(mw_mq_t handle, void *item, uint32_t timeout_ms)
{
    (void)handle;
    (void)item;
    (void)timeout_ms;
    return MW_ERR_NOT_INIT;
}

void mw_osal_mq_destroy(mw_mq_t handle)
{
    (void)handle;
}

/* ==================== Clock, Heap & Critical Section ==================== */

uint32_t mw_osal_tick_ms(void)
{
    return 0U;
}

void mw_osal_delay_ms(uint32_t ms)
{
    (void)ms;
}

void *mw_osal_malloc(size_t size)
{
    (void)size;
    return NULL;
}

void mw_osal_free(void *ptr)
{
    (void)ptr;
}

uint32_t mw_osal_enter_critical(void)
{
    return 0U;
}

void mw_osal_exit_critical(uint32_t saved_state)
{
    (void)saved_state;
}
