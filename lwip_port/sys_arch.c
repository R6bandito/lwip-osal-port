/*
 * OS-agnostic lwIP sys_arch implementation built on mw_osal.h.
 * To port lwIP to a different RTOS, only replace the mw_osal adapter.
 */

#include "lwip/debug.h"
#include "lwip/def.h"
#include "lwip/sys.h"
#include "lwip/mem.h"
#include "lwip/stats.h"
#include "mw_osal.h"

void sys_init(void)
{
    /* No global state initialization required */
}

u32_t sys_now(void)
{
    return (u32_t)mw_osal_tick_ms();
}

u32_t sys_jiffies(void)
{
    return (u32_t)mw_osal_tick_ms();
}

#if SYS_LIGHTWEIGHT_PROT

sys_prot_t sys_arch_protect(void)
{
    return (sys_prot_t)mw_osal_enter_critical();
}

void sys_arch_unprotect(sys_prot_t pval)
{
    mw_osal_exit_critical((uint32_t)pval);
}

#endif /* SYS_LIGHTWEIGHT_PROT */

void sys_arch_msleep(u32_t delay_ms)
{
    mw_osal_delay_ms((uint32_t)delay_ms);
}

#if !LWIP_COMPAT_MUTEX

err_t sys_mutex_new(sys_mutex_t *mutex)
{
    mw_err_t stat;
    LWIP_ASSERT("mutex != NULL", mutex != NULL);

    stat = mw_osal_mutex_create(&mutex->mut, "lwip_m");
    if (stat != MW_OK) {
        sys_mutex_set_invalid(mutex);
        SYS_STATS_INC(mutex.err);
        return ERR_MEM;
    }
    SYS_STATS_INC_USED(mutex);
    return ERR_OK;
}

void sys_mutex_lock(sys_mutex_t *mutex)
{
    mw_err_t stat;
    LWIP_ASSERT("mutex != NULL", mutex != NULL);
    LWIP_ASSERT("mutex->mut != NULL", mutex->mut != NULL);

    stat = mw_osal_mutex_lock(mutex->mut, MW_WAIT_FOREVER);
    LWIP_ASSERT("failed to lock mutex", stat == MW_OK);
    LWIP_UNUSED_ARG(stat);
}

void sys_mutex_unlock(sys_mutex_t *mutex)
{
    mw_err_t stat;
    LWIP_ASSERT("mutex != NULL", mutex != NULL);
    LWIP_ASSERT("mutex->mut != NULL", mutex->mut != NULL);

    stat = mw_osal_mutex_unlock(mutex->mut);
    LWIP_ASSERT("failed to unlock mutex", stat == MW_OK);
    LWIP_UNUSED_ARG(stat);
}

void sys_mutex_free(sys_mutex_t *mutex)
{
    LWIP_ASSERT("mutex != NULL", mutex != NULL);
    LWIP_ASSERT("mutex->mut != NULL", mutex->mut != NULL);

    SYS_STATS_DEC(mutex.used);
    mw_osal_mutex_destroy(mutex->mut);
    sys_mutex_set_invalid(mutex);
}

#endif /* !LWIP_COMPAT_MUTEX */

err_t sys_sem_new(sys_sem_t *sem, u8_t initial_count)
{
    mw_err_t stat;
    LWIP_ASSERT("sem != NULL", sem != NULL);

    stat = mw_osal_sem_create(&sem->sem, "lwip_s", (uint32_t)initial_count);
    if (stat != MW_OK) {
        sys_sem_set_invalid(sem);
        SYS_STATS_INC(sem.err);
        return ERR_MEM;
    }
    SYS_STATS_INC_USED(sem);
    return ERR_OK;
}

void sys_sem_signal(sys_sem_t *sem)
{
    mw_err_t stat;
    LWIP_ASSERT("sem != NULL", sem != NULL);
    LWIP_ASSERT("sem->sem != NULL", sem->sem != NULL);

    stat = mw_osal_sem_give(sem->sem);
    LWIP_ASSERT("sys_sem_signal failed", (stat == MW_OK) || (stat == MW_ERR_OVERFLOW));
    LWIP_UNUSED_ARG(stat);
}

u32_t sys_arch_sem_wait(sys_sem_t *sem, u32_t timeout_ms)
{
    mw_err_t stat;
    uint32_t start_ms;

    LWIP_ASSERT("sem != NULL", sem != NULL);
    LWIP_ASSERT("sem->sem != NULL", sem->sem != NULL);

    start_ms = mw_osal_tick_ms();
    if (timeout_ms == 0U) {
        stat = mw_osal_sem_take(sem->sem, MW_WAIT_FOREVER);
        LWIP_ASSERT("sys_arch_sem_wait failed", stat == MW_OK);
    } else {
        stat = mw_osal_sem_take(sem->sem, (uint32_t)timeout_ms);
        if (stat == MW_ERR_TIMEOUT) {
            return SYS_ARCH_TIMEOUT;
        }
        LWIP_ASSERT("sys_arch_sem_wait failed", stat == MW_OK);
    }
    LWIP_UNUSED_ARG(stat);
    return (u32_t)MW_TIME_ELAPSED(mw_osal_tick_ms(), start_ms);
}

void sys_sem_free(sys_sem_t *sem)
{
    LWIP_ASSERT("sem != NULL", sem != NULL);
    LWIP_ASSERT("sem->sem != NULL", sem->sem != NULL);

    SYS_STATS_DEC(sem.used);
    mw_osal_sem_destroy(sem->sem);
    sys_sem_set_invalid(sem);
}

