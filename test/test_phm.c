/**
 * @file test_phm.c
 * @module Test
 * @brief Unit tests of the process health monitoring.
 * @srs SRS_Phm_00001, SRS_Phm_00002, SRS_Phm_00003, SRS_Phm_00004, SRS_Phm_00005
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */
#include <string.h>

#include "Osal.h"
#include "Phm.h"
#include "harness.h"
#include "tests.h"

/** Entity identifiers of the tests. */
#define PHM_TEST_A 1U
#define PHM_TEST_B 2U

/** Checkpoints of the tests. */
#define PHM_CP_CYCLE 10U
#define PHM_CP_START 11U
#define PHM_CP_END 12U

static uint8_t phmFailedEntity;
static Phm_FailureType phmFailure;
static uint8_t phmFailedCheckpoint;
static uint32_t phmReactions;

/**
 * @brief Records a reaction.
 * @param entityId Entity that failed.
 * @param failure Why it failed.
 * @param checkpointId Checkpoint involved.
 * @param context Context of the configuration.
 */
static void phmOnReaction(uint8_t entityId, Phm_FailureType failure, uint8_t checkpointId, void * context)
{
    TEST_ASSERT(context == (void *)0x77U);
    phmFailedEntity = entityId;
    phmFailure = failure;
    phmFailedCheckpoint = checkpointId;
    phmReactions++;
}

/** Alive supervision of the test entities. */
static const Phm_AliveConfigType phmAliveA[1] = { { PHM_CP_CYCLE, 100U } };
/** Deadlines of the test entities. */
static const Phm_DeadlineConfigType phmDeadlinesA[1] = { { PHM_CP_START, PHM_CP_END, 5U, 40U } };
/** Allowed transitions of the test entities. */
static const Phm_LogicalConfigType phmLogicalA[3] = {
    { PHM_CHECKPOINT_ANY, PHM_CP_CYCLE },
    { PHM_CP_CYCLE, PHM_CP_START },
    { PHM_CP_START, PHM_CP_END }
};

/**
 * @brief Builds the configuration of the tests.
 * @param config Receives two entities.
 * @param[out] entities Entity array the configuration points to.
 */
static void phmBuildConfig(Phm_ConfigType * config, Phm_EntityConfigType * entities)
{
    (void)memset(entities, 0, sizeof(*entities) * 2U);
    entities[0].entityId = (uint8_t)PHM_TEST_A;
    entities[0].alive = phmAliveA;
    entities[0].aliveCount = 1U;
    entities[0].deadlines = phmDeadlinesA;
    entities[0].deadlineCount = 1U;
    entities[0].logical = phmLogicalA;
    entities[0].logicalCount = 3U;
    entities[1].entityId = (uint8_t)PHM_TEST_B;

    (void)memset(config, 0, sizeof(*config));
    config->entities = entities;
    config->entityCount = 2U;
    config->reaction = phmOnReaction;
    config->reactionContext = (void *)0x77U;
}

