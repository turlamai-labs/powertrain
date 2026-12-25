/**
 * @file ExecDet.h
 * @module ExecDet
 * @brief Deterministic execution: cyclic activation of a process with reproducible timing, random numbers and worker order.
 * @description
 *   The module follows the deterministic client of the Adaptive Platform
 *   (AUTOSAR AP SWS Execution Management, 7.6). A process runs in cycles:
 *   it registers its services, discovers the services it uses,
 *   initializes its data and then runs kRun cycles, each started by one
 *   call of ExecDet_WaitForActivation. The sequence of the activations is
 *   fixed; the kRun activations sit on a grid of the configured cycle
 *   time or, when the cycle time is zero, start when the synchronization
 *   master answers.
 *
 *   Everything the process reads during a cycle is a function of the
 *   configuration and the cycle number: the activation time stamps are
 *   the nominal grid times, the random numbers come from the seed, and
 *   the worker pool hands every element of a container its own random
 *   number whatever worker takes it. Time determinism is measured, not
 *   repaired: a cycle that ends after its cycle time is reported as an
 *   overrun and still starts the next cycle on the grid.
 *
 *   ExecDetMaster is the synchronization master: it answers a round of
 *   requests once at least M of its N clients asked (M-out-of-N), with
 *   the activation time of the next cycle. Redundant processes that run
 *   the same configuration therefore compute the same cycle at the same
 *   time.
 * @srs SRS_ExecDet_00001, SRS_ExecDet_00002, SRS_ExecDet_00003, SRS_ExecDet_00004, SRS_ExecDet_00005, SRS_ExecDet_00006, SRS_ExecDet_00007
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */
#ifndef EXECDET_H
#define EXECDET_H

#include "Core_Error.h"
#include "ExecDet_Types.h"

/**
 * @brief Prepares a client and starts its worker pool.
 * @description
 *   The client starts in the register phase. With a worker count above
 *   zero the pool threads are created here and wait for containers; with
 *   zero, ExecDet_RunWorkerPool runs the workers in the calling thread.
 * @param[out] client Instance. Must not be NULL.
 * @param[in] config Configuration. Must not be NULL. A standalone client
 *            (no master) needs a cycle time above zero, because an
 *            event-triggered activation needs a master that sends the event.
 * @return CORE_E_OK. CORE_E_INVALID_ARG for a NULL pointer, a worker count
 *         above EXECDET_WORKER_MAX or a standalone client without a cycle
 *         time. CORE_E_RESOURCE_UNAVAILABLE when the lock or a worker thread
 *         could not be created.
 * @pre The caller owns the storage of client and keeps it alive until
 *      ExecDet_Deinit.
 * @post The client is in the register phase; the pool is idle.
 * @reentrant Not reentrant (initializes one instance)
 * @isr Not callable from interrupt context
 * @serviceId 0x01
 * @srs SRS_ExecDet_00001
 */
Core_ErrorType ExecDet_Init(ExecDet_Type * client, const ExecDet_ConfigType * config);

/**
 * @brief Stops the worker pool of a client.
 * @description
 *   Every worker thread is joined. A client without a pool only forgets
 *   its configuration.
 * @param[in] client Instance. Must not be NULL.
 * @return CORE_E_OK, CORE_E_INVALID_ARG for a NULL pointer, CORE_E_NOT_OK
 *         when a worker thread could not be joined.
 * @pre ExecDet_Init was called and no call of ExecDet_RunWorkerPool is pending.
 * @post The storage of client can be reused.
 * @reentrant Not reentrant (joins the pool)
 * @isr Not callable from interrupt context
 * @serviceId 0x02
 * @srs SRS_ExecDet_00001
 */
Core_ErrorType ExecDet_Deinit(ExecDet_Type * client);

/**
 * @brief Waits for the next activation of the process.
 * @description
 *   The first calls return REGISTER_SERVICES, SERVICE_DISCOVERY and INIT
 *   at once. The kRun activations follow: every activation waits
 *   for its nominal time on the grid, so the wait never drifts. A client with a master
 *   synchronizes its first kRun; a client with a cycle time of zero
 *   synchronizes every cycle and starts when the master says so.
 *
 *   After the configured number of kRun cycles, or when the master says
 *   so, the activation is TERMINATE and stays TERMINATE. When the master
 *   asks for a new service discovery, the next activation is
 *   SERVICE_DISCOVERY and the kRun cycles continue after it.
 *
 *   A kRun cycle that ended after its cycle time is an overrun: the
 *   call returns CORE_E_TIMEOUT and the activation is still RUN, so the
 *   process decides how to react. The cycle is never skipped.
 * @param[in] client Instance. Must not be NULL.
 * @param[out] activation Cycle that starts. Must not be NULL.
 * @return CORE_E_OK: the activation is set. CORE_E_TIMEOUT: the previous
 *         kRun cycle overran, the activation is set. CORE_E_INVALID_ARG for
 *         a NULL pointer, CORE_E_COMMUNICATION_ERROR when the master could
 *         not be reached, CORE_E_NOT_OK when the monotonic clock cannot be read.
 * @pre ExecDet_Init was called.
 * @post activation is the cycle to run; the time stamps of the cycle are stable.
 * @reentrant Not reentrant (one main thread per client)
 * @isr Not callable from interrupt context
 * @serviceId 0x03
 * @srs SRS_ExecDet_00002, SRS_ExecDet_00003, SRS_ExecDet_00005
 */
