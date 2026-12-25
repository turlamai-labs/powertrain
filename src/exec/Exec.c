/**
 * @file Exec.c
 * @module Exec
 * @brief Execution management: machine state and function group states.
 * @description
 *   Requests are stored under a lock and executed by Exec_MainFunction in
 *   the order machine first, then one function group per call. A function
 *   group transition is checked against the generated transition table when
 *   it is requested. The callbacks of the project run outside the lock, so
 *   a callback may read the current state.
 * @srs SRS_Exec_00002, SRS_Exec_00003, SRS_Exec_00004, SRS_Exec_00005,
 *      SRS_Exec_00006, SRS_Exec_00007, SRS_Exec_00008
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */
#include <stddef.h>

#include "Exec.h"
#include "Exec_Cfg.h"
#include "Osal.h"

/* A pending function group request. */
typedef struct
{
    uint8_t pending;
    Exec_FgStateType target;
} Exec_FgRequestType;

static Exec_StateHandlerType exec_stateHandler[EXEC_FUNCTION_GROUP_COUNT];
static Exec_FgStateType exec_fgState[EXEC_FUNCTION_GROUP_COUNT];
static Exec_FgRequestType exec_fgRequest[EXEC_FUNCTION_GROUP_COUNT];

static Exec_MachineHandlerType exec_machineHandler;
static Exec_MachineStateType exec_machineState;
static uint8_t exec_machinePending;
static Exec_MachineStateType exec_machineTarget;

static Osal_MutexType exec_lock;
static uint8_t exec_initialized;

/**
 * @brief Tells whether a machine transition is allowed.
 * @param fromState Current machine state.
 * @param toState Requested machine state.
 * @return 1 when allowed, 0 otherwise.
 */
static uint8_t Exec_isMachineTransitionAllowed(Exec_MachineStateType fromState, Exec_MachineStateType toState)
{
    uint8_t allowed = 0U;

    switch (fromState)
    {
        case EXEC_MACHINE_STARTUP:
            allowed = (uint8_t)((toState == EXEC_MACHINE_RUNNING) || (toState == EXEC_MACHINE_SHUTDOWN));
            break;
        case EXEC_MACHINE_RUNNING:
            allowed = (uint8_t)((toState == EXEC_MACHINE_RESTART) || (toState == EXEC_MACHINE_SHUTDOWN));
            break;
        case EXEC_MACHINE_RESTART:
            allowed = (uint8_t)(toState == EXEC_MACHINE_STARTUP);
            break;
        case EXEC_MACHINE_SHUTDOWN:
            /* Shutdown is final. */
            allowed = 0U;
            break;
        default:
            /* Unknown states are never allowed. */
            allowed = 0U;
            break;
    }

    return allowed;
}

/**
 * @brief Tells whether a function group transition is listed in the table.
 * @param functionGroup Index of the function group.
 * @param fromState Current state of the function group.
 * @param toState Requested state.
 * @return 1 when listed, 0 otherwise.
 */
static uint8_t Exec_isFgTransitionAllowed(Exec_FunctionGroupType functionGroup,
                                          Exec_FgStateType fromState,
                                          Exec_FgStateType toState)
{
    uint8_t allowed = 0U;
    uint32_t index;

    if (toState == EXEC_FG_STATE_OFF)
    {
        /* Off is always reachable so that a group can always be stopped. */
        allowed = 1U;
    }

    for (index = 0U; (index < EXEC_TRANSITION_COUNT) && (allowed == 0U); index++)
    {
        const Exec_TransitionType *transition = &exec_transitionTable[index];
        if ((transition->functionGroup == functionGroup)
            && (transition->fromState == fromState)
            && (transition->toState == toState))
        {
            allowed = 1U;
        }
    }

    return allowed;
}

/**
 * @brief Checks that both callbacks of a function group handler are set.
 * @param handler Handler to check.
 * @return 1 when complete, 0 otherwise.
 */
static uint8_t Exec_isStateHandlerValid(const Exec_StateHandlerType * handler)
{
    return (uint8_t)((handler->enter != NULL) && (handler->leave != NULL));
}

