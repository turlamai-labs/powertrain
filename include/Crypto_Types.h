/**
 * @file Crypto_Types.h
 * @module Crypto
 * @brief Types of the cryptographic service: algorithms, key flags, key slots.
 * @description
 *   The service works on key slots, not on raw key material: every
 *   operation names a slot and the service checks the length and the
 *   permitted uses of the key before the engine runs. The engine is a
 *   table of function pointers bound once at initialization; the
 *   algorithms come from the engine, the service does not implement any.
 *   Nothing is allocated at run time.
 * @srs SRS_Crypto_00001
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */
#ifndef CRYPTO_TYPES_H
#define CRYPTO_TYPES_H

#include <stdint.h>

#include "Core_Error.h"
#include "Crypto_Cfg.h"

/* ----------------------------------------------------------------------- */
/* Constants                                                               */
/* ----------------------------------------------------------------------- */

#define CRYPTO_AES_BLOCK_SIZE 16U /* Bytes of one AES block, also the CMAC and GCM tag size. */
#define CRYPTO_SHA256_DIGEST_SIZE 32U /* Bytes of a SHA-256 digest. */
#define CRYPTO_AES_KEY_LENGTH 16U /* Bytes of an AES-128 key. */
#define CRYPTO_GCM_IV_MAX_SIZE 16U /* Longest IV accepted for GCM. */

/* ----------------------------------------------------------------------- */
/* Algorithms                                                              */
/* ----------------------------------------------------------------------- */

/** Algorithms the engine may provide. */
typedef enum
{
    CRYPTO_ALG_AES_128_CBC = 0, /* AES-128 in CBC mode, padding is left to the caller. */
    CRYPTO_ALG_AES_128_CMAC = 1, /* AES-CMAC, tag truncated to the requested length. */
    CRYPTO_ALG_AES_128_GCM = 2, /* AES-128 in GCM mode: encryption plus authentication. */
    CRYPTO_ALG_SHA2_256 = 3, /* SHA-256, public hash without a key. */
    CRYPTO_ALG_HMAC_SHA2_256 = 4 /* HMAC over SHA-256 with any key length. */
} Crypto_AlgorithmType;

/* ----------------------------------------------------------------------- */
/* Keys                                                                    */
/* ----------------------------------------------------------------------- */

/** Bits of the permitted uses of a key; several may be set at once. */
#define CRYPTO_KEY_USAGE_ENCRYPT 0x01U /* Symmetric encryption, GCM included. */
#define CRYPTO_KEY_USAGE_DECRYPT 0x02U /* Symmetric decryption, GCM included. */
#define CRYPTO_KEY_USAGE_MAC_GENERATE 0x04U /* CMAC and HMAC generation. */
#define CRYPTO_KEY_USAGE_MAC_VERIFY 0x08U /* CMAC and HMAC verification. */
#define CRYPTO_KEY_USAGE_EXPORT 0x10U /* The key may leave the service. */
#define CRYPTO_KEY_USAGE_DERIVE 0x20U /* The key may be used as a master key. */

/** Origin of the key material in a slot. */
typedef enum
{
    CRYPTO_KEY_ORIGIN_NONE = 0, /* The slot is empty. */
    CRYPTO_KEY_ORIGIN_IMPORTED = 1, /* Imported by the application. */
    CRYPTO_KEY_ORIGIN_GENERATED = 2 /* Generated inside the service. */
} Crypto_KeyOriginType;

/** One key slot. The application reads it with Crypto_KeyInfo only. */
typedef struct
{
    uint8_t used; /* 1 when the slot holds a key. */
    uint8_t origin; /* Crypto_KeyOriginType */
    uint8_t usage; /* Crypto_KeyUsageType bits. */
    uint16_t generation; /* Incremented on every change, starts at 1. */
    uint32_t length; /* Key length in bytes. */
    uint8_t key[CRYPTO_KEY_LENGTH_MAX]; /* Key material. */
} Crypto_KeySlotType;

/** Public description of a key slot, without the key material. */
typedef struct
{
    uint8_t used; /* 1 when the slot holds a key. */
    uint8_t origin; /* Crypto_KeyOriginType */
    uint8_t usage; /* Permitted uses. */
    uint16_t generation; /* Change counter. */
    uint32_t length; /* Key length in bytes. */
} Crypto_KeyInfoType;

/* ----------------------------------------------------------------------- */
/* Engine                                                                  */
/* ----------------------------------------------------------------------- */

