/**
 * @file Crypto.c
 * @module Crypto
 * @brief Cryptographic service: key slots, symmetric operations, hashing, random.
 * @description
 *   The service never touches key material directly for an operation: it
 *   resolves the slot, checks the length and the permitted uses, and hands
 *   the key to the engine. Tags are compared in constant time so that a
 *   verification does not reveal the position of the first mismatch.
 * @srs SRS_Crypto_00001
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */

#include "Crypto.h"

#include <string.h>

/* ----------------------------------------------------------------------- */
/* Internal helpers                                                        */
/* ----------------------------------------------------------------------- */

/**
 * @brief Returns the slot of a key id when it exists and holds a key.
 * @param crypto Service object, checked by the caller.
 * @param keyId Slot number.
 * @return The slot, or NULL.
 */
static Crypto_KeySlotType * Crypto_findKey(Crypto_Type * crypto, uint32_t keyId)
{
    Crypto_KeySlotType * slot = NULL;

    if (keyId < CRYPTO_KEY_SLOT_MAX)
    {
        slot = &crypto->keys[keyId];
        if (slot->used == 0U)
        {
            slot = NULL;
        }
    }
    return slot;
}

/**
 * @brief Checks that the initialized service is ready for an operation.
 * @param crypto Service object.
 * @return CORE_E_OK, CORE_E_INVALID_ARG, CORE_E_NOT_INITIALIZED or
 *         CORE_E_OUT_OF_RANGE when the bound engine needs more workspace than
 *         the configuration reserved.
 */
static Core_ErrorType Crypto_check(const Crypto_Type * crypto)
{
    Core_ErrorType result = CORE_E_NOT_INITIALIZED;

    if (crypto == NULL)
    {
        result = CORE_E_INVALID_ARG;
    }
    else if (crypto->state == (uint8_t)CRYPTO_STATE_INIT)
    {
        result = CORE_E_OK;
        if (crypto->engine->hashContextSize > CRYPTO_HASH_CONTEXT_SIZE)
        {
            result = CORE_E_OUT_OF_RANGE;
        }
    }
    return result;
}

/**
 * @brief Checks that a key exists, has the length of AES-128 and a usage.
 * @param crypto Service object.
 * @param keyId Slot number.
 * @param usage Required Crypto_KeyUsageType bit.
 * @param slot Result: the slot when all checks pass. Must not be NULL.
 * @return CORE_E_OK, CORE_E_OUT_OF_RANGE for an unknown slot, CORE_E_NOT_FOUND
 *         when the slot is empty, CORE_E_NOT_ALLOWED for a wrong key length or
 *         a missing usage.
 */
static Core_ErrorType Crypto_takeAesKey(Crypto_Type * crypto, uint32_t keyId, uint8_t usage,
                                        Crypto_KeySlotType ** slot)
{
    Core_ErrorType result = CORE_E_OK;

    *slot = Crypto_findKey(crypto, keyId);
    if (*slot == NULL)
    {
        result = (keyId < CRYPTO_KEY_SLOT_MAX) ? CORE_E_NOT_FOUND : CORE_E_OUT_OF_RANGE;
    }
    else if ((*slot)->length != CRYPTO_AES_KEY_LENGTH)
    {
        result = CORE_E_NOT_ALLOWED;
    }
    else if (((*slot)->usage & usage) == 0U)
    {
        result = CORE_E_NOT_ALLOWED;
    }
    return result;
}

/**
 * @brief Checks that a key exists and has a usage.
 * @param crypto Service object.
 * @param keyId Slot number.
 * @param usage Required Crypto_KeyUsageType bit.
 * @param slot Result: the slot when all checks pass. Must not be NULL.
 * @return CORE_E_OK, CORE_E_OUT_OF_RANGE, CORE_E_NOT_FOUND or CORE_E_NOT_ALLOWED.
 */
