/**
 * @file test_exec.c
 * @module Test
 * @brief Unit tests of the execution management.
 * @srs SRS_Exec_00002, SRS_Exec_00003, SRS_Exec_00004, SRS_Exec_00005,
 *      SRS_Exec_00006, SRS_Exec_00007, SRS_Exec_00008
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */
#include <stddef.h>

#include "Core_Error.h"
#include "Exec.h"
#include "Exec_Cfg.h"
#include "harness.h"
#include "tests.h"

/* Record of the callbacks the test received, in order. */
#define EXEC_TEST_RECORD_SIZE 32U

typedef enum
{
    EXEC_TEST_EVENT_NONE = 0,
    EXEC_TEST_EVENT_FG_LEAVE,
    EXEC_TEST_EVENT_FG_ENTER,
    EXEC_TEST_EVENT_MACHINE_LEAVE,
    EXEC_TEST_EVENT_MACHINE_ENTER
} Exec_TestEventType;

typedef struct
{
    Exec_TestEventType type;
    uint8_t group;
    uint8_t state;
} Exec_TestEventTypeRecord;

static Exec_TestEventTypeRecord exec_testRecord[EXEC_TEST_RECORD_SIZE];
static uint32_t exec_testRecordCount;
static uint8_t exec_testFailFlashing;

/**
 * @brief Appends an event to the record.
 * @param type Kind of the event.
 * @param group Function group or 0 for a machine event.
 * @param state State the event belongs to.
 */
static void exec_testRecordEvent(Exec_TestEventType type, uint8_t group, uint8_t state)
{
    if (exec_testRecordCount < EXEC_TEST_RECORD_SIZE)
    {
        exec_testRecord[exec_testRecordCount].type = type;
        exec_testRecord[exec_testRecordCount].group = group;
        exec_testRecord[exec_testRecordCount].state = state;
        exec_testRecordCount++;
    }
}

/**
 * @brief Counts the events of one kind in the record.
 * @param type Kind of the event.
 * @param group Function group of the event.
 * @param state State of the event.
 * @return Number of matching events.
 */
static uint32_t exec_testCount(Exec_TestEventType type, uint8_t group, uint8_t state)
{
    uint32_t count = 0U;
    uint32_t index;

    for (index = 0U; index < exec_testRecordCount; index++)
    {
        if ((exec_testRecord[index].type == type) && (exec_testRecord[index].group == group)
            && (exec_testRecord[index].state == state))
        {
            count++;
        }
    }

    return count;
}

/**
 * @brief Function group enter callback of the test.
 * @param functionGroup Group entered.
 * @param state State entered.
 * @return CORE_E_NOT_OK for the Flashing state when the failure is armed.
 */
static Core_ErrorType exec_testFgEnter(Exec_FunctionGroupType functionGroup, Exec_FgStateType state)
{
    Core_ErrorType result = CORE_E_OK;

    exec_testRecordEvent(EXEC_TEST_EVENT_FG_ENTER, (uint8_t)functionGroup, (uint8_t)state);

    if ((functionGroup == EXEC_FG_UPDATE) && (state == EXEC_FG_UPDATE_STATE_FLASHING)
        && (exec_testFailFlashing != 0U))
    {
        result = CORE_E_NOT_OK;
    }

    return result;
}

/**
 * @brief Function group leave callback of the test.
 * @param functionGroup Group left.
 * @param state State left.
 */
static void exec_testFgLeave(Exec_FunctionGroupType functionGroup, Exec_FgStateType state)
{
    exec_testRecordEvent(EXEC_TEST_EVENT_FG_LEAVE, (uint8_t)functionGroup, (uint8_t)state);
}

/**
 * @brief Machine enter callback of the test.
 * @param state State entered.
 */
static void exec_testMachineEnter(Exec_MachineStateType state)
{
    exec_testRecordEvent(EXEC_TEST_EVENT_MACHINE_ENTER, 0U, (uint8_t)state);
}

/**
 * @brief Machine leave callback of the test.
 * @param state State left.
 */
static void exec_testMachineLeave(Exec_MachineStateType state)
{
    exec_testRecordEvent(EXEC_TEST_EVENT_MACHINE_LEAVE, 0U, (uint8_t)state);
}

