/**
 * @file ExecDet.c
 * @module ExecDet
 * @brief Deterministic execution: cyclic activation of a process with reproducible timing, random numbers and worker order.
 * @description
 *   The client is a small sequence machine: register, discover, init,
 *   then the kRun cycles. A kRun activation waits for a nominal time on
 *   the grid of the cycle time, never for "now plus period", so the
 *   activations never drift; the lateness against the grid and the
 *   duration of the cycle are measured and an overrun of the cycle time
 *   is reported to the process. A master, when one is bound, fixes the
 *   time of the first kRun (or of every kRun when the cycle time is
 *   zero).
 *
 *   The random generator is SplitMix64: the state advances by an odd
 *   constant and the output is a reversible mix of it, so the sequence
 *   depends only on the seed. The worker pool hands out the elements by
 *   index; the random number of an element is drawn from the seed, the
 *   cycle and the index, not from the stream of the process, so the
 *   worker that takes the element makes no difference.
 *
 *   The master runs the M-out-of-N policy of the Adaptive Platform: a
 *   round closes when the minimum number of different clients asked.
 * @srs SRS_ExecDet_00001, SRS_ExecDet_00002, SRS_ExecDet_00003, SRS_ExecDet_00004, SRS_ExecDet_00005, SRS_ExecDet_00006, SRS_ExecDet_00007
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */
#include <string.h>

#include "ExecDet.h"
#include "Osal.h"

/** Step of the state of SplitMix64. */
#define EXECDET_MIX_STEP 0x9E3779B97F4A7C15ULL

/** First multiplier and shift of the final mix of SplitMix64. */
#define EXECDET_MIX_A 0xBF58476D1CE4E5B9ULL
#define EXECDET_SHIFT_A 30ULL

/** Second multiplier and shift of the final mix of SplitMix64. */
#define EXECDET_MIX_B 0x94D049BB133111EBULL
#define EXECDET_SHIFT_B 27ULL

/** Last shift of the final mix of SplitMix64. */
#define EXECDET_SHIFT_C 31ULL

/** Odd constant that spreads the element index over the 64-bit state. */
#define EXECDET_INDEX_STEP 0xD1B54A32D192ED03ULL

/**
 * @brief Draws one number from a SplitMix64 state.
 * @param state State to advance. Must not be NULL.
 * @return The number; the state advanced by one step.
 */
static uint64_t ExecDet_mix(uint64_t * state)
{
    uint64_t z = (*state) + EXECDET_MIX_STEP;

    *state = z;
    z = (z ^ (z >> EXECDET_SHIFT_A)) * EXECDET_MIX_A;
    z = (z ^ (z >> EXECDET_SHIFT_B)) * EXECDET_MIX_B;

    return z ^ (z >> EXECDET_SHIFT_C);
}

/**
 * @brief Draws the random number of one element of a container.
 * @description
 *   The state is the seed of the cycle combined with the cycle number and
 *   the index, so the number is the same whatever worker takes the element.
 * @param seed State of the generator at the start of the cycle.
 * @param loop Number of the kRun cycle.
 * @param index Position of the element in the container.
 * @return The random number of the element; the stream of the process is not touched.
 */
static uint32_t ExecDet_elementRandom(uint64_t seed, uint32_t loop, uint32_t index)
{
    uint64_t state = seed ^ (((uint64_t)loop << 32U) ^ ((uint64_t)index * EXECDET_INDEX_STEP));

    return (uint32_t)(ExecDet_mix(&state) >> 32U);
}

/**
 * @brief Loop of one worker thread of the pool.
 * @description
 *   The worker waits for a container, takes the next free element until
 *   the container is finished and waits again. It leaves the loop when
 *   the client stops.
 * @param argument The client, handed by Osal.
 */
