/**
 * @file Exec.h
 * @module Exec
 * @brief Execution management: machine state and function group states.
 * @description
 *   The execution management is the instance that brings the machine from
 *   Startup to Running and takes it to Restart or Shutdown. It groups the
 *   processes of the machine into function groups and switches each group
 *   between the states the project defines. A state change is requested
 *   from any thread and executed by Exec_MainFunction in the context of
 *   the execution management thread, so the callbacks of the project never
 *   run in the caller's context.
 *
 *   Transitions are checked against the table in Exec_Cfg.c; a transition
 *   that is not listed is rejected with CORE_E_NOT_ALLOWED. Off is always
 *   a valid target, so a function group can always be stopped.
 * @srs SRS_Exec_00001
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */
#ifndef EXEC_H
#define EXEC_H

#include "Core_Error.h"
#include "Exec_Types.h"

/**
 * @brief Initializes the execution management.
 * @description
 *   Every function group is in Off, the machine is in Startup. No callback
 *   is called.
 * @return CORE_E_OK, CORE_E_RESOURCE_UNAVAILABLE when the internal lock
 *         could not be created.
 * @pre Called once before any other Exec service.
 * @post Machine state is Startup, every function group is Off.
 * @reentrant Not reentrant (initializes static state)
 * @isr Not callable from interrupt context
 * @serviceId 0x01
 * @srs SRS_Exec_00002
 */
Core_ErrorType Exec_Init(void);

/**
 * @brief Registers the callbacks of one function group.
 * @param[in] functionGroup Index from Exec_Cfg.h, below EXEC_FUNCTION_GROUP_COUNT.
 * @param[in] handler Callbacks of the project. Must not be NULL; both
 *            functions must be set.
 * @return CORE_E_OK, CORE_E_INVALID_ARG for a bad index or handler.
 * @pre Exec_Init was called.
 * @reentrant Not reentrant (writes a table)
 * @isr Not callable from interrupt context
 * @serviceId 0x02
 * @srs SRS_Exec_00003
 */
Core_ErrorType Exec_SetStateHandler(Exec_FunctionGroupType functionGroup, const Exec_StateHandlerType *handler);

/**
 * @brief Registers the callbacks for machine state changes.
 * @param[in] handler Callbacks of the project. Must not be NULL; both
 *            functions must be set.
 * @return CORE_E_OK, CORE_E_INVALID_ARG for a NULL handler.
 * @pre Exec_Init was called.
 * @reentrant Not reentrant (writes static state)
 * @isr Not callable from interrupt context
 * @serviceId 0x03
 * @srs SRS_Exec_00003
 */
Core_ErrorType Exec_SetMachineHandler(const Exec_MachineHandlerType *handler);

/**
 * @brief Requests the next state of a function group.
 * @description
 *   The request is stored and executed by the next Exec_MainFunction. The
 *   transition is checked when the request is made, so a rejected request
 *   is reported immediately. Only one request per function group is pending;
 *   a second request before the main function ran returns CORE_E_BUSY.
 * @param[in] functionGroup Index from Exec_Cfg.h.
 * @param[in] state Target state from Exec_Cfg.h.
 * @return CORE_E_OK: request stored. CORE_E_NOT_INITIALIZED, CORE_E_INVALID_ARG,
 *         CORE_E_NOT_ALLOWED: transition not listed. CORE_E_BUSY: a request
 *         is pending for this group.
 * @reentrant Reentrant (protected by the internal lock)
 * @isr Not callable from interrupt context
 * @serviceId 0x04
 * @srs SRS_Exec_00004, SRS_Exec_00005
 */
Core_ErrorType Exec_SetFunctionGroupState(Exec_FunctionGroupType functionGroup, Exec_FgStateType state);

/**
 * @brief Reads the current state of a function group.
 * @param[in] functionGroup Index from Exec_Cfg.h.
 * @param[out] state Current state. Must not be NULL.
 * @return CORE_E_OK, CORE_E_INVALID_ARG for a bad index or NULL pointer.
 * @reentrant Reentrant
 * @isr Not callable from interrupt context
 * @serviceId 0x05
 * @srs SRS_Exec_00006
 */
Core_ErrorType Exec_GetFunctionGroupState(Exec_FunctionGroupType functionGroup, Exec_FgStateType *state);

/**
 * @brief Requests the next state of the machine.
 * @description
 *   Allowed: Startup to Running or Shutdown, Running to Restart or Shutdown,
 *   Restart to Startup. Shutdown is final. The request is executed by the
 *   next Exec_MainFunction.
 * @param[in] state Target machine state.
 * @return CORE_E_OK: request stored. CORE_E_NOT_INITIALIZED, CORE_E_INVALID_ARG,
 *         CORE_E_NOT_ALLOWED: transition not allowed. CORE_E_BUSY: a request
 *         is pending.
 * @reentrant Reentrant (protected by the internal lock)
 * @isr Not callable from interrupt context
 * @serviceId 0x06
 * @srs SRS_Exec_00007
 */
Core_ErrorType Exec_SetMachineState(Exec_MachineStateType state);

/**
 * @brief Reads the current machine state.
 * @param[out] state Current state. Must not be NULL.
 * @return CORE_E_OK, CORE_E_INVALID_ARG for a NULL pointer.
 * @reentrant Reentrant
 * @isr Not callable from interrupt context
 * @serviceId 0x07
 * @srs SRS_Exec_00007
 */
Core_ErrorType Exec_GetMachineState(Exec_MachineStateType *state);

/**
 * @brief Executes the pending machine and function group transitions.
 * @description
 *   A pending machine transition runs first, then one function group
 *   transition per call, lowest index first. Each function group transition
 *   calls leave of the old state, then enter of the new state; when enter
 *   fails, the group goes to Off and enter is called for Off. The callbacks
 *   run in the context of the caller of this function.
 * @return CORE_E_OK. Callback failures are reported to the project by the
 *         callbacks themselves; the main function never fails.
 * @pre Exec_Init was called.
 * @reentrant Not reentrant (one executor)
 * @isr Not callable from interrupt context
 * @serviceId 0x08
 * @srs SRS_Exec_00005, SRS_Exec_00008
 */
Core_ErrorType Exec_MainFunction(void);

#endif /* EXEC_H */
