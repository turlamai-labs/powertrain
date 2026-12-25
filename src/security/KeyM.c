/**
 * @file KeyM.c
 * @module KeyM
 * @brief Key management: ownership, life cycle, update and trust anchors.
 * @description
 *   Every key id maps to one slot record. Provision imports into an empty
 *   slot, derive computes HMAC-SHA-256 over the master key, stage unwraps
 *   a delivered key with GCM into the slot record and commit swaps it into
 *   Crypto after erasing the old key. Permission questions come from Iam;
 *   trust anchors are SHA-256 fingerprints of certificates.
 * @srs SRS_KeyM_00001, SRS_KeyM_00002, SRS_KeyM_00003, SRS_KeyM_00004,
 *      SRS_KeyM_00005, SRS_KeyM_00006, SRS_KeyM_00007, SRS_KeyM_00008,
 *      SRS_KeyM_00009
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */
#include <string.h>

#include "KeyM.h"

/** Bytes of a derived key (AES-128). */
#define KEYM_DERIVED_LENGTH 16U

/**
 * @brief Returns the slot record of a key id.
 * @param keym Instance. Must not be NULL.
 * @param keyId Key id.
 * @return The record or NULL when the id is out of range.
 */
static KeyM_SlotType * KeyM_slot(KeyM_Type * keym, uint32_t keyId)
{
    return (keyId < KEYM_SLOT_MAX) ? &keym->slots[keyId] : NULL;
}

/**
 * @brief Clears the staging area of a slot.
 * @param slot Slot record. Must not be NULL.
 */
static void KeyM_clearStaged(KeyM_SlotType * slot)
{
    (void)memset(slot->staged, 0, sizeof(slot->staged));
    slot->stagedLength = 0U;
    slot->stagedUsage = 0U;
    slot->stagedOverReady = 0U;
}

/**
 * @brief Checks that the caller owns the key in a READY slot.
 * @param slot Slot record. Must not be NULL.
 * @param owner Process asking.
 * @return CORE_E_OK or CORE_E_NOT_ALLOWED.
 */
static Core_ErrorType KeyM_checkOwner(const KeyM_SlotType * slot, uint16_t owner)
{
    return ((slot->owner == KEYM_OWNER_ANY) || (slot->owner == owner)) ? CORE_E_OK : CORE_E_NOT_ALLOWED;
}

/**
 * @brief Compares two fingerprints in constant time.
 * @param left First fingerprint. Must not be NULL.
 * @param right Second fingerprint. Must not be NULL.
 * @return 1 when equal, 0 otherwise.
 */
static uint8_t KeyM_fingerprintsEqual(const uint8_t * left, const uint8_t * right)
{
    uint8_t difference = 0U;

    for (uint32_t index = 0U; index < CRYPTO_SHA256_DIGEST_SIZE; index++)
    {
        difference = (uint8_t)(difference | (uint8_t)(left[index] ^ right[index]));
    }
    return (uint8_t)(difference == 0U);
}

Core_ErrorType KeyM_Init(KeyM_Type * keym, Crypto_Type * crypto)
{
    Core_ErrorType result;

    if ((keym == NULL) || (crypto == NULL))
    {
        result = CORE_E_INVALID_ARG;
    }
    else
    {
        (void)memset(keym, 0, sizeof(*keym));
        keym->crypto = crypto;
        result = CORE_E_OK;
    }

    return result;
}

