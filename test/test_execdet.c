/**
 * @file test_execdet.c
 * @module Test
 * @brief Unit tests of deterministic execution.
 * @srs SRS_ExecDet_00001, SRS_ExecDet_00002, SRS_ExecDet_00003, SRS_ExecDet_00004, SRS_ExecDet_00005, SRS_ExecDet_00006, SRS_ExecDet_00007
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */
#include <string.h>

#include "ExecDet.h"
#include "Osal.h"
#include "harness.h"
#include "tests.h"

/** Cycle time of the periodic clients in the tests: five milliseconds. */
#define EXECDET_TEST_CYCLE 5000000ULL

/** Tolerance of the host scheduler in nanoseconds. */
#define EXECDET_TEST_TOLERANCE 2000000ULL

/** Elements of the containers in the tests. */
#define EXECDET_TEST_ELEMENTS 40U

/** Master shared by the bound clients of a test. */
static ExecDetMaster_Type execdetMaster;

/** Serializes the calls of the channel: the master is not reentrant on its own. */
static Osal_MutexType execdetChannel;

/** Fills a standalone periodic configuration. */
static void execdetConfig(ExecDet_ConfigType * config, uint32_t workers)
{
    (void)memset(config, 0, sizeof(*config));
    config->cycleTimeNs = EXECDET_TEST_CYCLE;
    config->runLoopCount = 3U;
    config->randomSeed = 0x123456789ABCDEF0ULL;
    config->workerCount = workers;
}

/**
 * @brief Transport of a client bound to the shared master.
 * @param request Request of the client.
 * @param response Receives the response of the round.
 * @param context Client number as a pointer.
 * @return CORE_E_OK when the round closed, otherwise the error of the master.
 */
static Core_ErrorType execdetTransport(const ExecDet_SyncRequestType * request, ExecDet_SyncResponseType * response,
                                       void * context)
{
    Core_ErrorType result;

    uint16_t clientId = (uint16_t)((uintptr_t)context & 0xFFU);

    /* A real channel blocks until the master answered: ask again until the round of this client closed. */
    do
    {
        (void)Osal_MutexLock(&execdetChannel);
        result = ExecDetMaster_Request(&execdetMaster, clientId, request, response);
        (void)Osal_MutexUnlock(&execdetChannel);
        if (result == CORE_E_BUSY)
        {
            (void)Osal_SleepMs(1U);
        }
    } while (result == CORE_E_BUSY);

    return result;
}

/**
 * @brief Runs the three cycles before the first kRun.
 * @param client Instance.
 */
static void execdetReachRun(ExecDet_Type * client)
{
    ExecDet_ActivationType activation = EXECDET_ACTIVATION_TERMINATE;

    TEST_ASSERT(ExecDet_WaitForActivation(client, &activation) == CORE_E_OK);
    TEST_ASSERT(activation == EXECDET_ACTIVATION_REGISTER_SERVICES);
    TEST_ASSERT(ExecDet_WaitForActivation(client, &activation) == CORE_E_OK);
    TEST_ASSERT(activation == EXECDET_ACTIVATION_SERVICE_DISCOVERY);
    TEST_ASSERT(ExecDet_WaitForActivation(client, &activation) == CORE_E_OK);
    TEST_ASSERT(activation == EXECDET_ACTIVATION_INIT);
}

/**
 * @brief Receives the elements processed by the pool.
 * @param work Element of the container.
 */
static void execdetWorker(const ExecDet_WorkType * work)
{
    uint32_t * hits = (uint32_t *)work->context;
    uint32_t * element = (uint32_t *)work->element;

    element[0] = work->random;
    element[1] = work->index;
    hits[work->index]++;
}

/**
 * @brief Sleeps longer than the cycle time.
 * @param work Ignored.
 */
static void execdetSlowWorker(const ExecDet_WorkType * work)
{
    (void)work;
    (void)Osal_SleepMs(1U);
}