static void phm_init_body(void)
{
    Phm_Type phm;
    Phm_ConfigType config;
    Phm_EntityConfigType entities[2];
    uint32_t total = 0U;
    uint32_t failures = 0U;

    phmBuildConfig(&config, entities);
    TEST_ASSERT(Phm_Init(NULL, &config) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Phm_Init(&phm, NULL) == CORE_E_INVALID_ARG);
    config.reaction = NULL;
    TEST_ASSERT(Phm_Init(&phm, &config) == CORE_E_INVALID_ARG);
    config.reaction = phmOnReaction;
    entities[1].entityId = (uint8_t)PHM_TEST_A;
    TEST_ASSERT(Phm_Init(&phm, &config) == CORE_E_RESOURCE_UNAVAILABLE);
    entities[1].entityId = (uint8_t)PHM_TEST_B;
    entities[0].aliveCount = PHM_ALIVE_MAX + 1U;
    TEST_ASSERT(Phm_Init(&phm, &config) == CORE_E_OUT_OF_RANGE);
    entities[0].aliveCount = 1U;
    entities[0].alive = NULL;
    TEST_ASSERT(Phm_Init(&phm, &config) == CORE_E_INVALID_ARG);
    entities[0].alive = phmAliveA;

    TEST_ASSERT(Phm_Init(&phm, &config) == CORE_E_OK);
    TEST_ASSERT(Phm_GetState(&phm, (uint8_t)PHM_TEST_A) == PHM_STATE_OK);
    TEST_ASSERT(Phm_GetState(&phm, (uint8_t)PHM_TEST_B) == PHM_STATE_OK);
    TEST_ASSERT(Phm_GetState(&phm, 9U) == PHM_STATE_DISABLED);
    TEST_ASSERT(Phm_GetState(NULL, (uint8_t)PHM_TEST_A) == PHM_STATE_DISABLED);
    TEST_ASSERT(Phm_GetFailureCount(&phm, &total, &failures, (uint8_t)PHM_TEST_A) == CORE_E_OK);
    TEST_ASSERT((total == 0U) && (failures == 0U));
    TEST_ASSERT(Phm_GetFailureCount(&phm, &total, &failures, 9U) == CORE_E_NOT_FOUND);
    TEST_ASSERT(Phm_GetFailureCount(NULL, &total, NULL, 0U) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Phm_Checkpoint(&phm, 9U, 1U) == CORE_E_NOT_FOUND);
    TEST_ASSERT(Phm_Checkpoint(NULL, 0U, 1U) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Phm_Restart(&phm, 9U) == CORE_E_NOT_FOUND);
}

static void phm_alive_body(void)
{
    Phm_Type phm;
    Phm_ConfigType config;
    Phm_EntityConfigType entities[2];

    phmBuildConfig(&config, entities);
    TEST_ASSERT(Phm_Init(&phm, &config) == CORE_E_OK);
    phmReactions = 0U;

    /* The cycle checkpoint keeps the entity alive across two timeouts. */
    TEST_ASSERT(Phm_Checkpoint(&phm, (uint8_t)PHM_TEST_A, (uint8_t)PHM_CP_CYCLE) == CORE_E_OK);
    (void)Osal_SleepMs(10U);
    TEST_ASSERT(Phm_MainFunction(&phm) == CORE_E_OK);
    TEST_ASSERT(Phm_GetState(&phm, (uint8_t)PHM_TEST_A) == PHM_STATE_OK);
    TEST_ASSERT(Phm_Checkpoint(&phm, (uint8_t)PHM_TEST_A, (uint8_t)PHM_CP_CYCLE) == CORE_E_OK);
    (void)Osal_SleepMs(10U);
    TEST_ASSERT(Phm_MainFunction(&phm) == CORE_E_OK);
    TEST_ASSERT(Phm_GetState(&phm, (uint8_t)PHM_TEST_A) == PHM_STATE_OK);

    /* Without the checkpoint the entity fails once and freezes. */
    (void)Osal_SleepMs(150U);
    TEST_ASSERT(Phm_MainFunction(&phm) == CORE_E_OK);
    TEST_ASSERT(Phm_GetState(&phm, (uint8_t)PHM_TEST_A) == PHM_STATE_FAILED);
    TEST_ASSERT(phmReactions == 1U);
    TEST_ASSERT(phmFailedEntity == (uint8_t)PHM_TEST_A);
    TEST_ASSERT(phmFailure == PHM_FAILURE_ALIVE_TIMEOUT);
    TEST_ASSERT(phmFailedCheckpoint == (uint8_t)PHM_CP_CYCLE);
    TEST_ASSERT(Phm_MainFunction(&phm) == CORE_E_OK);
    TEST_ASSERT(phmReactions == 1U);
    TEST_ASSERT(Phm_Checkpoint(&phm, (uint8_t)PHM_TEST_A, (uint8_t)PHM_CP_CYCLE) == CORE_E_OK);
    TEST_ASSERT(phmReactions == 1U);

    /* A restart clears the failure; the failure counter keeps the history. */
    TEST_ASSERT(Phm_Restart(&phm, (uint8_t)PHM_TEST_A) == CORE_E_OK);
    TEST_ASSERT(Phm_GetState(&phm, (uint8_t)PHM_TEST_A) == PHM_STATE_OK);
    {
        uint32_t total = 0U;
        uint32_t failures = 0U;
        TEST_ASSERT(Phm_GetFailureCount(&phm, &total, &failures, (uint8_t)PHM_TEST_A) == CORE_E_OK);
        TEST_ASSERT((total == 1U) && (failures == 1U));
    }

    /* A disabled entity is not supervised. */
    TEST_ASSERT(Phm_SetEnabled(&phm, (uint8_t)PHM_TEST_A, 0U) == CORE_E_OK);
    TEST_ASSERT(Phm_GetState(&phm, (uint8_t)PHM_TEST_A) == PHM_STATE_DISABLED);
    (void)Osal_SleepMs(30U);
    TEST_ASSERT(Phm_MainFunction(&phm) == CORE_E_OK);
    TEST_ASSERT(Phm_GetState(&phm, (uint8_t)PHM_TEST_A) == PHM_STATE_DISABLED);
    TEST_ASSERT(Phm_SetEnabled(&phm, (uint8_t)PHM_TEST_A, 1U) == CORE_E_OK);
    TEST_ASSERT(Phm_GetState(&phm, (uint8_t)PHM_TEST_A) == PHM_STATE_OK);
    TEST_ASSERT(Phm_SetEnabled(&phm, 9U, 1U) == CORE_E_NOT_FOUND);
    TEST_ASSERT(Phm_SetEnabled(NULL, 0U, 0U) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Phm_MainFunction(NULL) == CORE_E_INVALID_ARG);
}

