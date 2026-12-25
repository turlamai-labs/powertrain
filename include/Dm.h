/**
 * @file Dm.h
 * @module Dm
 * @brief Diagnostics on the SoC: UDS server over DoIP, forwarding to the MCU.
 * @description
 *   Dm answers ISO 14229 requests: sessions, security access, reading and
 *   writing data identifiers, routine control, reading and clearing DTCs,
 *   tester present and ECU reset. Data identifiers and routines are served
 *   by callbacks or forwarded to the Dcm of the MCU (chassis). The server
 *   is transport independent: the project hands in UDS requests; a DoIP
 *   helper parses diagnostic messages and wraps the answer.
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */
#ifndef DM_H
#define DM_H

#include "Core_Error.h"
#include "Dm_Types.h"

/** Negative response codes used by the server. */
#define DM_NRC_SERVICE_NOT_SUPPORTED 0x11U
#define DM_NRC_SUB_FUNCTION_NOT_SUPPORTED 0x12U
#define DM_NRC_INCORRECT_MESSAGE_LENGTH 0x13U
#define DM_NRC_BUSY_REPEAT_REQUEST 0x21U
#define DM_NRC_CONDITIONS_NOT_CORRECT 0x22U
#define DM_NRC_REQUEST_SEQUENCE_ERROR 0x24U
#define DM_NRC_REQUEST_OUT_OF_RANGE 0x31U
#define DM_NRC_SECURITY_ACCESS_DENIED 0x33U
#define DM_NRC_INVALID_KEY 0x35U
#define DM_NRC_EXCEED_NUMBER_OF_ATTEMPTS 0x36U
#define DM_NRC_REQUIRED_TIME_DELAY_NOT_EXPIRED 0x37U
#define DM_NRC_SERVICE_NOT_SUPPORTED_IN_ACTIVE_SESSION 0x7FU

/**
 * @brief Initializes the server in the default session, locked.
 * @param[out] dm Instance. Must not be NULL.
 * @param[in] config Data identifiers, routines, timeouts. Must not be NULL.
 * @param[in] port Project callbacks. Must not be NULL.
 * @return CORE_E_OK, CORE_E_INVALID_ARG for a NULL pointer or a missing
 *         seed, key or forward callback, CORE_E_RESOURCE_UNAVAILABLE for
 *         a duplicate identifier, CORE_E_OUT_OF_RANGE for too many entries.
 * @serviceId 0x160
 * @reentrant FALSE
 * @isr FALSE
 * @srs SRS_Dm_00001
 */
Core_ErrorType Dm_Init(Dm_Type * dm, const Dm_ConfigType * config, const Dm_PortType * port);

/**
 * @brief Handles one UDS request and builds the response.
 * @description Checks session and security, serves the service through the
 *              configuration or the port, and builds a negative response
 *              (0x7F) when the request is rejected.
 * @param[in] dm Instance. Must not be NULL.
 * @param[in] request UDS request bytes, service identifier first. Must not be NULL.
 * @param[in] requestLength Bytes.
 * @param[out] response Receives the response. Must not be NULL.
 * @param[in] capacity Bytes available.
 * @param[out] responseLength Bytes written. Must not be NULL.
 * @return CORE_E_OK (also for a negative response), CORE_E_INVALID_ARG
 *         for a NULL pointer or an empty request, CORE_E_RESOURCE_UNAVAILABLE
 *         when the response does not fit.
 * @serviceId 0x161
 * @reentrant FALSE
 * @isr FALSE
 * @srs SRS_Dm_00002
 */
Core_ErrorType Dm_HandleRequest(Dm_Type * dm, const uint8_t * request, uint32_t requestLength, uint8_t * response,
                                 uint32_t capacity, uint32_t * responseLength);

/**
 * @brief Handles one DoIP diagnostic message (payload type 0x8001).
 * @description Parses the DoIP header, checks the protocol version and the
 *              target address, runs the UDS request inside and wraps the
 *              answer into a diagnostic message acknowledgement (0x8002).
 * @param[in] dm Instance. Must not be NULL.
 * @param[in] pdu DoIP header and payload. Must not be NULL.
 * @param[in] pduLength Bytes.
 * @param[out] response Receives the DoIP message. Must not be NULL.
 * @param[in] capacity Bytes available.
 * @param[out] responseLength Bytes written. Must not be NULL.
 * @return CORE_E_OK, CORE_E_INVALID_ARG for a NULL pointer or a malformed
 *         header, CORE_E_NOT_ALLOWED for a wrong target address,
 *         CORE_E_NOT_SUPPORTED for another payload type,
 *         CORE_E_RESOURCE_UNAVAILABLE when the response does not fit.
 * @serviceId 0x162
 * @reentrant FALSE
 * @isr FALSE
 * @srs SRS_Dm_00003
 */
Core_ErrorType Dm_DoipReceive(Dm_Type * dm, const uint8_t * pdu, uint32_t pduLength, uint8_t * response,
                              uint32_t capacity, uint32_t * responseLength);

/**
 * @brief Watches the S3 timeout.
 * @description Without a request for the configured time the extended and
 *              programming sessions return to the default session and the
 *              security access locks.
 * @param[in] dm Instance. Must not be NULL.
 * @return CORE_E_OK, CORE_E_INVALID_ARG for a NULL pointer.
 * @serviceId 0x163
 * @reentrant FALSE
 * @isr FALSE
 * @srs SRS_Dm_00004
 */
Core_ErrorType Dm_MainFunction(Dm_Type * dm);

/**
 * @brief Reads the session, the security state and the counters.
 * @param[in] dm Instance. Must not be NULL.
 * @param[out] session Session. May be NULL.
 * @param[out] security Security state. May be NULL.
 * @param[out] requests Requests served. May be NULL.
 * @param[out] nrcs Negative responses sent. May be NULL.
 * @return CORE_E_OK, CORE_E_INVALID_ARG for a NULL instance.
 * @serviceId 0x164
 * @reentrant FALSE
 * @isr FALSE
 * @srs SRS_Dm_00004
 */
Core_ErrorType Dm_GetStatus(const Dm_Type * dm, Dm_SessionType * session, Dm_SecurityStateType * security,
                            uint32_t * requests, uint32_t * nrcs);

#endif /* DM_H */