/* Validates the configuration and the sequence of the activations. */
static void execdet_init_body(void)
{
    ExecDet_Type client;
    ExecDet_ConfigType config;
    ExecDet_ActivationType activation = EXECDET_ACTIVATION_TERMINATE;
    uint64_t timeNs = 0U;
    uint32_t value;

    (void)memset(&config, 0, sizeof(config));
    TEST_ASSERT(ExecDet_Init(NULL, &config) == CORE_E_INVALID_ARG);
    TEST_ASSERT(ExecDet_Init(&client, NULL) == CORE_E_INVALID_ARG);

    execdetConfig(&config, EXECDET_WORKER_MAX + 1U);
    TEST_ASSERT(ExecDet_Init(&client, &config) == CORE_E_OUT_OF_RANGE);

    execdetConfig(&config, 0U);
    config.cycleTimeNs = 0U;
    TEST_ASSERT(ExecDet_Init(&client, &config) == CORE_E_INVALID_ARG);

    execdetConfig(&config, 0U);
    TEST_ASSERT(ExecDet_Init(&client, &config) == CORE_E_OK);

    /* The time stamps and the random numbers exist only inside a kRun cycle. */
    TEST_ASSERT(ExecDet_GetActivationTime(&client, &timeNs) == CORE_E_NOT_ALLOWED);
    TEST_ASSERT(ExecDet_GetNextActivationTime(&client, &timeNs) == CORE_E_NOT_ALLOWED);
    TEST_ASSERT(ExecDet_GetRandom(&client, &value) == CORE_E_NOT_ALLOWED);

    execdetReachRun(&client);
    TEST_ASSERT(ExecDet_WaitForActivation(&client, &activation) == CORE_E_OK);
    TEST_ASSERT(activation == EXECDET_ACTIVATION_RUN);
    TEST_ASSERT(ExecDet_GetActivationTime(&client, &timeNs) == CORE_E_OK);
    TEST_ASSERT(ExecDet_GetStats(&client, NULL) == CORE_E_INVALID_ARG);
    TEST_ASSERT(ExecDet_Deinit(&client) == CORE_E_OK);
    TEST_ASSERT(ExecDet_Deinit(NULL) == CORE_E_INVALID_ARG);
}

/* Periodic clients: three kRun cycles on the grid, then TERMINATE. */
static void execdet_periodic_body(void)
{
    ExecDet_Type client;
    ExecDet_ConfigType config;
    ExecDet_ActivationType activation = EXECDET_ACTIVATION_TERMINATE;
    ExecDet_StatsType stats;
    uint64_t firstNs = 0U;
    uint64_t secondNs = 0U;
    uint64_t nextNs = 0U;

    execdetConfig(&config, 0U);
    TEST_ASSERT(ExecDet_Init(&client, &config) == CORE_E_OK);
    execdetReachRun(&client);

    TEST_ASSERT(ExecDet_WaitForActivation(&client, &activation) == CORE_E_OK);
    TEST_ASSERT(activation == EXECDET_ACTIVATION_RUN);
    TEST_ASSERT(ExecDet_GetActivationTime(&client, &firstNs) == CORE_E_OK);
    TEST_ASSERT(ExecDet_GetNextActivationTime(&client, &nextNs) == CORE_E_OK);
    TEST_ASSERT(nextNs == (firstNs + EXECDET_TEST_CYCLE));

    /* The time stamps do not change within the cycle. */
    (void)Osal_SleepMs(1U);
    TEST_ASSERT(ExecDet_GetActivationTime(&client, &secondNs) == CORE_E_OK);
    TEST_ASSERT(secondNs == firstNs);

    TEST_ASSERT(ExecDet_WaitForActivation(&client, &activation) == CORE_E_OK);
    TEST_ASSERT(activation == EXECDET_ACTIVATION_RUN);
    TEST_ASSERT(ExecDet_GetActivationTime(&client, &secondNs) == CORE_E_OK);
    /* The second activation is on the grid: the wait does not drift by the sleep above. */
    TEST_ASSERT(secondNs == nextNs);

    TEST_ASSERT(ExecDet_WaitForActivation(&client, &activation) == CORE_E_OK);
    TEST_ASSERT(activation == EXECDET_ACTIVATION_RUN);
    TEST_ASSERT(ExecDet_WaitForActivation(&client, &activation) == CORE_E_OK);
    TEST_ASSERT(activation == EXECDET_ACTIVATION_TERMINATE);
    TEST_ASSERT(ExecDet_WaitForActivation(&client, &activation) == CORE_E_OK);
    TEST_ASSERT(activation == EXECDET_ACTIVATION_TERMINATE);
    TEST_ASSERT(ExecDet_GetActivationTime(&client, &firstNs) == CORE_E_NOT_ALLOWED);

    (void)memset(&stats, 0, sizeof(stats));
    TEST_ASSERT(ExecDet_GetStats(&client, &stats) == CORE_E_OK);
    TEST_ASSERT(stats.runCycles == 3U);
    TEST_ASSERT(stats.overruns == 0U);

    TEST_ASSERT(ExecDet_Deinit(&client) == CORE_E_OK);
}

