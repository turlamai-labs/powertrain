/**
 * @file SecBoot.c
 * @module SecBoot
 * @brief Secure boot: manifest check, streamed image hash and slot fallback.
 * @description
 *   Start parses the manifest, pins the certificate through KeyM and hands
 *   the signature to the project port, then opens the hash. Update feeds
 *   the image in chunks; Finish compares hash and length. Slot records are
 *   TRIAL, VALID or BAD: selecting a TRIAL slot counts the attempt, the
 *   application confirms it, and a slot that failed too often is BAD so
 *   the previous VALID slot is booted again.
 * @srs SRS_SecBoot_00001, SRS_SecBoot_00002, SRS_SecBoot_00003,
 *      SRS_SecBoot_00004, SRS_SecBoot_00005
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */
#include <string.h>

#include "SecBoot.h"

/** Magic at the start of every manifest. */
static const uint8_t SecBoot_magic[4] = { 'P', 'W', 'S', 'B' };

/**
 * @brief Reads a 32-bit value big endian.
 * @param in Buffer of 4 bytes. Must not be NULL.
 * @return The value.
 */
static uint32_t SecBoot_readU32(const uint8_t * in)
{
    return ((uint32_t)in[0] << 24) | ((uint32_t)in[1] << 16) | ((uint32_t)in[2] << 8) | (uint32_t)in[3];
}

/**
 * @brief Compares two hashes in constant time.
 * @param left First hash. Must not be NULL.
 * @param right Second hash. Must not be NULL.
 * @return 1 when equal, 0 otherwise.
 */
static uint8_t SecBoot_hashesEqual(const uint8_t * left, const uint8_t * right)
{
    uint8_t difference = 0U;

    for (uint32_t index = 0U; index < CRYPTO_SHA256_DIGEST_SIZE; index++)
    {
        difference = (uint8_t)(difference | (uint8_t)(left[index] ^ right[index]));
    }
    return (uint8_t)(difference == 0U);
}

/**
 * @brief Returns the slot record or NULL for a bad slot number.
 * @param secboot Instance. Must not be NULL.
 * @param slot Slot number.
 * @return The record or NULL.
 */
static SecBoot_SlotType * SecBoot_slot(SecBoot_Type * secboot, uint32_t slot)
{
    return (slot < 2U) ? &secboot->slots[slot] : NULL;
}

/**
 * @brief Ends the streaming state after an image.
 * @param secboot Instance. Must not be NULL.
 */
static void SecBoot_stop(SecBoot_Type * secboot)
{
    secboot->streaming = 0U;
    secboot->received = 0U;
    secboot->expectedLength = 0U;
    (void)memset(secboot->expectedHash, 0, sizeof(secboot->expectedHash));
}

/**
 * @brief Rejects an image and ends the streaming state.
 * @param secboot Instance. Must not be NULL.
 * @return Always CORE_E_STATE_VIOLATION.
 */
static Core_ErrorType SecBoot_reject(SecBoot_Type * secboot)
{
    secboot->rejected++;
    SecBoot_stop(secboot);
    return CORE_E_STATE_VIOLATION;
}

Core_ErrorType SecBoot_Init(SecBoot_Type * secboot, Crypto_Type * crypto, KeyM_Type * keym,
                            const SecBoot_PortType * port)
{
    Core_ErrorType result;

    if ((secboot == NULL) || (crypto == NULL) || (keym == NULL) || (port == NULL) || (port->verifySignature == NULL))
    {
        result = CORE_E_INVALID_ARG;
    }
    else
    {
        (void)memset(secboot, 0, sizeof(*secboot));
        secboot->crypto = crypto;
        secboot->keym = keym;
        secboot->port = *port;
        result = CORE_E_OK;
    }

    return result;
}

