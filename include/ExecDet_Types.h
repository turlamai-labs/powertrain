/**
 * @file ExecDet_Types.h
 * @module ExecDet
 * @brief Types of deterministic execution.
 * @description
 *   A process that must behave reproducibly runs in cycles. It calls
 *   ExecDet_WaitForActivation at the top of every cycle and runs one
 *   cycle when the call returns. The activation times sit on a grid, the
 *   random numbers and the time stamps handed to the process depend only
 *   on the seed and the cycle number, and the worker pool processes the
 *   elements of a container in a fixed order. A synchronization master
 *   can align the first activation (or every activation) of several
 *   processes so that redundant processes compute the same cycle at the
 *   same time.
 * @srs SRS_ExecDet_00001
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */
#ifndef EXECDET_TYPES_H
#define EXECDET_TYPES_H

#include "Core_Error.h"
#include "ExecDet_Cfg.h"
#include "Osal.h"

/** What the process does in the cycle that just started. */
typedef enum
{
    EXECDET_ACTIVATION_REGISTER_SERVICES = 0, /* Offer the services of the process. */
    EXECDET_ACTIVATION_SERVICE_DISCOVERY = 1, /* Look up the services the process uses. */
    EXECDET_ACTIVATION_INIT = 2, /* Initialize the data of the process. */
    EXECDET_ACTIVATION_RUN = 3, /* One cycle of the normal work. */
    EXECDET_ACTIVATION_TERMINATE = 4 /* Last cycle; the process ends its work. */
} ExecDet_ActivationType;

/** Where the client is in the sequence of its activations. */
typedef enum
{
    EXECDET_PHASE_REGISTER = 0, /* Next activation registers the services. */
    EXECDET_PHASE_DISCOVER = 1, /* Next activation does the service discovery. */
    EXECDET_PHASE_INIT = 2, /* Next activation initializes the process. */
    EXECDET_PHASE_RUN = 3, /* The kRun cycles follow, one per activation. */
    EXECDET_PHASE_TERMINATE = 4 /* Every activation is TERMINATE. */
} ExecDet_PhaseType;

/** One element of the container, handed to one worker. */
typedef struct
{
    void * element; /* Element of the container; the worker may change it. */
    uint32_t index; /* Position in the container; fixes the random number. */
    uint32_t random; /* Random number of this element in this cycle. */
    void * context; /* Context given to ExecDet_RunWorkerPool. */
} ExecDet_WorkType;

/** Processes one element of the container. Must not exchange data with other workers. */
typedef void (*ExecDet_WorkerType)(const ExecDet_WorkType * work);

/** Request of one client, sent before a synchronized activation. */
typedef struct
{
    ExecDet_ActivationType cycle; /* Cycle that ended. */
    uint32_t loop; /* Number of kRun cycles the client finished. */
    uint64_t activationNs; /* Activation time of the cycle that ended. */
} ExecDet_SyncRequestType;

/** Response of the master to all clients of a round. */
typedef struct
{
    ExecDet_ActivationType activation; /* RUN, SERVICE_DISCOVERY or TERMINATE. */
    uint64_t activationNs; /* Monotonic time of the next activation; zero starts it at once. */
} ExecDet_SyncResponseType;

/**
 * @brief Connection of a client to its synchronization master.
 * @description
 *   request hands one request to the master and waits for the response
 *   of the round. The project binds it to its transport (a direct call
 *   on one machine, a service over ara::com across machines). A client
 *   without a master (request is NULL) activates on the local clock.
 */
typedef struct
{
    Core_ErrorType (*request)(const ExecDet_SyncRequestType * request, ExecDet_SyncResponseType * response, void * context);
    void * context; /* Handed to request. May be NULL. */
} ExecDet_SyncType;

/** Configuration of one client; the project allocates and fills it statically. */
typedef struct
{
    uint64_t cycleTimeNs; /* Period of the kRun cycles; zero: event-triggered, every cycle synchronizes. */
    uint32_t runLoopCount; /* kRun cycles before TERMINATE; zero: no limit. */
    uint64_t firstActivationNs; /* Standalone only: monotonic time of the first kRun; zero starts it at once. */
    uint64_t randomSeed; // Initial state of the random generator; zero is replaced by one.
    ExecDet_SyncType sync; /* Master; request is NULL for a standalone process. */
    uint32_t workerCount; /* Workers of the pool; zero runs the pool in the calling thread. */
} ExecDet_ConfigType;