static void ExecDet_workerMain(void * argument)
{
    ExecDet_Type * client = (ExecDet_Type *)argument;
    uint8_t running = 1U;

    while (running != 0U)
    {
        ExecDet_WorkType work;
        uint8_t haveWork = 0U;

        (void)memset(&work, 0, sizeof(work));
        (void)Osal_MutexLock(&client->mutex);

        while ((client->stopping == 0U) && ((client->job.active == 0U) || (client->job.next >= client->job.count)))
        {
            (void)Osal_ConditionWait(&client->workCondition, &client->mutex);
        }

        if (client->stopping != 0U)
        {
            running = 0U;
        }
        else if (client->job.next < client->job.count)
        {
            const uint32_t index = client->job.next;

            client->job.next++;
            work.element = &client->job.elements[index * client->job.elementSize];
            work.index = index;
            work.random = ExecDet_elementRandom(client->job.seed, client->loop, index);
            work.context = client->job.context;
            haveWork = 1U;
        }
        else
        {
            /* Every element is taken: wait for the next container or for the stop. */
        }

        (void)Osal_MutexUnlock(&client->mutex);

        if (haveWork != 0U)
        {
            client->job.run(&work);

            (void)Osal_MutexLock(&client->mutex);
            client->job.done++;
            (void)Osal_ConditionBroadcast(&client->doneCondition);
            (void)Osal_MutexUnlock(&client->mutex);
        }
    }
}

/**
 * @brief Checks the configuration of a client.
 * @param config Configuration to check. Must not be NULL.
 * @return CORE_E_OK or the error of the check.
 */
static Core_ErrorType ExecDet_checkConfig(const ExecDet_ConfigType * config)
{
    Core_ErrorType result = CORE_E_OK;

    if (config->workerCount > EXECDET_WORKER_MAX)
    {
        result = CORE_E_OUT_OF_RANGE;
    }
    else if ((config->sync.request == NULL) && (config->cycleTimeNs == 0U))
    {
        /* An event-triggered activation needs a master that sends the event. */
        result = CORE_E_INVALID_ARG;
    }
    else
    {
        /* The configuration is consistent. */
    }

    return result;
}

/**
 * @brief Sends one request to the master and reads its response.
 * @description
 *   A standalone client has no master: the next kRun is RUN at the
 *   configured time of the first activation.
 * @param client Instance. Must not be NULL.
 * @param request Request to send. Must not be NULL.
 * @param response Receives the answer. Must not be NULL.
 * @return CORE_E_OK or CORE_E_COMMUNICATION_ERROR when the master could not be reached.
 */
static Core_ErrorType ExecDet_synchronize(ExecDet_Type * client, const ExecDet_SyncRequestType * request,
                                          ExecDet_SyncResponseType * response)
{
    if (client->config.sync.request == NULL)
    {
        response->activation = EXECDET_ACTIVATION_RUN;
        response->activationNs = client->config.firstActivationNs;

        return CORE_E_OK;
    }

    if (client->config.sync.request(request, response, client->config.sync.context) != CORE_E_OK)
    {
        return CORE_E_COMMUNICATION_ERROR;
    }

    return CORE_E_OK;
}

/**
 * @brief Waits until a nominal activation time and records the lateness.
 * @param client Instance. Must not be NULL.
 * @param targetNs Nominal time of the activation.
 * @param activation Receives EXECDET_ACTIVATION_RUN. Must not be NULL.
 * @return CORE_E_OK, CORE_E_NOT_OK when the clock cannot be read.
 */
static Core_ErrorType ExecDet_activate(ExecDet_Type * client, uint64_t targetNs, ExecDet_ActivationType * activation)
{
    Core_ErrorType result = Osal_SleepUntilNs(targetNs);
    uint64_t nowNs = 0U;

    if (result == CORE_E_OK)
    {
        result = Osal_ClockGetNs(&nowNs);
    }

    if (result != CORE_E_OK)
    {
        return CORE_E_NOT_OK;
    }

    client->activationNs = targetNs;
    client->nextActivationNs = targetNs + client->config.cycleTimeNs;
    client->loop++;
    client->inCycle = 1U;
    client->stats.runCycles++;

    if (nowNs > targetNs)
    {
        const uint64_t lateness = nowNs - targetNs;

        client->stats.lateCount++;
        client->stats.maxLatenessNs = (lateness > client->stats.maxLatenessNs) ? lateness : client->stats.maxLatenessNs;
    }

    client->lastCycle = EXECDET_ACTIVATION_RUN;
    *activation = EXECDET_ACTIVATION_RUN;

    return result;
}

/**
 * @brief Ends the sequence of a client: every further activation is TERMINATE.
 * @param client Instance. Must not be NULL.
 * @param activation Receives EXECDET_ACTIVATION_TERMINATE. Must not be NULL.
 */
