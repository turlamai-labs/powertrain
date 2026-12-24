/**
 * @file Osal.h
 * @module Osal
 * @brief Operating system abstraction: threads, mutexes, condition variables, time.
 * @description
 *   The stack runs on POSIX systems (Linux, QNX) today and on RTOS-based SoCs
 *   (FreeRTOS on Cortex-R) tomorrow. Every module of the stack only uses the
 *   primitives declared here, so porting to a new OS means writing one file
 *   under src/osal/<os>/ without touching a module.
 *
 *   All objects are statically allocated: the caller owns the storage and the
 *   stack never calls malloc. A thread control block is created once and joined
 *   once; the stack never detaches a thread, so shutdown is deterministic.
 * @srs SRS_Osal_00001
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). All rights reserved.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */
#ifndef OSAL_H
#define OSAL_H

#include <stdint.h>

#include "Core_Error.h"
#include "Osal_Types.h"

/**
 * @brief Creates a thread and starts it immediately.
 * @param[out] thread Thread control block, owned by the caller. Must not be NULL.
 * @param[in] entry Thread function. Must not be NULL. It returns when the
 *            thread ends; the return value carries no information.
 * @param[in] argument Argument passed to entry. May be NULL.
 * @param[in] name Name of the thread for the OS and logs. Must not be NULL;
 *            at most OSAL_THREAD_NAME_LENGTH - 1 characters.
 * @return CORE_E_OK: thread started. CORE_E_INVALID_ARG: a pointer is NULL.
 *         CORE_E_RESOURCE_UNAVAILABLE: the OS refused the thread.
 * @pre The caller owns the storage of thread and keeps it alive until
 *      Osal_ThreadJoin returned.
 * @post thread is joinable exactly once.
 * @reentrant Reentrant
 * @isr Not callable from interrupt context
 * @serviceId 0x01
 * @srs SRS_Osal_00002
 */
Core_ErrorType Osal_ThreadCreate(Osal_ThreadType *thread,
                                 void (*entry)(void *argument),
                                 void *argument,
                                 const char *name);

/**
 * @brief Waits until a thread ended and releases its resources.
 * @param[in] thread Thread created by Osal_ThreadCreate. Must not be NULL.
 * @return CORE_E_OK: thread ended. CORE_E_INVALID_ARG: NULL pointer.
 *         CORE_E_NOT_OK: the OS could not join the thread.
 * @pre thread was created once and was not joined before.
 * @post thread storage can be reused for a new thread.
 * @reentrant Not reentrant (joins one thread)
 * @isr Not callable from interrupt context
 * @serviceId 0x02
 * @srs SRS_Osal_00002
 */
Core_ErrorType Osal_ThreadJoin(Osal_ThreadType *thread);

/**
 * @brief Creates a mutex in the unlocked state.
 * @param[out] mutex Mutex object owned by the caller. Must not be NULL.
 * @return CORE_E_OK, or CORE_E_INVALID_ARG for a NULL pointer,
 *         CORE_E_RESOURCE_UNAVAILABLE when the OS refused the mutex.
 * @post The mutex is unlocked.
 * @reentrant Not reentrant (creates one object)
 * @isr Not callable from interrupt context
 * @serviceId 0x03
 * @srs SRS_Osal_00003
 */
Core_ErrorType Osal_MutexCreate(Osal_MutexType *mutex);

/**
 * @brief Locks a mutex, blocking until it is available.
 * @param[in] mutex Created mutex. Must not be NULL.
 * @return CORE_E_OK, or CORE_E_INVALID_ARG for a NULL pointer.
 * @pre The calling thread does not hold mutex.
 * @post The calling thread holds mutex.
 * @reentrant Not reentrant (one mutex)
 * @isr Not callable from interrupt context
 * @serviceId 0x04
 * @srs SRS_Osal_00003
 */
Core_ErrorType Osal_MutexLock(Osal_MutexType *mutex);

/**
 * @brief Locks a mutex only if it is free.
 * @param[in] mutex Created mutex. Must not be NULL.
 * @return CORE_E_OK: locked. CORE_E_BUSY: held by another thread.
 *         CORE_E_INVALID_ARG: NULL pointer.
 * @post On CORE_E_OK the calling thread holds mutex.
 * @reentrant Not reentrant (one mutex)
 * @isr Not callable from interrupt context
 * @serviceId 0x05
 * @srs SRS_Osal_00003
 */
Core_ErrorType Osal_MutexTryLock(Osal_MutexType *mutex);

