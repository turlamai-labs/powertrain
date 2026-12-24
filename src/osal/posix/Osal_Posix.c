/**
 * @file Osal_Posix.c
 * @module Osal
 * @brief POSIX implementation of the operating system abstraction.
 * @description
 *   Threads, mutexes, condition variables and the monotonic clock on their
 *   POSIX counterparts. Mutexes and condition variables are created with
 *   default attributes, so no object is shared between processes; the
 *   inter-process communication of the stack uses its own shared memory
 *   objects. A sleep is restarted after a signal until the time elapsed.
 * @srs SRS_Osal_00002, SRS_Osal_00003, SRS_Osal_00004, SRS_Osal_00005
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). All rights reserved.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */
#include <errno.h>
#include <time.h>

#include "Core_Error.h"
#include "Osal.h"

/* Milliseconds per second and nanoseconds per millisecond. */
#define OSAL_MS_PER_SEC 1000U
#define OSAL_NS_PER_MS 1000000L

/**
 * @brief Copies a thread name into the fixed buffer of a control block.
 * @param destination Buffer of OSAL_THREAD_NAME_LENGTH characters, not NULL.
 * @param source Name to copy, not NULL.
 */
static void Osal_copyName(char * destination, const char * source)
{
    size_t index;

    for (index = 0U; (index < (OSAL_THREAD_NAME_LENGTH - 1U)) && (source[index] != '\0'); index++)
    {
        destination[index] = source[index];
    }

    destination[index] = '\0';
}

/**
 * @brief Thread entry of the OS: runs the entry stored in the control block.
 * @param argument Pointer to the Osal_ThreadType the thread was started for.
 * @return Always NULL.
 */
static void * Osal_threadEntry(void * argument)
{
    Osal_ThreadType *thread = (Osal_ThreadType *)argument;

    thread->entry(thread->argument);

    return NULL;
}

Core_ErrorType Osal_ThreadCreate(Osal_ThreadType *thread,
                                 void (*entry)(void *argument),
                                 void *argument,
                                 const char *name)
{
    Core_ErrorType result = CORE_E_OK;

    if ((thread == NULL) || (entry == NULL) || (name == NULL))
    {
        result = CORE_E_INVALID_ARG;
    }
    else
    {
        thread->entry = entry;
        thread->argument = argument;
        Osal_copyName(thread->name, name);

        if (pthread_create(&thread->handle, NULL, Osal_threadEntry, thread) != 0)
        {
            result = CORE_E_RESOURCE_UNAVAILABLE;
        }
        else
        {
#if !defined(__APPLE__)
            (void)pthread_setname_np(thread->handle, thread->name);
#endif
        }
    }

    return result;
}

Core_ErrorType Osal_ThreadJoin(Osal_ThreadType *thread)
{
    Core_ErrorType result = CORE_E_OK;

    if (thread == NULL)
    {
        result = CORE_E_INVALID_ARG;
    }
    else if (pthread_join(thread->handle, NULL) != 0)
    {
        result = CORE_E_NOT_OK;
    }
    else
    {
        /* Nothing to release: the control block belongs to the caller. */
    }

    return result;
}

Core_ErrorType Osal_MutexCreate(Osal_MutexType *mutex)
{
    Core_ErrorType result = CORE_E_OK;

    if (mutex == NULL)
    {
        result = CORE_E_INVALID_ARG;
    }
    else if (pthread_mutex_init(&mutex->handle, NULL) != 0)
    {
        result = CORE_E_RESOURCE_UNAVAILABLE;
    }
    else
    {
        /* Mutex created in the unlocked state. */
    }

    return result;
}

Core_ErrorType Osal_MutexLock(Osal_MutexType *mutex)
{
    Core_ErrorType result = CORE_E_OK;

    if (mutex == NULL)
    {
        result = CORE_E_INVALID_ARG;
    }
    else if (pthread_mutex_lock(&mutex->handle) != 0)
    {
        result = CORE_E_NOT_OK;
    }

    return result;
}

Core_ErrorType Osal_MutexTryLock(Osal_MutexType *mutex)
{
    Core_ErrorType result = CORE_E_OK;

    if (mutex == NULL)
    {
        result = CORE_E_INVALID_ARG;
    }
    else
    {
        int osResult = pthread_mutex_trylock(&mutex->handle);
        if (osResult == EBUSY)
        {
            result = CORE_E_BUSY;
        }
        else if (osResult != 0)
        {
            result = CORE_E_NOT_OK;
        }
    }

    return result;
}

