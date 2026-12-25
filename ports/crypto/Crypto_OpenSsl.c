/**
 * @file Crypto_OpenSsl.c
 * @module Crypto_OpenSsl
 * @brief Host engine of the cryptographic service bound to OpenSSL.
 * @description
 *   Reference engine for development and tests on a host with OpenSSL
 *   3. It provides every algorithm of the engine interface. OpenSSL
 *   allocates its own contexts; the project port binds the chip security
 *   module instead and allocates nothing.
 * @srs SRS_Crypto_00010
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: heap use by OpenSSL.
 */

#include "Crypto_OpenSsl.h"

#include <openssl/evp.h>
#include <openssl/hmac.h>
#include <openssl/rand.h>

#include <string.h>

/** Longest output buffer handed to OpenSSL in one call. */
#define CRYPTO_OPENSSL_TAG_SIZE 16U

/* ----------------------------------------------------------------------- */
/* AES-CBC                                                                 */
/* ----------------------------------------------------------------------- */

/**
 * @brief Runs AES-128-CBC through the EVP interface.
 * @param context Workspace, unused: OpenSSL allocates its own.
 * @param key 16-byte key.
 * @param iv 16-byte initial vector.
 * @param input Whole blocks.
 * @param length Bytes.
 * @param output Same length.
 * @param encrypt 1 to encrypt, 0 to decrypt.
 * @return CORE_E_OK, CORE_E_NOT_SUPPORTED when the cipher is missing,
 *         CORE_E_COMMUNICATION_ERROR when OpenSSL fails.
 */
static Core_ErrorType Crypto_OpenSslAesCbc(void * context, const uint8_t key[CRYPTO_AES_KEY_LENGTH],
                                           const uint8_t iv[CRYPTO_AES_BLOCK_SIZE], const uint8_t * input,
                                           uint32_t length, uint8_t * output, uint8_t encrypt)
{
    EVP_CIPHER_CTX * ctx = EVP_CIPHER_CTX_new();
    Core_ErrorType result = CORE_E_COMMUNICATION_ERROR;
    int written = 0;
    int final = 0;

    (void)context;
    if (ctx == NULL)
    {
        result = CORE_E_RESOURCE_UNAVAILABLE;
    }
    else if (EVP_CipherInit_ex(ctx, EVP_aes_128_cbc(), NULL, key, iv, (encrypt != 0U) ? 1 : 0) == 1)
    {
        /* Padding is left to the caller: the input is whole blocks. */
        if ((EVP_CIPHER_CTX_set_padding(ctx, 0) == 1)
            && (EVP_CipherUpdate(ctx, output, &written, input, (int)length) == 1)
            && (EVP_CipherFinal_ex(ctx, output + written, &final) == 1))
        {
            result = CORE_E_OK;
        }
    }
    (void)EVP_CIPHER_CTX_free(ctx);
    return result;
}

/* ----------------------------------------------------------------------- */
/* AES-CMAC                                                                */
/* ----------------------------------------------------------------------- */

/**
 * @brief Runs AES-CMAC through the MAC interface.
 * @param key 16-byte key.
 * @param input Any length.
 * @param length Bytes.
 * @param mac Resulting 16-byte tag.
 * @return CORE_E_OK or CORE_E_COMMUNICATION_ERROR.
 */
static Core_ErrorType Crypto_OpenSslAesCmac(const uint8_t key[CRYPTO_AES_KEY_LENGTH], const uint8_t * input,
                                           uint32_t length, uint8_t mac[CRYPTO_AES_BLOCK_SIZE])
{
    EVP_MAC * cipher = EVP_MAC_fetch(NULL, "CMAC", NULL);
    EVP_MAC_CTX * ctx = (cipher != NULL) ? EVP_MAC_CTX_new(cipher) : NULL;
    Core_ErrorType result = CORE_E_COMMUNICATION_ERROR;
    size_t written = 0U;
    char algorithm[] = "AES-128-CBC";
    OSSL_PARAM parameters[2];

    parameters[0] = OSSL_PARAM_construct_utf8_string("cipher", algorithm, 0U);
    parameters[1] = OSSL_PARAM_construct_end();
    if (ctx == NULL)
    {
        result = CORE_E_RESOURCE_UNAVAILABLE;
    }
    else if (EVP_MAC_init(ctx, key, CRYPTO_AES_KEY_LENGTH, parameters) == 1)
    {
        result = CORE_E_OK;
        if (length != 0U)
        {
            result = (EVP_MAC_update(ctx, input, length) == 1) ? CORE_E_OK : CORE_E_COMMUNICATION_ERROR;
        }
        if ((result == CORE_E_OK) && (EVP_MAC_final(ctx, mac, &written, CRYPTO_AES_BLOCK_SIZE) == 1)
            && (written == CRYPTO_AES_BLOCK_SIZE))
        {
            result = CORE_E_OK;
        }
        else
        {
            result = CORE_E_COMMUNICATION_ERROR;
        }
    }
    (void)EVP_MAC_CTX_free(ctx);
    (void)EVP_MAC_free(cipher);
    return result;
}