/* A cycle longer than the cycle time is reported as an overrun and still starts on the grid. */
static void execdet_overrun_body(void)
{
    ExecDet_Type client;
    ExecDet_ConfigType config;
    ExecDet_ActivationType activation = EXECDET_ACTIVATION_TERMINATE;
    ExecDet_StatsType stats;

    execdetConfig(&config, 0U);
    config.cycleTimeNs = 20000000ULL;
    config.runLoopCount = 0U;
    TEST_ASSERT(ExecDet_Init(&client, &config) == CORE_E_OK);
    execdetReachRun(&client);

    TEST_ASSERT(ExecDet_WaitForActivation(&client, &activation) == CORE_E_OK);
    TEST_ASSERT(activation == EXECDET_ACTIVATION_RUN);
    (void)Osal_SleepMs(25U);

    TEST_ASSERT(ExecDet_WaitForActivation(&client, &activation) == CORE_E_TIMEOUT);
    TEST_ASSERT(activation == EXECDET_ACTIVATION_RUN);

    (void)memset(&stats, 0, sizeof(stats));
    TEST_ASSERT(ExecDet_GetStats(&client, &stats) == CORE_E_OK);
    TEST_ASSERT(stats.overruns == 1U);
    TEST_ASSERT(stats.maxCycleNs >= 25000000ULL);
    /* The grid was not moved: the second activation was late by the overrun. */
    TEST_ASSERT(stats.maxLatenessNs >= 5000000ULL);

    /* The grid was not moved: the next activation waits for its own nominal time and is on time. */
    TEST_ASSERT(ExecDet_WaitForActivation(&client, &activation) == CORE_E_OK);
    TEST_ASSERT(activation == EXECDET_ACTIVATION_RUN);

    TEST_ASSERT(ExecDet_Deinit(&client) == CORE_E_OK);
}

/* The random numbers depend only on the seed. */
static void execdet_random_body(void)
{
    ExecDet_Type client;
    ExecDet_ConfigType config;
    ExecDet_ActivationType activation;
    uint32_t first[4];
    uint32_t again[4];
    uint32_t index;

    execdetConfig(&config, 0U);
    config.runLoopCount = 0U;
    TEST_ASSERT(ExecDet_Init(&client, &config) == CORE_E_OK);
    execdetReachRun(&client);
    (void)ExecDet_WaitForActivation(&client, &activation);

    for (index = 0U; index < 4U; index++)
    {
        TEST_ASSERT(ExecDet_GetRandom(&client, &first[index]) == CORE_E_OK);
    }

    TEST_ASSERT(ExecDet_SetRandomSeed(&client, config.randomSeed) == CORE_E_OK);

    for (index = 0U; index < 4U; index++)
    {
        TEST_ASSERT(ExecDet_GetRandom(&client, &again[index]) == CORE_E_OK);
        TEST_ASSERT(again[index] == first[index]);
    }

    TEST_ASSERT(ExecDet_SetRandomSeed(&client, config.randomSeed + 1U) == CORE_E_OK);
    TEST_ASSERT(ExecDet_GetRandom(&client, &again[0]) == CORE_E_OK);
    TEST_ASSERT(again[0] != first[0]);

    TEST_ASSERT(ExecDet_Deinit(&client) == CORE_E_OK);
}

