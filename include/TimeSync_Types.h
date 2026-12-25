/**
 * @file TimeSync_Types.h
 * @module TimeSync
 * @brief Types of the synchronized time base.
 * @description
 *   The module keeps one linear model of the global time: the global
 *   time equals the monotonic clock plus an offset plus the drift the
 *   rate correction accumulated since the last synchronization. Every
 *   synchronization sample (a gPTP follow-up, a StbM callback of a
 *   co-processor or a backend time) refreshes the offset; the rate in
 *   parts per billion corrects the local oscillator between samples.
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */
#ifndef TIMESYNC_TYPES_H
#define TIMESYNC_TYPES_H

#include <stdint.h>

#include "TimeSync_Cfg.h"

/** Synchronization state of the time base. */
typedef enum
{
    TIMESYNC_UNSYNC = 0, /* No sample yet; the global time is unknown. */
    TIMESYNC_SYNC = 1, /* Samples arrive within the holdover timeout. */
    TIMESYNC_HOLDOVER = 2 /* No sample within the timeout; the model runs free. */
} TimeSync_StateType;

/** Configuration of one instance. */
typedef struct
{
    uint64_t holdoverTimeoutNs; /* Without a sample for this long the state becomes HOLDOVER. */
    uint64_t maxJumpNs; /* An offset change above this is counted as a jump. */
} TimeSync_ConfigType;

/** Counters and the last model for the backend and for diagnostics. */
typedef struct
{
    uint32_t syncCount; /* Samples accepted. */
    uint32_t lostCount; /* Transitions into holdover. */
    uint32_t jumpCount; /* Offset changes above maxJumpNs. */
    int64_t offsetNs; /* Offset of the last sample: global minus monotonic. */
    int32_t ratePpb; /* Current rate correction in parts per billion. */
} TimeSync_StatsType;

/** Instance of the time base. */
typedef struct
{
    TimeSync_ConfigType config;
    int64_t offsetNs;
    int32_t ratePpb;
    uint64_t lastSyncMonoNs;
    TimeSync_StateType state;
    TimeSync_StatsType stats;
} TimeSync_Type;

#endif /* TIMESYNC_TYPES_H */