static const Exec_StateHandlerType exec_testStateHandler =
{
    exec_testFgEnter,
    exec_testFgLeave
};

static const Exec_MachineHandlerType exec_testMachineHandler =
{
    exec_testMachineEnter,
    exec_testMachineLeave
};

/* Before Exec_Init every service reports CORE_E_NOT_INITIALIZED. */
static void exec_uninitialized_body(void)
{
    Exec_MachineStateType machineState = EXEC_MACHINE_SHUTDOWN;
    Exec_FgStateType fgState = EXEC_FG_STATE_OFF;

    TEST_ASSERT(Exec_SetMachineState(EXEC_MACHINE_RUNNING) == CORE_E_NOT_INITIALIZED);
    TEST_ASSERT(Exec_GetMachineState(&machineState) == CORE_E_NOT_INITIALIZED);
    TEST_ASSERT(Exec_SetFunctionGroupState(EXEC_FG_PERCEPTION, EXEC_FG_PERCEPTION_STATE_STANDBY) == CORE_E_NOT_INITIALIZED);
    TEST_ASSERT(Exec_GetFunctionGroupState(EXEC_FG_PERCEPTION, &fgState) == CORE_E_NOT_INITIALIZED);
    TEST_ASSERT(Exec_SetStateHandler(EXEC_FG_PERCEPTION, &exec_testStateHandler) == CORE_E_NOT_INITIALIZED);
    TEST_ASSERT(Exec_SetMachineHandler(&exec_testMachineHandler) == CORE_E_NOT_INITIALIZED);
}

static void exec_init_body(void)
{
    Exec_MachineStateType machineState = EXEC_MACHINE_SHUTDOWN;
    Exec_FgStateType perceptionState = EXEC_FG_PERCEPTION_STATE_ACTIVE;
    Exec_FgStateType updateState = EXEC_FG_UPDATE_STATE_FLASHING;

    TEST_ASSERT(Exec_Init() == CORE_E_OK);
    TEST_ASSERT(Exec_GetMachineState(&machineState) == CORE_E_OK);
    TEST_ASSERT(machineState == EXEC_MACHINE_STARTUP);
    TEST_ASSERT(Exec_GetFunctionGroupState(EXEC_FG_PERCEPTION, &perceptionState) == CORE_E_OK);
    TEST_ASSERT(perceptionState == EXEC_FG_STATE_OFF);
    TEST_ASSERT(Exec_GetFunctionGroupState(EXEC_FG_UPDATE, &updateState) == CORE_E_OK);
    TEST_ASSERT(updateState == EXEC_FG_STATE_OFF);

    TEST_ASSERT(Exec_SetStateHandler(EXEC_FUNCTION_GROUP_COUNT, &exec_testStateHandler) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Exec_SetStateHandler(EXEC_FG_PERCEPTION, NULL) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Exec_SetMachineHandler(NULL) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Exec_GetMachineState(NULL) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Exec_GetFunctionGroupState(EXEC_FUNCTION_GROUP_COUNT, &perceptionState) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Exec_GetFunctionGroupState(EXEC_FG_PERCEPTION, NULL) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Exec_SetFunctionGroupState(EXEC_FUNCTION_GROUP_COUNT, EXEC_FG_STATE_OFF) == CORE_E_INVALID_ARG);
}

