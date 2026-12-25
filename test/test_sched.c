/**
 * @file test_sched.c
 * @module Test
 * @brief Unit tests of the time-triggered schedule executor.
 * @srs SRS_Sched_00001, SRS_Sched_00002, SRS_Sched_00003, SRS_Sched_00004, SRS_Sched_00005
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */
#include <string.h>

#include "Osal.h"
#include "Sched.h"
#include "harness.h"
#include "tests.h"

/** Length of the hyper-period in the tests: twenty milliseconds. */
#define SCHED_TEST_PERIOD 20000000ULL

/** Step between two entries: two milliseconds. */
#define SCHED_TEST_STEP 2000000ULL

/** Tolerance of the host scheduler in nanoseconds. */
#define SCHED_TEST_TOLERANCE 50000000ULL

/** Order the tasks ran in, filled by the task callbacks. */
static uint8_t schedOrder[SCHED_ENTRY_MAX];
static uint32_t schedOrderCount;
static uint16_t schedLateTask;
static uint64_t schedLateNs;
static uint32_t schedLateCalls;
static uint16_t schedOverrunTask;
static uint32_t schedOverrunCalls;

/**
 * @brief Records one activation of a task in the order.
 * @param context Task number as a pointer.
 */
static void schedRecord(void * context)
{
    schedOrder[schedOrderCount] = (uint8_t)((uintptr_t)context & 0xFFU);
    schedOrderCount++;
}

/**
 * @brief Receives a late report.
 * @param taskId Task of the entry.
 * @param latenessNs Delay behind the table offset.
 * @param context Ignored.
 */
/**
 * @brief Sleeps a millisecond and records the activation.
 * @param context Task number as a pointer.
 */
static void schedRecordSlow(void * context)
{
    (void)Osal_SleepMs(1U);
    schedRecord(context);
}

static void schedOnLate(uint16_t taskId, uint64_t latenessNs, void * context)
{
    (void)context;
    schedLateTask = taskId;
    schedLateNs = latenessNs;
    schedLateCalls++;
}

/**
 * @brief Receives an overrun report.
 * @param taskId Task of the entry.
 * @param durationNs Measured duration.
 * @param context Ignored.
 */
static void schedOnOverrun(uint16_t taskId, uint64_t durationNs, void * context)
{
    (void)durationNs;
    (void)context;
    schedOverrunTask = taskId;
    schedOverrunCalls++;
}

/**
 * @brief Builds the table of the tests.
 * @param table Receives three entries: task 0, 1, 2 at 0, 2 ms, 4 ms.
 * @param wcetNs WCET of the entries.
 */
static void schedBuildTable(Sched_EntryType * table, uint32_t wcetNs)
{
    table[0].offsetNs = 0U;
    table[0].taskId = 0U;
    table[0].wcetNs = wcetNs;
    table[1].offsetNs = (uint32_t)SCHED_TEST_STEP;
    table[1].taskId = 1U;
    table[1].wcetNs = wcetNs;
    table[2].offsetNs = (uint32_t)(5U * SCHED_TEST_STEP);
    table[2].taskId = 2U;
    table[2].wcetNs = wcetNs;
}

static void sched_init_body(void)
{
    Sched_Type sched;
    Sched_Type *nullSched = NULL;
    Sched_ConfigType config;
    Sched_EntryType table[SCHED_ENTRY_MAX];
    Sched_TaskType tasks[3] = { { schedRecord, NULL }, { schedRecord, NULL }, { NULL, NULL } };
    Sched_TaskStatsType taskStats;

    (void)memset(&config, 0, sizeof(config));
    schedBuildTable(table, 0U);
    config.table = table;
    config.tableCount = 3U;
    config.hyperPeriodNs = SCHED_TEST_PERIOD;
    config.tasks = tasks;
    config.taskCount = 3U;
    config.monitor.late = schedOnLate;
    config.monitor.overrun = schedOnOverrun;

    TEST_ASSERT(Sched_Init(&sched, &config) == CORE_E_INVALID_ARG);
    tasks[2].run = schedRecord;
    TEST_ASSERT(Sched_Init(nullSched, &config) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Sched_Init(&sched, NULL) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Sched_Init(&sched, &config) == CORE_E_OK);
    TEST_ASSERT(Sched_GetState(&sched) == SCHED_STOPPED);
    TEST_ASSERT(Sched_GetState(nullSched) == SCHED_STOPPED);
    TEST_ASSERT(Sched_RunOnce(&sched) == CORE_E_NOT_ALLOWED);
    TEST_ASSERT(Sched_Run(&sched) == CORE_E_OK);

    /* Offsets must be strictly increasing and inside the hyper-period. */
    table[2].offsetNs = table[1].offsetNs;
    TEST_ASSERT(Sched_Init(&sched, &config) == CORE_E_NOT_ALLOWED);
    table[2].offsetNs = (uint32_t)SCHED_TEST_PERIOD;
    TEST_ASSERT(Sched_Init(&sched, &config) == CORE_E_INVALID_ARG);
    schedBuildTable(table, 0U);
    table[1].taskId = 3U;
    TEST_ASSERT(Sched_Init(&sched, &config) == CORE_E_OUT_OF_RANGE);
    schedBuildTable(table, 0U);
    config.hyperPeriodNs = 0U;
    TEST_ASSERT(Sched_Init(&sched, &config) == CORE_E_INVALID_ARG);
    config.hyperPeriodNs = SCHED_TEST_PERIOD;
    config.tableCount = SCHED_ENTRY_MAX + 1U;
    TEST_ASSERT(Sched_Init(&sched, &config) == CORE_E_OUT_OF_RANGE);
    config.tableCount = 3U;
    config.taskCount = 0U;
    TEST_ASSERT(Sched_Init(&sched, &config) == CORE_E_INVALID_ARG);
    config.taskCount = 3U;
    TEST_ASSERT(Sched_Init(&sched, &config) == CORE_E_OK);
    TEST_ASSERT(Sched_GetTaskStats(&sched, 3U, &taskStats) == CORE_E_NOT_FOUND);
    TEST_ASSERT(Sched_GetTaskStats(&sched, 0U, NULL) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Sched_GetStats(&sched, NULL) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Sched_Stop(NULL) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Sched_Start(NULL, 0U) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Sched_ReAnchor(&sched, 0U) == CORE_E_NOT_ALLOWED);
}

