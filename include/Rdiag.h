/**
 * @file Rdiag.h
 * @module Rdiag
 * @brief Remote diagnostic sessions: the vehicle side of the dispatch contract.
 * @description
 *   The backend opens a session (open-session), sends SOVD requests
 *   (sovd-request) and closes it (close-session). Rdiag checks every request
 *   against the resources and the mode of the open session, runs it through
 *   the project's Sovd service and answers with a sovd-response event; the
 *   session-opened and session-closed events report the state of the
 *   session. Events that cannot be sent right away are queued and flushed by
 *   the main function. Nothing is stored on the vehicle: the audit callback
 *   and the backend keep the record.
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */
#ifndef POWERTRAIN_RDIAG_H
#define POWERTRAIN_RDIAG_H

#include "Rdiag_Types.h"

/**
 * @brief Initializes the module without an open session.
 * @param rdiag Instance. Must not be NULL.
 * @param config Configuration; copied. Must not be NULL.
 * @param port Project callbacks; copied (may be NULL: no audit).
 * @param conn Session used for events. Must not be NULL.
 * @param sovd Service that answers the requests. Must not be NULL.
 * @return CORE_E_OK or CORE_E_INVALID_ARG.
 * @serviceId 0x1e0
 * @reentrant Not reentrant (own instance)
 * @isr Not callable from interrupt context
 * @srs SRS_Rdiag_00001
 */
Core_ErrorType Rdiag_Init(Rdiag_Type * rdiag, const Rdiag_ConfigType * config, const Rdiag_PortType * port,
                          Conn_Type * conn, Sovd_Type * sovd);

/**
 * @brief Forgets the session and the queued events.
 * @param rdiag Instance. Must not be NULL.
 * @return CORE_E_OK or CORE_E_INVALID_ARG.
 * @serviceId 0x1e1
 * @reentrant Not reentrant (own instance)
 * @isr Not callable from interrupt context
 * @srs SRS_Rdiag_00001
 */
Core_ErrorType Rdiag_DeInit(Rdiag_Type * rdiag);

/**
 * @brief Sends the queued events while the channel accepts them.
 * @description
 *   Call it from the project's main loop, after Conn_MainFunction so that an
 *   ack has already freed the slot.
 * @param rdiag Instance. Must not be NULL.
 * @return CORE_E_OK or CORE_E_INVALID_ARG; a channel that is still busy or
 *         closed keeps the queue and is not an error.
 * @serviceId 0x1e2
 * @reentrant Not reentrant (own instance)
 * @isr Not callable from interrupt context
 * @srs SRS_Rdiag_00004
 */
Core_ErrorType Rdiag_MainFunction(Rdiag_Type * rdiag);

/**
 * @brief Handles one command of the contract.
 * @description
 *   open-session binds the resources to a new session and answers
 *   session-opened; close-session and sovd-request about the open session
 *   do what the contract says; a command about another session is ignored
 *   with CORE_E_OK (the backend may have closed it while the vehicle was
 *   offline). Other types are returned as CORE_E_NOT_SUPPORTED so the
 *   project can route them elsewhere.
 * @param user Pointer given to Conn (the Rdiag instance).
 * @param type Command type token including quotes.
 * @param typeLength Bytes of type.
 * @param payload Payload object including braces.
 * @param payloadLength Bytes of payload.
 * @return CORE_E_OK, CORE_E_NOT_SUPPORTED, CORE_E_STATE_VIOLATION (read-write
 *         is not allowed, or a session is already open), CORE_E_INVALID_ARG.
 * @serviceId 0x1e3
 * @reentrant Not reentrant (own instance)
 * @isr Not callable from interrupt context
 * @srs SRS_Rdiag_00002, SRS_Rdiag_00003, SRS_Rdiag_00005
 */
Core_ErrorType Rdiag_HandleCommand(void * user, const char * type, uint32_t typeLength, const char * payload,
                                   uint32_t payloadLength);

/**
 * @brief Closes the open session on the vehicle's own initiative.
 * @description
 *   The project calls it when the session must end locally (a safety state,
 *   the Sovd service going away). The backend receives session-closed with
 *   the detail. Nothing happens when no session is open.
 * @param rdiag Instance. Must not be NULL.
 * @param detail Why the session ends; NULL for no detail.
 * @return CORE_E_OK, CORE_E_STATE_VIOLATION when the channel is closed,
 *         CORE_E_RESOURCE_UNAVAILABLE, CORE_E_INVALID_ARG.
 * @serviceId 0x1e4
 * @reentrant Not reentrant (own instance)
 * @isr Not callable from interrupt context
 * @srs SRS_Rdiag_00002
 */
Core_ErrorType Rdiag_Close(Rdiag_Type * rdiag, const char * detail);

/**
 * @brief Copies the counters.
 * @param rdiag Instance. Must not be NULL.
 * @param stats Receives the counters. Must not be NULL.
 * @return CORE_E_OK or CORE_E_INVALID_ARG.
 * @serviceId 0x1e5
 * @reentrant Reentrant (own instance)
 * @isr Not callable from interrupt context
 * @srs SRS_Rdiag_00006
 */
Core_ErrorType Rdiag_GetStats(const Rdiag_Type * rdiag, Rdiag_StatsType * stats);

#endif /* POWERTRAIN_RDIAG_H */
