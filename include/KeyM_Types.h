/**
 * @file KeyM_Types.h
 * @module KeyM
 * @brief Types of the key management.
 * @description
 *   KeyM adds ownership, life cycle and update staging to the key slots of
 *   the Crypto service, and keeps the trust anchors used to pin
 *   certificates. Every slot is identified by the key id of Crypto.
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */
#ifndef KEYM_TYPES_H
#define KEYM_TYPES_H

#include "Crypto.h"
#include "KeyM_Cfg.h"

/** Life cycle state of a key slot. */
typedef enum
{
    KEYM_SLOT_EMPTY = 0, /* No key; a staged key may be waiting. */
    KEYM_SLOT_READY = 1, /* The key in Crypto is in use. */
    KEYM_SLOT_STAGED = 2 /* A new key is unwrapped and waits for the commit. */
} KeyM_SlotStateType;

/** Owner of a key: a process id, or one of the special values. */
#define KEYM_OWNER_SYSTEM 0x0000U /* Platform itself. */
#define KEYM_OWNER_ANY 0xFFFFU /* Every process may use the key. */

/** Bookkeeping of one key slot; the key material stays in Crypto. */
typedef struct
{
    uint8_t state; /* KeyM_SlotStateType */
    uint8_t usage; /* Uses the owner allows on top of the Crypto usage. */
    uint16_t owner; /* Process that owns the key. */
    uint8_t staged[KEYM_KEY_LENGTH_MAX]; /* Unwrapped key waiting for commit. */
    uint32_t stagedLength; /* Bytes of the staged key. */
    uint8_t stagedUsage; /* Usage of the staged key. */
    uint8_t stagedOverReady; /* 1 when the slot held a key before staging. */
} KeyM_SlotType;

/** Trust anchor: the SHA-256 fingerprint of a certificate. */
typedef struct
{
    uint8_t used; /* 1 when the anchor is installed. */
    uint8_t fingerprint[CRYPTO_SHA256_DIGEST_SIZE]; /* Fingerprint of the certificate. */
} KeyM_AnchorType;

/** Instance of the service, filled by KeyM_Init. */
typedef struct
{
    Crypto_Type * crypto; /* Service holding the key material. */
    KeyM_SlotType slots[KEYM_SLOT_MAX]; /* One entry per Crypto key id. */
    KeyM_AnchorType anchors[KEYM_ANCHOR_MAX]; /* Pinned certificates. */
} KeyM_Type;

#endif /* KEYM_TYPES_H */