static Core_ErrorType Crypto_takeKey(Crypto_Type * crypto, uint32_t keyId, uint8_t usage,
                                     Crypto_KeySlotType ** slot)
{
    Core_ErrorType result = CORE_E_OK;

    *slot = Crypto_findKey(crypto, keyId);
    if (*slot == NULL)
    {
        result = (keyId < CRYPTO_KEY_SLOT_MAX) ? CORE_E_NOT_FOUND : CORE_E_OUT_OF_RANGE;
    }
    else if (((*slot)->usage & usage) == 0U)
    {
        result = CORE_E_NOT_ALLOWED;
    }
    return result;
}

/**
 * @brief Checks that a free slot exists.
 * @param crypto Service object.
 * @param keyId Slot number.
 * @return CORE_E_OK, CORE_E_OUT_OF_RANGE for an unknown slot, CORE_E_RESOURCE_UNAVAILABLE
 *         when the slot is in use.
 */
static Core_ErrorType Crypto_checkFree(Crypto_Type * crypto, uint32_t keyId)
{
    Core_ErrorType result = CORE_E_OK;

    if (keyId >= CRYPTO_KEY_SLOT_MAX)
    {
        result = CORE_E_OUT_OF_RANGE;
    }
    else if (crypto->keys[keyId].used != 0U)
    {
        result = CORE_E_RESOURCE_UNAVAILABLE;
    }
    return result;
}

/**
 * @brief Compares two tags byte by byte without an early exit.
 * @param left First tag.
 * @param right Second tag.
 * @param length Bytes.
 * @return 1 when equal.
 */
static uint8_t Crypto_equal(const uint8_t * left, const uint8_t * right, uint32_t length)
{
    uint8_t difference = 0U;

    for (uint32_t index = 0U; index < length; index++)
    {
        difference = (uint8_t)(difference | (uint8_t)(left[index] ^ right[index]));
    }
    return (uint8_t)(difference == 0U);
}

/**
 * @brief Checks a tag length against a maximum.
 * @param tagLength Pointer to the length.
 * @param maximum Largest accepted length.
 * @return CORE_E_OK or CORE_E_INVALID_ARG.
 */
static Core_ErrorType Crypto_checkTagLength(const uint32_t * tagLength, uint32_t maximum)
{
    Core_ErrorType result = CORE_E_INVALID_ARG;

    if ((tagLength != NULL) && (*tagLength >= 1U) && (*tagLength <= maximum))
    {
        result = CORE_E_OK;
    }
    return result;
}

/**
 * @brief Compares the prefix of a generated tag with a received tag.
 * @param computed Full tag from the engine.
 * @param tag Received prefix.
 * @param length Bytes of the prefix.
 * @return CORE_E_OK, CORE_E_STATE_VIOLATION when the prefix differs.
 */
static Core_ErrorType Crypto_verifyPrefix(const uint8_t * computed, const uint8_t * tag, uint32_t length)
{
    return (Crypto_equal(computed, tag, length) != 0U) ? CORE_E_OK : CORE_E_STATE_VIOLATION;
}

/* ----------------------------------------------------------------------- */
/* Lifecycle                                                               */
/* ----------------------------------------------------------------------- */

Core_ErrorType Crypto_Init(Crypto_Type * crypto, const Crypto_EngineType * engine)
{
    Core_ErrorType result = CORE_E_INVALID_ARG;

    if ((crypto != NULL) && (engine != NULL))
    {
        (void)memset(crypto, 0, sizeof(*crypto));
        crypto->engine = engine;
        crypto->state = (uint8_t)CRYPTO_STATE_INIT;
        result = CORE_E_OK;
    }
    return result;
}

const Crypto_EngineType * Crypto_GetEngine(const Crypto_Type * crypto)
{
    const Crypto_EngineType * engine = NULL;

    if ((crypto != NULL) && (crypto->state == (uint8_t)CRYPTO_STATE_INIT))
    {
        engine = crypto->engine;
    }
    return engine;
}

