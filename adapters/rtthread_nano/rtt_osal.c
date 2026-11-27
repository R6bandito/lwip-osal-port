#include "mw_osal.h"
#include <rtthread.h>
#include <rthw.h>

/*
 * RT-Thread Nano OSAL adapter implementation.
 * Requires RT_USING_SEMAPHORE, RT_USING_MUTEX, RT_USING_MESSAGEQUEUE,
 * and RT_USING_HEAP enabled in rtconfig.h.
 */

typedef struct {
    struct rt_thread static_thr;
    rt_thread_t      thr_ptr;
    bool             is_static;
} port_thr_wrap_t;

typedef struct {
    rt_mq_t rt_mq;
    size_t  item_size;
} port_mq_wrap_t;

/* Map semantic priority (higher = more urgent) to RT-Thread priority (lower = more urgent) */
static rt_uint8_t map_prio_to_rtt(uint8_t mw_prio)
{
    switch (mw_prio) {
    case MW_PRIO_HIGH:   return 10U;
    case MW_PRIO_NORMAL: return 16U;
    case MW_PRIO_LOW:
    default:             return 22U;
    }
}

/* Convert milliseconds to RT-Thread ticks with zero/overflow guard */
static rt_int32_t ms_to_ticks(uint32_t timeout_ms)
{
    if (timeout_ms == MW_WAIT_FOREVER) {
        return RT_WAITING_FOREVER;
    }
    if (timeout_ms == 0U) {
        return 0;
    }
    rt_int32_t ticks = (rt_int32_t)rt_tick_from_millisecond((rt_int32_t)timeout_ms);
    return (ticks > 0) ? ticks : 1;
}

/* ==================== Thread Management ==================== */

mw_err_t mw_osal_thread_create(mw_thread_t *handle, const mw_thread_attr_t *attr,
                               mw_thread_fn_t entry, void *arg)
{
    if (!handle || !attr || !entry || attr->stack_size == 0U) {
        return MW_ERR_INVALID_ARG;
    }

    port_thr_wrap_t *w = (port_thr_wrap_t *)rt_malloc(sizeof(port_thr_wrap_t));
    if (!w) {
        return MW_ERR_NO_MEM;
    }

    const char *name = attr->name ? attr->name : "mw_t";
    rt_uint8_t  prio = map_prio_to_rtt(attr->priority);

    if (attr->stack_buf != NULL) {
        /* Static stack mode (e.g. placing stack in dedicated SRAM/CCM) */
        w->is_static = true;
        rt_err_t rc = rt_thread_init(&w->static_thr, name, entry, arg,
                                     attr->stack_buf, attr->stack_size, prio, 10U);
        if (rc != RT_EOK) {
            rt_free(w);
            return MW_ERR_FAIL;
        }
        w->thr_ptr = &w->static_thr;
    } else {
        /* Dynamic stack mode from RT-Thread system heap */
        w->is_static = false;
        w->thr_ptr = rt_thread_create(name, entry, arg, attr->stack_size, prio, 10U);
        if (!w->thr_ptr) {
            rt_free(w);
            return MW_ERR_NO_MEM;
        }
    }

    rt_thread_startup(w->thr_ptr);
    *handle = (mw_thread_t)w;
    return MW_OK;
}

void mw_osal_thread_destroy(mw_thread_t handle)
{
    port_thr_wrap_t *w = (port_thr_wrap_t *)handle;
    if (!w) {
        return;
    }
    if (w->is_static) {
        rt_thread_detach(&w->static_thr);
    } else if (w->thr_ptr) {
        rt_thread_delete(w->thr_ptr);
    }
    rt_free(w);
}

/* ==================== Mutex (Priority Inheritance) ==================== */

mw_err_t mw_osal_mutex_create(mw_mutex_t *handle, const char *name)
{
    if (!handle) {
        return MW_ERR_INVALID_ARG;
    }
    rt_mutex_t m = rt_mutex_create(name ? name : "mw_m", RT_IPC_FLAG_PRIO);
    if (!m) {
        return MW_ERR_NO_MEM;
    }
    *handle = (mw_mutex_t)m;
    return MW_OK;
}

mw_err_t mw_osal_mutex_lock(mw_mutex_t handle, uint32_t timeout_ms)
{
    if (!handle) {
        return MW_ERR_INVALID_ARG;
    }
    rt_err_t rc = rt_mutex_take((rt_mutex_t)handle, ms_to_ticks(timeout_ms));
    if (rc == RT_EOK) {
        return MW_OK;
    }
    return (rc == -RT_ETIMEOUT) ? MW_ERR_TIMEOUT : MW_ERR_FAIL;
}

mw_err_t mw_osal_mutex_unlock(mw_mutex_t handle)
{
    if (!handle) {
        return MW_ERR_INVALID_ARG;
    }
    return (rt_mutex_release((rt_mutex_t)handle) == RT_EOK) ? MW_OK : MW_ERR_FAIL;
}

void mw_osal_mutex_destroy(mw_mutex_t handle)
{
    if (handle) {
        rt_mutex_delete((rt_mutex_t)handle);
    }
}

/* ==================== Semaphore ==================== */

mw_err_t mw_osal_sem_create(mw_sem_t *handle, const char *name, uint32_t init_cnt)
{
    if (!handle) {
        return MW_ERR_INVALID_ARG;
    }
    rt_sem_t s = rt_sem_create(name ? name : "mw_s", (rt_uint16_t)init_cnt, RT_IPC_FLAG_PRIO);
    if (!s) {
        return MW_ERR_NO_MEM;
    }
    *handle = (mw_sem_t)s;
    return MW_OK;
}

