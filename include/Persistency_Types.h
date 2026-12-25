/**
 * @file Persistency_Types.h
 * @module Persistency
 * @brief Types of the key-value store.
 * @description
 *   The store owns a region of a non-volatile backend. The region is cut
 *   into blocks of PERSISTENCY_BLOCK_SIZE bytes; one block holds one
 *   record: a header (magic, key, length, sequence, CRC) and the value.
 *   A write puts the new record into a free block first, then clears the
 *   magic of the old block. At open every block is checked and the record
 *   with the highest sequence wins, so a power loss during a write keeps
 *   either the old or the new value.
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */
#ifndef PERSISTENCY_TYPES_H
#define PERSISTENCY_TYPES_H

#include <stdint.h>

#include "Core_Error.h"
#include "Persistency_Cfg.h"

/** Bytes of the record header. */
#define PERSISTENCY_HEADER_SIZE 20U

/** Largest value of a record. */
#define PERSISTENCY_VALUE_MAX (PERSISTENCY_BLOCK_SIZE - PERSISTENCY_HEADER_SIZE)

/** Backend of the store: a file, a flash partition or a RAM buffer. */
typedef struct
{
    Core_ErrorType (* read)(void * context, uint32_t offset, uint8_t * data, uint32_t length); /* Reads bytes. */
    Core_ErrorType (* write)(void * context, uint32_t offset, const uint8_t * data, uint32_t length); /* Writes bytes. */
    Core_ErrorType (* erase)(void * context, uint32_t offset, uint32_t length); /* Sets bytes to 0xFF. */
    Core_ErrorType (* flush)(void * context); /* Makes every write durable. */
    void * context; /* Handed to every callback. */
    uint32_t size; /* Bytes of the region; at least PERSISTENCY_BLOCK_MAX blocks. */
} Persistency_PortType;

/** Where the newest valid record of a key lives. */
typedef struct
{
    uint32_t sequence; /* Sequence of the record. */
    uint16_t block; /* Block index, PERSISTENCY_BLOCK_MAX when the key is empty. */
    uint16_t length; /* Value length. */
} Persistency_EntryType;

/** Instance of the store, filled by Persistency_Init. */
typedef struct
{
    Persistency_PortType port; /* Backend callbacks. */
    Persistency_EntryType keys[PERSISTENCY_KEY_MAX]; /* Newest record of every key. */
    uint8_t open; /* 1 after a successful Persistency_Init. */
    uint32_t writes; /* Records written since Persistency_Init. */
    uint32_t damaged; /* Blocks ignored at open because of a torn write. */
} Persistency_Type;

#endif /* PERSISTENCY_TYPES_H */
