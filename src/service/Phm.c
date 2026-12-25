/**
 * @file Phm.c
 * @module Phm
 * @brief Process health monitoring: alive, deadline and logical supervision.
 * @description
 *   A checkpoint stamps the alive supervision it belongs to, closes the
 *   deadline it ends (too early is a violation) and opens the deadline it
 *   starts; the logical supervision compares it with the checkpoint
 *   before it. The main function looks for alive checkpoints and running
 *   deadlines that ran out of time. The first violation of an entity
 *   reports the reaction and freezes its supervision until a restart.
 * @srs SRS_Phm_00001, SRS_Phm_00002, SRS_Phm_00003, SRS_Phm_00004, SRS_Phm_00005
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */
#include <string.h>

#include "Osal.h"
#include "Phm.h"

/**
 * @brief Reads the monotonic clock in milliseconds.
 * @param nowMs Receives the time. Must not be NULL.
 * @return CORE_E_OK or the error of Osal.
 */
static Core_ErrorType Phm_now(uint64_t * nowMs)
{
    return Osal_ClockGetMs(nowMs);
}

/**
 * @brief Returns the slot of an entity id.
 * @param phm Instance. Must not be NULL.
 * @param entityId Entity id.
 * @return The index or PHM_ENTITY_MAX when not configured.
 */
static uint32_t Phm_find(const Phm_Type * phm, uint8_t entityId)
{
    uint32_t index;

    for (index = 0U; index < phm->config.entityCount; index++)
    {
        if (phm->config.entities[index].entityId == entityId)
        {
            break;
        }
    }

    return index;
}

/**
 * @brief Fails an entity: counts, reports and freezes its supervision.
 * @param phm Instance. Must not be NULL.
 * @param index Slot of the entity.
 * @param failure Why it failed.
 * @param checkpointId Checkpoint involved.
 */
static void Phm_fail(Phm_Type * phm, uint32_t index, Phm_FailureType failure, uint8_t checkpointId)
{
    Phm_EntityState * state = &phm->entities[index];

    state->state = PHM_STATE_FAILED;
    state->failureCount++;
    phm->failureCount++;
    phm->config.reaction(phm->config.entities[index].entityId, failure, checkpointId, phm->config.reactionContext);
}

/**
 * @brief Resets the supervision of an entity to the OK state.
 * @param phm Instance. Must not be NULL.
 * @param index Slot of the entity.
 * @param nowMs Time of the restart.
 */
static void Phm_reset(Phm_Type * phm, uint32_t index, uint64_t nowMs)
{
    Phm_EntityState * state = &phm->entities[index];
    const Phm_EntityConfigType * config = &phm->config.entities[index];
    uint32_t slot;

    /* The failure counter is a history and survives the restart. */
    const uint32_t failures = state->failureCount;

    (void)memset(state, 0, sizeof(*state));
    state->failureCount = failures;
    state->state = PHM_STATE_OK;
    state->lastCheckpoint = PHM_CHECKPOINT_NONE;

    for (slot = 0U; slot < config->aliveCount; slot++)
    {
        state->aliveLastMs[slot] = nowMs;
    }

    for (slot = 0U; slot < config->deadlineCount; slot++)
    {
        state->deadlineStartMs[slot] = nowMs;
    }
}

/**
 * @brief Validates the configuration of one entity.
 * @param config Entity configuration. Must not be NULL.
 * @return CORE_E_OK or the error of the check.
 */
static Core_ErrorType Phm_checkEntity(const Phm_EntityConfigType * config)
{
    Core_ErrorType result = CORE_E_OK;

    if (((config->aliveCount > 0U) && (config->alive == NULL))
        || ((config->deadlineCount > 0U) && (config->deadlines == NULL))
        || ((config->logicalCount > 0U) && (config->logical == NULL)))
    {
        result = CORE_E_INVALID_ARG;
    }
    else if ((config->aliveCount > PHM_ALIVE_MAX) || (config->deadlineCount > PHM_DEADLINE_MAX))
    {
        result = CORE_E_OUT_OF_RANGE;
    }
    else
    {
        uint32_t slot;

        for (slot = 0U; (result == CORE_E_OK) && (slot < config->deadlineCount); slot++)
        {
            if (config->deadlines[slot].maxMs < config->deadlines[slot].minMs)
            {
                result = CORE_E_INVALID_ARG;
            }
        }

        for (slot = 0U; (result == CORE_E_OK) && (slot < config->aliveCount); slot++)
        {
            if (config->alive[slot].timeoutMs == 0U)
            {
                result = CORE_E_INVALID_ARG;
            }
        }
    }

    return result;
}