/** Measurements of one client. */
typedef struct
{
    uint32_t runCycles; /* kRun cycles started. */
    uint32_t overruns; /* Cycles that ended after the configured cycle time. */
    uint32_t lateCount; /* Activations that started behind their grid time. */
    uint64_t maxLatenessNs; /* Largest delay behind the grid time. */
    uint64_t maxCycleNs; /* Longest cycle, from activation to the next wait. */
} ExecDet_StatsType;

/** Work shared between the calling thread and the pool. */
typedef struct
{
    ExecDet_WorkerType run; /* Worker of the current container. */
    uint8_t * elements; /* First element of the container. */
    uint32_t elementSize; /* Size of one element in bytes. */
    uint32_t count; /* Elements of the container. */
    uint32_t next; /* Element the next free worker takes. */
    uint32_t done; /* Elements finished. */
    uint8_t active; /* Nonzero while a container is being processed. */
    uint64_t seed; /* Random state of the cycle; fixes the random number of every element. */
    void * context; /* Handed to every worker. */
} ExecDet_JobType;

/** Client instance; the project allocates it statically. */
typedef struct
{
    ExecDet_ConfigType config;
    ExecDet_PhaseType phase;
    ExecDet_ActivationType lastCycle; /* Activation returned by the previous wait. */
    uint8_t inCycle; /* Nonzero between two waits: the process runs a cycle. */
    uint8_t needSync; /* Nonzero when the next kRun waits for the master. */
    uint8_t serviceChange; /* Nonzero when the master asked for a new service discovery. */
    uint8_t workerCount; /* Workers created by ExecDet_Init. */
    uint8_t stopping; /* Nonzero once ExecDet_Deinit started. */
    uint32_t loop; /* kRun cycles started. */
    uint64_t activationNs; /* Nominal activation time of the current cycle. */
    uint64_t nextActivationNs; /* Nominal activation time of the next kRun cycle. */
    uint64_t randomState; /* State of the random generator of the process. */
    ExecDet_StatsType stats;
    Osal_ThreadType workers[EXECDET_WORKER_MAX];
    Osal_MutexType mutex;
    Osal_ConditionType workCondition; /* Signalled when a container arrives or the pool stops. */
    Osal_ConditionType doneCondition; /* Signalled when an element finished. */
    ExecDet_JobType job;
} ExecDet_Type;

/** Configuration of one synchronization master. */
typedef struct
{
    uint32_t clientCount; /* Clients of the domain (N), 1 to EXECDET_CLIENT_MAX. */
    uint32_t minRequests; /* Requests that start a round (M), 1 to N. */
    uint64_t cycleTimeNs; /* Period of the kRun cycles; zero: event-triggered, every cycle waits for the master. */
    uint32_t runLoopCount; /* kRun cycles of every client before TERMINATE; zero: no limit. */
    uint64_t firstRunNs; /* Monotonic time of the first kRun; zero leaves one cycle as the lead time. */
} ExecDetMaster_ConfigType;

/** Master instance; the project allocates it statically. */
typedef struct
{
    ExecDetMaster_ConfigType config;
    ExecDet_SyncResponseType response; /* Response of the current round. */
    uint8_t collected[EXECDET_CLIENT_MAX]; /* Nonzero: the request of the client is in this round. */
    uint8_t served[EXECDET_CLIENT_MAX]; /* Nonzero: the client received the response of this round. */
    uint32_t servedCount; /* Clients that received the response of this round. */
    uint32_t requests; /* Requests of the current round. */
    uint32_t maxLoop; /* Largest loop count of the current round. */
    uint32_t rounds; /* Rounds that reached the minimum. */
    uint8_t matched; /* Nonzero when the response of the round is ready. */
    uint8_t serviceChange; /* Nonzero when the next response asks for a service discovery. */
} ExecDetMaster_Type;

#endif /* EXECDET_TYPES_H */
