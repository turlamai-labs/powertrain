/**
 * @file SecOC_Types.h
 * @module SecOC
 * @brief Types of the secure on-board communication on Ethernet.
 * @description
 *   One instance protects and verifies the messages of one binding with one
 *   key. The authenticator is a truncated CMAC over the message followed by
 *   the freshness value; the receiver accepts a message only when its
 *   freshness value is newer than the last accepted one.
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */
#ifndef SECOC_TYPES_H
#define SECOC_TYPES_H

#include "Crypto.h"

/** Freshness value appended to every protected message, big endian. */
#define SECOC_FRESHNESS_SIZE 4U

/** Longest authenticator the service truncates the CMAC to. */
#define SECOC_AUTHENTICATOR_MAX 16U

/** Instance of the service, filled by SecOC_Init. */
typedef struct
{
    Crypto_Type * crypto; /* Service that holds the key. */
    uint32_t keyId; /* Slot of the CMAC key. */
    uint8_t authenticatorLength; /* Bytes appended after the freshness. */
    uint32_t freshness; /* Last value sent, incremented per message. */
    uint32_t received; /* Last freshness value accepted. */
    uint32_t dropped; /* Messages rejected by SecOC_Verify. */
} SecOC_Type;

#endif /* SECOC_TYPES_H */