static void sched_run_body(void)
{
    Sched_Type sched;
    Sched_ConfigType config;
    Sched_EntryType table[SCHED_ENTRY_MAX];
    Sched_TaskType tasks[3] = { { schedRecord, (void *)0U }, { schedRecord, (void *)1U }, { schedRecord, (void *)2U } };
    Sched_TaskStatsType taskStats;
    Sched_StatsType stats;
    uint64_t anchor = 0U;
    uint32_t index;

    (void)memset(&config, 0, sizeof(config));
    schedBuildTable(table, 0U);
    config.table = table;
    config.tableCount = 3U;
    config.hyperPeriodNs = SCHED_TEST_PERIOD;
    config.tasks = tasks;
    config.taskCount = 3U;
    config.latenessLimitNs = SCHED_TEST_TOLERANCE;
    TEST_ASSERT(Sched_Init(&sched, &config) == CORE_E_OK);

    /* Two hyper-periods anchored at now: the order repeats and nothing is late. */
    (void)Osal_ClockGetNs(&anchor);
    TEST_ASSERT(Sched_Start(&sched, anchor) == CORE_E_OK);
    TEST_ASSERT(Sched_GetState(&sched) == SCHED_RUNNING);
    schedOrderCount = 0U;
    schedLateCalls = 0U;
    for (index = 0U; index < 6U; index++)
    {
        TEST_ASSERT(Sched_RunOnce(&sched) == CORE_E_OK);
    }

    TEST_ASSERT(schedOrderCount == 6U);
    for (index = 0U; index < 6U; index++)
    {
        TEST_ASSERT(schedOrder[index] == (uint8_t)(index % 3U));
    }

    TEST_ASSERT(Sched_GetStats(&sched, &stats) == CORE_E_OK);
    TEST_ASSERT(stats.hyperPeriods == 2U);
    TEST_ASSERT(stats.lateCount == 0U);
    TEST_ASSERT(stats.maxLatenessNs < SCHED_TEST_TOLERANCE);
    TEST_ASSERT(Sched_GetTaskStats(&sched, 1U, &taskStats) == CORE_E_OK);
    TEST_ASSERT(taskStats.activations == 2U);
    TEST_ASSERT(taskStats.maxLatenessNs < SCHED_TEST_TOLERANCE);
    TEST_ASSERT(taskStats.maxDurationNs < SCHED_TEST_TOLERANCE);

    /* Stopping inside a task ends the loop after the activation. */
    TEST_ASSERT(Sched_Stop(&sched) == CORE_E_OK);
    TEST_ASSERT(Sched_RunOnce(&sched) == CORE_E_NOT_ALLOWED);
    TEST_ASSERT(Sched_Run(&sched) == CORE_E_OK);
    TEST_ASSERT(Sched_Run(NULL) == CORE_E_INVALID_ARG);
}

