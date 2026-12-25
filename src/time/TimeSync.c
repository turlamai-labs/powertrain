/**
 * @file TimeSync.c
 * @module TimeSync
 * @brief Common time base for every process: synchronized time from gPTP.
 * @description
 *   The synchronized time is modeled as the monotonic clock plus an
 *   offset plus the drift a rate correction accumulated since the last
 *   sample. A sample refreshes the offset; a rate change folds the drift
 *   of the past interval into the offset so the time stays continuous.
 *   A missing sample within the holdover timeout moves the state to
 *   holdover; the model keeps running until the next sample.
 * @srs SRS_TimeSync_00001, SRS_TimeSync_00002, SRS_TimeSync_00003, SRS_TimeSync_00004
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */
#include <string.h>

#include "Osal.h"
#include "TimeSync.h"

/** Nanoseconds per second; the rate is given in parts per billion of it. */
#define TIMESYNC_NS_PER_SEC 1000000000LL

/**
 * @brief Returns the drift the rate accumulated over an interval.
 * @param intervalNs Elapsed monotonic nanoseconds, not negative.
 * @param ratePpb Rate in parts per billion.
 * @return Drift in nanoseconds; split so no product exceeds 62 bits.
 */
static int64_t TimeSync_drift(int64_t intervalNs, int32_t ratePpb)
{
    const int64_t seconds = intervalNs / TIMESYNC_NS_PER_SEC;
    const int64_t rest = intervalNs % TIMESYNC_NS_PER_SEC;
    const int64_t rate = (int64_t)ratePpb;

    return (seconds * rate) + ((rest * rate) / TIMESYNC_NS_PER_SEC);
}

/**
 * @brief Reads the monotonic clock in nanoseconds.
 * @param monoNs Receives the time. Must not be NULL.
 * @return CORE_E_OK or the error of Osal.
 */
static Core_ErrorType TimeSync_mono(uint64_t * monoNs)
{
    return Osal_ClockGetNs(monoNs);
}

/**
 * @brief Returns the model of the synchronized time at a monotonic instant.
 * @param timeSync Instance. Must not be NULL.
 * @param monoNs Monotonic instant in nanoseconds.
 * @return Synchronized time in nanoseconds.
 */
static uint64_t TimeSync_model(const TimeSync_Type * timeSync, uint64_t monoNs)
{
    const int64_t interval = (int64_t)(monoNs - timeSync->lastSyncMonoNs);
    const int64_t drift = TimeSync_drift(interval, timeSync->ratePpb);

    return (uint64_t)((int64_t)monoNs + timeSync->offsetNs + drift);
}

Core_ErrorType TimeSync_Init(TimeSync_Type * timeSync, const TimeSync_ConfigType * config)
{
    Core_ErrorType result = CORE_E_OK;

    if ((timeSync == NULL) || (config == NULL))
    {
        result = CORE_E_INVALID_ARG;
    }
    else
    {
        (void)memset(timeSync, 0, sizeof(*timeSync));
        timeSync->config = *config;
        timeSync->state = TIMESYNC_UNSYNC;
    }

    return result;
}

Core_ErrorType TimeSync_Update(TimeSync_Type * timeSync, uint64_t syncTimeNs)
{
    Core_ErrorType result = CORE_E_OK;

    if (timeSync == NULL)
    {
        result = CORE_E_INVALID_ARG;
    }
    else
    {
        uint64_t mono = 0U;
        result = TimeSync_mono(&mono);

        if (result == CORE_E_OK)
        {
            const int64_t offset = (int64_t)syncTimeNs - (int64_t)mono;
            const int64_t change = offset - timeSync->offsetNs;
            const int64_t magnitude = (change < 0) ? -change : change;

            if ((timeSync->state != TIMESYNC_UNSYNC) && (timeSync->config.maxJumpNs != 0U)
                && ((uint64_t)magnitude > timeSync->config.maxJumpNs))
            {
                timeSync->stats.jumpCount++;
            }

            timeSync->offsetNs = offset;
            timeSync->lastSyncMonoNs = mono;
            timeSync->state = TIMESYNC_SYNC;
            timeSync->stats.syncCount++;
            timeSync->stats.offsetNs = offset;
        }
    }

    return result;
}