static void ExecDet_terminate(ExecDet_Type * client, ExecDet_ActivationType * activation)
{
    client->phase = EXECDET_PHASE_TERMINATE;
    client->inCycle = 0U;
    client->lastCycle = EXECDET_ACTIVATION_TERMINATE;
    *activation = EXECDET_ACTIVATION_TERMINATE;
}

/**
 * @brief Runs one step of the kRun phase.
 * @param client Instance. Must not be NULL.
 * @param nowNs Current monotonic time, read by the caller.
 * @param activation Receives the activation. Must not be NULL.
 * @return CORE_E_OK or the error of the step.
 */
static Core_ErrorType ExecDet_runStep(ExecDet_Type * client, ExecDet_ActivationType * activation)
{
    ExecDet_SyncRequestType request;
    ExecDet_SyncResponseType response;
    uint64_t targetNs;
    Core_ErrorType result;

    if (client->serviceChange != 0U)
    {
        /* The master asked for a new service discovery: it runs before the next kRun cycle. */
        client->serviceChange = 0U;
        client->lastCycle = EXECDET_ACTIVATION_SERVICE_DISCOVERY;
        *activation = EXECDET_ACTIVATION_SERVICE_DISCOVERY;

        return CORE_E_OK;
    }

    if (client->needSync == 0U)
    {
        if ((client->config.runLoopCount != 0U) && (client->loop >= client->config.runLoopCount))
        {
            ExecDet_terminate(client, activation);

            return CORE_E_OK;
        }

        targetNs = client->nextActivationNs;
    }
    else
    {
        /* The first kRun, and every kRun of an event-triggered client, waits for the master. */
        (void)memset(&response, 0, sizeof(response));
        request.cycle = client->lastCycle;
        request.loop = client->loop;
        request.activationNs = client->activationNs;
        result = ExecDet_synchronize(client, &request, &response);

        if (result != CORE_E_OK)
        {
            return result;
        }

        client->needSync = (client->config.cycleTimeNs == 0U) ? 1U : 0U;

        if (response.activation == EXECDET_ACTIVATION_TERMINATE)
        {
            ExecDet_terminate(client, activation);

            return CORE_E_OK;
        }

        if (response.activation == EXECDET_ACTIVATION_SERVICE_DISCOVERY)
        {
            client->needSync = 1U;
            client->lastCycle = EXECDET_ACTIVATION_SERVICE_DISCOVERY;
            *activation = EXECDET_ACTIVATION_SERVICE_DISCOVERY;

            return CORE_E_OK;
        }

        if (response.activationNs == 0U)
        {
            /* At once means at once after the answer, not at the time the process started to wait. */
            result = Osal_ClockGetNs(&targetNs);

            if (result != CORE_E_OK)
            {
                return CORE_E_NOT_OK;
            }
        }
        else
        {
            targetNs = response.activationNs;
        }
    }

    return ExecDet_activate(client, targetNs, activation);
}

Core_ErrorType ExecDet_Init(ExecDet_Type * client, const ExecDet_ConfigType * config)
{
    Core_ErrorType result;
    uint32_t created = 0U;

    if ((client == NULL) || (config == NULL))
    {
        return CORE_E_INVALID_ARG;
    }

    result = ExecDet_checkConfig(config);

    if (result != CORE_E_OK)
    {
        return result;
    }

    (void)memset(client, 0, sizeof(*client));
    client->config = *config;
    client->phase = EXECDET_PHASE_REGISTER;
    client->lastCycle = EXECDET_ACTIVATION_TERMINATE;
    client->randomState = (config->randomSeed == 0U) ? 1U : config->randomSeed;
    result = Osal_MutexCreate(&client->mutex);

    if (result == CORE_E_OK)
    {
        result = Osal_ConditionCreate(&client->workCondition);
    }

    if (result == CORE_E_OK)
    {
        result = Osal_ConditionCreate(&client->doneCondition);
    }

    while ((result == CORE_E_OK) && (created < config->workerCount))
    {
        result = Osal_ThreadCreate(&client->workers[created], ExecDet_workerMain, client, "execdet-worker");

        if (result != CORE_E_OK)
        {
            result = CORE_E_RESOURCE_UNAVAILABLE;
        }
        else
        {
            created++;
        }
    }

    client->workerCount = (uint8_t)created;

    /* A failed start must not leave the threads that were created running. */
    if (result != CORE_E_OK)
    {
        (void)ExecDet_Deinit(client);
    }

    return result;
}

