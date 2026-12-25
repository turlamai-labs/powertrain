/**
 * @file Sched.c
 * @module Sched
 * @brief Deterministic scheduling: a static schedule table executed on absolute time.
 * @description
 *   The executor walks the table of one hyper-period: every entry is
 *   an absolute time on the monotonic clock, so the wait never drifts.
 *   The task runs to completion; lateness against the offset and the
 *   duration against the WCET are measured and reported to the monitor.
 *   Nothing is skipped: a late activation runs at once and the following
 *   ones follow. A new anchor from the global time applies at the next
 *   hyper-period.
 * @srs SRS_Sched_00001, SRS_Sched_00002, SRS_Sched_00003, SRS_Sched_00004, SRS_Sched_00005
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */
#include <string.h>

#include "Osal.h"
#include "Sched.h"

/**
 * @brief Returns the monotonic time in nanoseconds.
 * @param monoNs Receives the time. Must not be NULL.
 * @return CORE_E_OK or the error of Osal.
 */
static Core_ErrorType Sched_mono(uint64_t * monoNs)
{
    return Osal_ClockGetNs(monoNs);
}

/**
 * @brief Validates the table of the configuration.
 * @param config Configuration to check. Must not be NULL.
 * @return CORE_E_OK or the error of the check.
 */
static Core_ErrorType Sched_checkTable(const Sched_ConfigType * config)
{
    Core_ErrorType result = CORE_E_OK;
    uint32_t index = 0U;

    if ((config->table == NULL) || (config->tableCount == 0U) || (config->hyperPeriodNs == 0U))
    {
        result = CORE_E_INVALID_ARG;
    }
    else if (config->tableCount > SCHED_ENTRY_MAX)
    {
        result = CORE_E_OUT_OF_RANGE;
    }

    while ((result == CORE_E_OK) && (index < config->tableCount))
    {
        const Sched_EntryType * entry = &config->table[index];

        if (index > 0U)
        {
            if (entry->offsetNs <= config->table[index - 1U].offsetNs)
            {
                result = CORE_E_NOT_ALLOWED;
            }
        }

        if ((result == CORE_E_OK) && ((uint64_t)entry->offsetNs >= config->hyperPeriodNs))
        {
            result = CORE_E_INVALID_ARG;
        }

        if ((result == CORE_E_OK) && ((uint32_t)entry->taskId >= config->taskCount))
        {
            result = CORE_E_OUT_OF_RANGE;
        }

        index++;
    }

    return result;
}

/**
 * @brief Validates the tasks of the configuration.
 * @param config Configuration to check. Must not be NULL.
 * @return CORE_E_OK or the error of the check.
 */
static Core_ErrorType Sched_checkTasks(const Sched_ConfigType * config)
{
    Core_ErrorType result = CORE_E_OK;
    uint32_t index = 0U;

    if ((config->tasks == NULL) || (config->taskCount == 0U))
    {
        result = CORE_E_INVALID_ARG;
    }
    else if (config->taskCount > SCHED_TASK_MAX)
    {
        result = CORE_E_OUT_OF_RANGE;
    }

    while ((result == CORE_E_OK) && (index < config->taskCount))
    {
        if (config->tasks[index].run == NULL)
        {
            result = CORE_E_INVALID_ARG;
        }

        index++;
    }

    return result;
}

/**
 * @brief Reports and counts a late activation.
 * @param sched Instance. Must not be NULL.
 * @param taskId Task of the entry.
 * @param latenessNs Delay behind the table offset.
 */
static void Sched_reportLate(Sched_Type * sched, uint16_t taskId, uint64_t latenessNs)
{
    Sched_TaskStatsType * stats = &sched->taskStats[taskId];

    if (latenessNs > stats->maxLatenessNs)
    {
        stats->maxLatenessNs = latenessNs;
    }

    if (latenessNs > sched->stats.maxLatenessNs)
    {
        sched->stats.maxLatenessNs = latenessNs;
    }

    if (latenessNs > sched->config.latenessLimitNs)
    {
        stats->lateCount++;
        sched->stats.lateCount++;

        if (sched->config.monitor.late != NULL)
        {
            sched->config.monitor.late(taskId, latenessNs, sched->config.monitor.context);
        }
    }
}

/**
 * @brief Reports and counts an overrun of the WCET.
 * @param sched Instance. Must not be NULL.
 * @param taskId Task of the entry.
 * @param wcetNs Worst-case execution time of the entry; zero disables the check.
 * @param durationNs Measured duration.
 */
static void Sched_reportRun(Sched_Type * sched, uint16_t taskId, uint32_t wcetNs, uint64_t durationNs)
{
    Sched_TaskStatsType * stats = &sched->taskStats[taskId];

    stats->activations++;

    if (durationNs > stats->maxDurationNs)
    {
        stats->maxDurationNs = durationNs;
    }

    if ((wcetNs != 0U) && (durationNs > (uint64_t)wcetNs))
    {
        stats->overruns++;
        sched->stats.overruns++;

        if (sched->config.monitor.overrun != NULL)
        {
            sched->config.monitor.overrun(taskId, durationNs, sched->config.monitor.context);
        }
    }
}