/* A listed transition runs in the main function: leave, then enter. */
static void exec_transition_body(void)
{
    Exec_FgStateType state = EXEC_FG_STATE_OFF;

    exec_testRecordCount = 0U;
    TEST_ASSERT(Exec_SetStateHandler(EXEC_FG_PERCEPTION, &exec_testStateHandler) == CORE_E_OK);
    TEST_ASSERT(Exec_SetFunctionGroupState(EXEC_FG_PERCEPTION, EXEC_FG_PERCEPTION_STATE_STANDBY) == CORE_E_OK);

    /* The request is stored, the state changes only in the main function. */
    TEST_ASSERT(Exec_GetFunctionGroupState(EXEC_FG_PERCEPTION, &state) == CORE_E_OK);
    TEST_ASSERT(state == EXEC_FG_STATE_OFF);

    /* A second request before the main function is busy. */
    TEST_ASSERT(Exec_SetFunctionGroupState(EXEC_FG_PERCEPTION, EXEC_FG_PERCEPTION_STATE_ACTIVE) == CORE_E_BUSY);

    TEST_ASSERT(Exec_MainFunction() == CORE_E_OK);
    TEST_ASSERT(Exec_GetFunctionGroupState(EXEC_FG_PERCEPTION, &state) == CORE_E_OK);
    TEST_ASSERT(state == EXEC_FG_PERCEPTION_STATE_STANDBY);
    TEST_ASSERT(exec_testCount(EXEC_TEST_EVENT_FG_LEAVE, EXEC_FG_PERCEPTION, EXEC_FG_STATE_OFF) == 1U);
    TEST_ASSERT(exec_testCount(EXEC_TEST_EVENT_FG_ENTER, EXEC_FG_PERCEPTION, EXEC_FG_PERCEPTION_STATE_STANDBY) == 1U);

    /* Standby -> Active is listed. */
    TEST_ASSERT(Exec_SetFunctionGroupState(EXEC_FG_PERCEPTION, EXEC_FG_PERCEPTION_STATE_ACTIVE) == CORE_E_OK);
    TEST_ASSERT(Exec_MainFunction() == CORE_E_OK);
    TEST_ASSERT(Exec_GetFunctionGroupState(EXEC_FG_PERCEPTION, &state) == CORE_E_OK);
    TEST_ASSERT(state == EXEC_FG_PERCEPTION_STATE_ACTIVE);

    /* Active -> Off is always allowed, Off -> Active is not listed. */
    TEST_ASSERT(Exec_SetFunctionGroupState(EXEC_FG_PERCEPTION, EXEC_FG_STATE_OFF) == CORE_E_OK);
    TEST_ASSERT(Exec_MainFunction() == CORE_E_OK);
    TEST_ASSERT(Exec_SetFunctionGroupState(EXEC_FG_PERCEPTION, EXEC_FG_PERCEPTION_STATE_ACTIVE) == CORE_E_NOT_ALLOWED);
}

/* A group without a handler changes state without callbacks. */
static void exec_no_handler_body(void)
{
    Exec_FgStateType state = EXEC_FG_STATE_OFF;
    uint32_t countBefore = exec_testRecordCount;

    TEST_ASSERT(Exec_SetFunctionGroupState(EXEC_FG_UPDATE, EXEC_FG_UPDATE_STATE_FLASHING) == CORE_E_OK);
    TEST_ASSERT(Exec_MainFunction() == CORE_E_OK);
    TEST_ASSERT(Exec_GetFunctionGroupState(EXEC_FG_UPDATE, &state) == CORE_E_OK);
    TEST_ASSERT(state == EXEC_FG_UPDATE_STATE_FLASHING);
    TEST_ASSERT(exec_testRecordCount == countBefore);

    TEST_ASSERT(Exec_SetFunctionGroupState(EXEC_FG_UPDATE, EXEC_FG_STATE_OFF) == CORE_E_OK);
    TEST_ASSERT(Exec_MainFunction() == CORE_E_OK);
}

/* A failing enter sends the group to Off and calls enter for Off. */
static void exec_enter_failure_body(void)
{
    Exec_FgStateType state = EXEC_FG_STATE_OFF;

    exec_testRecordCount = 0U;
    exec_testFailFlashing = 1U;
    TEST_ASSERT(Exec_SetStateHandler(EXEC_FG_UPDATE, &exec_testStateHandler) == CORE_E_OK);
    TEST_ASSERT(Exec_SetFunctionGroupState(EXEC_FG_UPDATE, EXEC_FG_UPDATE_STATE_FLASHING) == CORE_E_OK);
    TEST_ASSERT(Exec_MainFunction() == CORE_E_OK);
    exec_testFailFlashing = 0U;

    TEST_ASSERT(Exec_GetFunctionGroupState(EXEC_FG_UPDATE, &state) == CORE_E_OK);
    TEST_ASSERT(state == EXEC_FG_STATE_OFF);
    TEST_ASSERT(exec_testCount(EXEC_TEST_EVENT_FG_ENTER, EXEC_FG_UPDATE, EXEC_FG_UPDATE_STATE_FLASHING) == 1U);
    TEST_ASSERT(exec_testCount(EXEC_TEST_EVENT_FG_LEAVE, EXEC_FG_UPDATE, EXEC_FG_UPDATE_STATE_FLASHING) == 1U);
    TEST_ASSERT(exec_testCount(EXEC_TEST_EVENT_FG_ENTER, EXEC_FG_UPDATE, EXEC_FG_STATE_OFF) == 1U);
}