/* ----------------------------------------------------------------------- */
/* AES-GCM                                                                 */
/* ----------------------------------------------------------------------- */

/**
 * @brief Runs AES-128-GCM through the EVP interface.
 * @param key 16-byte key.
 * @param iv Initial vector.
 * @param ivLength Bytes.
 * @param aad Additional authenticated data.
 * @param aadLength Bytes.
 * @param input Any length.
 * @param length Bytes.
 * @param output Same length.
 * @param tag Tag written or checked.
 * @param encrypt 1 to encrypt, 0 to decrypt.
 * @return CORE_E_OK, CORE_E_STATE_VIOLATION when the tag does not match,
 *         CORE_E_COMMUNICATION_ERROR otherwise.
 */
static Core_ErrorType Crypto_OpenSslAesGcm(const uint8_t key[CRYPTO_AES_KEY_LENGTH], const uint8_t * iv,
                                           uint32_t ivLength, const uint8_t * aad, uint32_t aadLength,
                                           const uint8_t * input, uint32_t length, uint8_t * output,
                                           uint8_t tag[CRYPTO_AES_BLOCK_SIZE], uint8_t encrypt)
{
    EVP_CIPHER_CTX * ctx = EVP_CIPHER_CTX_new();
    Core_ErrorType result = CORE_E_COMMUNICATION_ERROR;
    int written = 0;

    if (ctx == NULL)
    {
        result = CORE_E_RESOURCE_UNAVAILABLE;
    }
    else if ((EVP_CipherInit_ex(ctx, EVP_aes_128_gcm(), NULL, NULL, NULL, (encrypt != 0U) ? 1 : 0) == 1)
             && (EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_GCM_SET_IVLEN, (int)ivLength, NULL) == 1)
             && (EVP_CipherInit_ex(ctx, NULL, NULL, key, iv, (encrypt != 0U) ? 1 : 0) == 1))
    {
        result = CORE_E_OK;
        if ((aadLength != 0U) && (EVP_CipherUpdate(ctx, NULL, &written, aad, (int)aadLength) != 1))
        {
            result = CORE_E_COMMUNICATION_ERROR;
        }
        if ((result == CORE_E_OK) && (length != 0U)
            && (EVP_CipherUpdate(ctx, output, &written, input, (int)length) != 1))
        {
            result = CORE_E_COMMUNICATION_ERROR;
        }
        if (result == CORE_E_OK)
        {
            if (encrypt != 0U)
            {
                if ((EVP_CipherFinal_ex(ctx, output + written, &written) != 1)
                    || (EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_GCM_GET_TAG, CRYPTO_OPENSSL_TAG_SIZE, tag) != 1))
                {
                    result = CORE_E_COMMUNICATION_ERROR;
                }
            }
            else
            {
                if (EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_GCM_SET_TAG, CRYPTO_OPENSSL_TAG_SIZE, tag) != 1)
                {
                    result = CORE_E_COMMUNICATION_ERROR;
                }
                else if (EVP_CipherFinal_ex(ctx, output + written, &written) != 1)
                {
                    result = CORE_E_STATE_VIOLATION;
                }
            }
        }
    }
    (void)EVP_CIPHER_CTX_free(ctx);
    return result;
}

/* ----------------------------------------------------------------------- */
/* SHA-256 and HMAC                                                        */
/* ----------------------------------------------------------------------- */

/** Wrapper that lets the service hand out an EVP context in its workspace. */
typedef struct
{
    EVP_MD_CTX * ctx; /* Allocated by OpenSSL on start, freed on finish. */
} Crypto_OpenSslHashType;

/**
 * @brief Starts a SHA-256.
 * @param context Workspace of the service.
 * @return CORE_E_OK or CORE_E_RESOURCE_UNAVAILABLE.
 */
