/**
 * @file Persistency.c
 * @module Persistency
 * @brief Key-value store with power-fail safety.
 * @description
 *   Record layout in one block: magic "PWPK", key id, reserved, value
 *   length, sequence, CRC-32 of the first 12 header bytes and the value,
 *   then the value. An erased block (0xFF) is free; a block whose magic was
 *   cleared is obsolete and is erased before it is written again; a block
 *   with the magic but a bad CRC is a torn write and is ignored at open.
 * @srs SRS_Persistency_00001, SRS_Persistency_00002, SRS_Persistency_00003, SRS_Persistency_00004
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). All rights reserved.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */

#include <stddef.h>
#include <string.h>

#include "Persistency.h"

#define PERSISTENCY_MAGIC 0x5057504BU /* "PWPK" big endian. */
#define PERSISTENCY_FREE 0xFFFFU

/**
 * @brief Computes the CRC-32 (IEEE 802.3) of a byte range.
 * @param data Bytes. Must not be NULL when length is not 0.
 * @param length Bytes.
 * @return CRC-32.
 */
static uint32_t Persistency_crc32(const uint8_t * data, uint32_t length)
{
    uint32_t crc = 0xFFFFFFFFU;
    uint32_t index;

    for (index = 0U; index < length; index++)
    {
        uint32_t bit;

        crc ^= data[index];
        for (bit = 0U; bit < 8U; bit++)
        {
            crc = ((crc & 1U) != 0U) ? ((crc >> 1U) ^ 0xEDB88320U) : (crc >> 1U);
        }
    }

    return crc ^ 0xFFFFFFFFU;
}

/**
 * @brief Reads a big endian 32-bit value from a record.
 * @param data Buffer holding at least offset + 4 bytes. Must not be NULL.
 * @param offset Byte offset.
 * @return The value.
 */
static uint32_t Persistency_read32(const uint8_t * data, uint32_t offset)
{
    return ((uint32_t)data[offset] << 24U) | ((uint32_t)data[offset + 1U] << 16U) |
           ((uint32_t)data[offset + 2U] << 8U) | (uint32_t)data[offset + 3U];
}

/**
 * @brief Reads a big endian 16-bit value from a record.
 * @param data Buffer holding at least offset + 2 bytes. Must not be NULL.
 * @param offset Byte offset.
 * @return The value.
 */
static uint16_t Persistency_read16(const uint8_t * data, uint32_t offset)
{
    return (uint16_t)(((uint16_t)data[offset] << 8U) | (uint16_t)data[offset + 1U]);
}

/**
 * @brief Writes a big endian 32-bit value into a record.
 * @param[out] data Buffer holding at least offset + 4 bytes. Must not be NULL.
 * @param offset Byte offset.
 * @param value Value to write.
 */
static void Persistency_write32(uint8_t * data, uint32_t offset, uint32_t value)
{
    data[offset] = (uint8_t)(value >> 24U);
    data[offset + 1U] = (uint8_t)(value >> 16U);
    data[offset + 2U] = (uint8_t)(value >> 8U);
    data[offset + 3U] = (uint8_t)value;
}

/**
 * @brief Writes a big endian 16-bit value into a record.
 * @param[out] data Buffer holding at least offset + 2 bytes. Must not be NULL.
 * @param offset Byte offset.
 * @param value Value to write.
 */
static void Persistency_write16(uint8_t * data, uint32_t offset, uint16_t value)
{
    data[offset] = (uint8_t)(value >> 8U);
    data[offset + 1U] = (uint8_t)value;
}

/**
 * @brief Returns the byte offset of a block.
 * @param block Block index.
 * @return Offset in the region.
 */
static uint32_t Persistency_blockOffset(uint16_t block)
{
    return (uint32_t)block * PERSISTENCY_BLOCK_SIZE;
}

/**
 * @brief Reads one block of the backend.
 * @param store Instance. Must not be NULL.
 * @param block Block index.
 * @param[out] buffer Receives PERSISTENCY_BLOCK_SIZE bytes. Must not be NULL.
 * @return CORE_E_OK or CORE_E_COMMUNICATION_ERROR.
 */