Core_ErrorType TimeSync_SetRate(TimeSync_Type * timeSync, int32_t ratePpb)
{
    Core_ErrorType result = CORE_E_OK;

    if (timeSync == NULL)
    {
        result = CORE_E_INVALID_ARG;
    }
    else
    {
        const int64_t magnitude = ((int64_t)ratePpb < 0) ? -((int64_t)ratePpb) : (int64_t)ratePpb;

        if (magnitude > (int64_t)TIMESYNC_RATE_MAX_PPB)
        {
            result = CORE_E_OUT_OF_RANGE;
        }
        else
        {
            uint64_t mono = 0U;
            result = TimeSync_mono(&mono);

            if (result == CORE_E_OK)
            {
                /* Fold the drift of the past interval so the time stays continuous. */
                if (timeSync->state != TIMESYNC_UNSYNC)
                {
                    const int64_t interval = (int64_t)(mono - timeSync->lastSyncMonoNs);
                    timeSync->offsetNs += TimeSync_drift(interval, timeSync->ratePpb);
                    timeSync->lastSyncMonoNs = mono;
                }

                timeSync->ratePpb = ratePpb;
                timeSync->stats.ratePpb = ratePpb;
            }
        }
    }

    return result;
}

Core_ErrorType TimeSync_GetTime(const TimeSync_Type * timeSync, uint64_t * syncTimeNs)
{
    Core_ErrorType result = CORE_E_OK;

    if ((timeSync == NULL) || (syncTimeNs == NULL))
    {
        result = CORE_E_INVALID_ARG;
    }
    else if (timeSync->state == TIMESYNC_UNSYNC)
    {
        result = CORE_E_STATE_VIOLATION;
    }
    else
    {
        uint64_t mono = 0U;
        result = TimeSync_mono(&mono);

        if (result == CORE_E_OK)
        {
            *syncTimeNs = TimeSync_model(timeSync, mono);
        }
    }

    return result;
}

Core_ErrorType TimeSync_ToMonotonic(const TimeSync_Type * timeSync, uint64_t syncTimeNs, uint64_t * monoNs)
{
    Core_ErrorType result = CORE_E_OK;

    if ((timeSync == NULL) || (monoNs == NULL))
    {
        result = CORE_E_INVALID_ARG;
    }
    else if (timeSync->state == TIMESYNC_UNSYNC)
    {
        result = CORE_E_STATE_VIOLATION;
    }
    else
    {
        /* Invert the model: remove the offset, then the drift of the interval
         * the answer lies in. The rate is small, so one step is exact enough. */
        const int64_t target = (int64_t)syncTimeNs;
        const int64_t base = target - timeSync->offsetNs;
        const int64_t interval = base - (int64_t)timeSync->lastSyncMonoNs;
        const int64_t answer = base - TimeSync_drift(interval, timeSync->ratePpb);

        if (answer < 0)
        {
            *monoNs = 0U;
        }
        else
        {
            *monoNs = (uint64_t)answer;
        }
    }

    return result;
}

TimeSync_StateType TimeSync_GetState(const TimeSync_Type * timeSync)
{
    return (timeSync == NULL) ? TIMESYNC_UNSYNC : timeSync->state;
}

Core_ErrorType TimeSync_GetStats(const TimeSync_Type * timeSync, TimeSync_StatsType * stats)
{
    Core_ErrorType result = CORE_E_OK;

    if ((timeSync == NULL) || (stats == NULL))
    {
        result = CORE_E_INVALID_ARG;
    }
    else
    {
        *stats = timeSync->stats;
    }

    return result;
}

Core_ErrorType TimeSync_MainFunction(TimeSync_Type * timeSync)
{
    Core_ErrorType result = CORE_E_OK;

    if (timeSync == NULL)
    {
        result = CORE_E_INVALID_ARG;
    }
    else if ((timeSync->state == TIMESYNC_SYNC) && (timeSync->config.holdoverTimeoutNs != 0U))
    {
        uint64_t mono = 0U;
        result = TimeSync_mono(&mono);

        if ((result == CORE_E_OK) && ((mono - timeSync->lastSyncMonoNs) > timeSync->config.holdoverTimeoutNs))
        {
            timeSync->state = TIMESYNC_HOLDOVER;
            timeSync->stats.lostCount++;
        }
    }

    return result;
}