Core_ErrorType Phm_Init(Phm_Type * phm, const Phm_ConfigType * config)
{
    Core_ErrorType result = CORE_E_OK;

    if ((phm == NULL) || (config == NULL))
    {
        result = CORE_E_INVALID_ARG;
    }
    else if ((config->entities == NULL) || (config->reaction == NULL) || (config->entityCount == 0U))
    {
        result = CORE_E_INVALID_ARG;
    }
    else if (config->entityCount > PHM_ENTITY_MAX)
    {
        result = CORE_E_OUT_OF_RANGE;
    }
    else
    {
        uint64_t nowMs = 0U;
        uint32_t index;

        (void)memset(phm, 0, sizeof(*phm));
        phm->config = *config;

        for (index = 0U; (result == CORE_E_OK) && (index < config->entityCount); index++)
        {
            result = Phm_checkEntity(&config->entities[index]);

            if (result == CORE_E_OK)
            {
                uint32_t other;

                for (other = 0U; other < index; other++)
                {
                    if (config->entities[other].entityId == config->entities[index].entityId)
                    {
                        result = CORE_E_RESOURCE_UNAVAILABLE;
                    }
                }
            }
        }

        if (result == CORE_E_OK)
        {
            result = Phm_now(&nowMs);
        }

        if (result == CORE_E_OK)
        {
            phm->startMs = nowMs;

            for (index = 0U; index < config->entityCount; index++)
            {
                Phm_reset(phm, index, nowMs);
            }
        }
    }

    return result;
}

Core_ErrorType Phm_Checkpoint(Phm_Type * phm, uint8_t entityId, uint8_t checkpointId)
{
    Core_ErrorType result = CORE_E_OK;

    if (phm == NULL)
    {
        result = CORE_E_INVALID_ARG;
    }
    else
    {
        const uint32_t index = Phm_find(phm, entityId);

        if (index >= phm->config.entityCount)
        {
            result = CORE_E_NOT_FOUND;
        }
        else if (phm->entities[index].state == PHM_STATE_DISABLED)
        {
            /* Not supervised: checkpoints are ignored until the entity is enabled. */
            result = CORE_E_OK;
        }
        else if (phm->entities[index].state == PHM_STATE_FAILED)
        {
            /* Frozen until a restart, so one failure is reported once. */
            result = CORE_E_OK;
        }
        else
        {
            uint64_t nowMs = 0U;
            result = Phm_now(&nowMs);

            if (result == CORE_E_OK)
            {
                Phm_EntityState * state = &phm->entities[index];
                const Phm_EntityConfigType * config = &phm->config.entities[index];
                uint32_t slot;

                /* Logical supervision: the checkpoint must follow an allowed one. */
                if (config->logicalCount > 0U)
                {
                    uint8_t allowed = 0U;

                    for (slot = 0U; slot < config->logicalCount; slot++)
                    {
                        const Phm_LogicalConfigType * rule = &config->logical[slot];

                        if ((rule->toCheckpoint == checkpointId)
                            && ((rule->fromCheckpoint == PHM_CHECKPOINT_ANY)
                                || (rule->fromCheckpoint == state->lastCheckpoint)))
                        {
                            allowed = 1U;
                        }
                    }

                    if (allowed == 0U)
                    {
                        Phm_fail(phm, index, PHM_FAILURE_LOGICAL, checkpointId);
                    }
                }

                if (state->state == PHM_STATE_OK)
                {
                    for (slot = 0U; slot < config->aliveCount; slot++)
                    {
                        if (config->alive[slot].checkpointId == checkpointId)
                        {
                            state->aliveLastMs[slot] = nowMs;
                            state->aliveSeen[slot] = 1U;
                        }
                    }

                    for (slot = 0U; slot < config->deadlineCount; slot++)
                    {
                        const Phm_DeadlineConfigType * rule = &config->deadlines[slot];

                        if (rule->startCheckpoint == checkpointId)
                        {
                            state->deadlineStartMs[slot] = nowMs;
                            state->deadlineRunning[slot] = 1U;
                        }

                        if ((rule->endCheckpoint == checkpointId) && (state->deadlineRunning[slot] != 0U))
                        {
                            const uint64_t duration = nowMs - state->deadlineStartMs[slot];

                            state->deadlineRunning[slot] = 0U;

                            if (duration < (uint64_t)rule->minMs)
                            {
                                Phm_fail(phm, index, PHM_FAILURE_DEADLINE_EARLY, checkpointId);
                            }
                        }
                    }

                    state->lastCheckpoint = checkpointId;
                }
            }
        }
    }

    return result;
}