static void phm_deadline_body(void)
{
    Phm_Type phm;
    Phm_ConfigType config;
    Phm_EntityConfigType entities[2];

    phmBuildConfig(&config, entities);
    TEST_ASSERT(Phm_Init(&phm, &config) == CORE_E_OK);
    phmReactions = 0U;

    /* Too early: the end checkpoint arrives before the minimum. */
    TEST_ASSERT(Phm_Checkpoint(&phm, (uint8_t)PHM_TEST_A, (uint8_t)PHM_CP_CYCLE) == CORE_E_OK);
    TEST_ASSERT(Phm_Checkpoint(&phm, (uint8_t)PHM_TEST_A, (uint8_t)PHM_CP_START) == CORE_E_OK);
    TEST_ASSERT(Phm_Checkpoint(&phm, (uint8_t)PHM_TEST_A, (uint8_t)PHM_CP_END) == CORE_E_OK);
    TEST_ASSERT(phmReactions == 1U);
    TEST_ASSERT(phmFailure == PHM_FAILURE_DEADLINE_EARLY);
    TEST_ASSERT(Phm_GetState(&phm, (uint8_t)PHM_TEST_A) == PHM_STATE_FAILED);

    /* Too late: the end checkpoint does not arrive within the maximum. */
    TEST_ASSERT(Phm_Restart(&phm, (uint8_t)PHM_TEST_A) == CORE_E_OK);
    TEST_ASSERT(Phm_Checkpoint(&phm, (uint8_t)PHM_TEST_A, (uint8_t)PHM_CP_CYCLE) == CORE_E_OK);
    TEST_ASSERT(Phm_Checkpoint(&phm, (uint8_t)PHM_TEST_A, (uint8_t)PHM_CP_START) == CORE_E_OK);
    (void)Osal_SleepMs(50U);
    TEST_ASSERT(Phm_MainFunction(&phm) == CORE_E_OK);
    TEST_ASSERT(phmReactions == 2U);
    TEST_ASSERT(phmFailure == PHM_FAILURE_DEADLINE_TIMEOUT);
    TEST_ASSERT(phmFailedCheckpoint == (uint8_t)PHM_CP_END);

    /* In the window: the cycle is fresh, the deadline closes and nothing fails. */
    TEST_ASSERT(Phm_Restart(&phm, (uint8_t)PHM_TEST_A) == CORE_E_OK);
    TEST_ASSERT(Phm_Checkpoint(&phm, (uint8_t)PHM_TEST_A, (uint8_t)PHM_CP_CYCLE) == CORE_E_OK);
    TEST_ASSERT(Phm_Checkpoint(&phm, (uint8_t)PHM_TEST_A, (uint8_t)PHM_CP_START) == CORE_E_OK);
    (void)Osal_SleepMs(10U);
    TEST_ASSERT(Phm_Checkpoint(&phm, (uint8_t)PHM_TEST_A, (uint8_t)PHM_CP_END) == CORE_E_OK);
    TEST_ASSERT(Phm_MainFunction(&phm) == CORE_E_OK);
    TEST_ASSERT(phmReactions == 2U);
    TEST_ASSERT(Phm_GetState(&phm, (uint8_t)PHM_TEST_A) == PHM_STATE_OK);
}

