/**
 * @file Ipc.c
 * @module Ipc
 * @brief Lock-free message channel between two processes of one SoC.
 * @description
 *   Single-producer single-consumer ring. The sender owns the write index
 *   and only reads the read index; the receiver owns the read index and only
 *   reads the write index. Data is written before the index is stored, and
 *   the index is loaded after the data is read, which the acquire and
 *   release orders of Osal guarantee on every supported platform.
 * @srs SRS_Ipc_00002, SRS_Ipc_00003, SRS_Ipc_00004, SRS_Ipc_00005
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */
#include <string.h>

#include "Ipc.h"
#include "Osal.h"

/**
 * @brief Tells whether a region was created by Ipc_CreateRegion.
 * @param region Region to check.
 * @return 1 when valid, 0 otherwise.
 */
static uint8_t Ipc_isRegionValid(const Ipc_RegionType * region)
{
    return (uint8_t)((region->magic == IPC_REGION_MAGIC) && (region->slotCount == IPC_SLOT_COUNT)
                     && (region->slotSize == IPC_SLOT_SIZE));
}

/**
 * @brief Copies bytes between two buffers.
 * @param destination Target buffer, not NULL.
 * @param source Source buffer, not NULL when length is not 0.
 * @param length Number of bytes.
 */
static void Ipc_copyBytes(uint8_t * destination, const uint8_t * source, uint32_t length)
{
    uint32_t index;

    for (index = 0U; index < length; index++)
    {
        destination[index] = source[index];
    }
}

Core_ErrorType Ipc_CreateRegion(Ipc_RegionType *region)
{
    Core_ErrorType result = CORE_E_OK;

    if (region == NULL)
    {
        result = CORE_E_INVALID_ARG;
    }
    else
    {
        region->magic = IPC_REGION_MAGIC;
        region->slotCount = IPC_SLOT_COUNT;
        region->slotSize = IPC_SLOT_SIZE;
        Osal_AtomicStore(&region->writeIndex, 0U);
        Osal_AtomicStore(&region->readIndex, 0U);
    }

    return result;
}

Core_ErrorType Ipc_OpenSender(Ipc_ChannelType *channel, Ipc_RegionType *region)
{
    Core_ErrorType result = CORE_E_OK;

    if ((channel == NULL) || (region == NULL))
    {
        result = CORE_E_INVALID_ARG;
    }
    else if (Ipc_isRegionValid(region) == 0U)
    {
        result = CORE_E_INVALID_ARG;
    }
    else
    {
        channel->region = region;
    }

    return result;
}

Core_ErrorType Ipc_OpenReceiver(Ipc_ChannelType *channel, Ipc_RegionType *region)
{
    Core_ErrorType result = CORE_E_OK;

    if ((channel == NULL) || (region == NULL))
    {
        result = CORE_E_INVALID_ARG;
    }
    else if (Ipc_isRegionValid(region) == 0U)
    {
        result = CORE_E_INVALID_ARG;
    }
    else
    {
        channel->region = region;
    }

    return result;
}

Core_ErrorType Ipc_Send(Ipc_ChannelType *channel, const uint8_t *data, uint32_t length)
{
    Core_ErrorType result = CORE_E_OK;
    Ipc_RegionType *region;

    if ((channel == NULL) || (channel->region == NULL))
    {
        result = CORE_E_INVALID_ARG;
    }
    else if ((length > IPC_SLOT_SIZE) || ((data == NULL) && (length != 0U)))
    {
        result = CORE_E_INVALID_ARG;
    }
    else
    {
        uint32_t writeIndex;
        uint32_t next;
        region = channel->region;
        writeIndex = Osal_AtomicLoad(&region->writeIndex);
        next = (writeIndex + 1U) % IPC_SLOT_COUNT;
        if (next == Osal_AtomicLoad(&region->readIndex))
        {
            /* One slot is always kept empty so that full and empty differ. */
            result = CORE_E_BUSY;
        }
        else
        {
            Ipc_copyBytes(&region->slots[writeIndex][0], data, length);
            region->lengths[writeIndex] = length;
            Osal_AtomicStore(&region->writeIndex, next);
        }
    }

    return result;
}

Core_ErrorType Ipc_Receive(Ipc_ChannelType *channel, uint8_t *data, uint32_t capacity, uint32_t *length)
{
    Core_ErrorType result = CORE_E_OK;
    Ipc_RegionType *region;

    if ((channel == NULL) || (channel->region == NULL) || (data == NULL) || (length == NULL))
    {
        result = CORE_E_INVALID_ARG;
    }
    else
    {
        uint32_t readIndex;
        region = channel->region;
        readIndex = Osal_AtomicLoad(&region->readIndex);
        if (readIndex == Osal_AtomicLoad(&region->writeIndex))
        {
            result = CORE_E_BUSY;
        }
        else
        {
            uint32_t messageLength = region->lengths[readIndex];
            if (messageLength > capacity)
            {
                /* The message does not fit; it is dropped so that the channel
                 * does not block the sender with one bad message. */
                result = CORE_E_NOT_OK;
            }
            else
            {
                Ipc_copyBytes(data, &region->slots[readIndex][0], messageLength);
                *length = messageLength;
            }
            Osal_AtomicStore(&region->readIndex, (readIndex + 1U) % IPC_SLOT_COUNT);
        }
    }

    return result;
}