/**
 * @brief Unlocks a mutex held by the calling thread.
 * @param[in] mutex Created mutex held by the caller. Must not be NULL.
 * @return CORE_E_OK, or CORE_E_INVALID_ARG for a NULL pointer.
 * @pre The calling thread holds mutex.
 * @post mutex is released.
 * @reentrant Not reentrant (one mutex)
 * @isr Not callable from interrupt context
 * @serviceId 0x06
 * @srs SRS_Osal_00003
 */
Core_ErrorType Osal_MutexUnlock(Osal_MutexType *mutex);

/**
 * @brief Destroys a mutex nobody holds.
 * @param[in] mutex Created mutex. Must not be NULL.
 * @return CORE_E_OK, or CORE_E_INVALID_ARG for a NULL pointer.
 * @pre No thread holds mutex.
 * @post mutex storage can be reused.
 * @reentrant Not reentrant (one object)
 * @isr Not callable from interrupt context
 * @serviceId 0x07
 * @srs SRS_Osal_00003
 */
Core_ErrorType Osal_MutexDestroy(Osal_MutexType *mutex);

/**
 * @brief Creates a condition variable.
 * @param[out] condition Condition object owned by the caller. Must not be NULL.
 * @return CORE_E_OK, or CORE_E_INVALID_ARG for a NULL pointer,
 *         CORE_E_RESOURCE_UNAVAILABLE when the OS refused the object.
 * @reentrant Not reentrant (creates one object)
 * @isr Not callable from interrupt context
 * @serviceId 0x08
 * @srs SRS_Osal_00004
 */
Core_ErrorType Osal_ConditionCreate(Osal_ConditionType *condition);

/**
 * @brief Waits on a condition variable and releases the mutex while waiting.
 * @param[in] condition Created condition variable. Must not be NULL.
 * @param[in] mutex Mutex held by the calling thread. Must not be NULL.
 * @return CORE_E_OK: woken up. CORE_E_INVALID_ARG: NULL pointer.
 *         CORE_E_NOT_OK: the OS reported a failure.
 * @pre The calling thread holds mutex.
 * @post The calling thread holds mutex again. The predicate has to be
 *       checked again by the caller; spurious wake-ups are possible.
 * @reentrant Reentrant per condition
 * @isr Not callable from interrupt context
 * @serviceId 0x09
 * @srs SRS_Osal_00004
 */
Core_ErrorType Osal_ConditionWait(Osal_ConditionType *condition, Osal_MutexType *mutex);

/**
 * @brief Wakes up one thread waiting on a condition variable.
 * @param[in] condition Created condition variable. Must not be NULL.
 * @return CORE_E_OK, or CORE_E_INVALID_ARG for a NULL pointer.
 * @reentrant Reentrant per condition
 * @isr Not callable from interrupt context
 * @serviceId 0x10
 * @srs SRS_Osal_00004
 */
Core_ErrorType Osal_ConditionSignal(Osal_ConditionType *condition);

/**
 * @brief Wakes up every thread waiting on a condition variable.
 * @param[in] condition Created condition variable. Must not be NULL.
 * @return CORE_E_OK, or CORE_E_INVALID_ARG for a NULL pointer.
 * @reentrant Reentrant per condition
 * @isr Not callable from interrupt context
 * @serviceId 0x11
 * @srs SRS_Osal_00004
 */
Core_ErrorType Osal_ConditionBroadcast(Osal_ConditionType *condition);

/**
 * @brief Destroys a condition variable no thread waits on.
 * @param[in] condition Created condition variable. Must not be NULL.
 * @return CORE_E_OK, or CORE_E_INVALID_ARG for a NULL pointer.
 * @pre No thread waits on condition.
 * @reentrant Not reentrant (one object)
 * @isr Not callable from interrupt context
 * @serviceId 0x12
 * @srs SRS_Osal_00004
 */
Core_ErrorType Osal_ConditionDestroy(Osal_ConditionType *condition);

/**
 * @brief Reads the monotonic clock.
 * @param[out] nowMs Milliseconds since an unspecified fixed point. Must not
 *            be NULL. The clock never goes backwards.
 * @return CORE_E_OK, or CORE_E_INVALID_ARG for a NULL pointer.
 * @reentrant Reentrant
 * @isr Not callable from interrupt context
 * @serviceId 0x13
 * @srs SRS_Osal_00005
 */
Core_ErrorType Osal_ClockGetMs(uint64_t *nowMs);

/**
 * @brief Sleeps for at least the given time.
 * @param[in] durationMs Sleep time in milliseconds, 0 to 0xFFFFFFFF.
 * @return CORE_E_OK. A sleep is never interrupted by a signal.
 * @reentrant Reentrant
 * @isr Not callable from interrupt context
 * @serviceId 0x14
 * @srs SRS_Osal_00005
 */
Core_ErrorType Osal_SleepMs(uint32_t durationMs);

#endif /* OSAL_H */