Core_ErrorType Exec_Init(void)
{
    Core_ErrorType result = CORE_E_OK;
    uint32_t index;

    for (index = 0U; index < EXEC_FUNCTION_GROUP_COUNT; index++)
    {
        exec_stateHandler[index].enter = NULL;
        exec_stateHandler[index].leave = NULL;
        exec_fgState[index] = EXEC_FG_STATE_OFF;
        exec_fgRequest[index].pending = 0U;
        exec_fgRequest[index].target = EXEC_FG_STATE_OFF;
    }

    exec_machineHandler.enter = NULL;
    exec_machineHandler.leave = NULL;
    exec_machineState = EXEC_MACHINE_STARTUP;
    exec_machinePending = 0U;
    exec_machineTarget = EXEC_MACHINE_STARTUP;

    result = Osal_MutexCreate(&exec_lock);
    if (result == CORE_E_OK)
    {
        exec_initialized = 1U;
    }

    return result;
}

Core_ErrorType Exec_SetStateHandler(Exec_FunctionGroupType functionGroup, const Exec_StateHandlerType *handler)
{
    Core_ErrorType result = CORE_E_OK;

    if ((functionGroup >= EXEC_FUNCTION_GROUP_COUNT) || (handler == NULL)
        || (Exec_isStateHandlerValid(handler) == 0U))
    {
        result = CORE_E_INVALID_ARG;
    }
    else if (exec_initialized == 0U)
    {
        result = CORE_E_NOT_INITIALIZED;
    }
    else
    {
        (void)Osal_MutexLock(&exec_lock);
        exec_stateHandler[functionGroup] = *handler;
        (void)Osal_MutexUnlock(&exec_lock);
    }

    return result;
}

Core_ErrorType Exec_SetMachineHandler(const Exec_MachineHandlerType *handler)
{
    Core_ErrorType result = CORE_E_OK;

    if ((handler == NULL) || (handler->enter == NULL) || (handler->leave == NULL))
    {
        result = CORE_E_INVALID_ARG;
    }
    else if (exec_initialized == 0U)
    {
        result = CORE_E_NOT_INITIALIZED;
    }
    else
    {
        (void)Osal_MutexLock(&exec_lock);
        exec_machineHandler = *handler;
        (void)Osal_MutexUnlock(&exec_lock);
    }

    return result;
}

Core_ErrorType Exec_SetFunctionGroupState(Exec_FunctionGroupType functionGroup, Exec_FgStateType state)
{
    Core_ErrorType result = CORE_E_OK;

    if (functionGroup >= EXEC_FUNCTION_GROUP_COUNT)
    {
        result = CORE_E_INVALID_ARG;
    }
    else if (exec_initialized == 0U)
    {
        result = CORE_E_NOT_INITIALIZED;
    }
    else
    {
        (void)Osal_MutexLock(&exec_lock);
        if (exec_fgRequest[functionGroup].pending != 0U)
        {
            result = CORE_E_BUSY;
        }
        else if (Exec_isFgTransitionAllowed(functionGroup, exec_fgState[functionGroup], state) == 0U)
        {
            result = CORE_E_NOT_ALLOWED;
        }
        else
        {
            exec_fgRequest[functionGroup].pending = 1U;
            exec_fgRequest[functionGroup].target = state;
        }
        (void)Osal_MutexUnlock(&exec_lock);
    }

    return result;
}

Core_ErrorType Exec_GetFunctionGroupState(Exec_FunctionGroupType functionGroup, Exec_FgStateType *state)
{
    Core_ErrorType result = CORE_E_OK;

    if ((functionGroup >= EXEC_FUNCTION_GROUP_COUNT) || (state == NULL))
    {
        result = CORE_E_INVALID_ARG;
    }
    else if (exec_initialized == 0U)
    {
        result = CORE_E_NOT_INITIALIZED;
    }
    else
    {
        (void)Osal_MutexLock(&exec_lock);
        *state = exec_fgState[functionGroup];
        (void)Osal_MutexUnlock(&exec_lock);
    }

    return result;
}