/* ----------------------------------------------------------------------- */
/* Keys                                                                    */
/* ----------------------------------------------------------------------- */

Core_ErrorType Crypto_KeyImport(Crypto_Type * crypto, uint32_t keyId, const uint8_t * key, uint32_t length,
                                uint8_t usage)
{
    Core_ErrorType result = Crypto_check(crypto);

    if (result == CORE_E_OK)
    {
        result = CORE_E_INVALID_ARG;
        if ((key != NULL) && (length >= 1U) && (length <= CRYPTO_KEY_LENGTH_MAX) && (usage != 0U))
        {
            result = Crypto_checkFree(crypto, keyId);
            if (result == CORE_E_OK)
            {
                Crypto_KeySlotType * slot = &crypto->keys[keyId];

                (void)memset(slot->key, 0, sizeof(slot->key));
                (void)memcpy(slot->key, key, length);
                slot->length = length;
                slot->usage = usage;
                slot->origin = (uint8_t)CRYPTO_KEY_ORIGIN_IMPORTED;
                slot->generation = (uint16_t)(slot->generation + 1U);
                slot->used = 1U;
            }
        }
    }
    return result;
}

Core_ErrorType Crypto_KeyGenerate(Crypto_Type * crypto, uint32_t keyId, uint32_t length, uint8_t usage)
{
    Core_ErrorType result = Crypto_check(crypto);

    if (result == CORE_E_OK)
    {
        result = CORE_E_INVALID_ARG;
        if ((length >= 1U) && (length <= CRYPTO_KEY_LENGTH_MAX) && (usage != 0U))
        {
            result = Crypto_checkFree(crypto, keyId);
            if (result == CORE_E_OK)
            {
                if (crypto->engine->random == NULL)
                {
                    result = CORE_E_NOT_SUPPORTED;
                }
                else
                {
                    Crypto_KeySlotType * slot = &crypto->keys[keyId];

                    result = crypto->engine->random(slot->key, length);
                    if (result == CORE_E_OK)
                    {
                        slot->length = length;
                        slot->usage = usage;
                        slot->origin = (uint8_t)CRYPTO_KEY_ORIGIN_GENERATED;
                        slot->generation = (uint16_t)(slot->generation + 1U);
                        slot->used = 1U;
                    }
                    else
                    {
                        (void)memset(slot->key, 0, sizeof(slot->key));
                    }
                }
            }
        }
    }
    return result;
}

Core_ErrorType Crypto_KeyCopy(Crypto_Type * crypto, uint32_t sourceId, uint32_t targetId, uint8_t usage)
{
    Core_ErrorType result = Crypto_check(crypto);

    if (result == CORE_E_OK)
    {
        Crypto_KeySlotType * source = NULL;

        result = Crypto_takeKey(crypto, sourceId, CRYPTO_KEY_USAGE_EXPORT, &source);
        if (result == CORE_E_OK)
        {
            result = (usage != 0U) ? Crypto_checkFree(crypto, targetId) : CORE_E_INVALID_ARG;
            if (result == CORE_E_OK)
            {
                Crypto_KeySlotType * target = &crypto->keys[targetId];

                (void)memcpy(target->key, source->key, source->length);
                target->length = source->length;
                target->usage = usage;
                target->origin = source->origin;
                target->generation = (uint16_t)(target->generation + 1U);
                target->used = 1U;
            }
        }
    }
    return result;
}

Core_ErrorType Crypto_KeyExport(Crypto_Type * crypto, uint32_t keyId, uint8_t * key, uint32_t keySize,
                                uint32_t * length)
{
    Core_ErrorType result = Crypto_check(crypto);

    if (result == CORE_E_OK)
    {
        result = CORE_E_INVALID_ARG;
        if ((key != NULL) && (length != NULL))
        {
            Crypto_KeySlotType * slot = NULL;

            result = Crypto_takeKey(crypto, keyId, CRYPTO_KEY_USAGE_EXPORT, &slot);
            if (result == CORE_E_OK)
            {
                if (keySize < slot->length)
                {
                    result = CORE_E_OUT_OF_RANGE;
                }
                else
                {
                    (void)memcpy(key, slot->key, slot->length);
                    *length = slot->length;
                }
            }
        }
    }
    return result;
}

