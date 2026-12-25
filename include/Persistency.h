/**
 * @file Persistency.h
 * @module Persistency
 * @brief Key-value store with power-fail safety.
 * @description
 *   Every key holds one value of up to PERSISTENCY_VALUE_MAX bytes. A write
 *   goes to a free block and is flushed before the old block is released,
 *   so a power loss keeps the previous value or the new one, never a
 *   mixture. Records are CRC protected; a damaged record is ignored at
 *   open. The backend is a port: a file on a host, a flash partition on a
 *   target.
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */
#ifndef PERSISTENCY_H
#define PERSISTENCY_H

#include "Core_Error.h"
#include "Persistency_Types.h"

/**
 * @brief Opens the store and recovers the newest record of every key.
 * @description Every block is read; a record with a wrong magic, length or
 *              CRC is ignored and counted. The record with the highest
 *              sequence of a key wins.
 * @param[out] store Instance. Must not be NULL.
 * @param[in] port Backend callbacks. Must not be NULL with all callbacks set.
 * @return CORE_E_OK, CORE_E_INVALID_ARG, CORE_E_RESOURCE_UNAVAILABLE when
 *         the region is too small, CORE_E_COMMUNICATION_ERROR when the
 *         backend fails.
 * @serviceId 0xb0
 * @reentrant FALSE
 * @isr FALSE
 * @srs SRS_Persistency_00001
 */
Core_ErrorType Persistency_Init(Persistency_Type * store, const Persistency_PortType * port);

/**
 * @brief Reads the value of a key.
 * @param[in] store Instance. Must not be NULL.
 * @param[in] key Key number, below PERSISTENCY_KEY_MAX.
 * @param[out] data Receives the value. May be NULL when size is 0.
 * @param[in] size Bytes available in data.
 * @param[out] length Receives the value length. Must not be NULL.
 * @return CORE_E_OK, CORE_E_INVALID_ARG, CORE_E_NOT_INITIALIZED,
 *         CORE_E_NOT_FOUND when the key is empty, CORE_E_OUT_OF_RANGE
 *         when the key is not configured or the value does not fit,
 *         CORE_E_COMMUNICATION_ERROR when the backend fails.
 * @serviceId 0xb1
 * @reentrant FALSE
 * @isr FALSE
 * @srs SRS_Persistency_00002
 */
Core_ErrorType Persistency_Read(Persistency_Type * store, uint16_t key, uint8_t * data, uint32_t size,
                                 uint32_t * length);

/**
 * @brief Writes the value of a key.
 * @description The new record goes to a free block and is flushed; only
 *              then the magic of the old block is cleared. When no block
 *              is free the obsolete blocks are erased first.
 * @param[in] store Instance. Must not be NULL.
 * @param[in] key Key number, below PERSISTENCY_KEY_MAX.
 * @param[in] data Value. May be NULL when length is 0.
 * @param[in] length Value length, at most PERSISTENCY_VALUE_MAX.
 * @return CORE_E_OK, CORE_E_INVALID_ARG, CORE_E_NOT_INITIALIZED,
 *         CORE_E_OUT_OF_RANGE, CORE_E_RESOURCE_UNAVAILABLE when every
 *         block holds a valid record, CORE_E_COMMUNICATION_ERROR when the
 *         backend fails.
 * @serviceId 0xb2
 * @reentrant FALSE
 * @isr FALSE
 * @srs SRS_Persistency_00003
 */
Core_ErrorType Persistency_Write(Persistency_Type * store, uint16_t key, const uint8_t * data, uint32_t length);

/**
 * @brief Deletes the value of a key.
 * @param[in] store Instance. Must not be NULL.
 * @param[in] key Key number, below PERSISTENCY_KEY_MAX.
 * @return CORE_E_OK, CORE_E_INVALID_ARG, CORE_E_NOT_INITIALIZED,
 *         CORE_E_OUT_OF_RANGE, CORE_E_NOT_FOUND when the key is empty,
 *         CORE_E_COMMUNICATION_ERROR when the backend fails.
 * @serviceId 0xb3
 * @reentrant FALSE
 * @isr FALSE
 * @srs SRS_Persistency_00003
 */
Core_ErrorType Persistency_Delete(Persistency_Type * store, uint16_t key);

/**
 * @brief Erases the whole region and empties every key.
 * @param[in] store Instance. Must not be NULL.
 * @return CORE_E_OK, CORE_E_INVALID_ARG, CORE_E_NOT_INITIALIZED,
 *         CORE_E_COMMUNICATION_ERROR when the backend fails.
 * @serviceId 0xb4
 * @reentrant FALSE
 * @isr FALSE
 * @srs SRS_Persistency_00003
 */
Core_ErrorType Persistency_EraseAll(Persistency_Type * store);

/**
 * @brief Returns the number of records written since Persistency_Init.
 * @param[in] store Instance. NULL returns 0.
 * @return Records written; a wear indicator for the project.
 * @serviceId 0xb5
 * @reentrant FALSE
 * @isr FALSE
 * @srs SRS_Persistency_00004
 */
uint32_t Persistency_GetWriteCount(const Persistency_Type * store);

/**
 * @brief Returns the number of damaged records ignored at open.
 * @param[in] store Instance. NULL returns 0.
 * @return Damaged records found by the last Persistency_Init.
 * @serviceId 0xb6
 * @reentrant FALSE
 * @isr FALSE
 * @srs SRS_Persistency_00004
 */
uint32_t Persistency_GetDamagedCount(const Persistency_Type * store);

#endif /* PERSISTENCY_H */
