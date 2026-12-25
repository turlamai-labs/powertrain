/**
 * @file Ucm.c
 * @module Ucm
 * @brief Update manager: verified packages, A/B activation and rollback.
 * @description
 *   The package is verified once when it is loaded; the images are hashed
 *   while they are written and compared with the manifest afterwards. The
 *   boot switch and its confirmation are the project port; the manager only
 *   keeps the state and persists it.
 * @srs SRS_Ucm_00001, SRS_Ucm_00002, SRS_Ucm_00003, SRS_Ucm_00004
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */

#include <stddef.h>
#include <string.h>

#include "KeyM.h"
#include "Persistency.h"
#include "Ucm.h"

#define UCM_MAGIC 0x50575550U /* "PWUP" big endian. */
#define UCM_FORMAT_VERSION 1U
#define UCM_STATE_RECORD 0x55434D53U /* "UCMS" in front of the persisted state. */

/**
 * @brief Reads a big endian 16-bit value.
 * @param data Buffer holding at least offset + 2 bytes. Must not be NULL.
 * @param offset Byte offset.
 * @return The value.
 */
static uint16_t Ucm_read16(const uint8_t * data, uint32_t offset)
{
    return (uint16_t)(((uint16_t)data[offset] << 8U) | (uint16_t)data[offset + 1U]);
}

/**
 * @brief Reads a big endian 32-bit value.
 * @param data Buffer holding at least offset + 4 bytes. Must not be NULL.
 * @param offset Byte offset.
 * @return The value.
 */
static uint32_t Ucm_read32(const uint8_t * data, uint32_t offset)
{
    return ((uint32_t)data[offset] << 24U) | ((uint32_t)data[offset + 1U] << 16U) |
           ((uint32_t)data[offset + 2U] << 8U) | (uint32_t)data[offset + 3U];
}

/**
 * @brief Writes a big endian 32-bit value.
 * @param[out] data Buffer holding at least offset + 4 bytes. Must not be NULL.
 * @param offset Byte offset.
 * @param value Value to write.
 */
static void Ucm_write32(uint8_t * data, uint32_t offset, uint32_t value)
{
    data[offset] = (uint8_t)(value >> 24U);
    data[offset + 1U] = (uint8_t)(value >> 16U);
    data[offset + 2U] = (uint8_t)(value >> 8U);
    data[offset + 3U] = (uint8_t)value;
}

/**
 * @brief Finds the entry of a component of the loaded package.
 * @param ucm Instance. Must not be NULL.
 * @param component Component id.
 * @return The entry, or NULL when the package has no such component.
 */
static Ucm_ComponentInfoType * Ucm_find(Ucm_Type * ucm, uint16_t component)
{
    Ucm_ComponentInfoType * found = NULL;
    uint16_t index;

    for (index = 0U; index < ucm->componentCount; index++)
    {
        if (ucm->components[index].id == component)
        {
            found = &ucm->components[index];
            break;
        }
    }

    return found;
}

/**
 * @brief Compares two hashes in constant time.
 * @param first First hash. Must not be NULL.
 * @param second Second hash. Must not be NULL.
 * @return 1 when equal, 0 otherwise.
 */
static uint8_t Ucm_equal(const uint8_t * first, const uint8_t * second)
{
    uint8_t difference = 0U;
    uint32_t index;

    for (index = 0U; index < CRYPTO_SHA256_DIGEST_SIZE; index++)
    {
        difference = (uint8_t)(difference | (uint8_t)(first[index] ^ second[index]));
    }

    return (difference == 0U) ? 1U : 0U;
}

/**
 * @brief Saves the state in the persistency service when there is one.
 * @param ucm Instance. Must not be NULL.
 * @return CORE_E_OK or CORE_E_COMMUNICATION_ERROR.
 */
static Core_ErrorType Ucm_saveState(Ucm_Type * ucm)
{
    Core_ErrorType result = CORE_E_OK;

    if (ucm->persistency != NULL)
    {
        uint8_t record[5U];

        Ucm_write32(record, 0U, UCM_STATE_RECORD);
        record[4] = ucm->state;
        result = Persistency_Write(ucm->persistency, UCM_PERSISTENCY_KEY, record, sizeof(record));
    }

    return result;
}

/**
 * @brief Loads the state saved before the reset.
 * @param ucm Instance with persistency and state set. Must not be NULL.
 */