/* The pool processes every element once; the random numbers do not depend on the worker count. */
static void execdet_pool_body(void)
{
    ExecDet_Type client;
    ExecDet_ConfigType config;
    ExecDet_ActivationType activation;
    uint32_t elements[EXECDET_TEST_ELEMENTS][2];
    uint32_t hits[EXECDET_TEST_ELEMENTS];
    uint32_t expected[EXECDET_TEST_ELEMENTS];
    uint32_t index;

    /* Reference: the calling thread processes the container. */
    execdetConfig(&config, 0U);
    config.runLoopCount = 0U;
    TEST_ASSERT(ExecDet_Init(&client, &config) == CORE_E_OK);
    execdetReachRun(&client);
    (void)ExecDet_WaitForActivation(&client, &activation);
    (void)memset(hits, 0, sizeof(hits));
    TEST_ASSERT(ExecDet_RunWorkerPool(&client, execdetWorker, elements, 8U, EXECDET_TEST_ELEMENTS, hits) == CORE_E_OK);

    for (index = 0U; index < EXECDET_TEST_ELEMENTS; index++)
    {
        TEST_ASSERT(hits[index] == 1U);
        TEST_ASSERT(elements[index][1] == index);
        expected[index] = elements[index][0];
    }

    TEST_ASSERT(ExecDet_RunWorkerPool(&client, NULL, elements, 8U, 1U, hits) == CORE_E_INVALID_ARG);
    TEST_ASSERT(ExecDet_RunWorkerPool(&client, execdetWorker, NULL, 8U, 1U, hits) == CORE_E_INVALID_ARG);
    TEST_ASSERT(ExecDet_RunWorkerPool(&client, execdetWorker, elements, 0U, 1U, hits) == CORE_E_INVALID_ARG);
    /* An empty container is not an error. */
    TEST_ASSERT(ExecDet_RunWorkerPool(&client, execdetWorker, NULL, 0U, 0U, hits) == CORE_E_OK);
    TEST_ASSERT(ExecDet_Deinit(&client) == CORE_E_OK);

    /* Four workers, the same seed and cycle: the same random numbers per element. */
    execdetConfig(&config, 4U);
    config.runLoopCount = 0U;
    TEST_ASSERT(ExecDet_Init(&client, &config) == CORE_E_OK);
    execdetReachRun(&client);
    (void)ExecDet_WaitForActivation(&client, &activation);
    (void)memset(hits, 0, sizeof(hits));
    (void)memset(elements, 0, sizeof(elements));
    TEST_ASSERT(ExecDet_RunWorkerPool(&client, execdetWorker, elements, 8U, EXECDET_TEST_ELEMENTS, hits) == CORE_E_OK);

    for (index = 0U; index < EXECDET_TEST_ELEMENTS; index++)
    {
        TEST_ASSERT(hits[index] == 1U);
        TEST_ASSERT(elements[index][1] == index);
        TEST_ASSERT(elements[index][0] == expected[index]);
    }

    /* A worker slower than the others does not change the result of the next container. */
    TEST_ASSERT(ExecDet_RunWorkerPool(&client, execdetSlowWorker, elements, 8U, EXECDET_TEST_ELEMENTS, hits) == CORE_E_OK);
    (void)memset(hits, 0, sizeof(hits));
    TEST_ASSERT(ExecDet_RunWorkerPool(&client, execdetWorker, elements, 8U, EXECDET_TEST_ELEMENTS, hits) == CORE_E_OK);

    for (index = 0U; index < EXECDET_TEST_ELEMENTS; index++)
    {
        TEST_ASSERT(hits[index] == 1U);
        TEST_ASSERT(elements[index][0] == expected[index]);
    }

    TEST_ASSERT(ExecDet_Deinit(&client) == CORE_E_OK);
}