Core_ErrorType ExecDet_Deinit(ExecDet_Type * client)
{
    Core_ErrorType result = CORE_E_OK;
    uint32_t index = 0U;

    if (client == NULL)
    {
        return CORE_E_INVALID_ARG;
    }

    if (client->workerCount != 0U)
    {
        (void)Osal_MutexLock(&client->mutex);
        client->stopping = 1U;
        (void)Osal_ConditionBroadcast(&client->workCondition);
        (void)Osal_MutexUnlock(&client->mutex);
    }

    while (index < client->workerCount)
    {
        if (Osal_ThreadJoin(&client->workers[index]) != CORE_E_OK)
        {
            result = CORE_E_NOT_OK;
        }

        index++;
    }

    (void)Osal_ConditionDestroy(&client->doneCondition);
    (void)Osal_ConditionDestroy(&client->workCondition);
    (void)Osal_MutexDestroy(&client->mutex);
    client->workerCount = 0U;
    client->stopping = 0U;
    client->phase = EXECDET_PHASE_TERMINATE;

    return result;
}

Core_ErrorType ExecDet_WaitForActivation(ExecDet_Type * client, ExecDet_ActivationType * activation)
{
    Core_ErrorType result;
    uint64_t nowNs = 0U;

    if ((client == NULL) || (activation == NULL))
    {
        return CORE_E_INVALID_ARG;
    }

    result = Osal_ClockGetNs(&nowNs);

    if (result != CORE_E_OK)
    {
        return CORE_E_NOT_OK;
    }

    /* The duration and the overrun of the previous kRun cycle are measured at the next wait. */
    if ((client->inCycle != 0U) && (client->lastCycle == EXECDET_ACTIVATION_RUN))
    {
        const uint64_t duration = nowNs - client->activationNs;

        if (duration > client->stats.maxCycleNs)
        {
            client->stats.maxCycleNs = duration;
        }

        if ((client->config.cycleTimeNs != 0U) && (nowNs > client->nextActivationNs))
        {
            client->stats.overruns++;
            result = CORE_E_TIMEOUT;
        }
    }

    switch (client->phase)
    {
    case EXECDET_PHASE_REGISTER:
        client->phase = EXECDET_PHASE_DISCOVER;
        client->lastCycle = EXECDET_ACTIVATION_REGISTER_SERVICES;
        *activation = EXECDET_ACTIVATION_REGISTER_SERVICES;
        break;

    case EXECDET_PHASE_DISCOVER:
        client->phase = EXECDET_PHASE_INIT;
        client->lastCycle = EXECDET_ACTIVATION_SERVICE_DISCOVERY;
        *activation = EXECDET_ACTIVATION_SERVICE_DISCOVERY;
        break;

    case EXECDET_PHASE_INIT:
        client->phase = EXECDET_PHASE_RUN;
        client->needSync = 1U;
        client->lastCycle = EXECDET_ACTIVATION_INIT;
        *activation = EXECDET_ACTIVATION_INIT;
        break;

    case EXECDET_PHASE_RUN:
        /* The step may fail; the overrun of the previous cycle is kept otherwise. */
        {
            const Core_ErrorType step = ExecDet_runStep(client, activation);

            if (step != CORE_E_OK)
            {
                result = step;
            }
        }
        break;

    case EXECDET_PHASE_TERMINATE:
    default:
        client->inCycle = 0U;
        *activation = EXECDET_ACTIVATION_TERMINATE;
        break;
    }

    return result;
}

Core_ErrorType ExecDet_GetActivationTime(const ExecDet_Type * client, uint64_t * activationNs)
{
    if ((client == NULL) || (activationNs == NULL))
    {
        return CORE_E_INVALID_ARG;
    }

    if ((client->inCycle == 0U) || (client->lastCycle != EXECDET_ACTIVATION_RUN))
    {
        return CORE_E_NOT_ALLOWED;
    }

    *activationNs = client->activationNs;

    return CORE_E_OK;
}

Core_ErrorType ExecDet_GetNextActivationTime(const ExecDet_Type * client, uint64_t * activationNs)
{
    if ((client == NULL) || (activationNs == NULL))
    {
        return CORE_E_INVALID_ARG;
    }

    if ((client->inCycle == 0U) || (client->lastCycle != EXECDET_ACTIVATION_RUN) || (client->config.cycleTimeNs == 0U))
    {
        return CORE_E_NOT_ALLOWED;
    }

    *activationNs = client->nextActivationNs;

    return CORE_E_OK;
}