Core_ErrorType Sched_Init(Sched_Type * sched, const Sched_ConfigType * config)
{
    Core_ErrorType result = CORE_E_OK;

    if ((sched == NULL) || (config == NULL))
    {
        result = CORE_E_INVALID_ARG;
    }
    else
    {
        result = Sched_checkTasks(config);

        if (result == CORE_E_OK)
        {
            result = Sched_checkTable(config);
        }

        if (result == CORE_E_OK)
        {
            (void)memset(sched, 0, sizeof(*sched));
            sched->config = *config;
            sched->state = SCHED_STOPPED;
        }
    }

    return result;
}

Core_ErrorType Sched_Start(Sched_Type * sched, uint64_t anchorMonoNs)
{
    Core_ErrorType result = CORE_E_OK;

    if (sched == NULL)
    {
        result = CORE_E_INVALID_ARG;
    }
    else
    {
        sched->anchorMonoNs = anchorMonoNs;
        sched->nextEntry = 0U;
        sched->state = SCHED_RUNNING;
    }

    return result;
}

Core_ErrorType Sched_Stop(Sched_Type * sched)
{
    Core_ErrorType result = CORE_E_OK;

    if (sched == NULL)
    {
        result = CORE_E_INVALID_ARG;
    }
    else
    {
        sched->state = SCHED_STOPPED;
    }

    return result;
}

Core_ErrorType Sched_RunOnce(Sched_Type * sched)
{
    Core_ErrorType result = CORE_E_OK;

    if (sched == NULL)
    {
        result = CORE_E_INVALID_ARG;
    }
    else if (sched->state != SCHED_RUNNING)
    {
        result = CORE_E_NOT_ALLOWED;
    }
    else
    {
        const Sched_EntryType * entry = &sched->config.table[sched->nextEntry];
        const uint64_t target = sched->anchorMonoNs + (uint64_t)entry->offsetNs;
        uint64_t now = 0U;

        /* Absolute wait: a late entry runs at once, the clock never drifts. */
        result = Osal_SleepUntilNs(target);

        if (result == CORE_E_OK)
        {
            result = Sched_mono(&now);
        }

        if (result == CORE_E_OK)
        {
            const uint64_t start = now;
            const uint64_t lateness = (now > target) ? (now - target) : 0U;

            if (sched->nextEntry == 0U)
            {
                sched->stats.hyperPeriods++;
            }

            if (lateness > 0U)
            {
                Sched_reportLate(sched, entry->taskId, lateness);
            }

            sched->config.tasks[entry->taskId].run(sched->config.tasks[entry->taskId].context);

            result = Sched_mono(&now);

            if (result == CORE_E_OK)
            {
                Sched_reportRun(sched, entry->taskId, entry->wcetNs, now - start);
            }
        }

        if (result == CORE_E_OK)
        {
            sched->nextEntry++;

            if (sched->nextEntry >= sched->config.tableCount)
            {
                sched->nextEntry = 0U;

                /* A corrected anchor from the global time applies at the hyper-period. */
                if (sched->pendingAnchor != 0U)
                {
                    sched->anchorMonoNs = sched->pendingAnchorMonoNs;
                    sched->pendingAnchor = 0U;
                }
                else
                {
                    sched->anchorMonoNs += sched->config.hyperPeriodNs;
                }
            }
        }
    }

    return result;
}

Core_ErrorType Sched_Run(Sched_Type * sched)
{
    Core_ErrorType result = CORE_E_OK;

    if (sched == NULL)
    {
        result = CORE_E_INVALID_ARG;
    }
    else
    {
        while ((result == CORE_E_OK) && (sched->state == SCHED_RUNNING))
        {
            result = Sched_RunOnce(sched);
        }

        if (result == CORE_E_NOT_ALLOWED)
        {
            result = CORE_E_OK;
        }
    }

    return result;
}

Core_ErrorType Sched_ReAnchor(Sched_Type * sched, uint64_t anchorMonoNs)
{
    Core_ErrorType result = CORE_E_OK;

    if (sched == NULL)
    {
        result = CORE_E_INVALID_ARG;
    }
    else if (sched->state != SCHED_RUNNING)
    {
        result = CORE_E_NOT_ALLOWED;
    }
    else if (sched->nextEntry == 0U)
    {
        /* The next activation opens a hyper-period: the new anchor applies now. */
        sched->anchorMonoNs = anchorMonoNs;
    }
    else
    {
        sched->pendingAnchorMonoNs = anchorMonoNs;
        sched->pendingAnchor = 1U;
    }

    return result;
}

Sched_StateType Sched_GetState(const Sched_Type * sched)
{
    return (sched == NULL) ? SCHED_STOPPED : sched->state;
}

Core_ErrorType Sched_GetTaskStats(const Sched_Type * sched, uint16_t taskId, Sched_TaskStatsType * stats)
{
    Core_ErrorType result = CORE_E_OK;

    if ((sched == NULL) || (stats == NULL))
    {
        result = CORE_E_INVALID_ARG;
    }
    else if ((uint32_t)taskId >= sched->config.taskCount)
    {
        result = CORE_E_NOT_FOUND;
    }
    else
    {
        *stats = sched->taskStats[taskId];
    }

    return result;
}

Core_ErrorType Sched_GetStats(const Sched_Type * sched, Sched_StatsType * stats)
{
    Core_ErrorType result = CORE_E_OK;

    if ((sched == NULL) || (stats == NULL))
    {
        result = CORE_E_INVALID_ARG;
    }
    else
    {
        *stats = sched->stats;
    }

    return result;
}