static Core_ErrorType Persistency_readBlock(Persistency_Type * store, uint16_t block, uint8_t * buffer)
{
    return (store->port.read(store->port.context, Persistency_blockOffset(block), buffer, PERSISTENCY_BLOCK_SIZE) ==
            CORE_E_OK)
               ? CORE_E_OK
               : CORE_E_COMMUNICATION_ERROR;
}

/**
 * @brief Checks a block and returns its record fields.
 * @param buffer Block content. Must not be NULL.
 * @param[out] key Receives the key id. Must not be NULL.
 * @param[out] length Receives the value length. Must not be NULL.
 * @param[out] sequence Receives the sequence. Must not be NULL.
 * @return 1 for a valid record, 0 for a free block, -1 for a damaged record.
 */
static int8_t Persistency_parse(const uint8_t * buffer, uint16_t * key, uint16_t * length, uint32_t * sequence)
{
    int8_t result;

    if (Persistency_read32(buffer, 0U) != PERSISTENCY_MAGIC)
    {
        result = 0;
    }
    else
    {
        const uint16_t valueLength = Persistency_read16(buffer, 6U);

        *key = Persistency_read16(buffer, 4U);
        *length = valueLength;
        *sequence = Persistency_read32(buffer, 8U);

        if ((valueLength > PERSISTENCY_VALUE_MAX) || (*key >= PERSISTENCY_KEY_MAX))
        {
            result = -1;
        }
        else
        {
            result = 1;
        }
    }

    return result;
}

/**
 * @brief Verifies the CRC of a record.
 * @param buffer Block content. Must not be NULL.
 * @param length Value length.
 * @return 1 when the CRC matches, 0 otherwise.
 */
static uint8_t Persistency_checkCrc(const uint8_t * buffer, uint16_t length)
{
    uint8_t image[PERSISTENCY_BLOCK_SIZE];
    uint32_t crc;

    /* The CRC covers the first 12 header bytes and the value, not the CRC field. */
    (void)memcpy(image, buffer, 12U);
    (void)memcpy(&image[12U], &buffer[PERSISTENCY_HEADER_SIZE], length);
    crc = Persistency_crc32(image, 12U + length);

    return (crc == Persistency_read32(buffer, 12U)) ? 1U : 0U;
}

/**
 * @brief Keeps the newest record of every key.
 * @param store Instance. Must not be NULL.
 * @param key Key id of the record.
 * @param length Value length of the record.
 * @param sequence Sequence of the record.
 * @param block Block holding the record.
 */
static void Persistency_take(Persistency_Type * store, uint16_t key, uint16_t length, uint32_t sequence,
                             uint16_t block)
{
    Persistency_EntryType * entry = &store->keys[key];

    if ((entry->block == PERSISTENCY_FREE) || ((int32_t)(sequence - entry->sequence) > 0))
    {
        entry->block = block;
        entry->length = length;
        entry->sequence = sequence;
    }
}

Core_ErrorType Persistency_Init(Persistency_Type * store, const Persistency_PortType * port)
{
    Core_ErrorType result;

    if ((store == NULL) || (port == NULL))
    {
        result = CORE_E_INVALID_ARG;
    }
    else if ((port->read == NULL) || (port->write == NULL) || (port->erase == NULL) || (port->flush == NULL))
    {
        result = CORE_E_INVALID_ARG;
    }
    else if (port->size < (PERSISTENCY_BLOCK_MAX * PERSISTENCY_BLOCK_SIZE))
    {
        result = CORE_E_RESOURCE_UNAVAILABLE;
    }
    else
    {
        uint16_t key;
        uint16_t block;

        store->port = *port;
        for (key = 0U; key < PERSISTENCY_KEY_MAX; key++)
        {
            store->keys[key].block = PERSISTENCY_FREE;
            store->keys[key].length = 0U;
            store->keys[key].sequence = 0U;
        }
        store->writes = 0U;
        store->damaged = 0U;
        store->open = 0U;
        result = CORE_E_OK;

        for (block = 0U; (block < PERSISTENCY_BLOCK_MAX) && (result == CORE_E_OK); block++)
        {
            uint8_t buffer[PERSISTENCY_BLOCK_SIZE];

            result = Persistency_readBlock(store, block, buffer);
            if (result == CORE_E_OK)
            {
                uint16_t keyId = 0U;
                uint16_t length = 0U;
                uint32_t sequence = 0U;
                const int8_t state = Persistency_parse(buffer, &keyId, &length, &sequence);

                if (state < 0)
                {
                    store->damaged++;
                }
                else if ((state > 0) && (Persistency_checkCrc(buffer, length) == 0U))
                {
                    store->damaged++;
                }
                else if (state > 0)
                {
                    Persistency_take(store, keyId, length, sequence, block);
                }
                else
                {
                    /* Free block. */
                }
            }
        }

        if (result == CORE_E_OK)
        {
            store->open = 1U;
        }
    }

    return result;
}