Core_ErrorType Crypto_KeyErase(Crypto_Type * crypto, uint32_t keyId)
{
    Core_ErrorType result = Crypto_check(crypto);

    if (result == CORE_E_OK)
    {
        Crypto_KeySlotType * slot = Crypto_findKey(crypto, keyId);

        if (slot == NULL)
        {
            result = (keyId < CRYPTO_KEY_SLOT_MAX) ? CORE_E_NOT_FOUND : CORE_E_OUT_OF_RANGE;
        }
        else
        {
            const uint16_t generation = (uint16_t)(slot->generation + 1U);

            (void)memset(slot, 0, sizeof(*slot));
            slot->generation = generation;
        }
    }
    return result;
}

Core_ErrorType Crypto_KeyInfo(const Crypto_Type * crypto, uint32_t keyId, Crypto_KeyInfoType * info)
{
    Core_ErrorType result = Crypto_check(crypto);

    if (result == CORE_E_OK)
    {
        result = CORE_E_INVALID_ARG;
        if (info != NULL)
        {
            result = CORE_E_OUT_OF_RANGE;
            if (keyId < CRYPTO_KEY_SLOT_MAX)
            {
                const Crypto_KeySlotType * slot = &crypto->keys[keyId];

                info->used = slot->used;
                info->origin = slot->origin;
                info->usage = slot->usage;
                info->generation = slot->generation;
                info->length = slot->length;
                result = CORE_E_OK;
            }
        }
    }
    return result;
}

/* ----------------------------------------------------------------------- */
/* Symmetric operations                                                    */
/* ----------------------------------------------------------------------- */

Core_ErrorType Crypto_AesCbc(Crypto_Type * crypto, uint32_t keyId, const uint8_t iv[CRYPTO_AES_BLOCK_SIZE],
                             uint8_t * data, uint32_t length, uint8_t encrypt)
{
    Core_ErrorType result = Crypto_check(crypto);

    if (result == CORE_E_OK)
    {
        result = CORE_E_INVALID_ARG;
        if ((iv != NULL) && (data != NULL) && (length != 0U) && ((length % CRYPTO_AES_BLOCK_SIZE) == 0U))
        {
            Crypto_KeySlotType * slot = NULL;

            result = Crypto_takeAesKey(crypto, keyId,
                                        (encrypt != 0U) ? CRYPTO_KEY_USAGE_ENCRYPT : CRYPTO_KEY_USAGE_DECRYPT,
                                        &slot);
            if (result == CORE_E_OK)
            {
                if (crypto->engine->aesCbc == NULL)
                {
                    result = CORE_E_NOT_SUPPORTED;
                }
                else if (crypto->engine->aesContextSize > CRYPTO_AES_CONTEXT_SIZE)
                {
                    result = CORE_E_OUT_OF_RANGE;
                }
                else
                {
                    result = crypto->engine->aesCbc(crypto->aesContext, slot->key, iv, data, length, data,
                                                   encrypt);
                }
            }
        }
    }
    return result;
}