/* The machine goes Startup -> Running -> Restart -> Startup -> Shutdown. */
static void exec_machine_body(void)
{
    Exec_MachineStateType state = EXEC_MACHINE_SHUTDOWN;

    exec_testRecordCount = 0U;
    TEST_ASSERT(Exec_SetMachineHandler(&exec_testMachineHandler) == CORE_E_OK);

    TEST_ASSERT(Exec_SetMachineState(EXEC_MACHINE_RESTART) == CORE_E_NOT_ALLOWED);
    TEST_ASSERT(Exec_SetMachineState(EXEC_MACHINE_RUNNING) == CORE_E_OK);
    TEST_ASSERT(Exec_SetMachineState(EXEC_MACHINE_SHUTDOWN) == CORE_E_BUSY);
    TEST_ASSERT(Exec_MainFunction() == CORE_E_OK);
    TEST_ASSERT(Exec_GetMachineState(&state) == CORE_E_OK);
    TEST_ASSERT(state == EXEC_MACHINE_RUNNING);
    TEST_ASSERT(exec_testCount(EXEC_TEST_EVENT_MACHINE_LEAVE, 0U, (uint8_t)EXEC_MACHINE_STARTUP) == 1U);
    TEST_ASSERT(exec_testCount(EXEC_TEST_EVENT_MACHINE_ENTER, 0U, (uint8_t)EXEC_MACHINE_RUNNING) == 1U);

    TEST_ASSERT(Exec_SetMachineState(EXEC_MACHINE_STARTUP) == CORE_E_NOT_ALLOWED);
    TEST_ASSERT(Exec_SetMachineState(EXEC_MACHINE_RESTART) == CORE_E_OK);
    TEST_ASSERT(Exec_MainFunction() == CORE_E_OK);
    TEST_ASSERT(Exec_GetMachineState(&state) == CORE_E_OK);
    TEST_ASSERT(state == EXEC_MACHINE_RESTART);

    TEST_ASSERT(Exec_SetMachineState(EXEC_MACHINE_RUNNING) == CORE_E_NOT_ALLOWED);
    TEST_ASSERT(Exec_SetMachineState(EXEC_MACHINE_STARTUP) == CORE_E_OK);
    TEST_ASSERT(Exec_MainFunction() == CORE_E_OK);
    TEST_ASSERT(Exec_GetMachineState(&state) == CORE_E_OK);
    TEST_ASSERT(state == EXEC_MACHINE_STARTUP);

    TEST_ASSERT(Exec_SetMachineState(EXEC_MACHINE_SHUTDOWN) == CORE_E_OK);
    TEST_ASSERT(Exec_MainFunction() == CORE_E_OK);
    TEST_ASSERT(Exec_GetMachineState(&state) == CORE_E_OK);
    TEST_ASSERT(state == EXEC_MACHINE_SHUTDOWN);
    TEST_ASSERT(Exec_SetMachineState(EXEC_MACHINE_RUNNING) == CORE_E_NOT_ALLOWED);
}

int test_exec(void)
{
    int failures = Test_RunSuite("exec_uninitialized", exec_uninitialized_body);
    failures += Test_RunSuite("exec_init", exec_init_body);
    failures += Test_RunSuite("exec_transition", exec_transition_body);
    failures += Test_RunSuite("exec_no_handler", exec_no_handler_body);
    failures += Test_RunSuite("exec_enter_failure", exec_enter_failure_body);
    failures += Test_RunSuite("exec_machine", exec_machine_body);

    return failures;
}
