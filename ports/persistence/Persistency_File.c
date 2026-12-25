/**
 * @file Persistency_File.c
 * @module Persistency
 * @brief File backend of the key-value store for POSIX hosts.
 * @description pread and pwrite on one regular file, fsync as flush.
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: POSIX file I/O.
 */

#include <fcntl.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <unistd.h>

#include "Persistency_File.h"

/**
 * @brief Reads bytes of the region.
 * @param context Persistency_FileType. Must not be NULL.
 * @param offset Byte offset in the region.
 * @param[out] data Receives the bytes. Must not be NULL.
 * @param length Bytes.
 * @return CORE_E_OK or CORE_E_COMMUNICATION_ERROR.
 */
static Core_ErrorType Persistency_fileRead(void * context, uint32_t offset, uint8_t * data, uint32_t length)
{
    ssize_t done = pread(((const Persistency_FileType *)context)->descriptor, data, length, (off_t)offset);

    return ((done >= 0) && ((uint32_t)done == length)) ? CORE_E_OK : CORE_E_COMMUNICATION_ERROR;
}

/**
 * @brief Writes bytes of the region.
 * @param context Persistency_FileType. Must not be NULL.
 * @param offset Byte offset in the region.
 * @param data Bytes to write. Must not be NULL.
 * @param length Bytes.
 * @return CORE_E_OK or CORE_E_COMMUNICATION_ERROR.
 */
static Core_ErrorType Persistency_fileWrite(void * context, uint32_t offset, const uint8_t * data, uint32_t length)
{
    ssize_t done = pwrite(((const Persistency_FileType *)context)->descriptor, data, length, (off_t)offset);

    return ((done >= 0) && ((uint32_t)done == length)) ? CORE_E_OK : CORE_E_COMMUNICATION_ERROR;
}

/**
 * @brief Erases bytes of the region by writing 0xFF.
 * @param context Persistency_FileType. Must not be NULL.
 * @param offset Byte offset in the region.
 * @param length Bytes.
 * @return CORE_E_OK or CORE_E_COMMUNICATION_ERROR.
 */
static Core_ErrorType Persistency_fileErase(void * context, uint32_t offset, uint32_t length)
{
    uint8_t erased[PERSISTENCY_BLOCK_SIZE];
    Core_ErrorType result = CORE_E_OK;
    uint32_t done = 0U;

    (void)memset(erased, 0xFF, sizeof(erased));
    while ((done < length) && (result == CORE_E_OK))
    {
        const uint32_t chunk = ((length - done) < sizeof(erased)) ? (length - done) : (uint32_t)sizeof(erased);

        result = Persistency_fileWrite(context, offset + done, erased, chunk);
        done += chunk;
    }

    return result;
}

/**
 * @brief Makes every write durable with fsync.
 * @param context Persistency_FileType. Must not be NULL.
 * @return CORE_E_OK or CORE_E_COMMUNICATION_ERROR.
 */
static Core_ErrorType Persistency_fileFlush(void * context)
{
    return (fsync(((const Persistency_FileType *)context)->descriptor) == 0) ? CORE_E_OK : CORE_E_COMMUNICATION_ERROR;
}

Core_ErrorType Persistency_FileOpen(Persistency_FileType * file, const char * path, uint32_t size)
{
    Core_ErrorType result;

    if ((file == NULL) || (path == NULL))
    {
        result = CORE_E_INVALID_ARG;
    }
    else
    {
        const int descriptor = open(path, O_RDWR | O_CREAT, 0600);

        file->descriptor = -1;
        if (descriptor < 0)
        {
            result = CORE_E_COMMUNICATION_ERROR;
        }
        else
        {
            off_t current = lseek(descriptor, 0, SEEK_END);

            file->descriptor = descriptor;
            result = CORE_E_OK;
            if ((current < 0) || ((uint32_t)current > size))
            {
                result = CORE_E_COMMUNICATION_ERROR;
            }
            else if ((uint32_t)current < size)
            {
                /* A new or shorter file starts erased. */
                result = Persistency_fileErase(file, (uint32_t)current, size - (uint32_t)current);
            }
            if (result != CORE_E_OK)
            {
                (void)close(descriptor);
                file->descriptor = -1;
            }
        }
    }

    return result;
}

Core_ErrorType Persistency_FilePort(const Persistency_FileType * file, uint32_t size, Persistency_PortType * port)
{
    Core_ErrorType result;

    if ((file == NULL) || (port == NULL) || (file->descriptor < 0))
    {
        result = CORE_E_INVALID_ARG;
    }
    else
    {
        port->read = Persistency_fileRead;
        port->write = Persistency_fileWrite;
        port->erase = Persistency_fileErase;
        port->flush = Persistency_fileFlush;
        port->context = (void *)(uintptr_t)file;
        port->size = size;
        result = CORE_E_OK;
    }

    return result;
}

Core_ErrorType Persistency_FileClose(Persistency_FileType * file)
{
    Core_ErrorType result = (file == NULL) ? CORE_E_INVALID_ARG : CORE_E_OK;

    if ((result == CORE_E_OK) && (file->descriptor >= 0))
    {
        (void)close(file->descriptor);
        file->descriptor = -1;
    }

    return result;
}
