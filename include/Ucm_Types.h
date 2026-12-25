/**
 * @file Ucm_Types.h
 * @module Ucm
 * @brief Types of the update manager.
 * @description
 *   A package is a 32 byte header (magic "PWUP", format version, component
 *   count, manifest, certificate and signature lengths), the manifest with
 *   one 40 byte entry per component (id, slot, image length, SHA-256), the
 *   certificate of the backend and its signature over header and manifest.
 *   The same verification path as SecBoot is used: the certificate must be a
 *   KeyM trust anchor and the signature is checked by the project port.
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */
#ifndef UCM_TYPES_H
#define UCM_TYPES_H

#include <stdint.h>

#include "Core_Error.h"
#include "Crypto_Types.h"
#include "Persistency_Types.h"
#include "SecBoot_Types.h"
#include "Ucm_Cfg.h"

/** Bytes of the package header. */
#define UCM_HEADER_SIZE 32U

/** Bytes of one manifest entry. */
#define UCM_ENTRY_SIZE 40U

/** Slot of a manifest entry: the project decides which bank to write. */
#define UCM_SLOT_ANY 0xFFU

/** Update states, persisted after Activate. */
typedef enum
{
    UCM_STATE_IDLE = 0, /* No update pending. */
    UCM_STATE_ACTIVATED = 1 /* New images bootable, waiting for Confirm or Rollback. */
} Ucm_StateType;

/** Progress of one component of the loaded package. */
typedef enum
{
    UCM_COMPONENT_PENDING = 0, /* Not written yet. */
    UCM_COMPONENT_WRITING = 1, /* Bytes fed, hash running. */
    UCM_COMPONENT_VERIFIED = 2, /* Length and SHA-256 match the manifest. */
    UCM_COMPONENT_FAILED = 3 /* Write error or hash mismatch. */
} Ucm_ComponentStateType;

/** What the project wants to know about one component. */
typedef struct
{
    uint16_t id; /* Component id of the manifest. */
    uint8_t slot; /* Slot of the manifest, UCM_SLOT_ANY when free. */
    uint8_t state; /* Ucm_ComponentStateType */
    uint32_t length; /* Image length of the manifest. */
    uint32_t written; /* Bytes fed so far. */
    uint8_t hash[CRYPTO_SHA256_DIGEST_SIZE]; /* SHA-256 of the manifest. */
} Ucm_ComponentInfoType;

/** Project port: writing images and switching the boot slot. */
typedef struct
{
    Core_ErrorType (* write)(void * context, uint16_t component, uint32_t offset, const uint8_t * data,
                             uint32_t length); /* Writes image bytes to the inactive bank. */
    Core_ErrorType (* activate)(void * context); /* Makes the inactive bank bootable (A/B switch). */
    Core_ErrorType (* confirm)(void * context); /* Keeps the new bank for good. */
    Core_ErrorType (* rollback)(void * context); /* Boots the previous bank again. */
    SecBoot_VerifySignatureType verifySignature; /* Signature check of the package, see SecBoot. */
    void * context; /* Handed to every callback. */
} Ucm_PortType;

/** Instance of the manager, filled by Ucm_Init. */
typedef struct
{
    Crypto_Type * crypto; /* Service used for the image hash. */
    KeyM_Type * keym; /* Service holding the trust anchors. */
    Persistency_Type * persistency; /* Service holding the update state; NULL keeps it in RAM. */
    Ucm_PortType port; /* Project port. */
    Ucm_ComponentInfoType components[UCM_COMPONENT_MAX]; /* Components of the loaded package. */
    uint16_t componentCount; /* Components in the package, 0 when none is loaded. */
    uint8_t state; /* Ucm_StateType */
    uint8_t open; /* 1 after a successful Ucm_Init. */
    uint32_t rejected; /* Packages or images rejected since Ucm_Init. */
} Ucm_Type;

#endif /* UCM_TYPES_H */