/**
 * @brief Reads the magic of a block.
 * @param store Instance. Must not be NULL.
 * @param block Block index.
 * @param[out] magic Receives the first 4 bytes. Must not be NULL.
 * @return CORE_E_OK or CORE_E_COMMUNICATION_ERROR.
 */
static Core_ErrorType Persistency_readMagic(Persistency_Type * store, uint16_t block, uint32_t * magic)
{
    uint8_t header[4U];
    Core_ErrorType result =
        (store->port.read(store->port.context, Persistency_blockOffset(block), header, sizeof(header)) == CORE_E_OK)
            ? CORE_E_OK
            : CORE_E_COMMUNICATION_ERROR;

    if (result == CORE_E_OK)
    {
        *magic = Persistency_read32(header, 0U);
    }

    return result;
}

/**
 * @brief Scans the region for an erased block.
 * @description A released block still holds programmed bytes; the backend
 *              must erase it before it is written again.
 * @param store Instance. Must not be NULL.
 * @param[out] block Receives the block index. Must not be NULL.
 * @return CORE_E_OK, CORE_E_RESOURCE_UNAVAILABLE when no block is erased,
 *         CORE_E_COMMUNICATION_ERROR.
 */
static Core_ErrorType Persistency_scanFree(Persistency_Type * store, uint16_t * block)
{
    Core_ErrorType result = CORE_E_RESOURCE_UNAVAILABLE;
    uint16_t index;

    for (index = 0U; (index < PERSISTENCY_BLOCK_MAX) && (result != CORE_E_OK); index++)
    {
        uint32_t magic = 0U;

        result = Persistency_readMagic(store, index, &magic);
        if ((result == CORE_E_OK) && (magic == 0xFFFFFFFFU))
        {
            *block = index;
        }
        else if (result == CORE_E_OK)
        {
            result = CORE_E_RESOURCE_UNAVAILABLE;
        }
    }

    return result;
}

/**
 * @brief Erases every block that is not the newest record of a key.
 * @description Released, damaged and torn blocks go; erased blocks are left
 *              alone to save wear.
 * @param store Instance. Must not be NULL.
 * @return CORE_E_OK when at least one block was erased, CORE_E_NOT_FOUND
 *         when every block is live, CORE_E_COMMUNICATION_ERROR.
 */
static Core_ErrorType Persistency_eraseObsolete(Persistency_Type * store)
{
    Core_ErrorType result = CORE_E_NOT_FOUND;
    uint16_t index;

    for (index = 0U; (index < PERSISTENCY_BLOCK_MAX) && (result != CORE_E_COMMUNICATION_ERROR); index++)
    {
        uint8_t inUse = 0U;
        uint32_t magic = 0U;
        uint16_t key;

        for (key = 0U; key < PERSISTENCY_KEY_MAX; key++)
        {
            if (store->keys[key].block == index)
            {
                inUse = 1U;
            }
        }

        if (inUse == 0U)
        {
            Core_ErrorType readResult = Persistency_readMagic(store, index, &magic);

            if (readResult != CORE_E_OK)
            {
                result = readResult;
            }
            else if (magic != 0xFFFFFFFFU)
            {
                if (store->port.erase(store->port.context, Persistency_blockOffset(index), PERSISTENCY_BLOCK_SIZE) !=
                    CORE_E_OK)
                {
                    result = CORE_E_COMMUNICATION_ERROR;
                }
                else
                {
                    result = CORE_E_OK;
                }
            }
        }
    }

    if (result == CORE_E_OK)
    {
        result = (store->port.flush(store->port.context) == CORE_E_OK) ? CORE_E_OK : CORE_E_COMMUNICATION_ERROR;
    }

    return result;
}
/**
 * @brief Finds a free block; erases the obsolete ones when there is none.
 * @param store Instance. Must not be NULL.
 * @param[out] block Receives the block index. Must not be NULL.
 * @return CORE_E_OK, CORE_E_RESOURCE_UNAVAILABLE when every block is live,
 *         CORE_E_COMMUNICATION_ERROR.
 */
