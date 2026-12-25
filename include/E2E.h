/**
 * @file E2E.h
 * @module E2E
 * @brief End-to-end protection of safety-related data (AUTOSAR E2E profiles 1, 2, 4 and 5).
 * @description
 *   Safety-related data crossing a communication link (SOME/IP payload,
 *   shared memory, a bus) is wrapped with a counter and a CRC over the
 *   data and an identifier. The sender calls Protect before it transmits;
 *   the receiver calls Check and decides on the status. Repetition,
 *   loss, insertion, masquerade and corruption are detected; the counter
 *   state is kept per data element by the caller. The CRC routines of
 *   the Crc module are used with the AUTOSAR parameters, so protected
 *   data interworks with any other AUTOSAR E2E implementation.
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */
#ifndef E2E_H
#define E2E_H

#include "Core_Error.h"
#include "E2E_Types.h"

/**
 * @brief Protects one message with profile 1.
 * @description Writes the counter (0..14, then 0) and the CRC-8 SAE J1850
 *              over the data identifier bytes and every byte but the CRC
 *              byte. The counter of the state advances.
 * @param[in] state Counter state. Must not be NULL.
 * @param[in] config Configuration. Must not be NULL.
 * @param[in,out] data Serialized message. Must not be NULL.
 * @return CORE_E_OK, CORE_E_INVALID_ARG for a NULL pointer or a bad mode,
 *         CORE_E_OUT_OF_RANGE for an offset beyond the data.
 * @serviceId 0x140
 * @reentrant FALSE
 * @isr TRUE
 * @srs SRS_E2E_00001
 */
Core_ErrorType E2E_P01Protect(E2E_P01StateType * state, const E2E_P01ConfigType * config, uint8_t * data);

/**
 * @brief Checks one message with profile 1.
 * @description CRC first, then the counter: equal is a repetition, a step
 *              above the configured maximum is a synchronization error
 *              unless the maximum is 14, a step within is OK (OKSOMELOST
 *              when the step is above 1) and the state follows the counter.
 * @param[in] state Counter state. Must not be NULL.
 * @param[in] config Configuration. Must not be NULL.
 * @param[in] data Serialized message. Must not be NULL.
 * @param[out] status Result. Must not be NULL.
 * @return CORE_E_OK, CORE_E_INVALID_ARG for a NULL pointer or a bad mode,
 *         CORE_E_OUT_OF_RANGE for an offset beyond the data.
 * @serviceId 0x141
 * @reentrant FALSE
 * @isr TRUE
 * @srs SRS_E2E_00002
 */
Core_ErrorType E2E_P01Check(E2E_P01StateType * state, const E2E_P01ConfigType * config, const uint8_t * data,
                            E2E_CheckStatusType * status);

/**
 * @brief Protects one message with profile 2.
 * @description Writes the counter (0..15, then 0) and the CRC-8 0x2F over
 *              the data identifier the counter selects and every byte but
 *              the CRC byte.
 * @param[in] state Counter state. Must not be NULL.
 * @param[in] config Configuration. Must not be NULL.
 * @param[in,out] data Serialized message. Must not be NULL.
 * @return CORE_E_OK, CORE_E_INVALID_ARG for a NULL pointer,
 *         CORE_E_OUT_OF_RANGE for an offset beyond the data.
 * @serviceId 0x142
 * @reentrant FALSE
 * @isr TRUE
 * @srs SRS_E2E_00003
 */
Core_ErrorType E2E_P02Protect(E2E_P02StateType * state, const E2E_P02ConfigType * config, uint8_t * data);

/**
 * @brief Checks one message with profile 2.
 * @param[in] state Counter state. Must not be NULL.
 * @param[in] config Configuration. Must not be NULL.
 * @param[in] data Serialized message. Must not be NULL.
 * @param[out] status Result. Must not be NULL.
 * @return CORE_E_OK, CORE_E_INVALID_ARG for a NULL pointer,
 *         CORE_E_OUT_OF_RANGE for an offset beyond the data.
 * @serviceId 0x143
 * @reentrant FALSE
 * @isr TRUE
 * @srs SRS_E2E_00003
 */
Core_ErrorType E2E_P02Check(E2E_P02StateType * state, const E2E_P02ConfigType * config, const uint8_t * data,
                            E2E_CheckStatusType * status);

/**
 * @brief Protects one message with profile 4.
 * @description Header of eight bytes: length (two bytes, big endian), the
 *              counter (two bytes, big endian, 0..65535), the CRC-32
 *              0xF4ACFB13 (four bytes, big endian) over the length, the
 *              four bytes of the identifier and the data. The counter is
 *              not covered by the CRC.
 * @param[in] state Counter state. Must not be NULL.
 * @param[in] config Configuration. Must not be NULL.
 * @param[in,out] data Serialized message. Must not be NULL.
 * @return CORE_E_OK, CORE_E_INVALID_ARG for a NULL pointer or a length
 *         below nine bytes or above E2E_P04_DATA_MAX.
 * @serviceId 0x144
 * @reentrant FALSE
 * @isr TRUE
 * @srs SRS_E2E_00004
 */
Core_ErrorType E2E_P04Protect(E2E_P04StateType * state, const E2E_P04ConfigType * config, uint8_t * data);

/**
 * @brief Checks one message with profile 4.
 * @description Length and CRC first (a mismatch is WRONGCRC), then the
 *              counter as in profile 2.
 * @param[in] state Counter state. Must not be NULL.
 * @param[in] config Configuration. Must not be NULL.
 * @param[in] data Serialized message. Must not be NULL.
 * @param[out] status Result. Must not be NULL.
 * @return CORE_E_OK, CORE_E_INVALID_ARG for a NULL pointer.
 * @serviceId 0x145
 * @reentrant FALSE
 * @isr TRUE
 * @srs SRS_E2E_00004
 */
Core_ErrorType E2E_P04Check(E2E_P04StateType * state, const E2E_P04ConfigType * config, const uint8_t * data,
                             E2E_CheckStatusType * status);

/**
 * @brief Protects one message with profile 5.
 * @description Writes the counter (0..255, then 0) and the CRC-16
 *              CCITT-FALSE (two bytes, big endian) over the two bytes of
 *              the identifier and every byte but the two CRC bytes. The
 *              counter is not covered by the CRC.
 * @param[in] state Counter state. Must not be NULL.
 * @param[in] config Configuration. Must not be NULL.
 * @param[in,out] data Serialized message. Must not be NULL.
 * @return CORE_E_OK, CORE_E_INVALID_ARG for a NULL pointer,
 *         CORE_E_OUT_OF_RANGE for an offset beyond the data.
 * @serviceId 0x146
 * @reentrant FALSE
 * @isr TRUE
 * @srs SRS_E2E_00005
 */
Core_ErrorType E2E_P05Protect(E2E_P05StateType * state, const E2E_P05ConfigType * config, uint8_t * data);

/**
 * @brief Checks one message with profile 5.
 * @param[in] state Counter state. Must not be NULL.
 * @param[in] config Configuration. Must not be NULL.
 * @param[in] data Serialized message. Must not be NULL.
 * @param[out] status Result. Must not be NULL.
 * @return CORE_E_OK, CORE_E_INVALID_ARG for a NULL pointer,
 *         CORE_E_OUT_OF_RANGE for an offset beyond the data.
 * @serviceId 0x147
 * @reentrant FALSE
 * @isr TRUE
 * @srs SRS_E2E_00005
 */
Core_ErrorType E2E_P05Check(E2E_P05StateType * state, const E2E_P05ConfigType * config, const uint8_t * data,
                             E2E_CheckStatusType * status);

#endif /* E2E_H */
