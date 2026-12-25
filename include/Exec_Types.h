/**
 * @file Exec_Types.h
 * @module Exec
 * @brief Types of the execution management.
 * @description
 *   The machine has one state and a set of function groups, each with its
 *   own state. Function group states are project defined (for example
 *   Standby, Drive, Update) and generated into Exec_Cfg.h; Off is the only
 *   state the stack reserves, because every function group can return to it.
 * @srs SRS_Exec_00001
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */
#ifndef EXEC_TYPES_H
#define EXEC_TYPES_H

#include <stdint.h>

#include "Core_Error.h"

/** State of the whole machine, modelled after the Adaptive Platform. */
typedef enum
{
    EXEC_MACHINE_STARTUP = 0, /* Processes are being started. */
    EXEC_MACHINE_RUNNING = 1, /* All requested function groups are running. */
    EXEC_MACHINE_RESTART = 2, /* The machine restarts itself; next is Startup. */
    EXEC_MACHINE_SHUTDOWN = 3 /* The machine stops; no further state. */
} Exec_MachineStateType;

/** Index of a function group, generated in Exec_Cfg.h. */
typedef uint8_t Exec_FunctionGroupType;

/** State of a function group, generated in Exec_Cfg.h; 0 is Off. */
typedef uint8_t Exec_FgStateType;

/** The state every function group returns to when its entry fails. */
#define EXEC_FG_STATE_OFF ((Exec_FgStateType)0U)

/** One allowed transition of a function group, generated in Exec_Cfg.c. */
typedef struct
{
    Exec_FunctionGroupType functionGroup;
    Exec_FgStateType fromState;
    Exec_FgStateType toState;
} Exec_TransitionType;

/**
 * @brief Callbacks of the project for one function group.
 * @description
 *   The stack decides when a state changes; the project decides what the
 *   state means for its processes. enter starts the processes of the state,
 *   leave stops them. enter returns CORE_E_NOT_OK when a process could not
 *   be started; the group then returns to Off and enter is called for Off.
 */
typedef struct
{
    Core_ErrorType (*enter)(Exec_FunctionGroupType functionGroup, Exec_FgStateType state);
    void (*leave)(Exec_FunctionGroupType functionGroup, Exec_FgStateType state);
} Exec_StateHandlerType;

/**
 * @brief Callbacks of the project for machine state changes.
 * @description
 *   enter of Restart and Shutdown is the last call of the stack before the
 *   project restarts or powers down the machine.
 */
typedef struct
{
    void (*enter)(Exec_MachineStateType state);
    void (*leave)(Exec_MachineStateType state);
} Exec_MachineHandlerType;

#endif /* EXEC_TYPES_H */