/* The master closes a round with M of N requests and answers late clients with the same response. */
static void execdet_master_body(void)
{
    ExecDetMaster_Type master;
    ExecDetMaster_ConfigType config;
    ExecDet_SyncRequestType request;
    ExecDet_SyncResponseType response;
    ExecDet_SyncResponseType late;
    uint64_t nowNs = 0U;

    (void)memset(&request, 0, sizeof(request));
    (void)memset(&config, 0, sizeof(config));

    TEST_ASSERT(ExecDetMaster_Init(NULL, &config) == CORE_E_INVALID_ARG);
    TEST_ASSERT(ExecDetMaster_Init(&master, NULL) == CORE_E_INVALID_ARG);
    config.clientCount = 0U;
    TEST_ASSERT(ExecDetMaster_Init(&master, &config) == CORE_E_INVALID_ARG);
    config.clientCount = EXECDET_CLIENT_MAX + 1U;
    TEST_ASSERT(ExecDetMaster_Init(&master, &config) == CORE_E_INVALID_ARG);
    config.clientCount = 3U;
    config.minRequests = 4U;
    TEST_ASSERT(ExecDetMaster_Init(&master, &config) == CORE_E_INVALID_ARG);

    config.minRequests = 2U;
    config.cycleTimeNs = EXECDET_TEST_CYCLE;
    config.runLoopCount = 4U;
    (void)Osal_ClockGetNs(&nowNs);
    config.firstRunNs = nowNs + 100000000ULL;
    TEST_ASSERT(ExecDetMaster_Init(&master, &config) == CORE_E_OK);
    TEST_ASSERT(ExecDetMaster_GetResponse(&master, 0U, &response) == CORE_E_BUSY);

    /* One request does not close the round. */
    TEST_ASSERT(ExecDetMaster_Request(&master, 0U, &request, &response) == CORE_E_BUSY);
    /* A repeated request of the same client is not counted twice. */
    TEST_ASSERT(ExecDetMaster_Request(&master, 0U, &request, &response) == CORE_E_BUSY);
    TEST_ASSERT(ExecDetMaster_Request(&master, 9U, &request, &response) == CORE_E_OUT_OF_RANGE);

    /* The second request closes the round: the first kRun starts at the time of the domain. */
    TEST_ASSERT(ExecDetMaster_Request(&master, 1U, &request, &response) == CORE_E_OK);
    TEST_ASSERT(response.activation == EXECDET_ACTIVATION_RUN);
    TEST_ASSERT(response.activationNs == config.firstRunNs);
    /* The client whose request did not close the round reads the response later. */
    TEST_ASSERT(ExecDetMaster_GetResponse(&master, 0U, &late) == CORE_E_OK);
    TEST_ASSERT(late.activationNs == config.firstRunNs);
    /* A client that already read the response of the round gets nothing new. */
    TEST_ASSERT(ExecDetMaster_GetResponse(&master, 0U, &late) == CORE_E_BUSY);

    /* A late client receives the response of the round. */
    TEST_ASSERT(ExecDetMaster_Request(&master, 2U, &request, &response) == CORE_E_OK);
    TEST_ASSERT(response.activation == EXECDET_ACTIVATION_RUN);

    /* Every client that asked holds the response: the next request opens the next round. */
    TEST_ASSERT(ExecDetMaster_Request(&master, 0U, &request, &response) == CORE_E_BUSY);
    TEST_ASSERT(ExecDetMaster_NotifyServiceChange(&master) == CORE_E_OK);
    request.loop = 4U;
    TEST_ASSERT(ExecDetMaster_Request(&master, 1U, &request, &response) == CORE_E_OK);
    TEST_ASSERT(response.activation == EXECDET_ACTIVATION_SERVICE_DISCOVERY);

    /* The service discovery is answered once; then the loop count reached the limit. */
    TEST_ASSERT(ExecDetMaster_Request(&master, 0U, &request, &response) == CORE_E_OK);
    TEST_ASSERT(response.activation == EXECDET_ACTIVATION_SERVICE_DISCOVERY);
    TEST_ASSERT(ExecDetMaster_Request(&master, 1U, &request, &response) == CORE_E_BUSY);
    TEST_ASSERT(ExecDetMaster_Request(&master, 0U, &request, &response) == CORE_E_OK);
    TEST_ASSERT(response.activation == EXECDET_ACTIVATION_TERMINATE);
    TEST_ASSERT(response.activationNs == 0U);
    TEST_ASSERT(response.activationNs == 0U);
}

/** Record of one client that runs in its own thread, filled by the thread. */
typedef struct
{
    ExecDet_Type * client; /* Instance of the thread. */
    uint64_t times[4]; /* Nominal activation time of every kRun cycle. */
    uint32_t count; /* kRun cycles started. */
    Core_ErrorType error; /* First error other than CORE_E_OK. */
    Core_ErrorType first; /* Result of the first wait. */
} execdetRecordType;

/**
 * @brief Runs a client to TERMINATE and records its activation times.
 * @param argument Record of the client.
 */
static void execdetClientMain(void * argument)
{
    execdetRecordType * record = (execdetRecordType *)argument;
    ExecDet_ActivationType activation = EXECDET_ACTIVATION_TERMINATE;
    Core_ErrorType result;
    uint8_t firstWait = 1U;

    execdetReachRun(record->client);

    do
    {
        result = ExecDet_WaitForActivation(record->client, &activation);

        if (firstWait != 0U)
        {
            record->first = result;
            firstWait = 0U;
        }

        if (result != CORE_E_OK)
        {
            record->error = result;
        }

        if (activation == EXECDET_ACTIVATION_RUN)
        {
            (void)ExecDet_GetActivationTime(record->client, &record->times[record->count]);
            record->count++;
        }
    } while (activation != EXECDET_ACTIVATION_TERMINATE);
}

