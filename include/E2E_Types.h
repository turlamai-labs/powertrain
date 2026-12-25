/**
 * @file E2E_Types.h
 * @module E2E
 * @brief Types of the end-to-end protection (AUTOSAR E2E profiles 1, 2, 4 and 5).
 * @description
 *   Each profile adds a header to the serialized data: a CRC, a counter
 *   and (implicitly) a data identifier. The sender protects, the receiver
 *   checks and gets a status that tells whether the data is fresh,
 *   repeated, corrupted or out of synchronization.
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */
#ifndef E2E_TYPES_H
#define E2E_TYPES_H

#include <stddef.h>
#include <stdint.h>

#include "E2E_Cfg.h"

/** Result of a check. Values follow the AUTOSAR status enumerations. */
typedef enum
{
    E2E_E_OK = 0, /* Fresh and consistent. */
    E2E_E_REPEATED = 1, /* The counter did not advance: the message was repeated. */
    E2E_E_OKSOMELOST = 2, /* Fresh, but messages were lost in between (profile 1 only). */
    E2E_E_WRONGCRC = 3, /* CRC, length or data identifier mismatch: the data is corrupt. */
    E2E_E_SYNCERR = 4 /* The counter jumped: the receiver lost synchronization. */
} E2E_CheckStatusType;

/** How the data identifier of profile 1 enters the CRC. */
typedef enum
{
    E2E_P01_DATAID_BOTH = 0, /* Low and high byte of the data identifier. */
    E2E_P01_DATAID_LOW = 1, /* Low byte only. */
    E2E_P01_DATAID_ALT = 2, /* Low byte for an even counter, high byte for an odd one. */
    E2E_P01_DATAID_NIBBLE = 3, /* 12-bit identifier: low byte first, high nibble transmitted in the counter byte. */
} E2E_P01DataIdModeType;

/** Configuration of profile 1 (CRC-8 SAE J1850, 4-bit counter 0..14). */
typedef struct
{
    uint16_t dataId; /* Identifier of the data element. */
    uint8_t dataIdMode; /* One of E2E_P01DataIdModeType. */
    uint16_t crcOffset; /* Byte of the CRC. */
    uint16_t counterOffset; /* Byte holding the counter in its low nibble. */
    uint8_t maxDeltaCounter; /* Largest accepted counter step, 0..14. */
    uint16_t dataLength; /* Total length of the data in bytes. */
} E2E_P01ConfigType;

/** State of profile 1 shared by protect and check. */
typedef struct
{
    uint8_t counter; /* Counter of the last protected or accepted message. */
} E2E_P01StateType;

/** Configuration of profile 2 (CRC-8 0x2F, 4-bit counter 0..15, 16 data identifiers). */
typedef struct
{
    uint8_t dataIdList[E2E_P02_DATA_ID_LIST_SIZE]; /* Data identifier selected by the counter. */
    uint16_t crcOffset; /* Byte of the CRC. */
    uint16_t counterOffset; /* Byte of the counter. */
    uint8_t maxDeltaCounter; /* Largest accepted counter step, 0..15. */
    uint16_t dataLength; /* Total length of the data in bytes. */
} E2E_P02ConfigType;

/** State of profile 2. */
typedef struct
{
    uint8_t counter;
} E2E_P02StateType;

/** Configuration of profile 4 (CRC-32 0xF4ACFB13, 16-bit length, 16-bit counter, 32-bit identifier). */
typedef struct
{
    uint32_t dataId; /* Identifier, not transmitted, covered by the CRC. */
    uint16_t maxDeltaCounter; /* Largest accepted counter step, 0..255. */
    uint16_t dataLength; /* Total length of the data in bytes, at most E2E_P04_DATA_MAX. */
} E2E_P04ConfigType;

/** State of profile 4. */
typedef struct
{
    uint16_t counter;
} E2E_P04StateType;

/** Configuration of profile 5 (CRC-16 CCITT-FALSE, 8-bit counter, 16-bit identifier). */
typedef struct
{
    uint16_t dataId; /* Identifier, not transmitted, covered by the CRC. */
    uint16_t crcOffset; /* Byte of the CRC, two bytes big endian. */
    uint16_t counterOffset; /* Byte of the counter. */
    uint8_t maxDeltaCounter; /* Largest accepted counter step, 0..255. */
    uint16_t dataLength; /* Total length of the data in bytes. */
} E2E_P05ConfigType;

/** State of profile 5. */
typedef struct
{
    uint8_t counter;
} E2E_P05StateType;

#endif /* E2E_TYPES_H */