Core_ErrorType KeyM_KeyProvision(KeyM_Type * keym, uint32_t keyId, uint16_t owner, const uint8_t * key,
                                 uint32_t length, uint8_t usage)
{
    Core_ErrorType result = CORE_E_INVALID_ARG;
    KeyM_SlotType * slot = (keym != NULL) ? KeyM_slot(keym, keyId) : NULL;

    if ((keym == NULL) || (key == NULL) || (usage == 0U))
    {
        result = CORE_E_INVALID_ARG;
    }
    else if (slot == NULL)
    {
        result = CORE_E_OUT_OF_RANGE;
    }
    else if ((length == 0U) || (length > KEYM_KEY_LENGTH_MAX))
    {
        result = CORE_E_OUT_OF_RANGE;
    }
    else if (slot->state != (uint8_t)KEYM_SLOT_EMPTY)
    {
        /* Keys are updated through stage and commit, never in place. */
        result = CORE_E_STATE_VIOLATION;
    }
    else
    {
        result = Crypto_KeyImport(keym->crypto, keyId, key, length, usage);
        if (result == CORE_E_OK)
        {
            slot->state = (uint8_t)KEYM_SLOT_READY;
            slot->usage = usage;
            slot->owner = owner;
        }
    }

    return result;
}

Core_ErrorType KeyM_KeyDerive(KeyM_Type * keym, uint32_t masterKeyId, uint32_t keyId, uint16_t owner,
                              const uint8_t * info, uint32_t infoLength, uint8_t usage)
{
    Core_ErrorType result;
    KeyM_SlotType * slot = NULL;
    KeyM_SlotType * master = NULL;

    if ((keym == NULL) || (info == NULL) || (usage == 0U))
    {
        result = CORE_E_INVALID_ARG;
    }
    else
    {
        slot = KeyM_slot(keym, keyId);
        master = KeyM_slot(keym, masterKeyId);
        if ((slot == NULL) || (master == NULL))
        {
            result = CORE_E_OUT_OF_RANGE;
        }
        else if (master->state != (uint8_t)KEYM_SLOT_READY)
        {
            result = CORE_E_NOT_FOUND;
        }
        else if ((master->usage & CRYPTO_KEY_USAGE_DERIVE) == 0U)
        {
            result = CORE_E_NOT_ALLOWED;
        }
        else if (slot->state != (uint8_t)KEYM_SLOT_EMPTY)
        {
            result = CORE_E_STATE_VIOLATION;
        }
        else
        {
            uint8_t mac[CRYPTO_SHA256_DIGEST_SIZE];
            uint32_t macLength = KEYM_DERIVED_LENGTH;

            result = Crypto_HmacSha256(keym->crypto, masterKeyId, info, infoLength, mac, &macLength, 1U);
            if (result == CORE_E_OK)
            {
                /* A derived key may be used but never leaves the service. */
                uint8_t derivedUsage = (uint8_t)(usage & (uint8_t)~CRYPTO_KEY_USAGE_EXPORT);

                result = Crypto_KeyImport(keym->crypto, keyId, mac, KEYM_DERIVED_LENGTH, derivedUsage);
                if (result == CORE_E_OK)
                {
                    slot->state = (uint8_t)KEYM_SLOT_READY;
                    slot->usage = derivedUsage;
                    slot->owner = owner;
                }
            }
            (void)memset(mac, 0, sizeof(mac));
        }
    }

    return result;
}

