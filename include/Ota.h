/**
 * @file Ota.h
 * @module Ota
 * @brief OTA client: download, install and report over the dispatch contract.
 * @description
 *   Ota handles the OTA commands of the contract (check-update, download,
 *   install, confirm) and turns them into events (software-report,
 *   download-progress, download-result, install-result). Downloading runs
 *   chunk by chunk inside Ota_MainFunction; the SHA-256 of the stream is
 *   computed by Crypto and compared with the package. Installation is the
 *   project's call into Ucm. A pending final report survives a reboot
 *   through the persist and restore callbacks.
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */
#ifndef POWERTRAIN_OTA_H
#define POWERTRAIN_OTA_H

#include "Ota_Types.h"

/**
 * @brief Initializes the client and restores a pending confirmation.
 * @param ota Instance. Must not be NULL.
 * @param config Configuration; copied. Must not be NULL.
 * @param port Project callbacks; copied. Must not be NULL.
 * @param conn Session used for events. Must not be NULL.
 * @param crypto Hash engine. Must not be NULL.
 * @return CORE_E_OK or CORE_E_INVALID_ARG.
 * @serviceId 0x1d0
 * @reentrant Not reentrant (own instance)
 * @isr Not callable from interrupt context
 * @srs SRS_Ota_00001
 */
Core_ErrorType Ota_Init(Ota_Type * ota, const Ota_ConfigType * config, const Ota_PortType * port,
                        Conn_Type * conn, Crypto_Type * crypto);

/**
 * @brief Aborts a download and forgets the state.
 * @param ota Instance. Must not be NULL.
 * @return CORE_E_OK or CORE_E_INVALID_ARG.
 * @serviceId 0x1d1
 * @reentrant Not reentrant (own instance)
 * @isr Not callable from interrupt context
 * @srs SRS_Ota_00001
 */
Core_ErrorType Ota_DeInit(Ota_Type * ota);

/**
 * @brief Runs the session and the download work.
 * @description Calls Conn_MainFunction, then fetches one chunk while downloading
 *   and sends the final report of a pending confirmation once connected.
 * @param ota Instance. Must not be NULL.
 * @return CORE_E_OK or CORE_E_INVALID_ARG.
 * @serviceId 0x1d2
 * @reentrant Not reentrant (own instance)
 * @isr Not callable from interrupt context
 * @srs SRS_Ota_00003, SRS_Ota_00004
 */
Core_ErrorType Ota_MainFunction(Ota_Type * ota);

/**
 * @brief Handles one OTA command; plug it into Conn_PortType.command.
 * @description check-update reports the software list, download starts a
 *   download, install calls the project installer, confirm sends the final
 *   install-result. Other types are returned as CORE_E_NOT_SUPPORTED so the
 *   project can route them elsewhere.
 * @param user Pointer given to Conn (the Ota instance).
 * @param type Command type token including quotes.
 * @param typeLength Bytes of type.
 * @param payload Payload object including braces.
 * @param payloadLength Bytes of payload.
 * @return CORE_E_OK, CORE_E_NOT_SUPPORTED, CORE_E_STATE_VIOLATION or CORE_E_INVALID_ARG.
 * @serviceId 0x1d3
 * @reentrant Not reentrant (own instance)
 * @isr Not callable from interrupt context
 * @srs SRS_Ota_00002, SRS_Ota_00005, SRS_Ota_00006
 */
Core_ErrorType Ota_HandleCommand(void * user, const char * type, uint32_t typeLength,
                                 const char * payload, uint32_t payloadLength);

/**
 * @brief Sends the software-report event.
 * @param ota Instance. Must not be NULL.
 * @return CORE_E_OK, CORE_E_STATE_VIOLATION (not connected or event pending) or CORE_E_RESOURCE_UNAVAILABLE.
 * @serviceId 0x1d4
 * @reentrant Not reentrant (own instance)
 * @isr Not callable from interrupt context
 * @srs SRS_Ota_00002
 */
Core_ErrorType Ota_ReportSoftware(Ota_Type * ota);

/**
 * @brief Returns the current state.
 * @param ota Instance. Must not be NULL.
 * @param state Receives the state. Must not be NULL.
 * @return CORE_E_OK or CORE_E_INVALID_ARG.
 * @serviceId 0x1d5
 * @reentrant Reentrant (const instance)
 * @isr Callable from interrupt context
 * @srs SRS_Ota_00001
 */
Core_ErrorType Ota_GetState(const Ota_Type * ota, Ota_StateType * state);

/**
 * @brief Returns the counters.
 * @param ota Instance. Must not be NULL.
 * @param stats Receives the counters. Must not be NULL.
 * @return CORE_E_OK or CORE_E_INVALID_ARG.
 * @serviceId 0x1d6
 * @reentrant Reentrant (const instance)
 * @isr Callable from interrupt context
 * @srs SRS_Ota_00001
 */
Core_ErrorType Ota_GetStats(const Ota_Type * ota, Ota_StatsType * stats);

#endif /* POWERTRAIN_OTA_H */