Core_ErrorType Crypto_AesCmac(Crypto_Type * crypto, uint32_t keyId, const uint8_t * data, uint32_t length,
                              uint8_t * tag, uint32_t * tagLength, uint8_t generate)
{
    Core_ErrorType result = Crypto_check(crypto);

    if (result == CORE_E_OK)
    {
        result = CORE_E_INVALID_ARG;
        if (((data != NULL) || (length == 0U)) && (((generate == 0U) && (tag != NULL)) || (generate != 0U)))
        {
            result = Crypto_checkTagLength(tagLength, CRYPTO_AES_BLOCK_SIZE);
            if (result == CORE_E_OK)
            {
                Crypto_KeySlotType * slot = NULL;

                result = Crypto_takeAesKey(crypto, keyId,
                                            (generate != 0U) ? CRYPTO_KEY_USAGE_MAC_GENERATE
                                                             : CRYPTO_KEY_USAGE_MAC_VERIFY,
                                            &slot);
                if (result == CORE_E_OK)
                {
                    if (crypto->engine->aesCmac == NULL)
                    {
                        result = CORE_E_NOT_SUPPORTED;
                    }
                    else
                    {
                        uint8_t computed[CRYPTO_AES_BLOCK_SIZE];

                        result = crypto->engine->aesCmac(slot->key, data, length, computed);
                        if (result == CORE_E_OK)
                        {
                            if (generate != 0U)
                            {
                                (void)memcpy(tag, computed, *tagLength);
                            }
                            else
                            {
                                result = Crypto_verifyPrefix(computed, tag, *tagLength);
                            }
                        }
                    }
                }
            }
        }
    }
    return result;
}

Core_ErrorType Crypto_AesGcm(Crypto_Type * crypto, uint32_t keyId, const uint8_t * iv, uint32_t ivLength,
                             const uint8_t * aad, uint32_t aadLength, uint8_t * data, uint32_t length,
                             uint8_t tag[CRYPTO_AES_BLOCK_SIZE], uint8_t encrypt)
{
    Core_ErrorType result = Crypto_check(crypto);

    if (result == CORE_E_OK)
    {
        result = CORE_E_INVALID_ARG;
        if ((iv != NULL) && (ivLength >= 1U) && (ivLength <= CRYPTO_GCM_IV_MAX_SIZE) && (tag != NULL)
            && ((data != NULL) || (length == 0U)) && ((aad != NULL) || (aadLength == 0U)))
        {
            Crypto_KeySlotType * slot = NULL;

            result = Crypto_takeAesKey(crypto, keyId,
                                        (encrypt != 0U) ? CRYPTO_KEY_USAGE_ENCRYPT : CRYPTO_KEY_USAGE_DECRYPT,
                                        &slot);
            if (result == CORE_E_OK)
            {
                if (crypto->engine->aesGcm == NULL)
                {
                    result = CORE_E_NOT_SUPPORTED;
                }
                else
                {
                    result = crypto->engine->aesGcm(slot->key, iv, ivLength, aad, aadLength, data, length, data,
                                                   tag, encrypt);
                }
            }
        }
    }
    return result;
}

/* ----------------------------------------------------------------------- */
/* Hash and HMAC                                                           */
/* ----------------------------------------------------------------------- */

Core_ErrorType Crypto_Sha256(Crypto_Type * crypto, const uint8_t * data, uint32_t length, uint8_t digest[32])
{
    Core_ErrorType result = Crypto_check(crypto);

    if (result == CORE_E_OK)
    {
        result = CORE_E_INVALID_ARG;
        if (((data != NULL) || (length == 0U)) && (digest != NULL))
        {
            result = CORE_E_BUSY;
            if (crypto->hashInUse == 0U)
            {
                if (crypto->engine->sha256Init == NULL)
                {
                    result = CORE_E_NOT_SUPPORTED;
                }
                else
                {
                    crypto->hashInUse = 1U;
                    result = crypto->engine->sha256Init(crypto->hashContext);
                    if (result == CORE_E_OK)
                    {
                        result = crypto->engine->sha256Update(crypto->hashContext, data, length);
                    }
                    if (result == CORE_E_OK)
                    {
                        result = crypto->engine->sha256Finish(crypto->hashContext, digest);
                    }
                    crypto->hashInUse = 0U;
                }
            }
        }
    }
    return result;
}