Core_ErrorType ExecDet_WaitForActivation(ExecDet_Type * client, ExecDet_ActivationType * activation);

/**
 * @brief Reads the activation time of the current kRun cycle.
 * @description
 *   The value is the nominal grid time of the cycle, not the moment the
 *   wait returned, and it does not change within the cycle. Two redundant
 *   processes therefore read the same value.
 * @param[in] client Instance. Must not be NULL.
 * @param[out] activationNs Activation time on the monotonic clock, in nanoseconds. Must not be NULL.
 * @return CORE_E_OK, CORE_E_INVALID_ARG for a NULL pointer,
 *         CORE_E_NOT_ALLOWED outside a kRun cycle.
 * @pre ExecDet_Init was called.
 * @reentrant Reentrant (reads a stable value)
 * @isr Not callable from interrupt context
 * @serviceId 0x04
 * @srs SRS_ExecDet_00004
 */
Core_ErrorType ExecDet_GetActivationTime(const ExecDet_Type * client, uint64_t * activationNs);

/**
 * @brief Reads the activation time of the next kRun cycle.
 * @description
 *   The value is the current grid time plus the cycle time and does not
 *   change within the cycle.
 * @param[in] client Instance. Must not be NULL.
 * @param[out] activationNs Activation time on the monotonic clock, in nanoseconds. Must not be NULL.
 * @return CORE_E_OK, CORE_E_INVALID_ARG for a NULL pointer,
 *         CORE_E_NOT_ALLOWED outside a kRun cycle or with a cycle time of zero.
 * @pre ExecDet_Init was called.
 * @reentrant Reentrant (reads a stable value)
 * @isr Not callable from interrupt context
 * @serviceId 0x05
 * @srs SRS_ExecDet_00004
 */
Core_ErrorType ExecDet_GetNextActivationTime(const ExecDet_Type * client, uint64_t * activationNs);

/**
 * @brief Draws one deterministic random number for the process.
 * @description
 *   The generator is seeded by the configuration or ExecDet_SetRandomSeed
 *   and advances only by this call, so a process that draws the same count
 *   of numbers in every cycle computes the same sequence in every
 *   redundant copy.
 * @param[in] client Instance. Must not be NULL.
 * @param[out] value Random number, uniformly distributed over 32 bits. Must not be NULL.
 * @return CORE_E_OK, CORE_E_INVALID_ARG for a NULL pointer,
 *         CORE_E_NOT_ALLOWED outside a kRun cycle (the kInit cycle may draw as well).
 * @pre ExecDet_Init was called.
 * @reentrant Not reentrant (advances the generator)
 * @isr Not callable from interrupt context
 * @serviceId 0x06
 * @srs SRS_ExecDet_00007
 */
Core_ErrorType ExecDet_GetRandom(ExecDet_Type * client, uint32_t * value);

/**
 * @brief Sets the state of the random generator.
 * @description
 *   A seed of zero is replaced by one, the generator never stays at zero.
 * @param[in] client Instance. Must not be NULL.
 * @param[in] seed New state of the generator.
 * @return CORE_E_OK, CORE_E_INVALID_ARG for a NULL pointer.
 * @pre ExecDet_Init was called.
 * @reentrant Not reentrant (writes the generator)
 * @isr Not callable from interrupt context
 * @serviceId 0x07
 * @srs SRS_ExecDet_00007
 */
Core_ErrorType ExecDet_SetRandomSeed(ExecDet_Type * client, uint64_t seed);

/**
 * @brief Processes the elements of a container with the worker pool.
 * @description
 *   The call blocks until every element is processed. The pool takes the
 *   elements in the order of the container, each worker receives the
 *   element, its index and a random number that depends only on the
 *   seed, the cycle and the index; which worker takes the element does
 *   not change the result. With a worker count of zero the calling
 *   thread processes the elements in order.
 * @param[in] client Instance. Must not be NULL.
 * @param[in] run Worker for every element. Must not be NULL.
 * @param[in] elements First element of the container. Must not be NULL when count is not zero.
 * @param[in] elementSize Size of one element in bytes. Not zero when count is not zero.
 * @param[in] count Elements of the container.
 * @param[in] context Handed to every worker. May be NULL.
 * @return CORE_E_OK: every element is processed. CORE_E_INVALID_ARG for a
 *         NULL pointer, a zero element size or an element size that lets
 *         the container overflow. CORE_E_BUSY while another container is
 *         being processed, CORE_E_NOT_ALLOWED when the pool is stopping.
 * @pre ExecDet_Init was called.
 * @post Every element was handed to exactly one worker.
 * @reentrant Not reentrant (one container at a time)
 * @isr Not callable from interrupt context
 * @serviceId 0x08
 * @srs SRS_ExecDet_00007
 */