static void Ucm_loadState(Ucm_Type * ucm)
{
    if (ucm->persistency != NULL)
    {
        uint8_t record[5U];
        uint32_t length = 0U;

        if ((Persistency_Read(ucm->persistency, UCM_PERSISTENCY_KEY, record, sizeof(record), &length) == CORE_E_OK) &&
            (length == sizeof(record)) && (Ucm_read32(record, 0U) == UCM_STATE_RECORD))
        {
            ucm->state = record[4];
        }
    }
}

/**
 * @brief Releases the hash stream of a component that failed.
 * @description Crypto keeps one hash stream; finishing it discards the
 *              digest and makes the stream free for the next component.
 * @param ucm Instance. Must not be NULL.
 */
static void Ucm_abortHash(Ucm_Type * ucm)
{
    uint8_t digest[CRYPTO_SHA256_DIGEST_SIZE];

    (void)Crypto_HashFinish(ucm->crypto, digest);
}

/**
 * @brief Checks the arguments of every call that needs an open manager.
 * @param ucm Instance.
 * @return CORE_E_OK or the error to return.
 */
static Core_ErrorType Ucm_checkOpen(const Ucm_Type * ucm)
{
    Core_ErrorType result;

    if (ucm == NULL)
    {
        result = CORE_E_INVALID_ARG;
    }
    else if (ucm->open == 0U)
    {
        result = CORE_E_NOT_INITIALIZED;
    }
    else
    {
        result = CORE_E_OK;
    }

    return result;
}

Core_ErrorType Ucm_Init(Ucm_Type * ucm, Crypto_Type * crypto, KeyM_Type * keym, Persistency_Type * persistency,
                        const Ucm_PortType * port)
{
    Core_ErrorType result;

    if ((ucm == NULL) || (crypto == NULL) || (keym == NULL) || (port == NULL))
    {
        result = CORE_E_INVALID_ARG;
    }
    else if ((port->write == NULL) || (port->activate == NULL) || (port->confirm == NULL) || (port->rollback == NULL) ||
             (port->verifySignature == NULL))
    {
        result = CORE_E_INVALID_ARG;
    }
    else
    {
        (void)memset(ucm->components, 0, sizeof(ucm->components));
        ucm->crypto = crypto;
        ucm->keym = keym;
        ucm->persistency = persistency;
        ucm->port = *port;
        ucm->componentCount = 0U;
        ucm->state = (uint8_t)UCM_STATE_IDLE;
        ucm->rejected = 0U;
        ucm->open = 1U;
        Ucm_loadState(ucm);
        result = CORE_E_OK;
    }

    return result;
}

Core_ErrorType Ucm_LoadPackage(Ucm_Type * ucm, const uint8_t * package, uint32_t length)
{
    Core_ErrorType result = Ucm_checkOpen(ucm);

    if ((result == CORE_E_OK) && (package == NULL))
    {
        result = CORE_E_INVALID_ARG;
    }

    if (result == CORE_E_OK)
    {
        if (ucm->state == (uint8_t)UCM_STATE_ACTIVATED)
        {
            result = CORE_E_BUSY;
        }
        else if ((length < UCM_HEADER_SIZE) || (Ucm_read32(package, 0U) != UCM_MAGIC))
        {
            ucm->rejected++;
            result = CORE_E_STATE_VIOLATION;
        }
        else if (Ucm_read16(package, 4U) != UCM_FORMAT_VERSION)
        {
            ucm->rejected++;
            result = CORE_E_NOT_SUPPORTED;
        }
        else
        {
            const uint16_t count = Ucm_read16(package, 6U);
            const uint32_t manifestLength = Ucm_read32(package, 8U);
            const uint32_t certificateLength = Ucm_read32(package, 12U);
            const uint32_t signatureLength = Ucm_read32(package, 16U);
            uint16_t index;

            if ((count == 0U) || (count > UCM_COMPONENT_MAX) || (manifestLength != (count * UCM_ENTRY_SIZE)) ||
                (certificateLength == 0U) || (signatureLength == 0U) ||
                (length != (UCM_HEADER_SIZE + manifestLength + certificateLength + signatureLength)))
            {
                ucm->rejected++;
                result = CORE_E_STATE_VIOLATION;
            }
            else
            {
                const uint8_t * manifest = &package[UCM_HEADER_SIZE];
                const uint8_t * certificate = &manifest[manifestLength];
                const uint8_t * signature = &certificate[certificateLength];

                /* A component left half written keeps the hash stream; release it. */
                for (index = 0U; index < ucm->componentCount; index++)
                {
                    if (ucm->components[index].state == (uint8_t)UCM_COMPONENT_WRITING)
                    {
                        Ucm_abortHash(ucm);
                    }
                }

                /* The certificate must be trusted and header plus manifest signed by it. */
                result = KeyM_TrustAnchorVerify(ucm->keym, certificate, certificateLength, NULL);
                if (result == CORE_E_OK)
                {
                    result = ucm->port.verifySignature(ucm->port.context, certificate, certificateLength, package,
                                                       UCM_HEADER_SIZE + manifestLength, signature, signatureLength);
                }

                if (result != CORE_E_OK)
                {
                    ucm->rejected++;
                    result = CORE_E_STATE_VIOLATION;
                }
                else
                {
                    for (index = 0U; index < count; index++)
                    {
                        const uint8_t * entry = &manifest[index * UCM_ENTRY_SIZE];

                        ucm->components[index].id = Ucm_read16(entry, 0U);
                        ucm->components[index].slot = entry[2U];
                        ucm->components[index].state = (uint8_t)UCM_COMPONENT_PENDING;
                        ucm->components[index].length = Ucm_read32(entry, 4U);
                        ucm->components[index].written = 0U;
                        (void)memcpy(ucm->components[index].hash, &entry[8U], CRYPTO_SHA256_DIGEST_SIZE);
                    }
                    ucm->componentCount = count;
                    result = CORE_E_OK;
                }
            }
        }
    }

    return result;
}

