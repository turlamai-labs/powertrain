/**
 * @file test_timesync.c
 * @module Test
 * @brief Unit tests of the synchronized time base.
 * @srs SRS_TimeSync_00001, SRS_TimeSync_00002, SRS_TimeSync_00003, SRS_TimeSync_00004
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */
#include <string.h>

#include "Osal.h"
#include "TimeSync.h"
#include "harness.h"
#include "tests.h"

/** Epoch of the synchronized time in the tests: one second. */
#define TS_EPOCH 1000000000ULL

/** Tolerance for the host scheduler in nanoseconds. */
#define TS_TOLERANCE_NS 50000000ULL

static void timesync_init_body(void)
{
    TimeSync_Type ts;
    TimeSync_Type *nullTs = NULL;
    const TimeSync_ConfigType config = { 10000000U, 1000000U };
    uint64_t now = 0U;
    TimeSync_StatsType stats;

    TEST_ASSERT(TimeSync_Init(&ts, &config) == CORE_E_OK);
    TEST_ASSERT(TimeSync_GetState(&ts) == TIMESYNC_UNSYNC);
    TEST_ASSERT(TimeSync_GetTime(&ts, &now) == CORE_E_STATE_VIOLATION);
    TEST_ASSERT(TimeSync_ToMonotonic(&ts, now, &now) == CORE_E_STATE_VIOLATION);
    TEST_ASSERT(TimeSync_Init(nullTs, &config) == CORE_E_INVALID_ARG);
    TEST_ASSERT(TimeSync_Init(&ts, NULL) == CORE_E_INVALID_ARG);
    TEST_ASSERT(TimeSync_GetState(nullTs) == TIMESYNC_UNSYNC);
    TEST_ASSERT(TimeSync_GetStats(&ts, NULL) == CORE_E_INVALID_ARG);
    TEST_ASSERT(TimeSync_GetStats(&ts, &stats) == CORE_E_OK);
    TEST_ASSERT(stats.syncCount == 0U);
    TEST_ASSERT(TimeSync_MainFunction(&ts) == CORE_E_OK);
    TEST_ASSERT(TimeSync_GetState(&ts) == TIMESYNC_UNSYNC);
}

static void timesync_sync_body(void)
{
    TimeSync_Type ts;
    const TimeSync_ConfigType config = { 0U, 1000000U };
    uint64_t mono = 0U;
    uint64_t global = 0U;
    uint64_t back = 0U;
    TimeSync_StatsType stats;

    (void)TimeSync_Init(&ts, &config);
    TEST_ASSERT(TimeSync_Update(NULL, TS_EPOCH) == CORE_E_INVALID_ARG);
    TEST_ASSERT(TimeSync_Update(&ts, TS_EPOCH) == CORE_E_OK);
    TEST_ASSERT(TimeSync_GetState(&ts) == TIMESYNC_SYNC);

    /* The synchronized time is the epoch plus the elapsed monotonic time. */
    TEST_ASSERT(Osal_ClockGetNs(&mono) == CORE_E_OK);
    TEST_ASSERT(TimeSync_GetTime(&ts, &global) == CORE_E_OK);
    TEST_ASSERT(global >= TS_EPOCH);
    TEST_ASSERT((global - TS_EPOCH) <= (mono + TS_TOLERANCE_NS));

    /* Conversion back lands on the monotonic clock. */
    TEST_ASSERT(TimeSync_GetTime(&ts, &global) == CORE_E_OK);
    TEST_ASSERT(TimeSync_ToMonotonic(&ts, global, &back) == CORE_E_OK);
    TEST_ASSERT(Osal_ClockGetNs(&mono) == CORE_E_OK);
    TEST_ASSERT(back <= mono);
    TEST_ASSERT((mono - back) < TS_TOLERANCE_NS);

    /* An offset change above the threshold is a jump; a small one is not. */
    TEST_ASSERT(TimeSync_GetStats(&ts, &stats) == CORE_E_OK);
    TEST_ASSERT(stats.jumpCount == 0U);
    TEST_ASSERT(TimeSync_Update(&ts, TS_EPOCH + 500000ULL) == CORE_E_OK);
    TEST_ASSERT(TimeSync_GetStats(&ts, &stats) == CORE_E_OK);
    TEST_ASSERT(stats.jumpCount == 0U);
    TEST_ASSERT(TimeSync_Update(&ts, TS_EPOCH + 5000000000ULL) == CORE_E_OK);
    TEST_ASSERT(TimeSync_GetStats(&ts, &stats) == CORE_E_OK);
    TEST_ASSERT(stats.jumpCount == 1U);
    TEST_ASSERT(stats.syncCount == 3U);
}

