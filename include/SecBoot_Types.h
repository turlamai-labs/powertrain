/**
 * @file SecBoot_Types.h
 * @module SecBoot
 * @brief Types of the secure boot of the SoC application images.
 * @description
 *   A manifest authenticates one image: header (magic, lengths, image hash),
 *   certificate and signature. SecBoot checks the certificate against the
 *   KeyM trust anchors, checks the signature through the project port, then
 *   streams the image through the hash and compares. Slots are tracked as
 *   TRIAL, VALID or BAD so that a new image that never confirms falls back
 *   to the previous one.
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */
#ifndef SECBOOT_TYPES_H
#define SECBOOT_TYPES_H

#include "Crypto.h"
#include "KeyM.h"
#include "SecBoot_Cfg.h"

/** Signed header of a manifest; the certificate and signature follow. */
#define SECBOOT_HEADER_SIZE 52U
#define SECBOOT_MANIFEST_MAX 512U

/** Life cycle state of a boot slot. */
typedef enum
{
    SECBOOT_SLOT_EMPTY = 0, /* No image was accepted. */
    SECBOOT_SLOT_TRIAL = 1, /* Accepted by the check, not yet confirmed by the application. */
    SECBOOT_SLOT_VALID = 2, /* Confirmed by the application. */
    SECBOOT_SLOT_BAD = 3 /* Failed too often; never selected again until re-installed. */
} SecBoot_SlotStateType;

/** Bookkeeping of one boot slot; persist it through the project port. */
typedef struct
{
    uint8_t state; /* SecBoot_SlotStateType */
    uint32_t attempts; /* Boots of a TRIAL image that were not confirmed. */
} SecBoot_SlotType;

/**
 * @brief Checks a signature over data with the public key of a certificate.
 * @param context Port context given to SecBoot_Init.
 * @param certificate Certificate carrying the key. Must not be NULL.
 * @param certificateLength Bytes of the certificate.
 * @param data Signed bytes. Must not be NULL.
 * @param dataLength Bytes of data.
 * @param signature Signature bytes. Must not be NULL.
 * @param signatureLength Bytes of the signature.
 * @return CORE_E_OK when the signature is valid, CORE_E_STATE_VIOLATION
 *         otherwise, CORE_E_NOT_SUPPORTED when the port cannot verify.
 */
typedef Core_ErrorType (*SecBoot_VerifySignatureType)(void * context, const uint8_t * certificate,
                                                      uint32_t certificateLength, const uint8_t * data,
                                                      uint32_t dataLength, const uint8_t * signature,
                                                      uint32_t signatureLength);

/** Project port: asymmetric verification lives in the SoC security module. */
typedef struct
{
    SecBoot_VerifySignatureType verifySignature; /* Signature check of the manifest. */
    void * context; /* Handed to verifySignature. */
} SecBoot_PortType;

/** Instance of the service, filled by SecBoot_Init. */
typedef struct
{
    Crypto_Type * crypto; /* Service used for the image hash. */
    KeyM_Type * keym; /* Service holding the trust anchors. */
    SecBoot_PortType port; /* Signature verification of the project. */
    SecBoot_SlotType slots[2]; /* Slot A is 0, slot B is 1. */
    uint8_t expectedHash[CRYPTO_SHA256_DIGEST_SIZE]; /* Hash from the accepted manifest. */
    uint32_t expectedLength; /* Image length from the accepted manifest. */
    uint32_t received; /* Bytes fed since SecBoot_Start. */
    uint8_t streaming; /* 1 while an image is being hashed. */
    uint32_t rejected; /* Images rejected since SecBoot_Init. */
} SecBoot_Type;

#endif /* SECBOOT_TYPES_H */