err_t sys_mbox_new(sys_mbox_t *mbox, int size)
{
    mw_err_t stat;
    LWIP_ASSERT("mbox != NULL", mbox != NULL);
    LWIP_ASSERT("size > 0", size > 0);

    stat = mw_osal_mq_create(&mbox->mbx, "lwip_q", sizeof(void *), (size_t)size);
    if (stat != MW_OK) {
        sys_mbox_set_invalid(mbox);
        SYS_STATS_INC(mbox.err);
        return ERR_MEM;
    }
    SYS_STATS_INC_USED(mbox);
    return ERR_OK;
}

void sys_mbox_post(sys_mbox_t *mbox, void *msg)
{
    mw_err_t stat;
    LWIP_ASSERT("mbox != NULL", mbox != NULL);
    LWIP_ASSERT("mbox->mbx != NULL", mbox->mbx != NULL);

    /* Pass &msg so the pointer value itself (including NULL) is copied into the queue */
    stat = mw_osal_mq_send(mbox->mbx, &msg, MW_WAIT_FOREVER);
    LWIP_ASSERT("mbox post failed", stat == MW_OK);
    LWIP_UNUSED_ARG(stat);
}

err_t sys_mbox_trypost(sys_mbox_t *mbox, void *msg)
{
    mw_err_t stat;
    LWIP_ASSERT("mbox != NULL", mbox != NULL);
    LWIP_ASSERT("mbox->mbx != NULL", mbox->mbx != NULL);

    stat = mw_osal_mq_send(mbox->mbx, &msg, 0U);
    if (stat == MW_OK) {
        return ERR_OK;
    }
    SYS_STATS_INC(mbox.err);
    return ERR_MEM;
}

err_t sys_mbox_trypost_fromisr(sys_mbox_t *mbox, void *msg)
{
    mw_err_t stat;
    LWIP_ASSERT("mbox != NULL", mbox != NULL);
    LWIP_ASSERT("mbox->mbx != NULL", mbox->mbx != NULL);

    stat = mw_osal_mq_send_isr(mbox->mbx, &msg);
    if (stat == MW_OK) {
        return ERR_OK;
    }
    SYS_STATS_INC(mbox.err);
    return ERR_MEM;
}

u32_t sys_arch_mbox_fetch(sys_mbox_t *mbox, void **msg, u32_t timeout_ms)
{
    mw_err_t stat;
    void *msg_dummy;
    uint32_t start_ms;

    LWIP_ASSERT("mbox != NULL", mbox != NULL);
    LWIP_ASSERT("mbox->mbx != NULL", mbox->mbx != NULL);

    /* lwIP allows msg == NULL to pop and discard an item while still blocking */
    if (!msg) {
        msg = &msg_dummy;
    }

    start_ms = mw_osal_tick_ms();
    if (timeout_ms == 0U) {
        stat = mw_osal_mq_recv(mbox->mbx, msg, MW_WAIT_FOREVER);
        LWIP_ASSERT("mbox fetch failed", stat == MW_OK);
    } else {
        stat = mw_osal_mq_recv(mbox->mbx, msg, (uint32_t)timeout_ms);
        if (stat == MW_ERR_TIMEOUT) {
            *msg = NULL;
            return SYS_ARCH_TIMEOUT;
        }
        LWIP_ASSERT("mbox fetch failed", stat == MW_OK);
    }
    LWIP_UNUSED_ARG(stat);
    return (u32_t)MW_TIME_ELAPSED(mw_osal_tick_ms(), start_ms);
}

u32_t sys_arch_mbox_tryfetch(sys_mbox_t *mbox, void **msg)
{
    mw_err_t stat;
    void *msg_dummy;

    LWIP_ASSERT("mbox != NULL", mbox != NULL);
    LWIP_ASSERT("mbox->mbx != NULL", mbox->mbx != NULL);

    if (!msg) {
        msg = &msg_dummy;
    }

    stat = mw_osal_mq_recv(mbox->mbx, msg, 0U);
    if (stat != MW_OK) {
        *msg = NULL;
        return SYS_MBOX_EMPTY;
    }
    return 0U;
}

void sys_mbox_free(sys_mbox_t *mbox)
{
    LWIP_ASSERT("mbox != NULL", mbox != NULL);
    LWIP_ASSERT("mbox->mbx != NULL", mbox->mbx != NULL);

    mw_osal_mq_destroy(mbox->mbx);
    sys_mbox_set_invalid(mbox);
    SYS_STATS_DEC(mbox.used);
}

sys_thread_t sys_thread_new(const char *name, lwip_thread_fn thread, void *arg, int stacksize, int prio)
{
    mw_thread_t handle = NULL;
    mw_err_t stat;
    sys_thread_t lwip_thread;
    mw_thread_attr_t attr;

    LWIP_ASSERT("invalid stacksize", stacksize > 0);

    attr.name       = name;
    attr.stack_size = (uint32_t)stacksize;
    attr.stack_buf  = NULL;
    attr.priority   = (uint8_t)prio;

    stat = mw_osal_thread_create(&handle, &attr, (mw_thread_fn_t)thread, arg);
    LWIP_ASSERT("task creation failed", stat == MW_OK);
    LWIP_UNUSED_ARG(stat);

    lwip_thread.thread_handle = handle;
    return lwip_thread;
}
