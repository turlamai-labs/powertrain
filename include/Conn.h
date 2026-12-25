/**
 * @file Conn.h
 * @module Conn
 * @brief Cloud connectivity: one TLS session with dispatch carrying JSON messages.
 * @description
 *   Conn owns the session state machine (connect, hello, connected, reconnect)
 *   and the message framing; transport, TLS, signature verification and the
 *   clock come from the project through Conn_PortType. Messages are
 *   newline-delimited JSON objects as defined by the dispatch contract
 *   (contract-version 1): commands carry a monotonic sequence and a
 *   signature, events are retried until the backend acknowledges the id.
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */
#ifndef POWERTRAIN_CONN_H
#define POWERTRAIN_CONN_H

#include <stdint.h>

#include "Conn_Types.h"

/**
 * @brief Resets the instance to disconnected.
 * @param conn Instance. Must not be NULL.
 * @param config Configuration; copied into the instance. Must not be NULL.
 * @param port Project callbacks; copied into the instance. Must not be NULL.
 * @return CORE_E_OK or CORE_E_INVALID_ARG; a previous instance loses its session.
 * @serviceId 0x1c0
 * @reentrant Not reentrant (own instance)
 * @isr Not callable from interrupt context
 * @srs SRS_Conn_00001
 */
Core_ErrorType Conn_Init(Conn_Type * conn, const Conn_ConfigType * config, const Conn_PortType * port);

/**
 * @brief Closes the session and forgets the pending event.
 * @param conn Instance. Must not be NULL.
 * @return CORE_E_OK or CORE_E_INVALID_ARG.
 * @serviceId 0x1c1
 * @reentrant Not reentrant (own instance)
 * @isr Not callable from interrupt context
 * @srs SRS_Conn_00001
 */
Core_ErrorType Conn_DeInit(Conn_Type * conn);

/**
 * @brief Sends the hello message (vehicle id, contract version, software list).
 * @description
 *   Called by the state machine after a successful connect; public so a project
 *   can re-register after a software change.
 * @param conn Instance. Must not be NULL.
 * @return CORE_E_OK, CORE_E_INVALID_ARG, CORE_E_STATE_VIOLATION when no session,
 *         CORE_E_RESOURCE_UNAVAILABLE when the message does not fit.
 * @serviceId 0x1c2
 * @reentrant Not reentrant (own instance)
 * @isr Not callable from interrupt context
 * @srs SRS_Conn_00002
 */
Core_ErrorType Conn_SendHello(Conn_Type * conn);

/**
 * @brief Queues an event and sends it; retried until the backend acks the id.
 * @param conn Instance. Must not be NULL.
 * @param type Event type of the contract (e.g. "software-report"). Must not be NULL.
 * @param payloadJson Payload object without braces, e.g. "\"assignment\":\"a1\"". Must not be NULL.
 * @return CORE_E_OK, CORE_E_INVALID_ARG, CORE_E_STATE_VIOLATION when not connected or an
 *         event is still pending, CORE_E_RESOURCE_UNAVAILABLE when the message does not fit.
 * @serviceId 0x1c3
 * @reentrant Not reentrant (own instance)
 * @isr Not callable from interrupt context
 * @srs SRS_Conn_00004
 */
Core_ErrorType Conn_SendEvent(Conn_Type * conn, const char * type, const char * payloadJson);

/**
 * @brief Handles one received message line.
 * @description
 *   welcome completes the handshake; ack clears the pending event; command is
 *   verified (signature, monotonic sequence) and handed to the command callback.
 *   Lines are expected without the trailing newline.
 * @param conn Instance. Must not be NULL.
 * @param text Message text. Must not be NULL.
 * @param length Bytes of text.
 * @return CORE_E_OK, CORE_E_INVALID_ARG, CORE_E_STATE_VIOLATION on a rejected command,
 *         CORE_E_NOT_SUPPORTED on an unknown type.
 * @serviceId 0x1c4
 * @reentrant Not reentrant (own instance)
 * @isr Not callable from interrupt context
 * @srs SRS_Conn_00003, SRS_Conn_00005
 */
Core_ErrorType Conn_ReceiveMessage(Conn_Type * conn, const char * text, uint32_t length);

/**
 * @brief Runs the state machine: connect, hello timeout, receive, resend.
 * @param conn Instance. Must not be NULL.
 * @return CORE_E_OK or CORE_E_INVALID_ARG; connection problems are counted, not returned.
 * @serviceId 0x1c5
 * @reentrant Not reentrant (own instance)
 * @isr Not callable from interrupt context
 * @srs SRS_Conn_00001, SRS_Conn_00004
 */
Core_ErrorType Conn_MainFunction(Conn_Type * conn);

/**
 * @brief Returns the current state.
 * @param conn Instance. Must not be NULL.
 * @param state Receives the state. Must not be NULL.
 * @return CORE_E_OK or CORE_E_INVALID_ARG.
 * @serviceId 0x1c6
 * @reentrant Reentrant (const instance)
 * @isr Callable from interrupt context
 * @srs SRS_Conn_00001
 */
Core_ErrorType Conn_GetState(const Conn_Type * conn, Conn_StateType * state);

/**
 * @brief Returns the counters.
 * @param conn Instance. Must not be NULL.
 * @param stats Receives the counters. Must not be NULL.
 * @return CORE_E_OK or CORE_E_INVALID_ARG.
 * @serviceId 0x1c7
 * @reentrant Reentrant (const instance)
 * @isr Callable from interrupt context
 * @srs SRS_Conn_00001
 */
Core_ErrorType Conn_GetStats(const Conn_Type * conn, Conn_StatsType * stats);

#endif /* POWERTRAIN_CONN_H */
