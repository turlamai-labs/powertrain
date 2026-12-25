/**
 * @file Sovd.h
 * @module Sovd
 * @brief Vehicle diagnostics service (SOVD, ISO 17978): REST resources over HTTP, WebSocket frames.
 * @description
 *   The service turns an HTTP request (method and path) into a JSON answer
 *   or a status code. The transport (TLS, the TCP connection) belongs to the
 *   project or to Connectivity; Sovd parses, routes, encodes and counts.
 *   Resources live under /vehicle: the vehicle, its applications, and per
 *   application faults, data, configuration, logs, updates and diagnostics.
 *   The same handler serves remote sessions: dispatch wraps method, path and
 *   body in a sovd-request and gets status and body back.
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */
#ifndef SOVD_H
#define SOVD_H

#include "Sovd_Types.h"

/**
 * @brief Initializes the service in read-only mode.
 * @param sovd Service. Must not be NULL.
 * @param config Configuration. Must not be NULL.
 * @param port Port of the project. May be NULL (every resource without a callback answers 501).
 * @return CORE_E_OK: initialized. CORE_E_INVALID_ARG: NULL pointer.
 *         CORE_E_OUT_OF_RANGE: more applications than SOVD_APP_MAX.
 *         CORE_E_RESOURCE_UNAVAILABLE: duplicate application name.
 * @post mode is SOVD_MODE_READ_ONLY; counters are zero.
 * @reentrant Not reentrant (one service)
 * @isr Not callable from interrupt context
 * @serviceId 0x1a0
 * @srs SRS_Sovd_00001
 */
Core_ErrorType Sovd_Init(Sovd_Type * sovd, const Sovd_ConfigType * config, const Sovd_PortType * port);

/**
 * @brief Parses the request line of an HTTP request.
 * @param request Bytes of the request. Must not be NULL.
 * @param length Bytes available.
 * @param[out] method Receives the method. Must not be NULL.
 * @param[out] path Receives the path without the query, zero terminated. Must not be NULL.
 * @param pathCapacity Bytes available including the terminator.
 * @param[out] bodyOffset Offset of the body (after the blank line). Must not be NULL.
 * @return CORE_E_OK: parsed. CORE_E_INVALID_ARG: NULL pointer or malformed request line.
 *         CORE_E_OUT_OF_RANGE: path longer than pathCapacity. CORE_E_COMMUNICATION_ERROR: no blank line yet.
 * @reentrant Reentrant
 * @isr Not callable from interrupt context
 * @serviceId 0x1a1
 * @srs SRS_Sovd_00002
 */
Core_ErrorType Sovd_ParseHttp(const uint8_t * request, uint32_t length, Sovd_MethodType * method, char * path,
                              uint32_t pathCapacity, uint32_t * bodyOffset);

/**
 * @brief Handles one request and builds the JSON answer.
 * @param sovd Service. Must not be NULL.
 * @param method HTTP method.
 * @param path Resource path, zero terminated. Must not be NULL.
 * @param body Request body; NULL when there is none.
 * @param bodyLength Bytes of the body.
 * @param response Receives the body. May be NULL when capacity is 0.
 * @param capacity Bytes available.
 * @param[out] status Receives the HTTP status code. Must not be NULL.
 * @param[out] responseLength Bytes written. Must not be NULL.
 * @return CORE_E_OK: answered (status says how). CORE_E_INVALID_ARG: NULL pointer.
 *         CORE_E_RESOURCE_UNAVAILABLE: the answer does not fit.
 * @reentrant Not reentrant (one service)
 * @isr Not callable from interrupt context
 * @serviceId 0x1a2
 * @srs SRS_Sovd_00003, SRS_Sovd_00004, SRS_Sovd_00005, SRS_Sovd_00006, SRS_Sovd_00007
 */