Core_ErrorType KeyM_KeyStage(KeyM_Type * keym, uint32_t keyId, uint32_t kekId, const uint8_t * iv,
                             uint32_t ivLength, const uint8_t * wrapped, uint32_t length, uint8_t usage)
{
    Core_ErrorType result;
    KeyM_SlotType * slot = NULL;

    if ((keym == NULL) || (iv == NULL) || (wrapped == NULL) || (usage == 0U))
    {
        result = CORE_E_INVALID_ARG;
    }
    else
    {
        slot = KeyM_slot(keym, keyId);
        if (slot == NULL)
        {
            result = CORE_E_OUT_OF_RANGE;
        }
        else if ((length <= CRYPTO_AES_BLOCK_SIZE) || (length > (KEYM_KEY_LENGTH_MAX + CRYPTO_AES_BLOCK_SIZE)))
        {
            result = CORE_E_OUT_OF_RANGE;
        }
        else if (slot->state == (uint8_t)KEYM_SLOT_STAGED)
        {
            /* Commit or abort the staged key first. */
            result = CORE_E_STATE_VIOLATION;
        }
        else
        {
            uint32_t cipherLength = length - CRYPTO_AES_BLOCK_SIZE;
            uint8_t tag[CRYPTO_AES_BLOCK_SIZE];

            (void)memcpy(slot->staged, wrapped, cipherLength);
            (void)memcpy(tag, &wrapped[cipherLength], CRYPTO_AES_BLOCK_SIZE);
            result = Crypto_AesGcm(keym->crypto, kekId, iv, ivLength, NULL, 0U, slot->staged, cipherLength, tag, 0U);
            if (result == CORE_E_OK)
            {
                slot->stagedOverReady = (uint8_t)((slot->state == (uint8_t)KEYM_SLOT_READY) ? 1U : 0U);
                slot->state = (uint8_t)KEYM_SLOT_STAGED;
                slot->stagedLength = cipherLength;
                slot->stagedUsage = usage;
            }
            else
            {
                /* A failed unwrap leaves nothing behind. */
                KeyM_clearStaged(slot);
            }
        }
    }

    return result;
}

Core_ErrorType KeyM_KeyCommit(KeyM_Type * keym, uint32_t keyId)
{
    Core_ErrorType result;
    KeyM_SlotType * slot = (keym != NULL) ? KeyM_slot(keym, keyId) : NULL;

    if (keym == NULL)
    {
        result = CORE_E_INVALID_ARG;
    }
    else if (slot == NULL)
    {
        result = CORE_E_OUT_OF_RANGE;
    }
    else if (slot->state != (uint8_t)KEYM_SLOT_STAGED)
    {
        result = CORE_E_STATE_VIOLATION;
    }
    else
    {
        uint8_t usage = slot->stagedUsage;
        uint32_t length = slot->stagedLength;

        /* Erasing first moves the generation on even if the import fails. */
        result = Crypto_KeyErase(keym->crypto, keyId);
        if ((result == CORE_E_OK) || (result == CORE_E_NOT_FOUND))
        {
            /* NOT_FOUND: the slot was empty, a first install. */
            result = Crypto_KeyImport(keym->crypto, keyId, slot->staged, length, usage);
        }

        if (result == CORE_E_OK)
        {
            slot->state = (uint8_t)KEYM_SLOT_READY;
            slot->usage = usage;
        }
        else
        {
            slot->state = (uint8_t)KEYM_SLOT_EMPTY;
        }
        KeyM_clearStaged(slot);
    }

    return result;
}

Core_ErrorType KeyM_KeyAbort(KeyM_Type * keym, uint32_t keyId)
{
    Core_ErrorType result;
    KeyM_SlotType * slot = (keym != NULL) ? KeyM_slot(keym, keyId) : NULL;

    if (keym == NULL)
    {
        result = CORE_E_INVALID_ARG;
    }
    else if (slot == NULL)
    {
        result = CORE_E_OUT_OF_RANGE;
    }
    else if (slot->state != (uint8_t)KEYM_SLOT_STAGED)
    {
        result = CORE_E_STATE_VIOLATION;
    }
    else
    {
        uint8_t overReady = slot->stagedOverReady;

        /* The key in a ready slot was never touched, so the slot stays
         * ready; a first install returns the slot to empty. */
        KeyM_clearStaged(slot);
        slot->state = (overReady != 0U) ? (uint8_t)KEYM_SLOT_READY : (uint8_t)KEYM_SLOT_EMPTY;
        result = CORE_E_OK;
    }

    return result;
}