Core_ErrorType Crypto_HashStart(Crypto_Type * crypto)
{
    Core_ErrorType result = Crypto_check(crypto);

    if (result == CORE_E_OK)
    {
        result = CORE_E_BUSY;
        if (crypto->hashInUse == 0U)
        {
            if (crypto->engine->sha256Init == NULL)
            {
                result = CORE_E_NOT_SUPPORTED;
            }
            else
            {
                crypto->hashInUse = 1U;
                result = crypto->engine->sha256Init(crypto->hashContext);
                if (result != CORE_E_OK)
                {
                    crypto->hashInUse = 0U;
                }
            }
        }
    }
    return result;
}

Core_ErrorType Crypto_HashUpdate(Crypto_Type * crypto, const uint8_t * data, uint32_t length)
{
    Core_ErrorType result = Crypto_check(crypto);

    if (result == CORE_E_OK)
    {
        result = CORE_E_INVALID_ARG;
        if ((data != NULL) || (length == 0U))
        {
            result = CORE_E_NOT_ALLOWED;
            if (crypto->hashInUse != 0U)
            {
                result = crypto->engine->sha256Update(crypto->hashContext, data, length);
            }
        }
    }
    return result;
}

Core_ErrorType Crypto_HashFinish(Crypto_Type * crypto, uint8_t digest[32])
{
    Core_ErrorType result = Crypto_check(crypto);

    if (result == CORE_E_OK)
    {
        result = CORE_E_INVALID_ARG;
        if (digest != NULL)
        {
            result = CORE_E_NOT_ALLOWED;
            if (crypto->hashInUse != 0U)
            {
                result = crypto->engine->sha256Finish(crypto->hashContext, digest);
                crypto->hashInUse = 0U;
            }
        }
    }
    return result;
}

Core_ErrorType Crypto_HmacSha256(Crypto_Type * crypto, uint32_t keyId, const uint8_t * data, uint32_t length,
                                 uint8_t * tag, uint32_t * tagLength, uint8_t generate)
{
    Core_ErrorType result = Crypto_check(crypto);

    if (result == CORE_E_OK)
    {
        result = CORE_E_INVALID_ARG;
        if (((data != NULL) || (length == 0U)) && (((generate == 0U) && (tag != NULL)) || (generate != 0U)))
        {
            result = Crypto_checkTagLength(tagLength, CRYPTO_SHA256_DIGEST_SIZE);
            if (result == CORE_E_OK)
            {
                Crypto_KeySlotType * slot = NULL;

                result = Crypto_takeKey(crypto, keyId,
                                        (generate != 0U) ? CRYPTO_KEY_USAGE_MAC_GENERATE
                                                         : CRYPTO_KEY_USAGE_MAC_VERIFY,
                                        &slot);
                if (result == CORE_E_OK)
                {
                    if (crypto->engine->hmacSha256 == NULL)
                    {
                        result = CORE_E_NOT_SUPPORTED;
                    }
                    else
                    {
                        uint8_t computed[CRYPTO_SHA256_DIGEST_SIZE];

                        result = crypto->engine->hmacSha256(slot->key, slot->length, data, length, computed);
                        if (result == CORE_E_OK)
                        {
                            if (generate != 0U)
                            {
                                (void)memcpy(tag, computed, *tagLength);
                            }
                            else
                            {
                                result = Crypto_verifyPrefix(computed, tag, *tagLength);
                            }
                        }
                    }
                }
            }
        }
    }
    return result;
}

Core_ErrorType Crypto_RandomGenerate(Crypto_Type * crypto, uint8_t * output, uint32_t length)
{
    Core_ErrorType result = Crypto_check(crypto);

    if (result == CORE_E_OK)
    {
        result = CORE_E_INVALID_ARG;
        if ((output != NULL) && (length != 0U))
        {
            if (crypto->engine->random == NULL)
            {
                result = CORE_E_NOT_SUPPORTED;
            }
            else
            {
                result = crypto->engine->random(output, length);
                if (result != CORE_E_OK)
                {
                    (void)memset(output, 0, length);
                    result = CORE_E_COMMUNICATION_ERROR;
                }
            }
        }
    }
    return result;
}