Core_ErrorType Phm_MainFunction(Phm_Type * phm)
{
    Core_ErrorType result = CORE_E_OK;

    if (phm == NULL)
    {
        result = CORE_E_INVALID_ARG;
    }
    else
    {
        uint64_t nowMs = 0U;
        result = Phm_now(&nowMs);

        if (result == CORE_E_OK)
        {
            uint32_t index;

            for (index = 0U; index < phm->config.entityCount; index++)
            {
                Phm_EntityState * state = &phm->entities[index];
                const Phm_EntityConfigType * config = &phm->config.entities[index];
                uint32_t slot;

                if (state->state != PHM_STATE_OK)
                {
                    continue;
                }

                for (slot = 0U; slot < config->aliveCount; slot++)
                {
                    if ((nowMs - state->aliveLastMs[slot]) > (uint64_t)config->alive[slot].timeoutMs)
                    {
                        Phm_fail(phm, index, PHM_FAILURE_ALIVE_TIMEOUT, config->alive[slot].checkpointId);
                        break;
                    }
                }

                if (state->state == PHM_STATE_OK)
                {
                    for (slot = 0U; slot < config->deadlineCount; slot++)
                    {
                        if ((state->deadlineRunning[slot] != 0U)
                            && ((nowMs - state->deadlineStartMs[slot]) > (uint64_t)config->deadlines[slot].maxMs))
                        {
                            state->deadlineRunning[slot] = 0U;
                            Phm_fail(phm, index, PHM_FAILURE_DEADLINE_TIMEOUT, config->deadlines[slot].endCheckpoint);
                            break;
                        }
                    }
                }
            }
        }
    }

    return result;
}

Core_ErrorType Phm_Restart(Phm_Type * phm, uint8_t entityId)
{
    Core_ErrorType result = CORE_E_OK;

    if (phm == NULL)
    {
        result = CORE_E_INVALID_ARG;
    }
    else
    {
        const uint32_t index = Phm_find(phm, entityId);

        if (index >= phm->config.entityCount)
        {
            result = CORE_E_NOT_FOUND;
        }
        else
        {
            uint64_t nowMs = 0U;
            result = Phm_now(&nowMs);

            if (result == CORE_E_OK)
            {
                Phm_reset(phm, index, nowMs);
            }
        }
    }

    return result;
}

Core_ErrorType Phm_SetEnabled(Phm_Type * phm, uint8_t entityId, uint8_t enabled)
{
    Core_ErrorType result;

    if (enabled != 0U)
    {
        result = Phm_Restart(phm, entityId);
    }
    else if (phm == NULL)
    {
        result = CORE_E_INVALID_ARG;
    }
    else
    {
        const uint32_t index = Phm_find(phm, entityId);

        if (index >= phm->config.entityCount)
        {
            result = CORE_E_NOT_FOUND;
        }
        else
        {
            phm->entities[index].state = PHM_STATE_DISABLED;
            result = CORE_E_OK;
        }
    }

    return result;
}

Phm_EntityStateType Phm_GetState(const Phm_Type * phm, uint8_t entityId)
{
    Phm_EntityStateType state = PHM_STATE_DISABLED;

    if (phm != NULL)
    {
        const uint32_t index = Phm_find(phm, entityId);

        if (index < phm->config.entityCount)
        {
            state = phm->entities[index].state;
        }
    }

    return state;
}

Core_ErrorType Phm_GetFailureCount(const Phm_Type * phm, uint32_t * total, uint32_t * entityFailures,
                                   uint8_t entityId)
{
    Core_ErrorType result = CORE_E_OK;

    if (phm == NULL)
    {
        result = CORE_E_INVALID_ARG;
    }
    else
    {
        if (total != NULL)
        {
            *total = phm->failureCount;
        }

        if (entityFailures != NULL)
        {
            const uint32_t index = Phm_find(phm, entityId);

            if (index >= phm->config.entityCount)
            {
                result = CORE_E_NOT_FOUND;
            }
            else
            {
                *entityFailures = phm->entities[index].failureCount;
            }
        }
    }

    return result;
}