/**
 * @brief Runs AES-128 in CBC mode over whole blocks.
 * @param context Workspace of aesContextSize bytes.
 * @param key 16-byte key.
 * @param iv 16-byte initial vector.
 * @param input Whole blocks.
 * @param length Bytes, a multiple of 16.
 * @param output Same length as the input; may alias it.
 * @param encrypt 1 to encrypt, 0 to decrypt.
 * @return CORE_E_OK or CORE_E_INVALID_ARG for a length that is not whole blocks.
 */
typedef Core_ErrorType (*Crypto_AesCbcType)(void * context, const uint8_t key[CRYPTO_AES_KEY_LENGTH],
                                            const uint8_t iv[CRYPTO_AES_BLOCK_SIZE], const uint8_t * input,
                                            uint32_t length, uint8_t * output, uint8_t encrypt);

/**
 * @brief Runs AES-CMAC over the data.
 * @param key 16-byte key.
 * @param input Any length.
 * @param length Bytes.
 * @param mac Resulting 16-byte tag.
 * @return CORE_E_OK or CORE_E_INVALID_ARG.
 */
typedef Core_ErrorType (*Crypto_AesCmacType)(const uint8_t key[CRYPTO_AES_KEY_LENGTH], const uint8_t * input,
                                             uint32_t length, uint8_t mac[CRYPTO_AES_BLOCK_SIZE]);

/**
 * @brief Runs AES-128 in GCM mode.
 * @param key 16-byte key.
 * @param iv Initial vector, 1 to 16 bytes.
 * @param ivLength Bytes.
 * @param aad Additional authenticated data, may be NULL.
 * @param aadLength Bytes.
 * @param input Any length.
 * @param length Bytes.
 * @param output Same length; may alias the input. May be NULL when length is 0.
 * @param tag 16-byte tag produced when encrypt is 1, checked when it is 0.
 * @param encrypt 1 to encrypt, 0 to decrypt and check the tag.
 * @return CORE_E_OK, CORE_E_INVALID_ARG, CORE_E_STATE_VIOLATION when the tag does not match.
 */
typedef Core_ErrorType (*Crypto_AesGcmType)(const uint8_t key[CRYPTO_AES_KEY_LENGTH], const uint8_t * iv,
                                            uint32_t ivLength, const uint8_t * aad, uint32_t aadLength,
                                            const uint8_t * input, uint32_t length, uint8_t * output,
                                            uint8_t tag[CRYPTO_AES_BLOCK_SIZE], uint8_t encrypt);

/** @brief Initializes a SHA-256 context. @param context Workspace of hashContextSize bytes. */
typedef Core_ErrorType (*Crypto_Sha256InitType)(void * context);

/**
 * @brief Feeds data into a SHA-256 context.
 * @param context Workspace.
 * @param input Any length.
 * @param length Bytes.
 */
typedef Core_ErrorType (*Crypto_Sha256UpdateType)(void * context, const uint8_t * input, uint32_t length);

/** @brief Finishes a SHA-256 context. @param context Workspace. @param digest 32-byte result. */
typedef Core_ErrorType (*Crypto_Sha256FinishType)(void * context, uint8_t digest[CRYPTO_SHA256_DIGEST_SIZE]);

/**
 * @brief Runs HMAC-SHA-256.
 * @param key Any length.
 * @param keyLength Bytes.
 * @param input Any length.
 * @param length Bytes.
 * @param mac 32-byte result.
 */
typedef Core_ErrorType (*Crypto_HmacSha256Type)(const uint8_t * key, uint32_t keyLength, const uint8_t * input,
                                                uint32_t length, uint8_t mac[CRYPTO_SHA256_DIGEST_SIZE]);

/** @brief Fills the buffer with random bytes. @param output Buffer. @param length Bytes. */
typedef Core_ErrorType (*Crypto_RandomType)(uint8_t * output, uint32_t length);

/** Engine of the project port. Functions that are NULL are not available. */
typedef struct
{
    uint32_t aesContextSize; /* Bytes of CBC workspace. */
    uint32_t hashContextSize; /* Bytes of SHA-256 workspace. */
    Crypto_AesCbcType aesCbc; /* AES-128-CBC. */
    Crypto_AesCmacType aesCmac; /* AES-128-CMAC. */
    Crypto_AesGcmType aesGcm; /* AES-128-GCM. */
    Crypto_Sha256InitType sha256Init; /* SHA-256 start. */
    Crypto_Sha256UpdateType sha256Update; /* SHA-256 data. */
    Crypto_Sha256FinishType sha256Finish; /* SHA-256 end. */
    Crypto_HmacSha256Type hmacSha256; /* HMAC-SHA-256. */
    Crypto_RandomType random; /* Random bytes. */
} Crypto_EngineType;

#endif /* CRYPTO_TYPES_H */