Core_ErrorType Exec_SetMachineState(Exec_MachineStateType state)
{
    Core_ErrorType result = CORE_E_OK;

    if (exec_initialized == 0U)
    {
        result = CORE_E_NOT_INITIALIZED;
    }
    else
    {
        (void)Osal_MutexLock(&exec_lock);
        if (exec_machinePending != 0U)
        {
            result = CORE_E_BUSY;
        }
        else if (Exec_isMachineTransitionAllowed(exec_machineState, state) == 0U)
        {
            result = CORE_E_NOT_ALLOWED;
        }
        else
        {
            exec_machinePending = 1U;
            exec_machineTarget = state;
        }
        (void)Osal_MutexUnlock(&exec_lock);
    }

    return result;
}

Core_ErrorType Exec_GetMachineState(Exec_MachineStateType *state)
{
    Core_ErrorType result = CORE_E_OK;

    if (state == NULL)
    {
        result = CORE_E_INVALID_ARG;
    }
    else if (exec_initialized == 0U)
    {
        result = CORE_E_NOT_INITIALIZED;
    }
    else
    {
        (void)Osal_MutexLock(&exec_lock);
        *state = exec_machineState;
        (void)Osal_MutexUnlock(&exec_lock);
    }

    return result;
}

/**
 * @brief Executes a pending machine transition.
 * @description
 *   Takes the request under the lock, then runs leave of the old state and
 *   enter of the new state outside the lock. The machine state changes
 *   between the two calls.
 */
static void Exec_runMachineTransition(void)
{
    Exec_MachineStateType fromState;
    Exec_MachineStateType toState;
    Exec_MachineHandlerType handler;
    uint8_t run = 0U;

    (void)Osal_MutexLock(&exec_lock);
    if (exec_machinePending != 0U)
    {
        exec_machinePending = 0U;
        fromState = exec_machineState;
        toState = exec_machineTarget;
        exec_machineState = toState;
        handler = exec_machineHandler;
        run = 1U;
    }
    (void)Osal_MutexUnlock(&exec_lock);

    if (run != 0U)
    {
        if (handler.leave != NULL)
        {
            handler.leave(fromState);
        }

        if (handler.enter != NULL)
        {
            handler.enter(toState);
        }
    }
}

/**
 * @brief Executes the transition of one function group.
 * @description
 *   Runs leave of the old state, then enter of the new state. When enter
 *   fails, the group goes to Off: the state is set to Off and enter is
 *   called for Off so that the project stops what it started.
 * @param functionGroup Index of the function group.
 * @param toState Target state of the pending request.
 */
static void Exec_runFgTransition(Exec_FunctionGroupType functionGroup, Exec_FgStateType toState)
{
    Exec_StateHandlerType handler = exec_stateHandler[functionGroup];
    Exec_FgStateType fromState = exec_fgState[functionGroup];
    Core_ErrorType enterResult;

    exec_fgState[functionGroup] = toState;
    handler.leave(functionGroup, fromState);
    enterResult = handler.enter(functionGroup, toState);

    if ((enterResult != CORE_E_OK) && (toState != EXEC_FG_STATE_OFF))
    {
        exec_fgState[functionGroup] = EXEC_FG_STATE_OFF;
        handler.leave(functionGroup, toState);
        (void)handler.enter(functionGroup, EXEC_FG_STATE_OFF);
    }
}

Core_ErrorType Exec_MainFunction(void)
{
    uint32_t index;
    uint8_t run = 0U;
    Exec_FunctionGroupType functionGroup = 0U;
    Exec_FgStateType toState = EXEC_FG_STATE_OFF;

    if (exec_initialized != 0U)
    {
        Exec_runMachineTransition();

        (void)Osal_MutexLock(&exec_lock);
        for (index = 0U; (index < EXEC_FUNCTION_GROUP_COUNT) && (run == 0U); index++)
        {
            if (exec_fgRequest[index].pending != 0U)
            {
                exec_fgRequest[index].pending = 0U;
                functionGroup = (Exec_FunctionGroupType)index;
                toState = exec_fgRequest[index].target;
                run = 1U;
            }
        }
        (void)Osal_MutexUnlock(&exec_lock);

        if (run != 0U)
        {
            if (exec_stateHandler[functionGroup].enter == NULL)
            {
                /* No handler: the state changes without callbacks. */
                (void)Osal_MutexLock(&exec_lock);
                exec_fgState[functionGroup] = toState;
                (void)Osal_MutexUnlock(&exec_lock);
            }
            else
            {
                Exec_runFgTransition(functionGroup, toState);
            }
        }
    }

    return CORE_E_OK;
}