uint16_t Ucm_GetComponentCount(const Ucm_Type * ucm)
{
    return (ucm != NULL) ? ucm->componentCount : 0U;
}

Core_ErrorType Ucm_GetComponent(const Ucm_Type * ucm, uint16_t index, Ucm_ComponentInfoType * info)
{
    Core_ErrorType result;

    if ((ucm == NULL) || (info == NULL))
    {
        result = CORE_E_INVALID_ARG;
    }
    else if (index >= ucm->componentCount)
    {
        result = CORE_E_OUT_OF_RANGE;
    }
    else
    {
        *info = ucm->components[index];
        result = CORE_E_OK;
    }

    return result;
}

Core_ErrorType Ucm_WriteImage(Ucm_Type * ucm, uint16_t component, const uint8_t * data, uint32_t length)
{
    Core_ErrorType result = Ucm_checkOpen(ucm);

    if ((result == CORE_E_OK) && ((data == NULL) && (length != 0U)))
    {
        result = CORE_E_INVALID_ARG;
    }

    if (result == CORE_E_OK)
    {
        Ucm_ComponentInfoType * entry = Ucm_find(ucm, component);

        if (entry == NULL)
        {
            result = CORE_E_NOT_FOUND;
        }
        else if (entry->state == (uint8_t)UCM_COMPONENT_FAILED)
        {
            result = CORE_E_NOT_ALLOWED;
        }
        else if (entry->written + length > entry->length)
        {
            Ucm_abortHash(ucm);
            entry->state = (uint8_t)UCM_COMPONENT_FAILED;
            ucm->rejected++;
            result = CORE_E_STATE_VIOLATION;
        }
        else if (length == 0U)
        {
            result = CORE_E_OK;
        }
        else
        {
            if (entry->state == (uint8_t)UCM_COMPONENT_PENDING)
            {
                result = Crypto_HashStart(ucm->crypto);
                if (result == CORE_E_OK)
                {
                    entry->state = (uint8_t)UCM_COMPONENT_WRITING;
                }
            }

            if (result == CORE_E_OK)
            {
                result = Crypto_HashUpdate(ucm->crypto, data, length);
            }

            if (result != CORE_E_OK)
            {
                Ucm_abortHash(ucm);
                entry->state = (uint8_t)UCM_COMPONENT_FAILED;
                ucm->rejected++;
                result = CORE_E_COMMUNICATION_ERROR;
            }
            else
            {
                result = ucm->port.write(ucm->port.context, component, entry->written, data, length);
                if (result != CORE_E_OK)
                {
                    Ucm_abortHash(ucm);
                    entry->state = (uint8_t)UCM_COMPONENT_FAILED;
                    ucm->rejected++;
                    result = CORE_E_COMMUNICATION_ERROR;
                }
            }

            if (result == CORE_E_OK)
            {
                entry->written += length;
            }
        }
    }

    return result;
}