static Core_ErrorType Persistency_findFree(Persistency_Type * store, uint16_t * block)
{
    Core_ErrorType result = Persistency_scanFree(store, block);

    if (result == CORE_E_RESOURCE_UNAVAILABLE)
    {
        result = Persistency_eraseObsolete(store);
        if (result == CORE_E_OK)
        {
            result = Persistency_scanFree(store, block);
        }
        else if (result == CORE_E_NOT_FOUND)
        {
            result = CORE_E_RESOURCE_UNAVAILABLE;
        }
    }

    return result;
}

/**
 * @brief Releases the block of an old record by clearing its magic.
 * @param store Instance. Must not be NULL.
 * @param block Block index.
 * @return CORE_E_OK or CORE_E_COMMUNICATION_ERROR.
 */
static Core_ErrorType Persistency_release(Persistency_Type * store, uint16_t block)
{
    const uint8_t zero[4] = {0U, 0U, 0U, 0U};
    Core_ErrorType result =
        (store->port.write(store->port.context, Persistency_blockOffset(block), zero, 4U) == CORE_E_OK)
            ? CORE_E_OK
            : CORE_E_COMMUNICATION_ERROR;

    if (result == CORE_E_OK)
    {
        result = (store->port.flush(store->port.context) == CORE_E_OK) ? CORE_E_OK : CORE_E_COMMUNICATION_ERROR;
    }

    return result;
}

/**
 * @brief Checks the arguments of every call that needs an open store.
 * @param store Instance.
 * @param key Key id.
 * @return CORE_E_OK or the error to return.
 */
static Core_ErrorType Persistency_checkKey(const Persistency_Type * store, uint16_t key)
{
    Core_ErrorType result;

    if (store == NULL)
    {
        result = CORE_E_INVALID_ARG;
    }
    else if (store->open == 0U)
    {
        result = CORE_E_NOT_INITIALIZED;
    }
    else if (key >= PERSISTENCY_KEY_MAX)
    {
        result = CORE_E_OUT_OF_RANGE;
    }
    else
    {
        result = CORE_E_OK;
    }

    return result;
}

Core_ErrorType Persistency_Read(Persistency_Type * store, uint16_t key, uint8_t * data, uint32_t size,
                                 uint32_t * length)
{
    Core_ErrorType result = Persistency_checkKey(store, key);

    if (result == CORE_E_OK)
    {
        if (length == NULL)
        {
            result = CORE_E_INVALID_ARG;
        }
        else if (store->keys[key].block == PERSISTENCY_FREE)
        {
            result = CORE_E_NOT_FOUND;
        }
        else if (size < store->keys[key].length)
        {
            result = CORE_E_OUT_OF_RANGE;
        }
        else
        {
            *length = store->keys[key].length;
            result = CORE_E_OK;
            if (store->keys[key].length != 0U)
            {
                if (data == NULL)
                {
                    result = CORE_E_INVALID_ARG;
                }
                else if (store->port.read(store->port.context,
                                         Persistency_blockOffset(store->keys[key].block) + PERSISTENCY_HEADER_SIZE,
                                         data, store->keys[key].length) != CORE_E_OK)
                {
                    result = CORE_E_COMMUNICATION_ERROR;
                }
            }
        }
    }

    return result;
}