static void sched_late_body(void)
{
    Sched_Type sched;
    Sched_ConfigType config;
    Sched_EntryType table[SCHED_ENTRY_MAX];
    Sched_TaskType tasks[3] = { { schedRecordSlow, (void *)0U }, { schedRecordSlow, (void *)1U }, { schedRecordSlow, (void *)2U } };
    Sched_TaskStatsType taskStats;
    Sched_StatsType stats;
    uint64_t anchor = 0U;
    uint64_t now = 0U;

    (void)memset(&config, 0, sizeof(config));
    schedBuildTable(table, 100000U); /* 100 us: every run of a slow task is an overrun. */
    config.table = table;
    config.tableCount = 3U;
    config.hyperPeriodNs = SCHED_TEST_PERIOD;
    config.tasks = tasks;
    config.taskCount = 3U;
    config.latenessLimitNs = 500000U;
    config.monitor.late = schedOnLate;
    config.monitor.overrun = schedOnOverrun;
    TEST_ASSERT(Sched_Init(&sched, &config) == CORE_E_OK);

    /* An anchor 3 ms in the past: the first two entries run at once and are
     * reported late in table order. The host may also wake late for the third
     * entry, so only the order and the minimum are asserted. */
    (void)Osal_ClockGetNs(&now);
    anchor = now - 3000000ULL;
    schedOrderCount = 0U;
    schedLateCalls = 0U;
    schedOverrunCalls = 0U;
    TEST_ASSERT(Sched_Start(&sched, anchor) == CORE_E_OK);
    TEST_ASSERT(Sched_RunOnce(&sched) == CORE_E_OK);
    TEST_ASSERT(schedLateCalls == 1U);
    TEST_ASSERT(schedLateTask == 0U);
    TEST_ASSERT(schedLateNs >= 2900000ULL);
    TEST_ASSERT(Sched_RunOnce(&sched) == CORE_E_OK);
    TEST_ASSERT(schedLateCalls == 2U);
    TEST_ASSERT(schedLateTask == 1U);
    TEST_ASSERT(Sched_RunOnce(&sched) == CORE_E_OK);
    TEST_ASSERT(schedOrderCount == 3U);

    TEST_ASSERT(Sched_GetStats(&sched, &stats) == CORE_E_OK);
    TEST_ASSERT(stats.lateCount >= 2U);
    TEST_ASSERT(stats.overruns == 3U);
    TEST_ASSERT(Sched_GetTaskStats(&sched, 0U, &taskStats) == CORE_E_OK);
    TEST_ASSERT(taskStats.activations == 1U);
    TEST_ASSERT(taskStats.lateCount == 1U);
    TEST_ASSERT(taskStats.overruns == 1U);
    TEST_ASSERT(taskStats.maxLatenessNs >= 2900000ULL);
    TEST_ASSERT(schedOverrunCalls == 3U);
}

static void sched_reanchor_body(void)
{
    Sched_Type sched;
    Sched_ConfigType config;
    Sched_EntryType table[SCHED_ENTRY_MAX];
    Sched_TaskType tasks[3] = { { schedRecord, (void *)0U }, { schedRecord, (void *)1U }, { schedRecord, (void *)2U } };
    Sched_StatsType stats;
    uint64_t anchor = 0U;
    uint64_t next = 0U;

    (void)memset(&config, 0, sizeof(config));
    schedBuildTable(table, 0U);
    config.table = table;
    config.tableCount = 3U;
    config.hyperPeriodNs = SCHED_TEST_PERIOD;
    config.tasks = tasks;
    config.taskCount = 3U;
    TEST_ASSERT(Sched_Init(&sched, &config) == CORE_E_OK);

    /* A new anchor in the middle of a hyper-period applies at its end. */
    (void)Osal_ClockGetNs(&anchor);
    TEST_ASSERT(Sched_Start(&sched, anchor) == CORE_E_OK);
    TEST_ASSERT(Sched_RunOnce(&sched) == CORE_E_OK);
    next = anchor + (2U * SCHED_TEST_PERIOD);
    TEST_ASSERT(Sched_ReAnchor(&sched, next) == CORE_E_OK);
    TEST_ASSERT(Sched_RunOnce(&sched) == CORE_E_OK);
    TEST_ASSERT(Sched_RunOnce(&sched) == CORE_E_OK);
    TEST_ASSERT(sched.anchorMonoNs == next);

    /* A new anchor before the first entry applies at once. */
    next = anchor + (3U * SCHED_TEST_PERIOD);
    TEST_ASSERT(Sched_ReAnchor(&sched, next) == CORE_E_OK);
    TEST_ASSERT(sched.anchorMonoNs == next);
    TEST_ASSERT(Sched_ReAnchor(NULL, next) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Sched_GetStats(&sched, &stats) == CORE_E_OK);
    TEST_ASSERT(stats.hyperPeriods == 1U);
}

int test_sched(void)
{
    int failures = Test_RunSuite("sched_init", sched_init_body);
    failures += Test_RunSuite("sched_run", sched_run_body);
    failures += Test_RunSuite("sched_late", sched_late_body);
    failures += Test_RunSuite("sched_reanchor", sched_reanchor_body);
    return failures;
}
