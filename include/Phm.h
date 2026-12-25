/**
 * @file Phm.h
 * @module Phm
 * @brief Process health monitoring: alive, deadline and logical supervision.
 * @description
 *   Each supervised entity reports checkpoints while it runs. Alive
 *   supervision expects every watched checkpoint within its timeout,
 *   deadline supervision measures start-to-end windows, and logical
 *   supervision checks the order of the checkpoints. A violation is
 *   reported once to the reaction and the entity stays FAILED until the
 *   project restarts it with Phm_Restart, which also resets the
 *   supervision. The main function evaluates the timeouts between
 *   checkpoints; it must be called periodically.
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */
#ifndef PHM_H
#define PHM_H

#include "Core_Error.h"
#include "Phm_Types.h"

/**
 * @brief Initializes the monitor with its entities.
 * @param[out] phm Instance. Must not be NULL.
 * @param[in] config Entities, reaction and context. Must not be NULL.
 * @return CORE_E_OK, CORE_E_INVALID_ARG for a NULL pointer or a missing
 *         reaction, CORE_E_OUT_OF_RANGE for too many entities or
 *         supervisions, CORE_E_RESOURCE_UNAVAILABLE for a duplicate entity.
 * @serviceId 0x150
 * @reentrant FALSE
 * @isr FALSE
 * @srs SRS_Phm_00001
 */
Core_ErrorType Phm_Init(Phm_Type * phm, const Phm_ConfigType * config);

/**
 * @brief Reports a checkpoint of an entity.
 * @description Updates the alive, deadline and logical supervision of the
 *              entity and detects early deadlines and wrong orders at
 *              once. Checkpoints of an entity in FAILED are ignored until
 *              it is restarted; checkpoints of a disabled entity restart it.
 * @param[in] phm Instance. Must not be NULL.
 * @param[in] entityId Entity reporting.
 * @param[in] checkpointId Checkpoint reached.
 * @return CORE_E_OK, CORE_E_INVALID_ARG for a NULL pointer,
 *         CORE_E_NOT_FOUND for an unknown entity.
 * @serviceId 0x151
 * @reentrant FALSE
 * @isr FALSE
 * @srs SRS_Phm_00002
 */
Core_ErrorType Phm_Checkpoint(Phm_Type * phm, uint8_t entityId, uint8_t checkpointId);

/**
 * @brief Evaluates the timeouts of every entity.
 * @description Checks that each watched alive checkpoint arrived within
 *              its timeout and that each running deadline did not exceed
 *              its maximum. Call it at least as often as the shortest
 *              timeout.
 * @param[in] phm Instance. Must not be NULL.
 * @return CORE_E_OK, CORE_E_INVALID_ARG for a NULL pointer,
 *         CORE_E_NOT_OK when the clock cannot be read.
 * @serviceId 0x152
 * @reentrant FALSE
 * @isr FALSE
 * @srs SRS_Phm_00003
 */
Core_ErrorType Phm_MainFunction(Phm_Type * phm);

/**
 * @brief Restarts the supervision of an entity.
 * @description Called after the project restarted the process. The state
 *              returns to OK and every supervision starts over.
 * @param[in] phm Instance. Must not be NULL.
 * @param[in] entityId Entity to restart.
 * @return CORE_E_OK, CORE_E_INVALID_ARG for a NULL pointer,
 *         CORE_E_NOT_FOUND for an unknown entity.
 * @serviceId 0x153
 * @reentrant FALSE
 * @isr FALSE
 * @srs SRS_Phm_00004
 */
Core_ErrorType Phm_Restart(Phm_Type * phm, uint8_t entityId);

/**
 * @brief Switches the supervision of an entity off or on.
 * @description A disabled entity is not supervised and its checkpoints
 *              are ignored; enabling it restarts its supervision.
 * @param[in] phm Instance. Must not be NULL.
 * @param[in] entityId Entity to switch.
 * @param[in] enabled Nonzero to enable.
 * @return CORE_E_OK, CORE_E_INVALID_ARG for a NULL pointer,
 *         CORE_E_NOT_FOUND for an unknown entity.
 * @serviceId 0x154
 * @reentrant FALSE
 * @isr FALSE
 * @srs SRS_Phm_00004
 */
Core_ErrorType Phm_SetEnabled(Phm_Type * phm, uint8_t entityId, uint8_t enabled);

/**
 * @brief Reads the state of an entity.
 * @param[in] phm Instance. Must not be NULL.
 * @param[in] entityId Entity to read.
 * @return The state; PHM_STATE_DISABLED for an unknown entity.
 * @serviceId 0x155
 * @reentrant TRUE
 * @isr TRUE
 * @srs SRS_Phm_00005
 */
Phm_EntityStateType Phm_GetState(const Phm_Type * phm, uint8_t entityId);

/**
 * @brief Reads the failure counters.
 * @param[in] phm Instance. Must not be NULL.
 * @param[out] total Failures of every entity. May be NULL.
 * @param[out] entityFailures Failures of one entity. May be NULL when entityId is not needed.
 * @param[in] entityId Entity of entityFailures; ignored when NULL.
 * @return CORE_E_OK, CORE_E_INVALID_ARG for a NULL instance,
 *         CORE_E_NOT_FOUND for an unknown entity.
 * @serviceId 0x156
 * @reentrant FALSE
 * @isr FALSE
 * @srs SRS_Phm_00005
 */
Core_ErrorType Phm_GetFailureCount(const Phm_Type * phm, uint32_t * total, uint32_t * entityFailures,
                                   uint8_t entityId);

#endif /* PHM_H */