static void phm_logical_body(void)
{
    Phm_Type phm;
    Phm_ConfigType config;
    Phm_EntityConfigType entities[2];

    phmBuildConfig(&config, entities);
    TEST_ASSERT(Phm_Init(&phm, &config) == CORE_E_OK);
    phmReactions = 0U;

    /* After the cycle only the start may follow. */
    TEST_ASSERT(Phm_Checkpoint(&phm, (uint8_t)PHM_TEST_A, (uint8_t)PHM_CP_CYCLE) == CORE_E_OK);
    TEST_ASSERT(Phm_Checkpoint(&phm, (uint8_t)PHM_TEST_A, (uint8_t)PHM_CP_END) == CORE_E_OK);
    TEST_ASSERT(phmReactions == 1U);
    TEST_ASSERT(phmFailure == PHM_FAILURE_LOGICAL);
    TEST_ASSERT(phmFailedCheckpoint == (uint8_t)PHM_CP_END);
    TEST_ASSERT(Phm_GetState(&phm, (uint8_t)PHM_TEST_A) == PHM_STATE_FAILED);

    /* The allowed order passes (the deadline needs its minimum). */
    TEST_ASSERT(Phm_Restart(&phm, (uint8_t)PHM_TEST_A) == CORE_E_OK);
    TEST_ASSERT(Phm_Checkpoint(&phm, (uint8_t)PHM_TEST_A, (uint8_t)PHM_CP_CYCLE) == CORE_E_OK);
    TEST_ASSERT(Phm_Checkpoint(&phm, (uint8_t)PHM_TEST_A, (uint8_t)PHM_CP_START) == CORE_E_OK);
    (void)Osal_SleepMs(10U);
    TEST_ASSERT(Phm_Checkpoint(&phm, (uint8_t)PHM_TEST_A, (uint8_t)PHM_CP_END) == CORE_E_OK);
    TEST_ASSERT(phmReactions == 1U);
    TEST_ASSERT(Phm_GetState(&phm, (uint8_t)PHM_TEST_A) == PHM_STATE_OK);

    /* An entity without logical supervision accepts any order. */
    TEST_ASSERT(Phm_Checkpoint(&phm, (uint8_t)PHM_TEST_B, 200U) == CORE_E_OK);
    TEST_ASSERT(Phm_Checkpoint(&phm, (uint8_t)PHM_TEST_B, 3U) == CORE_E_OK);
    TEST_ASSERT(Phm_GetState(&phm, (uint8_t)PHM_TEST_B) == PHM_STATE_OK);
}

int test_phm(void)
{
    int failures = Test_RunSuite("phm_init", phm_init_body);
    failures += Test_RunSuite("phm_alive", phm_alive_body);
    failures += Test_RunSuite("phm_deadline", phm_deadline_body);
    failures += Test_RunSuite("phm_logical", phm_logical_body);
    return failures;
}