Core_ErrorType Osal_MutexUnlock(Osal_MutexType *mutex)
{
    Core_ErrorType result = CORE_E_OK;

    if (mutex == NULL)
    {
        result = CORE_E_INVALID_ARG;
    }
    else if (pthread_mutex_unlock(&mutex->handle) != 0)
    {
        result = CORE_E_NOT_OK;
    }

    return result;
}

Core_ErrorType Osal_MutexDestroy(Osal_MutexType *mutex)
{
    Core_ErrorType result = CORE_E_OK;

    if (mutex == NULL)
    {
        result = CORE_E_INVALID_ARG;
    }
    else if (pthread_mutex_destroy(&mutex->handle) != 0)
    {
        result = CORE_E_NOT_OK;
    }

    return result;
}

Core_ErrorType Osal_ConditionCreate(Osal_ConditionType *condition)
{
    Core_ErrorType result = CORE_E_OK;

    if (condition == NULL)
    {
        result = CORE_E_INVALID_ARG;
    }
    else if (pthread_cond_init(&condition->handle, NULL) != 0)
    {
        result = CORE_E_RESOURCE_UNAVAILABLE;
    }

    return result;
}

Core_ErrorType Osal_ConditionWait(Osal_ConditionType *condition, Osal_MutexType *mutex)
{
    Core_ErrorType result = CORE_E_OK;

    if ((condition == NULL) || (mutex == NULL))
    {
        result = CORE_E_INVALID_ARG;
    }
    else
    {
        int osResult = pthread_cond_wait(&condition->handle, &mutex->handle);
        if (osResult != 0)
        {
            result = CORE_E_NOT_OK;
        }
    }

    return result;
}

Core_ErrorType Osal_ConditionSignal(Osal_ConditionType *condition)
{
    Core_ErrorType result = CORE_E_OK;

    if (condition == NULL)
    {
        result = CORE_E_INVALID_ARG;
    }
    else if (pthread_cond_signal(&condition->handle) != 0)
    {
        result = CORE_E_NOT_OK;
    }

    return result;
}

Core_ErrorType Osal_ConditionBroadcast(Osal_ConditionType *condition)
{
    Core_ErrorType result = CORE_E_OK;

    if (condition == NULL)
    {
        result = CORE_E_INVALID_ARG;
    }
    else if (pthread_cond_broadcast(&condition->handle) != 0)
    {
        result = CORE_E_NOT_OK;
    }

    return result;
}

Core_ErrorType Osal_ConditionDestroy(Osal_ConditionType *condition)
{
    Core_ErrorType result = CORE_E_OK;

    if (condition == NULL)
    {
        result = CORE_E_INVALID_ARG;
    }
    else if (pthread_cond_destroy(&condition->handle) != 0)
    {
        result = CORE_E_NOT_OK;
    }

    return result;
}

Core_ErrorType Osal_ClockGetMs(uint64_t *nowMs)
{
    Core_ErrorType result = CORE_E_OK;

    if (nowMs == NULL)
    {
        result = CORE_E_INVALID_ARG;
    }
    else
    {
        struct timespec now;
        if (clock_gettime(CLOCK_MONOTONIC, &now) != 0)
        {
            result = CORE_E_NOT_OK;
        }
        else
        {
            *nowMs = ((uint64_t)now.tv_sec * (uint64_t)OSAL_MS_PER_SEC)
                     + ((uint64_t)now.tv_nsec / (uint64_t)OSAL_NS_PER_MS);
        }
    }

    return result;
}

Core_ErrorType Osal_SleepMs(uint32_t durationMs)
{
    struct timespec remaining;
    remaining.tv_sec = (time_t)(durationMs / OSAL_MS_PER_SEC);
    remaining.tv_nsec = (long)((durationMs % OSAL_MS_PER_SEC) * (uint32_t)OSAL_NS_PER_MS);

    /* nanosleep reports EINTR when a signal arrived and writes back the
     * remaining time, so the sleep continues until the time elapsed. */
    while ((nanosleep(&remaining, &remaining) == -1) && (errno == EINTR))
    {
        /* Keep sleeping. */
    }

    return CORE_E_OK;
}