static void timesync_rate_body(void)
{
    TimeSync_Type ts;
    const TimeSync_ConfigType config = { 0U, 0U };
    uint64_t start = 0U;
    uint64_t global = 0U;
    uint64_t elapsed = 0U;
    int64_t drift = 0;
    TimeSync_StatsType stats;

    (void)TimeSync_Init(&ts, &config);
    TEST_ASSERT(TimeSync_SetRate(&ts, 1000) == CORE_E_OK);
    TEST_ASSERT(TimeSync_SetRate(&ts, (int32_t)TIMESYNC_RATE_MAX_PPB + 1) == CORE_E_OUT_OF_RANGE);
    TEST_ASSERT(TimeSync_SetRate(NULL, 0) == CORE_E_INVALID_ARG);

    /* With 100 ppm the synchronized time runs 2 us fast per 20 ms. */
    (void)TimeSync_SetRate(&ts, 100000);
    (void)TimeSync_Update(&ts, TS_EPOCH);
    (void)Osal_ClockGetNs(&start);
    (void)Osal_SleepMs(20U);
    TEST_ASSERT(TimeSync_GetTime(&ts, &global) == CORE_E_OK);
    TEST_ASSERT(Osal_ClockGetNs(&elapsed) == CORE_E_OK);
    elapsed -= start;
    drift = (int64_t)(global - TS_EPOCH) - (int64_t)elapsed;
    TEST_ASSERT(drift >= 1000LL);
    TEST_ASSERT(drift <= 10000LL);

    /* A rate change keeps the time continuous: the drift folds into the offset. */
    TEST_ASSERT(TimeSync_GetStats(&ts, &stats) == CORE_E_OK);
    TEST_ASSERT(stats.ratePpb == 100000);
    TEST_ASSERT(TimeSync_SetRate(&ts, -100000) == CORE_E_OK);
    TEST_ASSERT(TimeSync_GetStats(&ts, &stats) == CORE_E_OK);
    TEST_ASSERT(stats.ratePpb == -100000);
    TEST_ASSERT(TimeSync_GetTime(&ts, &global) == CORE_E_OK);
    drift = (int64_t)(global - TS_EPOCH) - (int64_t)elapsed;
    TEST_ASSERT(drift >= 0LL);
    TEST_ASSERT(drift <= 100000LL);
}

static void timesync_holdover_body(void)
{
    TimeSync_Type ts;
    const TimeSync_ConfigType config = { 5000000U, 0U };
    TimeSync_StatsType stats;

    (void)TimeSync_Init(&ts, &config);
    (void)TimeSync_Update(&ts, TS_EPOCH);
    TEST_ASSERT(TimeSync_MainFunction(&ts) == CORE_E_OK);
    TEST_ASSERT(TimeSync_GetState(&ts) == TIMESYNC_SYNC);

    /* The time keeps running while no sample arrives, and the model runs free. */
    (void)Osal_SleepMs(10U);
    TEST_ASSERT(TimeSync_MainFunction(&ts) == CORE_E_OK);
    TEST_ASSERT(TimeSync_GetState(&ts) == TIMESYNC_HOLDOVER);
    TEST_ASSERT(TimeSync_MainFunction(&ts) == CORE_E_OK);
    TEST_ASSERT(TimeSync_GetStats(&ts, &stats) == CORE_E_OK);
    TEST_ASSERT(stats.lostCount == 1U);

    /* The next sample returns to SYNC. */
    TEST_ASSERT(TimeSync_Update(&ts, TS_EPOCH) == CORE_E_OK);
    TEST_ASSERT(TimeSync_GetState(&ts) == TIMESYNC_SYNC);
    TEST_ASSERT(TimeSync_MainFunction(NULL) == CORE_E_INVALID_ARG);
}

int test_timesync(void)
{
    int failures = Test_RunSuite("timesync_init", timesync_init_body);
    failures += Test_RunSuite("timesync_sync", timesync_sync_body);
    failures += Test_RunSuite("timesync_rate", timesync_rate_body);
    failures += Test_RunSuite("timesync_holdover", timesync_holdover_body);
    return failures;
}