Core_ErrorType SecBoot_Start(SecBoot_Type * secboot, const uint8_t * manifest, uint32_t length,
                             uint32_t * imageLength)
{
    Core_ErrorType result;

    if ((secboot == NULL) || (manifest == NULL))
    {
        result = CORE_E_INVALID_ARG;
    }
    else if (secboot->streaming != 0U)
    {
        result = CORE_E_BUSY;
    }
    else if ((length < SECBOOT_HEADER_SIZE) || (memcmp(manifest, SecBoot_magic, sizeof(SecBoot_magic)) != 0))
    {
        /* Too short for the header, or not a manifest. */
        secboot->rejected++;
        result = CORE_E_STATE_VIOLATION;
    }
    else
    {
        uint32_t manifestLength = SecBoot_readU32(&manifest[4]);
        uint32_t announced = SecBoot_readU32(&manifest[8]);
        uint32_t certificateLength = SecBoot_readU32(&manifest[44]);
        uint32_t signatureLength = SecBoot_readU32(&manifest[48]);

        if ((manifestLength != length) || (certificateLength == 0U) || (signatureLength == 0U)
            || (length != (SECBOOT_HEADER_SIZE + certificateLength + signatureLength)))
        {
            secboot->rejected++;
            result = CORE_E_STATE_VIOLATION;
        }
        else
        {
            const uint8_t * certificate = &manifest[SECBOOT_HEADER_SIZE];
            const uint8_t * signature = &certificate[certificateLength];

            /* The certificate must be a trusted one and the header signed. */
            result = KeyM_TrustAnchorVerify(secboot->keym, certificate, certificateLength, NULL);
            if (result == CORE_E_OK)
            {
                result = secboot->port.verifySignature(secboot->port.context, certificate, certificateLength, manifest,
                                                       SECBOOT_HEADER_SIZE, signature, signatureLength);
                if (result == CORE_E_OK)
                {
                    result = Crypto_HashStart(secboot->crypto);
                    if (result == CORE_E_OK)
                    {
                        (void)memcpy(secboot->expectedHash, &manifest[12], CRYPTO_SHA256_DIGEST_SIZE);
                        secboot->expectedLength = announced;
                        secboot->received = 0U;
                        secboot->streaming = 1U;
                        if (imageLength != NULL)
                        {
                            *imageLength = announced;
                        }
                    }
                }
            }

            if ((result != CORE_E_OK) && (result != CORE_E_BUSY))
            {
                /* Only a content problem counts as a rejected image. */
                secboot->rejected++;
            }
        }
    }

    return result;
}

Core_ErrorType SecBoot_Update(SecBoot_Type * secboot, const uint8_t * data, uint32_t length)
{
    Core_ErrorType result;

    if ((secboot == NULL) || (data == NULL))
    {
        result = CORE_E_INVALID_ARG;
    }
    else if (secboot->streaming == 0U)
    {
        result = CORE_E_NOT_ALLOWED;
    }
    else if ((secboot->received + length) > secboot->expectedLength)
    {
        /* More bytes than announced: reject without waiting for the end. */
        result = SecBoot_reject(secboot);
    }
    else
    {
        result = Crypto_HashUpdate(secboot->crypto, data, length);
        if (result == CORE_E_OK)
        {
            secboot->received += length;
        }
    }

    return result;
}

Core_ErrorType SecBoot_Finish(SecBoot_Type * secboot)
{
    Core_ErrorType result;

    if (secboot == NULL)
    {
        result = CORE_E_INVALID_ARG;
    }
    else if (secboot->streaming == 0U)
    {
        result = CORE_E_NOT_ALLOWED;
    }
    else if (secboot->received != secboot->expectedLength)
    {
        /* Shorter than announced. */
        result = SecBoot_reject(secboot);
    }
    else
    {
        uint8_t digest[CRYPTO_SHA256_DIGEST_SIZE];

        result = Crypto_HashFinish(secboot->crypto, digest);
        if (result != CORE_E_OK)
        {
            SecBoot_stop(secboot);
        }
        else if (SecBoot_hashesEqual(digest, secboot->expectedHash) == 0U)
        {
            result = SecBoot_reject(secboot);
        }
        else
        {
            SecBoot_stop(secboot);
            result = CORE_E_OK;
        }
    }

    return result;
}

Core_ErrorType SecBoot_SlotSetTrial(SecBoot_Type * secboot, uint32_t slot)
{
    Core_ErrorType result;
    SecBoot_SlotType * record = (secboot != NULL) ? SecBoot_slot(secboot, slot) : NULL;

    if (secboot == NULL)
    {
        result = CORE_E_INVALID_ARG;
    }
    else if (record == NULL)
    {
        result = CORE_E_OUT_OF_RANGE;
    }
    else
    {
        record->state = (uint8_t)SECBOOT_SLOT_TRIAL;
        record->attempts = 0U;
        result = CORE_E_OK;
    }

    return result;
}