Core_ErrorType ExecDet_RunWorkerPool(ExecDet_Type * client, ExecDet_WorkerType run, void * elements,
                                     uint32_t elementSize, uint32_t count, void * context);

/**
 * @brief Reads the measurements of a client.
 * @param[in] client Instance. Must not be NULL.
 * @param[out] stats Measurements. Must not be NULL.
 * @return CORE_E_OK, CORE_E_INVALID_ARG for a NULL pointer.
 * @pre ExecDet_Init was called.
 * @reentrant Not reentrant (the main thread changes the counters)
 * @isr Not callable from interrupt context
 * @serviceId 0x09
 * @srs SRS_ExecDet_00005
 */
Core_ErrorType ExecDet_GetStats(const ExecDet_Type * client, ExecDet_StatsType * stats);

/**
 * @brief Prepares a synchronization master.
 * @description
 *   The master is a time slave of the global time: the project derives the
 *   time of the first kRun (ExecDetMaster_ConfigType.firstRunNs) from the
 *   synchronized time and converts it to the monotonic clock with
 *   TimeSync_ToMonotonic, so that masters on different machines start
 *   the first cycle at the same instant.
 * @param[out] master Instance. Must not be NULL.
 * @param[in] config Configuration. Must not be NULL.
 * @return CORE_E_OK, CORE_E_INVALID_ARG for a NULL pointer, a client count
 *         of zero or above EXECDET_CLIENT_MAX, a minimum above the client count.
 * @pre The caller owns the storage of master and keeps it alive.
 * @post The first round is open and has no request.
 * @reentrant Not reentrant (initializes one instance)
 * @isr Not callable from interrupt context
 * @serviceId 0x01
 * @srs SRS_ExecDet_00006
 */
Core_ErrorType ExecDetMaster_Init(ExecDetMaster_Type * master, const ExecDetMaster_ConfigType * config);

/**
 * @brief Hands the request of one client to the master.
 * @description
 *   A round closes when at least the minimum number of different clients
 *   asked. The master then fixes the response of the round: the next
 *   activation is RUN at the configured time of the first kRun, later
 *   at once; it is SERVICE_DISCOVERY after ExecDetMaster_NotifyServiceChange,
 *   and TERMINATE when the largest loop count reached the configured
 *   number of kRun cycles. A client that asks after the round closed
 *   receives the same response. The round ends when every client that asked
 *   received the response; a client that asks again before that waits
 *   (CORE_E_BUSY), its next request opens the next round.
 * @param[in] master Instance. Must not be NULL.
 * @param[in] clientId Index of the client, below the configured client count.
 * @param[in] request Request of the client. Must not be NULL.
 * @param[out] response Response of the round. Must not be NULL.
 * @return CORE_E_OK: the response is set. CORE_E_BUSY: the round is still
 *         open, the client's request is counted and the caller waits for
 *         ExecDetMaster_GetResponse. CORE_E_INVALID_ARG for a NULL pointer,
 *         CORE_E_OUT_OF_RANGE for an unknown client.
 * @pre ExecDetMaster_Init was called.
 * @reentrant Reentrant (protected by the caller's transport: one request at a time)
 * @isr Not callable from interrupt context
 * @serviceId 0x02
 * @srs SRS_ExecDet_00006
 */
Core_ErrorType ExecDetMaster_Request(ExecDetMaster_Type * master, uint16_t clientId,
                                     const ExecDet_SyncRequestType * request, ExecDet_SyncResponseType * response);

/**
 * @brief Reads the response of the round that just closed.
 * @description
 *   The transport of a client whose request did not close the round
 *   polls this call, or waits on a condition of the transport that the
 *   transport signals when a round closed. The client is noted as served,
 *   so the round can end once every client that asked received the response;
 *   a client that already holds the response gets CORE_E_BUSY.
 * @param[in] master Instance. Must not be NULL.
 * @param[in] clientId Index of the client that reads the response.
 * @param[out] response Response of the round. Must not be NULL.
 * @return CORE_E_OK: the response is set. CORE_E_BUSY while the round is open.
 * @pre ExecDetMaster_Init was called.
 * @reentrant Not reentrant (notes the served clients of a round)
 * @isr Not callable from interrupt context
 * @serviceId 0x03
 * @srs SRS_ExecDet_00006
 */
Core_ErrorType ExecDetMaster_GetResponse(ExecDetMaster_Type * master, uint16_t clientId, ExecDet_SyncResponseType * response);

/**
 * @brief Asks the master to send a new service discovery before the next kRun cycle.
 * @description
 *   The project calls it when a service one of its clients uses went away
 *   and must be replaced. Only the next response carries the request.
 * @param[in] master Instance. Must not be NULL.
 * @return CORE_E_OK, CORE_E_INVALID_ARG for a NULL pointer.
 * @pre ExecDetMaster_Init was called.
 * @reentrant Reentrant (writes one flag)
 * @isr Not callable from interrupt context
 * @serviceId 0x04
 * @srs SRS_ExecDet_00006
 */
Core_ErrorType ExecDetMaster_NotifyServiceChange(ExecDetMaster_Type * master);

#endif /* EXECDET_H */
