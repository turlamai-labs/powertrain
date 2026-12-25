/**
 * @file TimeSync.h
 * @module TimeSync
 * @brief Common time base for every process: synchronized time from gPTP.
 * @description
 *   The monotonic clock of Osal never jumps, so it drives deadlines; the
 *   synchronized time drives time stamps and the start of hyper-periods.
 *   TimeSync keeps both in one linear model: the synchronized time is the
 *   monotonic time plus an offset, corrected by a rate in parts per billion
 *   that the time source (linuxptp, a gPTP stack on the switch, a co-processor)
 *   reports with every sample. Samples come in through TimeSync_Update; when
 *   none arrives within the holdover timeout the model keeps running in
 *   holdover and the project can decide what to trust.
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */
#ifndef TIMESYNC_H
#define TIMESYNC_H

#include "Core_Error.h"
#include "TimeSync_Types.h"

/**
 * @brief Initializes the time base in the unsynchronized state.
 * @param[out] timeSync Instance. Must not be NULL.
 * @param[in] config Holdover timeout and jump threshold. Zero disables both.
 * @return CORE_E_OK, CORE_E_INVALID_ARG for a NULL pointer.
 * @serviceId 0x100
 * @reentrant FALSE
 * @isr FALSE
 * @srs SRS_TimeSync_00001
 */
Core_ErrorType TimeSync_Init(TimeSync_Type * timeSync, const TimeSync_ConfigType * config);

/**
 * @brief Feeds one sample of the synchronized time, taken now.
 * @description The caller reads the time of the source and calls this at
 *              once. A change of the offset above the configured jump
 *              threshold is counted and leaves the time base working.
 * @param[in] timeSync Instance. Must not be NULL.
 * @param[in] syncTimeNs Synchronized time in nanoseconds since its epoch.
 * @return CORE_E_OK, CORE_E_INVALID_ARG, CORE_E_NOT_OK when the monotonic
 *         clock cannot be read.
 * @serviceId 0x101
 * @reentrant FALSE
 * @isr FALSE
 * @srs SRS_TimeSync_00002
 */
Core_ErrorType TimeSync_Update(TimeSync_Type * timeSync, uint64_t syncTimeNs);

/**
 * @brief Sets the rate correction of the local oscillator.
 * @description The time source reports the frequency error of the local
 *              clock in parts per billion. The correction already
 *              accumulated since the last sample is folded into the
 *              offset, so the synchronized time stays continuous.
 * @param[in] timeSync Instance. Must not be NULL.
 * @param[in] ratePpb Rate in parts per billion, at most TIMESYNC_RATE_MAX_PPB
 *            in magnitude.
 * @return CORE_E_OK, CORE_E_INVALID_ARG, CORE_E_OUT_OF_RANGE.
 * @serviceId 0x102
 * @reentrant FALSE
 * @isr FALSE
 * @srs SRS_TimeSync_00002
 */
Core_ErrorType TimeSync_SetRate(TimeSync_Type * timeSync, int32_t ratePpb);

/**
 * @brief Reads the synchronized time.
 * @param[in] timeSync Instance. Must not be NULL.
 * @param[out] syncTimeNs Synchronized time in nanoseconds. Must not be NULL.
 * @return CORE_E_OK, CORE_E_INVALID_ARG, CORE_E_STATE_VIOLATION while
 *         unsynchronized, CORE_E_NOT_OK when the clock cannot be read.
 * @serviceId 0x103
 * @reentrant TRUE
 * @isr FALSE
 * @srs SRS_TimeSync_00003
 */
Core_ErrorType TimeSync_GetTime(const TimeSync_Type * timeSync, uint64_t * syncTimeNs);

/**
 * @brief Converts a deadline of the synchronized time to the monotonic clock.
 * @description The result feeds Osal_SleepUntilNs, so a scheduler anchored to
 *              the global time waits on the clock that never jumps. A time
 *              before the current monotonic time is returned as is; the
 *              caller decides whether the deadline is already lost.
 * @param[in] timeSync Instance. Must not be NULL.
 * @param[in] syncTimeNs Deadline in nanoseconds of the synchronized time.
 * @param[out] monoNs The same instant on the monotonic clock. Must not be NULL.
 * @return CORE_E_OK, CORE_E_INVALID_ARG, CORE_E_STATE_VIOLATION while
 *         unsynchronized, CORE_E_NOT_OK when the clock cannot be read.
 * @serviceId 0x104
 * @reentrant TRUE
 * @isr FALSE
 * @srs SRS_TimeSync_00003
 */
Core_ErrorType TimeSync_ToMonotonic(const TimeSync_Type * timeSync, uint64_t syncTimeNs, uint64_t * monoNs);

/**
 * @brief Reads the synchronization state.
 * @param[in] timeSync Instance. Must not be NULL.
 * @return The state; TIMESYNC_UNSYNC for a NULL pointer.
 * @serviceId 0x105
 * @reentrant TRUE
 * @isr TRUE
 * @srs SRS_TimeSync_00004
 */
TimeSync_StateType TimeSync_GetState(const TimeSync_Type * timeSync);

/**
 * @brief Reads counters and the current model.
 * @param[in] timeSync Instance. Must not be NULL.
 * @param[out] stats Counters and model. Must not be NULL.
 * @return CORE_E_OK, CORE_E_INVALID_ARG for a NULL pointer.
 * @serviceId 0x106
 * @reentrant FALSE
 * @isr FALSE
 * @srs SRS_TimeSync_00004
 */
Core_ErrorType TimeSync_GetStats(const TimeSync_Type * timeSync, TimeSync_StatsType * stats);

/**
 * @brief Watches the holdover timeout.
 * @description Call it periodically. When no sample arrived within the
 *              holdover timeout the state becomes HOLDOVER once and the
 *              lost counter increases; the next sample returns to SYNC.
 * @param[in] timeSync Instance. Must not be NULL.
 * @return CORE_E_OK, CORE_E_INVALID_ARG, CORE_E_NOT_OK when the clock
 *         cannot be read.
 * @serviceId 0x107
 * @reentrant FALSE
 * @isr FALSE
 * @srs SRS_TimeSync_00004
 */
Core_ErrorType TimeSync_MainFunction(TimeSync_Type * timeSync);

#endif /* TIMESYNC_H */
