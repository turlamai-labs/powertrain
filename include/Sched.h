/**
 * @file Sched.h
 * @module Sched
 * @brief Deterministic scheduling: a static schedule table executed on absolute time.
 * @description
 *   The configuration tool turns the design (tasks, periods that divide
 *   the hyper-period, WCET) into a table of activations sorted by offset.
 *   At run time the executor walks the table: it waits with the monotonic
 *   clock until the absolute time of the entry, runs the task to
 *   completion and starts the table again at the next hyper-period. The
 *   start of a hyper-period is anchored to the global time, so every
 *   controller runs the same table at the same instant. Lateness and WCET
 *   overrun are measured and reported; the schedule itself is never
 *   changed at run time. The scheduling policy of the operating system
 *   (priority, memory locking, core affinity) belongs to the project port.
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */
#ifndef SCHED_H
#define SCHED_H

#include "Core_Error.h"
#include "Sched_Types.h"

/**
 * @brief Validates the table and the tasks and leaves the executor stopped.
 * @param[out] sched Instance. Must not be NULL.
 * @param[in] config Table, hyper-period, tasks and monitor. Must not be NULL.
 * @return CORE_E_OK, CORE_E_INVALID_ARG for a NULL pointer, a hyper-period
 *         of zero, a task without a callback or an entry offset beyond the
 *         hyper-period, CORE_E_OUT_OF_RANGE for too many entries or tasks
 *         or an entry that names no task, CORE_E_NOT_ALLOWED for offsets
 *         that are not strictly increasing.
 * @serviceId 0x120
 * @reentrant FALSE
 * @isr FALSE
 * @srs SRS_Sched_00001
 */
Core_ErrorType Sched_Init(Sched_Type * sched, const Sched_ConfigType * config);

/**
 * @brief Starts the table at an absolute time.
 * @description The anchor is the monotonic time of the first hyper-period
 *              start. The project derives it from the global time: take
 *              the next multiple of the hyper-period (plus the phase of the
 *              schedule) in the synchronized time of TimeSync and convert
 *              it with TimeSync_ToMonotonic. An anchor in the past starts
 *              at once and the first activations are late.
 * @param[in] sched Instance. Must not be NULL.
 * @param[in] anchorMonoNs Monotonic time of the first hyper-period start.
 * @return CORE_E_OK, CORE_E_INVALID_ARG for a NULL pointer.
 * @serviceId 0x121
 * @reentrant FALSE
 * @isr FALSE
 * @srs SRS_Sched_00002
 */
Core_ErrorType Sched_Start(Sched_Type * sched, uint64_t anchorMonoNs);

/**
 * @brief Stops the executor after the current activation.
 * @param[in] sched Instance. Must not be NULL.
 * @return CORE_E_OK, CORE_E_INVALID_ARG for a NULL pointer.
 * @serviceId 0x122
 * @reentrant TRUE
 * @isr FALSE
 * @srs SRS_Sched_00002
 */
Core_ErrorType Sched_Stop(Sched_Type * sched);

/**
 * @brief Executes the next entry of the table.
 * @description Blocks until the absolute time of the entry, runs the
 *              task to completion and measures lateness and duration.
 *              Lateness above the configured limit and a duration above
 *              the WCET are reported to the monitor and counted. A late
 *              activation is executed, never skipped.
 * @param[in] sched Instance. Must not be NULL.
 * @return CORE_E_OK, CORE_E_INVALID_ARG for a NULL pointer,
 *         CORE_E_NOT_ALLOWED while stopped, CORE_E_NOT_OK when the
 *         monotonic clock cannot be read.
 * @serviceId 0x123
 * @reentrant FALSE
 * @isr FALSE
 * @srs SRS_Sched_00003
 */
Core_ErrorType Sched_RunOnce(Sched_Type * sched);

/**
 * @brief Executes the table until the executor is stopped.
 * @description Runs Sched_RunOnce in a loop. A stop from a task ends the
 *              loop after the current activation.
 * @param[in] sched Instance. Must not be NULL.
 * @return The first error other than CORE_E_NOT_ALLOWED, or CORE_E_OK
 *         when stopped.
 * @serviceId 0x124
 * @reentrant FALSE
 * @isr FALSE
 * @srs SRS_Sched_00003
 */
Core_ErrorType Sched_Run(Sched_Type * sched);

/**
 * @brief Moves the anchor to a new hyper-period start.
 * @description Called when the global time base was corrected by more
 *              than the tolerance of the schedule: the current
 *              hyper-period completes, then the table restarts at the new
 *              anchor. An anchor in the past restarts at once.
 * @param[in] sched Instance. Must not be NULL.
 * @param[in] anchorMonoNs Monotonic time of the next hyper-period start.
 * @return CORE_E_OK, CORE_E_INVALID_ARG for a NULL pointer,
 *         CORE_E_NOT_ALLOWED while stopped.
 * @serviceId 0x125
 * @reentrant FALSE
 * @isr FALSE
 * @srs SRS_Sched_00004
 */
Core_ErrorType Sched_ReAnchor(Sched_Type * sched, uint64_t anchorMonoNs);

/**
 * @brief Reads the state of the executor.
 * @param[in] sched Instance. Must not be NULL.
 * @return The state; SCHED_STOPPED for a NULL pointer.
 * @serviceId 0x126
 * @reentrant TRUE
 * @isr TRUE
 * @srs SRS_Sched_00005
 */
Sched_StateType Sched_GetState(const Sched_Type * sched);

/**
 * @brief Reads the measurements of one task.
 * @param[in] sched Instance. Must not be NULL.
 * @param[in] taskId Index into the task array.
 * @param[out] stats Measurements. Must not be NULL.
 * @return CORE_E_OK, CORE_E_INVALID_ARG for a NULL pointer,
 *         CORE_E_NOT_FOUND for an unknown task.
 * @serviceId 0x127
 * @reentrant FALSE
 * @isr FALSE
 * @srs SRS_Sched_00005
 */
Core_ErrorType Sched_GetTaskStats(const Sched_Type * sched, uint16_t taskId, Sched_TaskStatsType * stats);

/**
 * @brief Reads the measurements of the executor.
 * @param[in] sched Instance. Must not be NULL.
 * @param[out] stats Measurements. Must not be NULL.
 * @return CORE_E_OK, CORE_E_INVALID_ARG for a NULL pointer.
 * @serviceId 0x128
 * @reentrant FALSE
 * @isr FALSE
 * @srs SRS_Sched_00005
 */
Core_ErrorType Sched_GetStats(const Sched_Type * sched, Sched_StatsType * stats);

#endif /* SCHED_H */
