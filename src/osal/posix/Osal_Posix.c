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
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */
#include <errno.h>
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include "Core_Error.h"
#include "Osal.h"

/* Milliseconds per second and nanoseconds per millisecond. */
#define OSAL_MS_PER_SEC 1000U
#define OSAL_NS_PER_MS 1000000L
#define OSAL_NS_PER_SEC 1000000000ULL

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

/**
 * @brief Converts a timespec to nanoseconds.
 * @param now Time to convert. Must not be NULL.
 * @return Nanoseconds.
 */
static uint64_t osal_nanoseconds(const struct timespec *now)
{
    return ((uint64_t)now->tv_sec * OSAL_NS_PER_SEC) + (uint64_t)now->tv_nsec;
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

Core_ErrorType Osal_ClockGetNs(uint64_t *nowNs)
{
    Core_ErrorType result = CORE_E_OK;

    if (nowNs == NULL)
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
            *nowNs = osal_nanoseconds(&now);
        }
    }

    return result;
}

Core_ErrorType Osal_SleepUntilNs(uint64_t targetNs)
{
    struct timespec target;
    Core_ErrorType result = CORE_E_OK;

    if (clock_gettime(CLOCK_MONOTONIC, &target) != 0)
    {
        result = CORE_E_NOT_OK;
    }
    else
    {
        /* Sleep the remaining time and re-read the clock: a late wake-up, a
         * signal or an early return all converge on the absolute target. */
        while (osal_nanoseconds(&target) < targetNs)
        {
            const uint64_t remaining = targetNs - osal_nanoseconds(&target);

            target.tv_sec = (time_t)(remaining / OSAL_NS_PER_SEC);
            target.tv_nsec = (long)(remaining % OSAL_NS_PER_SEC);
            (void)nanosleep(&target, &target);
            (void)clock_gettime(CLOCK_MONOTONIC, &target);
        }
    }

    return result;
}

/* Shared memory and atomics. POSIX shared memory is a file in /dev/shm;
 * the region is created with the requested size when it does not exist. */

uint32_t Osal_AtomicLoad(const volatile uint32_t *value)
{
    return __atomic_load_n(value, __ATOMIC_ACQUIRE);
}

void Osal_AtomicStore(volatile uint32_t *value, uint32_t content)
{
    __atomic_store_n(value, content, __ATOMIC_RELEASE);
}

Core_ErrorType Osal_SharedMemoryOpen(Osal_SharedMemoryType *memory, const char *name, uint32_t size, uint8_t create)
{
    Core_ErrorType result = CORE_E_OK;
    int descriptor = -1;
    int flags = O_RDWR;

    if ((memory == NULL) || (name == NULL) || (size == 0U))
    {
        result = CORE_E_INVALID_ARG;
    }
    else if (create != 0U)
    {
        flags |= O_CREAT;
    }

    if (result == CORE_E_OK)
    {
        descriptor = shm_open(name, flags, 0600);
        if (descriptor < 0)
        {
            result = (errno == ENOENT) ? CORE_E_NOT_FOUND : CORE_E_RESOURCE_UNAVAILABLE;
        }
    }

    if (result == CORE_E_OK)
    {
        struct stat status;
        if ((fstat(descriptor, &status) == 0) && ((uint32_t)status.st_size < size))
        {
            if (ftruncate(descriptor, (off_t)size) != 0)
            {
                result = CORE_E_RESOURCE_UNAVAILABLE;
            }
        }
        else if (fstat(descriptor, &status) != 0)
        {
            result = CORE_E_RESOURCE_UNAVAILABLE;
        }
    }

    if (result == CORE_E_OK)
    {
        void *address = mmap(NULL, (size_t)size, PROT_READ | PROT_WRITE, MAP_SHARED, descriptor, 0);
        if (address == MAP_FAILED)
        {
            result = CORE_E_RESOURCE_UNAVAILABLE;
        }
        else
        {
            memory->address = address;
            memory->size = size;
        }
    }

    if (descriptor >= 0)
    {
        (void)close(descriptor);
    }

    return result;
}

Core_ErrorType Osal_SharedMemoryClose(Osal_SharedMemoryType *memory)
{
    Core_ErrorType result = CORE_E_OK;

    if (memory == NULL)
    {
        result = CORE_E_INVALID_ARG;
    }
    else if (munmap(memory->address, (size_t)memory->size) != 0)
    {
        result = CORE_E_NOT_OK;
    }
    else
    {
        memory->address = NULL;
        memory->size = 0U;
    }

    return result;
}

Core_ErrorType Osal_SharedMemoryUnlink(const char *name)
{
    Core_ErrorType result = CORE_E_OK;

    if (name == NULL)
    {
        result = CORE_E_INVALID_ARG;
    }
    else if (shm_unlink(name) != 0)
    {
        result = (errno == ENOENT) ? CORE_E_NOT_FOUND : CORE_E_NOT_OK;
    }

    return result;
}