/* Two event-triggered clients bound to one master start their cycles together. */
static void execdet_sync_body(void)
{
    ExecDet_Type first;
    ExecDet_Type second;
    ExecDet_ConfigType config;
    ExecDetMaster_ConfigType masterConfig;
    Osal_ThreadType threads[2];
    execdetRecordType records[2];
    uint32_t index;

    (void)memset(&masterConfig, 0, sizeof(masterConfig));
    masterConfig.clientCount = 2U;
    masterConfig.minRequests = 2U;
    masterConfig.cycleTimeNs = 0U;
    masterConfig.runLoopCount = 2U;
    TEST_ASSERT(ExecDetMaster_Init(&execdetMaster, &masterConfig) == CORE_E_OK);
    TEST_ASSERT(Osal_MutexCreate(&execdetChannel) == CORE_E_OK);

    (void)memset(&config, 0, sizeof(config));
    config.cycleTimeNs = 0U;
    config.sync.request = execdetTransport;
    config.randomSeed = 42U;
    TEST_ASSERT(ExecDet_Init(&first, &config) == CORE_E_OK);
    config.sync.context = (void *)(uintptr_t)1U;
    TEST_ASSERT(ExecDet_Init(&second, &config) == CORE_E_OK);

    (void)memset(records, 0, sizeof(records));
    records[0].client = &first;
    records[0].first = CORE_E_OK;
    records[1].client = &second;
    records[1].first = CORE_E_OK;

    /* The first client waits in the channel until the second one asked. */
    TEST_ASSERT(Osal_ThreadCreate(&threads[0], execdetClientMain, &records[0], "execdet-client-0") == CORE_E_OK);
    (void)Osal_SleepMs(5U);
    TEST_ASSERT(records[0].count == 0U);
    TEST_ASSERT(Osal_ThreadCreate(&threads[1], execdetClientMain, &records[1], "execdet-client-1") == CORE_E_OK);
    TEST_ASSERT(Osal_ThreadJoin(&threads[0]) == CORE_E_OK);
    TEST_ASSERT(Osal_ThreadJoin(&threads[1]) == CORE_E_OK);

    for (index = 0U; index < 2U; index++)
    {
        TEST_ASSERT(records[index].error == CORE_E_OK);
        TEST_ASSERT(records[index].count == 2U);
    }

    /* Both clients started every cycle together: the activation times differ only by the polling of the channel. */
    for (index = 0U; index < 2U; index++)
    {
        const uint64_t delta = (records[0].times[index] > records[1].times[index])
                                   ? (records[0].times[index] - records[1].times[index])
                                   : (records[1].times[index] - records[0].times[index]);

        TEST_ASSERT(delta < EXECDET_TEST_TOLERANCE);
    }

    TEST_ASSERT(ExecDet_Deinit(&first) == CORE_E_OK);
    TEST_ASSERT(ExecDet_Deinit(&second) == CORE_E_OK);
    (void)Osal_MutexDestroy(&execdetChannel);
}
/* A master that cannot be reached is a communication error, not an activation. */
static void execdet_nosync_body(void)
{
    ExecDet_Type client;
    ExecDet_ConfigType config;
    ExecDet_ActivationType activation = EXECDET_ACTIVATION_TERMINATE;

    (void)memset(&config, 0, sizeof(config));
    config.cycleTimeNs = EXECDET_TEST_CYCLE;
    config.sync.request = execdetTransport;
    config.sync.context = (void *)(uintptr_t)200U;
    TEST_ASSERT(ExecDet_Init(&client, &config) == CORE_E_OK);
    execdetReachRun(&client);
    TEST_ASSERT(ExecDet_WaitForActivation(&client, &activation) == CORE_E_COMMUNICATION_ERROR);
    TEST_ASSERT(ExecDet_Deinit(&client) == CORE_E_OK);
}

int test_execdet(void)
{
    int failures = Test_RunSuite("execdet_init", execdet_init_body);
    failures += Test_RunSuite("execdet_periodic", execdet_periodic_body);
    failures += Test_RunSuite("execdet_overrun", execdet_overrun_body);
    failures += Test_RunSuite("execdet_random", execdet_random_body);
    failures += Test_RunSuite("execdet_pool", execdet_pool_body);
    failures += Test_RunSuite("execdet_master", execdet_master_body);
    failures += Test_RunSuite("execdet_sync", execdet_sync_body);
    failures += Test_RunSuite("execdet_nosync", execdet_nosync_body);
    return failures;
}