mw_err_t mw_osal_sem_take(mw_sem_t handle, uint32_t timeout_ms)
{
    if (!handle) {
        return MW_ERR_INVALID_ARG;
    }
    rt_err_t rc = rt_sem_take((rt_sem_t)handle, ms_to_ticks(timeout_ms));
    if (rc == RT_EOK) {
        return MW_OK;
    }
    return (rc == -RT_ETIMEOUT) ? MW_ERR_TIMEOUT : MW_ERR_FAIL;
}

mw_err_t mw_osal_sem_give(mw_sem_t handle)
{
    if (!handle) {
        return MW_ERR_INVALID_ARG;
    }
    return (rt_sem_release((rt_sem_t)handle) == RT_EOK) ? MW_OK : MW_ERR_FAIL;
}

mw_err_t mw_osal_sem_give_isr(mw_sem_t handle)
{
    /* RT-Thread rt_sem_release is natively ISR-safe */
    if (!handle) {
        return MW_ERR_INVALID_ARG;
    }
    return (rt_sem_release((rt_sem_t)handle) == RT_EOK) ? MW_OK : MW_ERR_FAIL;
}

void mw_osal_sem_destroy(mw_sem_t handle)
{
    if (handle) {
        rt_sem_delete((rt_sem_t)handle);
    }
}

/* ==================== Fixed-Size Message Queue ==================== */

mw_err_t mw_osal_mq_create(mw_mq_t *handle, const char *name, size_t item_size, size_t max_items)
{
    if (!handle || item_size == 0U || max_items == 0U) {
        return MW_ERR_INVALID_ARG;
    }
    port_mq_wrap_t *w = (port_mq_wrap_t *)rt_malloc(sizeof(port_mq_wrap_t));
    if (!w) {
        return MW_ERR_NO_MEM;
    }
    w->item_size = item_size;
    w->rt_mq = rt_mq_create(name ? name : "mw_q", (rt_size_t)item_size, (rt_size_t)max_items, RT_IPC_FLAG_FIFO);
    if (!w->rt_mq) {
        rt_free(w);
        return MW_ERR_NO_MEM;
    }
    *handle = (mw_mq_t)w;
    return MW_OK;
}

mw_err_t mw_osal_mq_send(mw_mq_t handle, const void *item, uint32_t timeout_ms)
{
    port_mq_wrap_t *w = (port_mq_wrap_t *)handle;
    if (!w || !w->rt_mq || !item) {
        return MW_ERR_INVALID_ARG;
    }

    rt_err_t rc;
    if (timeout_ms == 0U) {
        rc = rt_mq_send(w->rt_mq, item, (rt_size_t)w->item_size);
    } else {
        rc = rt_mq_send_wait(w->rt_mq, item, (rt_size_t)w->item_size, ms_to_ticks(timeout_ms));
    }
    if (rc == RT_EOK) {
        return MW_OK;
    }
    return (rc == -RT_EFULL || rc == -RT_ETIMEOUT) ? MW_ERR_OVERFLOW : MW_ERR_FAIL;
}

mw_err_t mw_osal_mq_send_isr(mw_mq_t handle, const void *item)
{
    /* RT-Thread non-blocking rt_mq_send is natively ISR-safe */
    port_mq_wrap_t *w = (port_mq_wrap_t *)handle;
    if (!w || !w->rt_mq || !item) {
        return MW_ERR_INVALID_ARG;
    }
    rt_err_t rc = rt_mq_send(w->rt_mq, item, (rt_size_t)w->item_size);
    return (rc == RT_EOK) ? MW_OK : MW_ERR_OVERFLOW;
}

mw_err_t mw_osal_mq_recv(mw_mq_t handle, void *item, uint32_t timeout_ms)
{
    port_mq_wrap_t *w = (port_mq_wrap_t *)handle;
    if (!w || !w->rt_mq || !item) {
        return MW_ERR_INVALID_ARG;
    }
    rt_err_t rc = rt_mq_recv(w->rt_mq, item, (rt_size_t)w->item_size, ms_to_ticks(timeout_ms));
    if (rc == RT_EOK) {
        return MW_OK;
    }
    return (rc == -RT_ETIMEOUT) ? MW_ERR_TIMEOUT : MW_ERR_FAIL;
}

void mw_osal_mq_destroy(mw_mq_t handle)
{
    port_mq_wrap_t *w = (port_mq_wrap_t *)handle;
    if (!w) {
        return;
    }
    if (w->rt_mq) {
        rt_mq_delete(w->rt_mq);
    }
    rt_free(w);
}

/* ==================== Clock, Heap & Critical Section ==================== */

uint32_t mw_osal_tick_ms(void)
{
    return (uint32_t)((uint64_t)rt_tick_get() * 1000ULL / RT_TICK_PER_SECOND);
}

void mw_osal_delay_ms(uint32_t ms)
{
    rt_thread_mdelay((rt_int32_t)ms);
}

void *mw_osal_malloc(size_t size)
{
    return rt_malloc((rt_size_t)size);
}

void mw_osal_free(void *ptr)
{
    if (ptr) {
        rt_free(ptr);
    }
}

uint32_t mw_osal_enter_critical(void)
{
    return (uint32_t)rt_hw_interrupt_disable();
}

void mw_osal_exit_critical(uint32_t saved_state)
{
    rt_hw_interrupt_enable((rt_base_t)saved_state);
}
