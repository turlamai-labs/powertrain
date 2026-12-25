/**
 * @file SecOC.h
 * @module SecOC
 * @brief Secure on-board communication for SOME/IP messages.
 * @description
 *   A protected message is the plain message followed by a 4-byte freshness
 *   value and a truncated CMAC over both. The receiver recomputes the CMAC
 *   through the Crypto service and accepts the message only when the CMAC
 *   matches and the freshness value is newer than the last accepted one, so
 *   a recorded message cannot be replayed. SecOC_Bind installs the pair of
 *   hooks on a Sm binding.
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */
#ifndef SECOC_H
#define SECOC_H

#include "Core_Error.h"
#include "SecOC_Types.h"
#include "Sm.h"

/**
 * @brief Initializes one instance.
 * @param[out] secoc Instance. Must not be NULL.
 * @param[in] crypto Service holding the key, initialized by the caller. Must not be NULL.
 * @param[in] keyId Slot holding a CMAC key with MAC generate and verify usage.
 * @param[in] authenticatorLength Bytes appended after the freshness value, 1 to SECOC_AUTHENTICATOR_MAX.
 * @return CORE_E_OK, CORE_E_INVALID_ARG, CORE_E_OUT_OF_RANGE.
 * @serviceId 0x60
 * @reentrant FALSE
 * @isr FALSE
 * @srs SRS_SecOC_00001
 */
Core_ErrorType SecOC_Init(SecOC_Type * secoc, Crypto_Type * crypto, uint32_t keyId, uint8_t authenticatorLength);

/**
 * @brief Appends freshness and authenticator to a message.
 * @description The output is message, freshness (4 bytes, big endian, one
 *              higher than the previous) and the truncated CMAC over both.
 *              The freshness value wraps around; a wrap is accepted by the
 *              receiver only after SecOC_SetReceiveFreshness.
 * @param[in] secoc Instance. Must not be NULL.
 * @param[in] message Plain message. Must not be NULL.
 * @param[in] length Bytes of the plain message.
 * @param[out] output Receives the protected message. Must not overlap message.
 * @param[in] outputSize Bytes available in output; length + 4 + authenticatorLength are needed.
 * @param[out] outputLength Bytes written. Must not be NULL.
 * @return CORE_E_OK, CORE_E_INVALID_ARG, CORE_E_NOT_INITIALIZED,
 *         CORE_E_RESOURCE_UNAVAILABLE when output is too small, the Crypto
 *         result otherwise.
 * @serviceId 0x61
 * @reentrant FALSE
 * @isr FALSE
 * @srs SRS_SecOC_00002
 */
Core_ErrorType SecOC_Protect(SecOC_Type * secoc, const uint8_t * message, uint32_t length, uint8_t * output,
                             uint32_t outputSize, uint32_t * outputLength);

/**
 * @brief Verifies a protected message and strips freshness and authenticator.
 * @description A message is accepted when its CMAC matches and its freshness
 *              value is newer than the last accepted one. Rejected messages
 *              are counted and CORE_E_STATE_VIOLATION is returned.
 * @param[in] secoc Instance. Must not be NULL.
 * @param[in] message Protected message. Must not be NULL.
 * @param[in] length Bytes of the protected message.
 * @param[out] output Receives the plain message. Must not overlap message.
 * @param[in] outputSize Bytes available in output.
 * @param[out] outputLength Bytes of the plain message. Must not be NULL.
 * @return CORE_E_OK, CORE_E_INVALID_ARG, CORE_E_NOT_INITIALIZED,
 *         CORE_E_STATE_VIOLATION for a tampered, replayed or malformed
 *         message, CORE_E_RESOURCE_UNAVAILABLE when output is too small.
 * @serviceId 0x62
 * @reentrant FALSE
 * @isr FALSE
 * @srs SRS_SecOC_00003
 */
Core_ErrorType SecOC_Verify(SecOC_Type * secoc, const uint8_t * message, uint32_t length, uint8_t * output,
                            uint32_t outputSize, uint32_t * outputLength);

/**
 * @brief Installs the protection hooks on a Sm binding.
 * @param[in] secoc Instance. Must not be NULL.
 * @param[in,out] binding Binding that protects every message it sends. Must not be NULL.
 * @return CORE_E_OK, CORE_E_INVALID_ARG, the result of Sm_BindingSetSecurity.
 * @serviceId 0x63
 * @reentrant FALSE
 * @isr FALSE
 * @srs SRS_SecOC_00004
 */
Core_ErrorType SecOC_Bind(SecOC_Type * secoc, Sm_BindingType * binding);

/**
 * @brief Sets the freshness value the receiver compares against.
 * @description Used after a restart of the sender or a wrap of the counter.
 * @param[in] secoc Instance. Must not be NULL.
 * @param[in] freshness Value the next accepted message must exceed.
 * @return CORE_E_OK, CORE_E_INVALID_ARG.
 * @serviceId 0x64
 * @reentrant FALSE
 * @isr FALSE
 * @srs SRS_SecOC_00005
 */
Core_ErrorType SecOC_SetReceiveFreshness(SecOC_Type * secoc, uint32_t freshness);

/**
 * @brief Returns the number of messages rejected by SecOC_Verify.
 * @param[in] secoc Instance. NULL returns 0.
 * @return Rejected messages since SecOC_Init.
 * @serviceId 0x65
 * @reentrant FALSE
 * @isr FALSE
 * @srs SRS_SecOC_00006
 */
uint32_t SecOC_GetDropCount(const SecOC_Type * secoc);

#endif /* SECOC_H */
