/**
 * @file SecOC.c
 * @module SecOC
 * @brief Secure on-board communication for SOME/IP messages.
 * @description
 *   Protect copies the message, appends the next freshness value and the
 *   truncated CMAC over both. Verify takes the leading bytes of a protected
 *   message as input, lets the Crypto service recompute and compare the
 *   CMAC, and accepts only a freshness value newer than the last one
 *   accepted. The two hooks handed to Sm_BindingSetSecurity are thin
 *   wrappers so one instance serves one binding.
 * @srs SRS_SecOC_00001, SRS_SecOC_00002, SRS_SecOC_00003, SRS_SecOC_00004,
 *      SRS_SecOC_00005, SRS_SecOC_00006
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */
#include <string.h>

#include "SecOC.h"

/**
 * @brief Writes a 32-bit freshness value big endian.
 * @param out Buffer of 4 bytes. Must not be NULL.
 * @param value Value to write.
 */
static void SecOC_writeFreshness(uint8_t * out, uint32_t value)
{
    out[0] = (uint8_t)(value >> 24);
    out[1] = (uint8_t)(value >> 16);
    out[2] = (uint8_t)(value >> 8);
    out[3] = (uint8_t)value;
}

/**
 * @brief Reads a 32-bit freshness value big endian.
 * @param in Buffer of 4 bytes. Must not be NULL.
 * @return The value.
 */
static uint32_t SecOC_readFreshness(const uint8_t * in)
{
    return ((uint32_t)in[0] << 24) | ((uint32_t)in[1] << 16) | ((uint32_t)in[2] << 8) | (uint32_t)in[3];
}

/**
 * @brief Tells whether the instance can protect or verify.
 * @param secoc Instance. Must not be NULL.
 * @return 1 when a Crypto service and a valid authenticator length are set, 0 otherwise.
 */
static uint8_t SecOC_isReady(const SecOC_Type * secoc)
{
    return ((secoc->crypto != NULL) && (secoc->authenticatorLength != 0U)
            && (secoc->authenticatorLength <= SECOC_AUTHENTICATOR_MAX))
               ? 1U
               : 0U;
}

/**
 * @brief Computes or checks the truncated CMAC through the Crypto service.
 * @param secoc Instance holding the key. Must not be NULL.
 * @param data Bytes the CMAC covers. Must not be NULL.
 * @param length Bytes of data.
 * @param tag Receives the truncated CMAC when generating, holds the expected
 *            bytes when checking.
 * @param generate 1 to generate, 0 to check.
 * @return The Crypto result; CORE_E_STATE_VIOLATION when a check fails.
 */
static Core_ErrorType SecOC_compute(SecOC_Type * secoc, const uint8_t * data, uint32_t length, uint8_t * tag,
                                    uint8_t generate)
{
    uint32_t tagLength = secoc->authenticatorLength;

    return Crypto_AesCmac(secoc->crypto, secoc->keyId, data, length, tag, &tagLength, generate);
}


Core_ErrorType SecOC_Init(SecOC_Type * secoc, Crypto_Type * crypto, uint32_t keyId, uint8_t authenticatorLength)
{
    Core_ErrorType result;

    if ((secoc == NULL) || (crypto == NULL))
    {
        result = CORE_E_INVALID_ARG;
    }
    else if ((authenticatorLength == 0U) || (authenticatorLength > SECOC_AUTHENTICATOR_MAX))
    {
        result = CORE_E_OUT_OF_RANGE;
    }
    else
    {
        (void)memset(secoc, 0, sizeof(*secoc));
        secoc->crypto = crypto;
        secoc->keyId = keyId;
        secoc->authenticatorLength = authenticatorLength;
        result = CORE_E_OK;
    }

    return result;
}

Core_ErrorType SecOC_Protect(SecOC_Type * secoc, const uint8_t * message, uint32_t length, uint8_t * output,
                             uint32_t outputSize, uint32_t * outputLength)
{
    Core_ErrorType result;

    if ((secoc == NULL) || (message == NULL) || (output == NULL) || (outputLength == NULL))
    {
        result = CORE_E_INVALID_ARG;
    }
    else if (SecOC_isReady(secoc) == 0U)
    {
        result = CORE_E_NOT_INITIALIZED;
    }
    else if (outputSize < (length + SECOC_FRESHNESS_SIZE + secoc->authenticatorLength))
    {
        result = CORE_E_RESOURCE_UNAVAILABLE;
    }
    else
    {
        uint32_t total = length + SECOC_FRESHNESS_SIZE;

        secoc->freshness++;
        (void)memcpy(output, message, length);
        SecOC_writeFreshness(&output[length], secoc->freshness);
        result = SecOC_compute(secoc, output, total, &output[total], 1U);
        if (result == CORE_E_OK)
        {
            *outputLength = total + secoc->authenticatorLength;
        }
        else
        {
            /* The value is not reused; a failed protection still advanced. */
            *outputLength = 0U;
        }
    }

    return result;
}

