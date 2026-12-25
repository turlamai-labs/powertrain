/**
 * @file Phm_Types.h
 * @module Phm
 * @brief Types of the process health monitoring.
 * @description
 *   Every supervised entity (a process or a function group) reports
 *   checkpoints. Alive supervision expects a checkpoint within its
 *   timeout, deadline supervision measures the time between a start and
 *   an end checkpoint, and logical supervision checks the order of the
 *   checkpoints against the allowed transitions. A violation moves the
 *   entity to FAILED and calls the reaction once; the project maps the
 *   reaction to Exec (restart the process, switch the function group).
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */
#ifndef PHM_TYPES_H
#define PHM_TYPES_H

#include <stddef.h>
#include <stdint.h>

#include "Phm_Cfg.h"

/** Why an entity failed. */
typedef enum
{
    PHM_FAILURE_ALIVE_TIMEOUT = 0, /* A checkpoint did not arrive within its timeout. */
    PHM_FAILURE_DEADLINE_TIMEOUT = 1, /* The end checkpoint did not arrive within the maximum. */
    PHM_FAILURE_DEADLINE_EARLY = 2, /* The end checkpoint arrived before the minimum. */
    PHM_FAILURE_LOGICAL = 3 /* The checkpoint order is not allowed. */
} Phm_FailureType;

/** State of a supervised entity. */
typedef enum
{
    PHM_STATE_OK = 0,
    PHM_STATE_FAILED = 1, /* A violation was reported; it stays until the entity is restarted. */
    PHM_STATE_DISABLED = 2 /* Not supervised. */
} Phm_EntityStateType;

/** Alive supervision: the checkpoint must arrive within the timeout, again and again. */
typedef struct
{
    uint8_t checkpointId; /* Checkpoint to watch. */
    uint32_t timeoutMs; /* Maximum time between two arrivals, from the restart. */
} Phm_AliveConfigType;

/** Deadline supervision: the time from the start to the end checkpoint must be within a window. */
typedef struct
{
    uint8_t startCheckpoint; /* Checkpoint that starts the measurement. */
    uint8_t endCheckpoint; /* Checkpoint that ends it. */
    uint32_t minMs; /* Shortest allowed duration. */
    uint32_t maxMs; /* Longest allowed duration; checked in the main function. */
} Phm_DeadlineConfigType;

/** Logical supervision: the checkpoint may follow the listed checkpoint. */
typedef struct
{
    uint8_t fromCheckpoint; /* Checkpoint expected before the next one; PHM_CHECKPOINT_ANY for any. */
    uint8_t toCheckpoint; /* Checkpoint that follows. */
} Phm_LogicalConfigType;

/** Supervision of one entity. */
typedef struct
{
    uint8_t entityId; /* Number of the entity, used by the application and the reaction. */
    const Phm_AliveConfigType * alive; /* Alive supervisions. May be NULL. */
    uint32_t aliveCount;
    const Phm_DeadlineConfigType * deadlines; /* Deadline supervisions. May be NULL. */
    uint32_t deadlineCount;
    const Phm_LogicalConfigType * logical; /* Allowed transitions. May be NULL for no logical supervision. */
    uint32_t logicalCount;
} Phm_EntityConfigType;

/**
 * @brief Called once when an entity fails.
 * @param entityId Entity that failed.
 * @param failure Why it failed.
 * @param checkpointId Checkpoint involved (the one that came too late, ended a deadline, or broke the order).
 * @param context Context given in the configuration.
 */
typedef void (*Phm_ReactionCallbackType)(uint8_t entityId, Phm_FailureType failure, uint8_t checkpointId,
                                         void * context);

/** Configuration of the monitor. */
typedef struct
{
    const Phm_EntityConfigType * entities; /* Must not be NULL. */
    uint32_t entityCount; /* At most PHM_ENTITY_MAX. */
    Phm_ReactionCallbackType reaction; /* Must not be NULL. */
    void * reactionContext; /* May be NULL. */
} Phm_ConfigType;

/** Runtime state of one entity. */
typedef struct
{
    Phm_EntityStateType state;
    uint8_t lastCheckpoint; /* PHM_CHECKPOINT_NONE after a restart. */
    uint64_t aliveLastMs[PHM_ALIVE_MAX]; /* Time of the last arrival of each alive checkpoint. */
    uint8_t aliveSeen[PHM_ALIVE_MAX]; /* Nonzero once the checkpoint arrived. */
    uint64_t deadlineStartMs[PHM_DEADLINE_MAX]; /* Time the start checkpoint arrived. */
    uint8_t deadlineRunning[PHM_DEADLINE_MAX]; /* Nonzero between the start and the end checkpoint. */
    uint32_t failureCount; /* Violations reported since the initialization. */
} Phm_EntityState;

/** Monitor instance; the project allocates it statically. */
typedef struct
{
    Phm_ConfigType config;
    uint64_t startMs; /* Time of the last (re)start of the supervision. */
    Phm_EntityState entities[PHM_ENTITY_MAX];
    uint32_t failureCount; /* Sum of the entity failures. */
} Phm_Type;

#endif /* PHM_TYPES_H */