Core_ErrorType ExecDet_GetRandom(ExecDet_Type * client, uint32_t * value)
{
    if ((client == NULL) || (value == NULL))
    {
        return CORE_E_INVALID_ARG;
    }

    if ((client->phase != EXECDET_PHASE_RUN) || (client->inCycle == 0U))
    {
        return CORE_E_NOT_ALLOWED;
    }

    *value = (uint32_t)(ExecDet_mix(&client->randomState) >> 32U);

    return CORE_E_OK;
}

Core_ErrorType ExecDet_SetRandomSeed(ExecDet_Type * client, uint64_t seed)
{
    if (client == NULL)
    {
        return CORE_E_INVALID_ARG;
    }

    client->randomState = (seed == 0U) ? 1U : seed;

    return CORE_E_OK;
}

Core_ErrorType ExecDet_RunWorkerPool(ExecDet_Type * client, ExecDet_WorkerType run, void * elements,
                                     uint32_t elementSize, uint32_t count, void * context)
{
    Core_ErrorType result = CORE_E_OK;
    uint32_t index = 0U;

    if ((client == NULL) || (run == NULL))
    {
        return CORE_E_INVALID_ARG;
    }

    if ((count != 0U) && ((elements == NULL) || (elementSize == 0U) || ((count > UINT32_MAX / elementSize))))
    {
        return CORE_E_INVALID_ARG;
    }

    if (count == 0U)
    {
        return CORE_E_OK;
    }

    if (client->workerCount == 0U)
    {
        /* No pool: the calling thread is the only worker. */
        for (index = 0U; index < count; index++)
        {
            ExecDet_WorkType work;

            work.element = &(((uint8_t *)elements)[index * elementSize]);
            work.index = index;
            work.random = ExecDet_elementRandom(client->randomState, client->loop, index);
            work.context = context;
            run(&work);
        }

        return CORE_E_OK;
    }

    (void)Osal_MutexLock(&client->mutex);

    if (client->stopping != 0U)
    {
        result = CORE_E_NOT_ALLOWED;
    }
    else if (client->job.active != 0U)
    {
        result = CORE_E_BUSY;
    }
    else
    {
        client->job.run = run;
        client->job.elements = (uint8_t *)elements;
        client->job.elementSize = elementSize;
        client->job.count = count;
        client->job.next = 0U;
        client->job.done = 0U;
        client->job.seed = client->randomState;
        client->job.context = context;
        client->job.active = 1U;
        (void)Osal_ConditionBroadcast(&client->workCondition);

        while ((client->job.done < count) && (client->stopping == 0U))
        {
            (void)Osal_ConditionWait(&client->doneCondition, &client->mutex);
        }

        client->job.active = 0U;
        client->job.run = NULL;
        client->job.elements = NULL;
    }

    (void)Osal_MutexUnlock(&client->mutex);

    return result;
}

Core_ErrorType ExecDet_GetStats(const ExecDet_Type * client, ExecDet_StatsType * stats)
{
    if ((client == NULL) || (stats == NULL))
    {
        return CORE_E_INVALID_ARG;
    }

    *stats = client->stats;

    return CORE_E_OK;
}

Core_ErrorType ExecDetMaster_Init(ExecDetMaster_Type * master, const ExecDetMaster_ConfigType * config)
{
    if ((master == NULL) || (config == NULL))
    {
        return CORE_E_INVALID_ARG;
    }

    if ((config->clientCount == 0U) || (config->clientCount > EXECDET_CLIENT_MAX) || (config->minRequests == 0U) ||
        (config->minRequests > config->clientCount))
    {
        return CORE_E_INVALID_ARG;
    }

    (void)memset(master, 0, sizeof(*master));
    master->config = *config;

    return CORE_E_OK;
}

/**
 * @brief Fixes the response of a round once the minimum number of requests arrived.
 * @param master Instance. Must not be NULL.
 * @return CORE_E_OK.
 */