static Core_ErrorType Crypto_OpenSslSha256Init(void * context)
{
    Crypto_OpenSslHashType * hash = (Crypto_OpenSslHashType *)context;

    hash->ctx = EVP_MD_CTX_new();
    if ((hash->ctx == NULL) || (EVP_DigestInit_ex(hash->ctx, EVP_sha256(), NULL) != 1))
    {
        (void)EVP_MD_CTX_free(hash->ctx);
        hash->ctx = NULL;
        return CORE_E_RESOURCE_UNAVAILABLE;
    }
    return CORE_E_OK;
}

/**
 * @brief Feeds data into a SHA-256.
 * @param context Workspace of the service.
 * @param input Any length.
 * @param length Bytes.
 * @return CORE_E_OK or CORE_E_COMMUNICATION_ERROR.
 */
static Core_ErrorType Crypto_OpenSslSha256Update(void * context, const uint8_t * input, uint32_t length)
{
    Crypto_OpenSslHashType * hash = (Crypto_OpenSslHashType *)context;

    return ((hash->ctx != NULL) && (EVP_DigestUpdate(hash->ctx, input, length) == 1)) ? CORE_E_OK
                                                                                      : CORE_E_COMMUNICATION_ERROR;
}

/**
 * @brief Finishes a SHA-256 and frees the OpenSSL context.
 * @param context Workspace of the service.
 * @param digest 32-byte result.
 * @return CORE_E_OK or CORE_E_COMMUNICATION_ERROR.
 */
static Core_ErrorType Crypto_OpenSslSha256Finish(void * context, uint8_t digest[CRYPTO_SHA256_DIGEST_SIZE])
{
    Crypto_OpenSslHashType * hash = (Crypto_OpenSslHashType *)context;
    unsigned int size = CRYPTO_SHA256_DIGEST_SIZE;
    const Core_ErrorType result = ((hash->ctx != NULL) && (EVP_DigestFinal_ex(hash->ctx, digest, &size) == 1)
                                   && (size == CRYPTO_SHA256_DIGEST_SIZE))
                                      ? CORE_E_OK
                                      : CORE_E_COMMUNICATION_ERROR;

    (void)EVP_MD_CTX_free(hash->ctx);
    hash->ctx = NULL;
    return result;
}

/**
 * @brief Runs HMAC-SHA-256.
 * @param key Any length.
 * @param keyLength Bytes.
 * @param input Any length.
 * @param length Bytes.
 * @param mac 32-byte result.
 * @return CORE_E_OK or CORE_E_COMMUNICATION_ERROR.
 */
static Core_ErrorType Crypto_OpenSslHmacSha256(const uint8_t * key, uint32_t keyLength, const uint8_t * input,
                                               uint32_t length, uint8_t mac[CRYPTO_SHA256_DIGEST_SIZE])
{
    unsigned int size = CRYPTO_SHA256_DIGEST_SIZE;

    return ((HMAC(EVP_sha256(), key, (int)keyLength, input, length, mac, &size) != NULL)
            && (size == CRYPTO_SHA256_DIGEST_SIZE))
               ? CORE_E_OK
               : CORE_E_COMMUNICATION_ERROR;
}

/**
 * @brief Fills a buffer with random bytes.
 * @param output Buffer.
 * @param length Bytes.
 * @return CORE_E_OK or CORE_E_COMMUNICATION_ERROR.
 */
static Core_ErrorType Crypto_OpenSslRandom(uint8_t * output, uint32_t length)
{
    return (RAND_bytes(output, (int)length) == 1) ? CORE_E_OK : CORE_E_COMMUNICATION_ERROR;
}

/* ----------------------------------------------------------------------- */
/* Engine table                                                            */
/* ----------------------------------------------------------------------- */

static const Crypto_EngineType Crypto_OpenSslEngineTable = {
    0U, /* OpenSSL allocates its own CBC workspace. */
    sizeof(Crypto_OpenSslHashType),
    Crypto_OpenSslAesCbc,
    Crypto_OpenSslAesCmac,
    Crypto_OpenSslAesGcm,
    Crypto_OpenSslSha256Init,
    Crypto_OpenSslSha256Update,
    Crypto_OpenSslSha256Finish,
    Crypto_OpenSslHmacSha256,
    Crypto_OpenSslRandom
};

const Crypto_EngineType * Crypto_OpenSslEngine(void)
{
    return &Crypto_OpenSslEngineTable;
}