Core_ErrorType SecOC_Verify(SecOC_Type * secoc, const uint8_t * message, uint32_t length, uint8_t * output,
                            uint32_t outputSize, uint32_t * outputLength)
{
    Core_ErrorType result;

    if ((secoc == NULL) || (message == NULL) || (output == NULL) || (outputLength == NULL))
    {
        result = CORE_E_INVALID_ARG;
    }
    else if (SecOC_isReady(secoc) == 0U)
    {
        result = CORE_E_NOT_INITIALIZED;
    }
    else
    {
        uint32_t overhead = SECOC_FRESHNESS_SIZE + secoc->authenticatorLength;

        if (length < overhead)
        {
            /* Shorter than the appended fields: not a protected message. */
            secoc->dropped++;
            result = CORE_E_STATE_VIOLATION;
        }
        else if (outputSize < (length - overhead))
        {
            result = CORE_E_RESOURCE_UNAVAILABLE;
        }
        else
        {
            /* The CMAC covers the plain message and the freshness value. */
            uint32_t total = length - overhead;
            uint32_t freshness;
            uint8_t tag[SECOC_AUTHENTICATOR_MAX];

            (void)memcpy(tag, &message[total + SECOC_FRESHNESS_SIZE], secoc->authenticatorLength);
            result = SecOC_compute(secoc, message, total + SECOC_FRESHNESS_SIZE, tag, 0U);
            if (result != CORE_E_OK)
            {
                secoc->dropped++;
            }
            else
            {
                freshness = SecOC_readFreshness(&message[total]);

                if (freshness <= secoc->received)
                {
                    /* Replay: not newer than the last accepted message. */
                    secoc->dropped++;
                    result = CORE_E_STATE_VIOLATION;
                }
                else
                {
                    (void)memcpy(output, message, total);
                    *outputLength = total;
                    secoc->received = freshness;
                    result = CORE_E_OK;
                }
            }
        }
    }

    return result;
}

/**
 * @brief Protect hook of a Sm binding.
 * @param context The SecOC instance installed by SecOC_Bind.
 * @param message Plain message.
 * @param length Bytes of the plain message.
 * @param output Receives the protected message.
 * @param outputSize Bytes available in output.
 * @param outputLength Bytes written.
 * @return The result of SecOC_Protect.
 */
static Core_ErrorType SecOC_protectHook(void * context, const uint8_t * message, uint32_t length, uint8_t * output,
                                       uint32_t outputSize, uint32_t * outputLength)
{
    return SecOC_Protect((SecOC_Type *)context, message, length, output, outputSize, outputLength);
}

/**
 * @brief Verify hook of a Sm binding.
 * @param context The SecOC instance installed by SecOC_Bind.
 * @param message Protected message.
 * @param length Bytes of the protected message.
 * @param output Receives the plain message.
 * @param outputSize Bytes available in output.
 * @param outputLength Bytes of the plain message.
 * @return The result of SecOC_Verify.
 */
static Core_ErrorType SecOC_verifyHook(void * context, const uint8_t * message, uint32_t length, uint8_t * output,
                                      uint32_t outputSize, uint32_t * outputLength)
{
    return SecOC_Verify((SecOC_Type *)context, message, length, output, outputSize, outputLength);
}

Core_ErrorType SecOC_Bind(SecOC_Type * secoc, Sm_BindingType * binding)
{
    Core_ErrorType result;

    if ((secoc == NULL) || (binding == NULL))
    {
        result = CORE_E_INVALID_ARG;
    }
    else if (SecOC_isReady(secoc) == 0U)
    {
        result = CORE_E_NOT_INITIALIZED;
    }
    else
    {
        result = Sm_BindingSetSecurity(binding, SecOC_protectHook, SecOC_verifyHook, secoc);
    }

    return result;
}

Core_ErrorType SecOC_SetReceiveFreshness(SecOC_Type * secoc, uint32_t freshness)
{
    Core_ErrorType result;

    if (secoc == NULL)
    {
        result = CORE_E_INVALID_ARG;
    }
    else
    {
        secoc->received = freshness;
        result = CORE_E_OK;
    }

    return result;
}

uint32_t SecOC_GetDropCount(const SecOC_Type * secoc)
{
    return (secoc == NULL) ? 0U : secoc->dropped;
}
