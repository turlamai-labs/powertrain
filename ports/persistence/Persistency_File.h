/**
 * @file Persistency_File.h
 * @module Persistency
 * @brief File backend of the key-value store for POSIX hosts.
 * @description
 *   The store region is one regular file of a fixed size. Reads and writes
 *   go through pread and pwrite, flush is fsync, erase writes 0xFF. A new
 *   file is filled with 0xFF first, which is what the store expects of an
 *   erased backend.
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: POSIX file I/O.
 */
#ifndef PERSISTENCY_FILE_H
#define PERSISTENCY_FILE_H

#include <sys/types.h>

#include "Persistency_Types.h"

/** Open region file. */
typedef struct
{
    int descriptor; /* File descriptor, -1 when closed. */
} Persistency_FileType;

/**
 * @brief Opens or creates the region file.
 * @param[out] file File to open. Must not be NULL.
 * @param[in] path Path of the file. Must not be NULL.
 * @param[in] size Region size in bytes; a new or shorter file is extended with 0xFF.
 * @return CORE_E_OK, CORE_E_INVALID_ARG, CORE_E_COMMUNICATION_ERROR.
 */
Core_ErrorType Persistency_FileOpen(Persistency_FileType * file, const char * path, uint32_t size);

/**
 * @brief Fills a port with the callbacks of an open file.
 * @param[in] file Open file. Must not be NULL.
 * @param[in] size Region size in bytes; must match Persistency_FileOpen.
 * @param[out] port Port to fill. Must not be NULL.
 * @return CORE_E_OK, CORE_E_INVALID_ARG.
 */
Core_ErrorType Persistency_FilePort(const Persistency_FileType * file, uint32_t size, Persistency_PortType * port);

/**
 * @brief Closes the region file.
 * @param[in,out] file File to close. Must not be NULL.
 * @return CORE_E_OK, CORE_E_INVALID_ARG.
 */
Core_ErrorType Persistency_FileClose(Persistency_FileType * file);

#endif /* PERSISTENCY_FILE_H */