Core_ErrorType Ucm_VerifyImage(Ucm_Type * ucm, uint16_t component)
{
    Core_ErrorType result = Ucm_checkOpen(ucm);

    if (result == CORE_E_OK)
    {
        Ucm_ComponentInfoType * entry = Ucm_find(ucm, component);

        if (entry == NULL)
        {
            result = CORE_E_NOT_FOUND;
        }
        else if (entry->state != (uint8_t)UCM_COMPONENT_WRITING)
        {
            result = (entry->state == (uint8_t)UCM_COMPONENT_VERIFIED) ? CORE_E_OK : CORE_E_STATE_VIOLATION;
            if (result != CORE_E_OK)
            {
                entry->state = (uint8_t)UCM_COMPONENT_FAILED;
                ucm->rejected++;
            }
        }
        else
        {
            uint8_t digest[CRYPTO_SHA256_DIGEST_SIZE];

            result = Crypto_HashFinish(ucm->crypto, digest);
            if (result != CORE_E_OK)
            {
                result = CORE_E_COMMUNICATION_ERROR;
            }
            else if ((entry->written != entry->length) || (Ucm_equal(digest, entry->hash) == 0U))
            {
                entry->state = (uint8_t)UCM_COMPONENT_FAILED;
                ucm->rejected++;
                result = CORE_E_STATE_VIOLATION;
            }
            else
            {
                entry->state = (uint8_t)UCM_COMPONENT_VERIFIED;
            }
        }
    }

    return result;
}

Core_ErrorType Ucm_Activate(Ucm_Type * ucm)
{
    Core_ErrorType result = Ucm_checkOpen(ucm);

    if (result == CORE_E_OK)
    {
        uint16_t index;

        result = CORE_E_OK;
        for (index = 0U; (index < ucm->componentCount) && (result == CORE_E_OK); index++)
        {
            if (ucm->components[index].state != (uint8_t)UCM_COMPONENT_VERIFIED)
            {
                result = CORE_E_NOT_ALLOWED;
            }
        }

        if (ucm->componentCount == 0U)
        {
            result = CORE_E_NOT_ALLOWED;
        }
        else if (result == CORE_E_OK)
        {
            result = ucm->port.activate(ucm->port.context);
            if (result != CORE_E_OK)
            {
                result = CORE_E_COMMUNICATION_ERROR;
            }
            else
            {
                ucm->state = (uint8_t)UCM_STATE_ACTIVATED;
                result = Ucm_saveState(ucm);
                if (result != CORE_E_OK)
                {
                    result = CORE_E_COMMUNICATION_ERROR;
                }
            }
        }
    }

    return result;
}

Core_ErrorType Ucm_Confirm(Ucm_Type * ucm)
{
    Core_ErrorType result = Ucm_checkOpen(ucm);

    if (result == CORE_E_OK)
    {
        if (ucm->state != (uint8_t)UCM_STATE_ACTIVATED)
        {
            result = CORE_E_NOT_ALLOWED;
        }
        else
        {
            result = ucm->port.confirm(ucm->port.context);
            if (result != CORE_E_OK)
            {
                result = CORE_E_COMMUNICATION_ERROR;
            }
            else
            {
                ucm->state = (uint8_t)UCM_STATE_IDLE;
                ucm->componentCount = 0U;
                result = Ucm_saveState(ucm);
                if (result != CORE_E_OK)
                {
                    result = CORE_E_COMMUNICATION_ERROR;
                }
            }
        }
    }

    return result;
}

Core_ErrorType Ucm_Rollback(Ucm_Type * ucm)
{
    Core_ErrorType result = Ucm_checkOpen(ucm);

    if (result == CORE_E_OK)
    {
        if (ucm->state != (uint8_t)UCM_STATE_ACTIVATED)
        {
            result = CORE_E_NOT_ALLOWED;
        }
        else
        {
            result = ucm->port.rollback(ucm->port.context);
            if (result != CORE_E_OK)
            {
                result = CORE_E_COMMUNICATION_ERROR;
            }
            else
            {
                ucm->state = (uint8_t)UCM_STATE_IDLE;
                ucm->componentCount = 0U;
                result = Ucm_saveState(ucm);
                if (result != CORE_E_OK)
                {
                    result = CORE_E_COMMUNICATION_ERROR;
                }
            }
        }
    }

    return result;
}

uint8_t Ucm_GetState(const Ucm_Type * ucm)
{
    return (ucm != NULL) ? ucm->state : (uint8_t)UCM_STATE_IDLE;
}

uint32_t Ucm_GetRejectedCount(const Ucm_Type * ucm)
{
    return (ucm != NULL) ? ucm->rejected : 0U;
}