Core_ErrorType KeyM_KeyCheckPermission(KeyM_Type * keym, uint32_t keyId, uint16_t owner, uint8_t usage)
{
    Core_ErrorType result;
    KeyM_SlotType * slot = (keym != NULL) ? KeyM_slot(keym, keyId) : NULL;

    if (keym == NULL)
    {
        result = CORE_E_INVALID_ARG;
    }
    else if (slot == NULL)
    {
        result = CORE_E_OUT_OF_RANGE;
    }
    else if (slot->state != (uint8_t)KEYM_SLOT_READY)
    {
        result = CORE_E_NOT_FOUND;
    }
    else
    {
        result = KeyM_checkOwner(slot, owner);
        if ((result == CORE_E_OK) && ((usage & slot->usage) != usage))
        {
            result = CORE_E_NOT_ALLOWED;
        }
    }

    return result;
}

Core_ErrorType KeyM_KeyRemove(KeyM_Type * keym, uint32_t keyId, uint16_t owner)
{
    Core_ErrorType result;
    KeyM_SlotType * slot = (keym != NULL) ? KeyM_slot(keym, keyId) : NULL;

    if (keym == NULL)
    {
        result = CORE_E_INVALID_ARG;
    }
    else if (slot == NULL)
    {
        result = CORE_E_OUT_OF_RANGE;
    }
    else if (slot->state != (uint8_t)KEYM_SLOT_READY)
    {
        result = CORE_E_NOT_FOUND;
    }
    else
    {
        result = KeyM_checkOwner(slot, owner);
        if (result == CORE_E_OK)
        {
            result = Crypto_KeyErase(keym->crypto, keyId);
        }
        if (result == CORE_E_OK)
        {
            slot->state = (uint8_t)KEYM_SLOT_EMPTY;
            slot->usage = 0U;
            slot->owner = KEYM_OWNER_SYSTEM;
        }
    }

    return result;
}

Core_ErrorType KeyM_TrustAnchorInstall(KeyM_Type * keym, uint32_t anchorId, const uint8_t * certificate,
                                        uint32_t length)
{
    Core_ErrorType result;

    if ((keym == NULL) || (certificate == NULL) || (length == 0U))
    {
        result = CORE_E_INVALID_ARG;
    }
    else if (anchorId >= KEYM_ANCHOR_MAX)
    {
        result = CORE_E_OUT_OF_RANGE;
    }
    else
    {
        result = Crypto_Sha256(keym->crypto, certificate, length, keym->anchors[anchorId].fingerprint);
        if (result == CORE_E_OK)
        {
            keym->anchors[anchorId].used = 1U;
        }
    }

    return result;
}

Core_ErrorType KeyM_TrustAnchorVerify(KeyM_Type * keym, const uint8_t * certificate, uint32_t length,
                                      uint32_t * anchorId)
{
    Core_ErrorType result;

    if ((keym == NULL) || (certificate == NULL))
    {
        result = CORE_E_INVALID_ARG;
    }
    else
    {
        uint8_t fingerprint[CRYPTO_SHA256_DIGEST_SIZE];

        result = Crypto_Sha256(keym->crypto, certificate, length, fingerprint);
        if (result == CORE_E_OK)
        {
            result = CORE_E_STATE_VIOLATION;
            for (uint32_t index = 0U; index < KEYM_ANCHOR_MAX; index++)
            {
                if ((keym->anchors[index].used != 0U)
                    && (KeyM_fingerprintsEqual(fingerprint, keym->anchors[index].fingerprint) != 0U))
                {
                    if (anchorId != NULL)
                    {
                        *anchorId = index;
                    }
                    result = CORE_E_OK;
                    break;
                }
            }
        }
    }

    return result;
}

Core_ErrorType KeyM_GetKeyState(KeyM_Type * keym, uint32_t keyId, uint8_t * state)
{
    Core_ErrorType result;
    KeyM_SlotType * slot = (keym != NULL) ? KeyM_slot(keym, keyId) : NULL;

    if ((keym == NULL) || (state == NULL))
    {
        result = CORE_E_INVALID_ARG;
    }
    else if (slot == NULL)
    {
        result = CORE_E_OUT_OF_RANGE;
    }
    else
    {
        *state = slot->state;
        result = CORE_E_OK;
    }

    return result;
}