Core_ErrorType Sovd_Handle(Sovd_Type * sovd, Sovd_MethodType method, const char * path, const uint8_t * body,
                           uint32_t bodyLength, char * response, uint32_t capacity, uint32_t * status,
                           uint32_t * responseLength);

/**
 * @brief Formats a complete HTTP response around a body.
 * @param status Status code.
 * @param body Body bytes; NULL for an empty body.
 * @param bodyLength Bytes of the body.
 * @param response Receives the response. Must not be NULL.
 * @param capacity Bytes available.
 * @param[out] responseLength Bytes written. Must not be NULL.
 * @return CORE_E_OK or CORE_E_RESOURCE_UNAVAILABLE.
 * @reentrant Reentrant
 * @isr Not callable from interrupt context
 * @serviceId 0x1a3
 * @srs SRS_Sovd_00002
 */
Core_ErrorType Sovd_BuildHttpResponse(uint32_t status, const char * body, uint32_t bodyLength, char * response,
                                       uint32_t capacity, uint32_t * responseLength);

/**
 * @brief Encodes one WebSocket frame (server to client: unmasked).
 * @param opcode SOVD_WS_* opcode.
 * @param payload Payload bytes; NULL when empty.
 * @param payloadLength Bytes of the payload.
 * @param frame Receives the frame. Must not be NULL.
 * @param capacity Bytes available.
 * @param[out] frameLength Bytes written. Must not be NULL.
 * @return CORE_E_OK or CORE_E_RESOURCE_UNAVAILABLE / CORE_E_INVALID_ARG.
 * @reentrant Reentrant
 * @isr Not callable from interrupt context
 * @serviceId 0x1a4
 * @srs SRS_Sovd_00008
 */
Core_ErrorType Sovd_WsEncode(uint8_t opcode, const uint8_t * payload, uint32_t payloadLength, uint8_t * frame,
                             uint32_t capacity, uint32_t * frameLength);

/**
 * @brief Decodes one WebSocket frame (client to server: masked) and unmasks the payload in place.
 * @param frame Frame bytes; the payload is unmasked in the buffer. Must not be NULL.
 * @param length Bytes available.
 * @param[out] opcode Receives the opcode. Must not be NULL.
 * @param[out] payloadOffset Offset of the payload inside frame. Must not be NULL.
 * @param[out] payloadLength Bytes of the payload. Must not be NULL.
 * @return CORE_E_OK: decoded. CORE_E_INVALID_ARG: NULL pointer or malformed frame.
 *         CORE_E_COMMUNICATION_ERROR: the frame is not masked (servers refuse unmasked client frames).
 * @reentrant Reentrant
 * @isr Not callable from interrupt context
 * @serviceId 0x1a5
 * @srs SRS_Sovd_00008
 */
Core_ErrorType Sovd_WsParse(uint8_t * frame, uint32_t length, uint8_t * opcode, uint32_t * payloadOffset,
                            uint32_t * payloadLength);

/**
 * @brief Switches the access mode.
 * @param sovd Service. Must not be NULL.
 * @param mode New mode.
 * @return CORE_E_OK or CORE_E_INVALID_ARG.
 * @reentrant Not reentrant (one service)
 * @isr Not callable from interrupt context
 * @serviceId 0x1a6
 * @srs SRS_Sovd_00007
 */
Core_ErrorType Sovd_SetMode(Sovd_Type * sovd, Sovd_ModeType mode);

/**
 * @brief Returns the counters of the service.
 * @param sovd Service. Must not be NULL.
 * @param stats Receives a copy. Must not be NULL.
 * @return CORE_E_OK or CORE_E_INVALID_ARG.
 * @reentrant Reentrant for distinct stats
 * @isr Not callable from interrupt context
 * @serviceId 0x1a7
 * @srs SRS_Sovd_00001
 */
Core_ErrorType Sovd_GetStats(const Sovd_Type * sovd, Sovd_StatsType * stats);

#endif /* SOVD_H */