Core_ErrorType SecBoot_SlotConfirm(SecBoot_Type * secboot, uint32_t slot)
{
    Core_ErrorType result;
    SecBoot_SlotType * record = (secboot != NULL) ? SecBoot_slot(secboot, slot) : NULL;

    if (secboot == NULL)
    {
        result = CORE_E_INVALID_ARG;
    }
    else if (record == NULL)
    {
        result = CORE_E_OUT_OF_RANGE;
    }
    else if ((record->state == (uint8_t)SECBOOT_SLOT_EMPTY) || (record->state == (uint8_t)SECBOOT_SLOT_BAD))
    {
        result = CORE_E_STATE_VIOLATION;
    }
    else
    {
        record->state = (uint8_t)SECBOOT_SLOT_VALID;
        record->attempts = 0U;
        result = CORE_E_OK;
    }

    return result;
}

Core_ErrorType SecBoot_SlotReportFailure(SecBoot_Type * secboot, uint32_t slot)
{
    Core_ErrorType result;
    SecBoot_SlotType * record = (secboot != NULL) ? SecBoot_slot(secboot, slot) : NULL;

    if (secboot == NULL)
    {
        result = CORE_E_INVALID_ARG;
    }
    else if (record == NULL)
    {
        result = CORE_E_OUT_OF_RANGE;
    }
    else if (record->state != (uint8_t)SECBOOT_SLOT_EMPTY)
    {
        /* A slot that failed on its own is never tried again; reinstalling
         * an image sets it to TRIAL afresh. */
        record->state = (uint8_t)SECBOOT_SLOT_BAD;
        result = CORE_E_OK;
    }
    else
    {
        result = CORE_E_OK;
    }

    return result;
}

Core_ErrorType SecBoot_SlotSelect(SecBoot_Type * secboot, uint32_t * slot)
{
    Core_ErrorType result;

    if ((secboot == NULL) || (slot == NULL))
    {
        result = CORE_E_INVALID_ARG;
    }
    else
    {
        SecBoot_SlotType * trial = NULL;
        SecBoot_SlotType * valid = NULL;

        /* A newer image sits in slot B by convention; prefer it. */
        for (int32_t index = 1; index >= 0; index--)
        {
            SecBoot_SlotType * record = &secboot->slots[index];

            if ((record->state == (uint8_t)SECBOOT_SLOT_TRIAL) && (trial == NULL))
            {
                trial = record;
            }
            else if ((record->state == (uint8_t)SECBOOT_SLOT_VALID) && (valid == NULL))
            {
                valid = record;
            }
        }

        if ((trial != NULL) && (trial->attempts < SECBOOT_TRIAL_MAX))
        {
            /* This boot counts as an attempt; the port persists the record
             * before the application starts. */
            trial->attempts++;
            *slot = (uint32_t)(trial - &secboot->slots[0]);
            result = CORE_E_OK;
        }
        else if (valid != NULL)
        {
            *slot = (uint32_t)(valid - &secboot->slots[0]);
            result = CORE_E_OK;
        }
        else
        {
            result = CORE_E_NOT_FOUND;
        }
    }

    return result;
}

Core_ErrorType SecBoot_SlotSet(SecBoot_Type * secboot, uint32_t slot, const SecBoot_SlotType * record)
{
    Core_ErrorType result;
    SecBoot_SlotType * target = (secboot != NULL) ? SecBoot_slot(secboot, slot) : NULL;

    if ((secboot == NULL) || (record == NULL))
    {
        result = CORE_E_INVALID_ARG;
    }
    else if (target == NULL)
    {
        result = CORE_E_OUT_OF_RANGE;
    }
    else if (record->state > (uint8_t)SECBOOT_SLOT_BAD)
    {
        result = CORE_E_OUT_OF_RANGE;
    }
    else
    {
        *target = *record;
        result = CORE_E_OK;
    }

    return result;
}

Core_ErrorType SecBoot_SlotGet(SecBoot_Type * secboot, uint32_t slot, SecBoot_SlotType * record)
{
    Core_ErrorType result;
    const SecBoot_SlotType * source = (secboot != NULL) ? SecBoot_slot(secboot, slot) : NULL;

    if ((secboot == NULL) || (record == NULL))
    {
        result = CORE_E_INVALID_ARG;
    }
    else if (source == NULL)
    {
        result = CORE_E_OUT_OF_RANGE;
    }
    else
    {
        *record = *source;
        result = CORE_E_OK;
    }

    return result;
}

uint32_t SecBoot_GetRejectedCount(const SecBoot_Type * secboot)
{
    return (secboot == NULL) ? 0U : secboot->rejected;
}
