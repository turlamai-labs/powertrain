/**
 * @file test_osal.c
 * @module Test
 * @brief Unit tests of the operating system abstraction.
 * @srs SRS_Osal_00002, SRS_Osal_00003, SRS_Osal_00004, SRS_Osal_00005
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */
#include <stdint.h>

#include "Core_Error.h"
#include "Osal.h"
#include "harness.h"
#include "tests.h"

#define OSAL_TEST_INCREMENTS 1000U
#define OSAL_TEST_SLEEP_MS 20U

/* Data shared between the test thread and the main thread. */
typedef struct
{
    Osal_MutexType *mutex;
    Osal_ConditionType *condition;
    uint32_t counter;
} Osal_TestSharedType;

/**
 * @brief Increments the shared counter under the mutex.
 * @param argument Pointer to the shared data.
 */
static void osal_incrementThread(void *argument)
{
    Osal_TestSharedType *shared = (Osal_TestSharedType *)argument;
    uint32_t index;

    for (index = 0U; index < OSAL_TEST_INCREMENTS; index++)
    {
        (void)Osal_MutexLock(shared->mutex);
        shared->counter++;
        (void)Osal_MutexUnlock(shared->mutex);
    }
}

/**
 * @brief Waits until the counter is set, then marks the wait as done.
 * @param argument Pointer to the shared data.
 */
static void osal_waitThread(void *argument)
{
    Osal_TestSharedType *shared = (Osal_TestSharedType *)argument;

    (void)Osal_MutexLock(shared->mutex);
    while (shared->counter == 0U)
    {
        (void)Osal_ConditionWait(shared->condition, shared->mutex);
    }
    shared->counter = 2U;
    (void)Osal_MutexUnlock(shared->mutex);
}

static void osal_mutex_body(void)
{
    Osal_MutexType mutex;
    Osal_MutexType *nullMutex = NULL;

    TEST_ASSERT(Osal_MutexCreate(&mutex) == CORE_E_OK);
    TEST_ASSERT(Osal_MutexLock(&mutex) == CORE_E_OK);
    TEST_ASSERT(Osal_MutexUnlock(&mutex) == CORE_E_OK);
    TEST_ASSERT(Osal_MutexDestroy(&mutex) == CORE_E_OK);
    TEST_ASSERT(Osal_MutexCreate(nullMutex) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Osal_MutexLock(nullMutex) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Osal_MutexTryLock(nullMutex) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Osal_MutexUnlock(nullMutex) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Osal_MutexDestroy(nullMutex) == CORE_E_INVALID_ARG);
}

static void osal_thread_body(void)
{
    Osal_MutexType mutex;
    Osal_ThreadType thread;
    Osal_TestSharedType shared;
    uint32_t index;

    TEST_ASSERT(Osal_MutexCreate(&mutex) == CORE_E_OK);
    shared.mutex = &mutex;
    shared.condition = NULL;
    shared.counter = 0U;

    TEST_ASSERT(Osal_ThreadCreate(&thread, osal_incrementThread, &shared, "counter") == CORE_E_OK);

    for (index = 0U; index < OSAL_TEST_INCREMENTS; index++)
    {
        (void)Osal_MutexLock(&mutex);
        shared.counter++;
        (void)Osal_MutexUnlock(&mutex);
    }

    TEST_ASSERT(Osal_ThreadJoin(&thread) == CORE_E_OK);
    TEST_ASSERT(shared.counter == (2U * OSAL_TEST_INCREMENTS));
    TEST_ASSERT(Osal_MutexDestroy(&mutex) == CORE_E_OK);

    TEST_ASSERT(Osal_ThreadCreate(NULL, osal_incrementThread, &shared, "counter") == CORE_E_INVALID_ARG);
    TEST_ASSERT(Osal_ThreadCreate(&thread, NULL, &shared, "counter") == CORE_E_INVALID_ARG);
    TEST_ASSERT(Osal_ThreadCreate(&thread, osal_incrementThread, &shared, NULL) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Osal_ThreadJoin(NULL) == CORE_E_INVALID_ARG);
}

static void osal_condition_body(void)
{
    Osal_MutexType mutex;
    Osal_ConditionType condition;
    Osal_ThreadType thread;
    Osal_TestSharedType shared;

    TEST_ASSERT(Osal_MutexCreate(&mutex) == CORE_E_OK);
    TEST_ASSERT(Osal_ConditionCreate(&condition) == CORE_E_OK);
    shared.mutex = &mutex;
    shared.condition = &condition;
    shared.counter = 0U;

    TEST_ASSERT(Osal_ThreadCreate(&thread, osal_waitThread, &shared, "waiter") == CORE_E_OK);

    (void)Osal_SleepMs(OSAL_TEST_SLEEP_MS);
    (void)Osal_MutexLock(&mutex);
    shared.counter = 1U;
    (void)Osal_MutexUnlock(&mutex);
    TEST_ASSERT(Osal_ConditionSignal(&condition) == CORE_E_OK);

    TEST_ASSERT(Osal_ThreadJoin(&thread) == CORE_E_OK);
    TEST_ASSERT(shared.counter == 2U);

    TEST_ASSERT(Osal_ConditionBroadcast(&condition) == CORE_E_OK);
    TEST_ASSERT(Osal_ConditionDestroy(&condition) == CORE_E_OK);
    TEST_ASSERT(Osal_MutexDestroy(&mutex) == CORE_E_OK);

    TEST_ASSERT(Osal_ConditionWait(NULL, &mutex) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Osal_ConditionWait(&condition, NULL) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Osal_ConditionSignal(NULL) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Osal_ConditionBroadcast(NULL) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Osal_ConditionDestroy(NULL) == CORE_E_INVALID_ARG);
}

static void osal_clock_body(void)
{
    uint64_t before = 0U;
    uint64_t after = 0U;
    uint64_t *nullClock = NULL;

    TEST_ASSERT(Osal_ClockGetMs(&before) == CORE_E_OK);
    TEST_ASSERT(Osal_SleepMs(OSAL_TEST_SLEEP_MS) == CORE_E_OK);
    TEST_ASSERT(Osal_ClockGetMs(&after) == CORE_E_OK);
    TEST_ASSERT((after - before) >= (uint64_t)OSAL_TEST_SLEEP_MS);
    TEST_ASSERT(Osal_ClockGetMs(nullClock) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Osal_SleepMs(0U) == CORE_E_OK);

    /* Nanosecond clock and absolute wait: a passed target returns at once. */
    TEST_ASSERT(Osal_ClockGetNs(&before) == CORE_E_OK);
    TEST_ASSERT(Osal_SleepUntilNs(before + 2000000ULL) == CORE_E_OK);
    TEST_ASSERT(Osal_ClockGetNs(&after) == CORE_E_OK);
    TEST_ASSERT((after - before) >= 2000000ULL);
    TEST_ASSERT(Osal_SleepUntilNs(after - 1ULL) == CORE_E_OK);
    TEST_ASSERT(Osal_ClockGetNs(NULL) == CORE_E_INVALID_ARG);
}

int test_osal(void)
{
    int failures = Test_RunSuite("osal_mutex", osal_mutex_body);
    failures += Test_RunSuite("osal_thread", osal_thread_body);
    failures += Test_RunSuite("osal_condition", osal_condition_body);
    failures += Test_RunSuite("osal_clock", osal_clock_body);

    return failures;
}