Core_ErrorType Persistency_Write(Persistency_Type * store, uint16_t key, const uint8_t * data, uint32_t length)
{
    Core_ErrorType result = Persistency_checkKey(store, key);

    if ((result == CORE_E_OK) && ((length > PERSISTENCY_VALUE_MAX) || ((data == NULL) && (length != 0U))))
    {
        result = CORE_E_OUT_OF_RANGE;
    }

    if (result == CORE_E_OK)
    {
        uint16_t block = 0U;

        result = Persistency_findFree(store, &block);
        if (result == CORE_E_OK)
        {
            uint8_t record[PERSISTENCY_BLOCK_SIZE];
            uint8_t image[PERSISTENCY_BLOCK_SIZE];
            const uint16_t previous = store->keys[key].block;

            (void)memset(record, 0xFF, sizeof(record));
            Persistency_write32(record, 0U, PERSISTENCY_MAGIC);
            Persistency_write16(record, 4U, key);
            Persistency_write16(record, 6U, (uint16_t)length);
            Persistency_write32(record, 8U, store->keys[key].sequence + 1U);
            if (length != 0U)
            {
                (void)memcpy(&record[PERSISTENCY_HEADER_SIZE], data, length);
            }

            /* The CRC covers the first 12 header bytes and the value, not the CRC field. */
            (void)memcpy(image, record, 12U);
            (void)memcpy(&image[12U], &record[PERSISTENCY_HEADER_SIZE], length);
            Persistency_write32(record, 12U, Persistency_crc32(image, 12U + length));

            result = (store->port.write(store->port.context, Persistency_blockOffset(block), record,
                                        PERSISTENCY_BLOCK_SIZE) == CORE_E_OK)
                         ? CORE_E_OK
                         : CORE_E_COMMUNICATION_ERROR;
            if (result == CORE_E_OK)
            {
                result = (store->port.flush(store->port.context) == CORE_E_OK) ? CORE_E_OK : CORE_E_COMMUNICATION_ERROR;
            }

            if (result == CORE_E_OK)
            {
                store->keys[key].block = block;
                store->keys[key].length = (uint16_t)length;
                store->keys[key].sequence++;
                store->writes++;

                if (previous != PERSISTENCY_FREE)
                {
                    result = Persistency_release(store, previous);
                }
            }
        }
    }

    return result;
}

Core_ErrorType Persistency_Delete(Persistency_Type * store, uint16_t key)
{
    Core_ErrorType result = Persistency_checkKey(store, key);

    if (result == CORE_E_OK)
    {
        if (store->keys[key].block == PERSISTENCY_FREE)
        {
            result = CORE_E_NOT_FOUND;
        }
        else
        {
            const uint16_t previous = store->keys[key].block;

            result = Persistency_release(store, previous);
            if (result == CORE_E_OK)
            {
                store->keys[key].block = PERSISTENCY_FREE;
                store->keys[key].length = 0U;
            }
        }
    }

    return result;
}

Core_ErrorType Persistency_EraseAll(Persistency_Type * store)
{
    Core_ErrorType result = (store == NULL) ? CORE_E_INVALID_ARG : CORE_E_NOT_INITIALIZED;

    if ((store != NULL) && (store->open != 0U))
    {
        result = (store->port.erase(store->port.context, 0U, PERSISTENCY_BLOCK_MAX * PERSISTENCY_BLOCK_SIZE) == CORE_E_OK)
                     ? CORE_E_OK
                     : CORE_E_COMMUNICATION_ERROR;
        if (result == CORE_E_OK)
        {
            result = (store->port.flush(store->port.context) == CORE_E_OK) ? CORE_E_OK : CORE_E_COMMUNICATION_ERROR;
        }
        if (result == CORE_E_OK)
        {
            uint16_t key;

            for (key = 0U; key < PERSISTENCY_KEY_MAX; key++)
            {
                store->keys[key].block = PERSISTENCY_FREE;
                store->keys[key].length = 0U;
            }
        }
    }

    return result;
}

uint32_t Persistency_GetWriteCount(const Persistency_Type * store)
{
    return (store != NULL) ? store->writes : 0U;
}

uint32_t Persistency_GetDamagedCount(const Persistency_Type * store)
{
    return (store != NULL) ? store->damaged : 0U;
}
