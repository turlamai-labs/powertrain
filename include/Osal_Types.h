/**
 * @file Osal_Types.h
 * @module Osal
 * @brief Object types of the operating system abstraction.
 * @description
 *   The objects are plain structs so that callers can allocate them
 *   statically. Their content depends on the selected OS port, which is why
 *   this header selects the port's type definitions and nothing else of the
 *   OS leaks into the stack. The size of the objects is part of the ABI of
 *   a powertrain release.
 * @srs SRS_Osal_00001
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */
#ifndef OSAL_TYPES_H
#define OSAL_TYPES_H

/* Length of a thread name including the terminating character. */
#define OSAL_THREAD_NAME_LENGTH 16U

#if defined(POWERTRAIN_OSAL_POSIX)
#include <pthread.h>
#include <time.h>

/** Thread control block: the OS handle and the entry the thread runs. */
typedef struct
{
    pthread_t handle;
    char name[OSAL_THREAD_NAME_LENGTH];
    void (*entry)(void *argument);
    void *argument;
} Osal_ThreadType;

/** Mutex object. */
typedef struct
{
    pthread_mutex_t handle;
} Osal_MutexType;

/** Condition variable object. */
typedef struct
{
    pthread_cond_t handle;
} Osal_ConditionType;

/** Shared memory mapping. */
typedef struct
{
    void *address;
    uint32_t size;
} Osal_SharedMemoryType;

#else
#error "No OSAL port selected: define POWERTRAIN_OSAL_POSIX."
#endif

#endif /* OSAL_TYPES_H */