static Core_ErrorType ExecDetMaster_closeRound(ExecDetMaster_Type * master)
{
    master->response.activation = EXECDET_ACTIVATION_RUN;
    master->response.activationNs = 0U;

    if (master->serviceChange != 0U)
    {
        master->serviceChange = 0U;
        master->response.activation = EXECDET_ACTIVATION_SERVICE_DISCOVERY;
    }
    else if ((master->config.runLoopCount != 0U) && (master->maxLoop >= master->config.runLoopCount))
    {
        master->response.activation = EXECDET_ACTIVATION_TERMINATE;
    }
    else if (master->config.cycleTimeNs != 0U)
    {
        /* Periodic clients synchronize once: the first kRun starts at the time of the domain. */
        if ((master->rounds == 0U) && (master->config.firstRunNs != 0U))
        {
            master->response.activationNs = master->config.firstRunNs;
        }
        else
        {
            uint64_t nowNs = 0U;

            (void)Osal_ClockGetNs(&nowNs);
            master->response.activationNs = nowNs + master->config.cycleTimeNs;
        }
    }
    else
    {
        /* Event-triggered clients start the cycle at once. */
    }

    master->matched = 1U;
    master->rounds++;

    return CORE_E_OK;
}

/**
 * @brief Notes that a client received the response of the round.
 * @param master Instance. Must not be NULL.
 * @param clientId Index of the client that asked.
 */
static void ExecDetMaster_noteServed(ExecDetMaster_Type * master, uint16_t clientId)
{
    if ((master->collected[clientId] != 0U) && (master->served[clientId] == 0U))
    {
        master->served[clientId] = 1U;
        master->servedCount++;
    }
}

Core_ErrorType ExecDetMaster_Request(ExecDetMaster_Type * master, uint16_t clientId,
                                     const ExecDet_SyncRequestType * request, ExecDet_SyncResponseType * response)
{
    if ((master == NULL) || (request == NULL) || (response == NULL))
    {
        return CORE_E_INVALID_ARG;
    }

    if ((uint32_t)clientId >= master->config.clientCount)
    {
        return CORE_E_OUT_OF_RANGE;
    }

    if ((master->collected[clientId] != 0U) && (master->matched != 0U))
    {
        if (master->served[clientId] == 0U)
        {
            /* The client asked in this round and did not read the response yet. */
            *response = master->response;
            (void)ExecDetMaster_noteServed(master, clientId);

            return CORE_E_OK;
        }

        if (master->servedCount < master->requests)
        {
            /* Other clients did not read the response yet: the client waits for the next round. */
            return CORE_E_BUSY;
        }

        /* Every client that asked holds the response: the next round opens. */
        (void)memset(master->collected, 0, sizeof(master->collected));
        (void)memset(master->served, 0, sizeof(master->served));
        master->requests = 0U;
        master->servedCount = 0U;
        master->maxLoop = 0U;
        master->matched = 0U;
    }
    else if (master->collected[clientId] != 0U)
    {
        /* A repeated request while the round is open is not counted twice. */
        return CORE_E_BUSY;
    }
    else
    {
        /* The request joins the open round. */
    }

    master->collected[clientId] = 1U;
    master->requests++;

    if (request->loop > master->maxLoop)
    {
        master->maxLoop = request->loop;
    }

    if (master->matched == 0U)
    {
        if (master->requests < master->config.minRequests)
        {
            return CORE_E_BUSY;
        }

        (void)ExecDetMaster_closeRound(master);
    }

    *response = master->response;
    (void)ExecDetMaster_noteServed(master, clientId);

    return CORE_E_OK;
}

Core_ErrorType ExecDetMaster_GetResponse(ExecDetMaster_Type * master, uint16_t clientId, ExecDet_SyncResponseType * response)
{
    if ((master == NULL) || (response == NULL))
    {
        return CORE_E_INVALID_ARG;
    }

    if ((master->matched == 0U) || ((master->collected[clientId] != 0U) && (master->served[clientId] != 0U)))
    {
        /* The round is open, or the client already holds its response. */
        return CORE_E_BUSY;
    }

    *response = master->response;
    (void)ExecDetMaster_noteServed(master, clientId);

    return CORE_E_OK;
}

Core_ErrorType ExecDetMaster_NotifyServiceChange(ExecDetMaster_Type * master)
{
    if (master == NULL)
    {
        return CORE_E_INVALID_ARG;
    }

    master->serviceChange = 1U;

    return CORE_E_OK;
}
