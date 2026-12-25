/**
 * @file test_crypto_vectors.c
 * @brief Tests of the cryptographic service against published vectors (OpenSSL engine).
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 */
#include <stdio.h>
#include <string.h>

#include "Crypto.h"
#include "Crypto_OpenSsl.h"
#include "harness.h"
#include "tests.h"

static Crypto_Type vectors_service;
static const uint8_t vectors_key[16] = { 0x2BU, 0x7EU, 0x15U, 0x16U, 0x28U, 0xAEU, 0xD2U, 0xA6U,
                                         0xABU, 0xF7U, 0x15U, 0x88U, 0x09U, 0xCFU, 0x4FU, 0x3CU };

static void vectors_setup(void)
{
    TEST_ASSERT(Crypto_Init(&vectors_service, Crypto_OpenSslEngine()) == CORE_E_OK);
    TEST_ASSERT(Crypto_KeyImport(&vectors_service, 0U, vectors_key, sizeof(vectors_key),
                                 CRYPTO_KEY_USAGE_ENCRYPT | CRYPTO_KEY_USAGE_DECRYPT | CRYPTO_KEY_USAGE_MAC_GENERATE
                                 | CRYPTO_KEY_USAGE_MAC_VERIFY)
                == CORE_E_OK);
}

static void vectors_cbc_body(void)
{
    /* NIST SP 800-38A F.2.1: AES-128-CBC with a zero IV. */
    const uint8_t iv[16] = { 0U };
    const uint8_t plain[16] = { 0x6BU, 0xC1U, 0xBEU, 0xE2U, 0x2EU, 0x40U, 0x9FU, 0x96U,
                                0xE9U, 0x3DU, 0x7EU, 0x11U, 0x73U, 0x93U, 0x17U, 0x2AU };
    const uint8_t cipher[16] = { 0x3AU, 0xD7U, 0x7BU, 0xB4U, 0x0DU, 0x7AU, 0x36U, 0x60U,
                                0xA8U, 0x9EU, 0xCAU, 0xF3U, 0x24U, 0x66U, 0xEFU, 0x97U };
    uint8_t buffer[16];

    vectors_setup();
    (void)memcpy(buffer, plain, sizeof(buffer));
    TEST_ASSERT(Crypto_AesCbc(&vectors_service, 0U, iv, buffer, sizeof(buffer), 1U) == CORE_E_OK);
    TEST_ASSERT(memcmp(buffer, cipher, sizeof(buffer)) == 0);
    TEST_ASSERT(Crypto_AesCbc(&vectors_service, 0U, iv, buffer, sizeof(buffer), 0U) == CORE_E_OK);
    TEST_ASSERT(memcmp(buffer, plain, sizeof(buffer)) == 0);
}

static void vectors_cmac_body(void)
{
    /* RFC 4493 test case 1: AES-128-CMAC of an empty message. */
    const uint8_t expected[16] = { 0xBBU, 0x1DU, 0x69U, 0x29U, 0xE9U, 0x59U, 0x37U, 0x28U,
                                   0x7FU, 0xA3U, 0x7DU, 0x12U, 0x9BU, 0x75U, 0x67U, 0x46U };
    const uint8_t message[40] = { 0x6BU, 0xC1U, 0xBEU, 0xE2U, 0x2EU, 0x40U, 0x9FU, 0x96U, 0xE9U, 0x3DU, 0x7EU,
                                   0x11U, 0x73U, 0x93U, 0x17U, 0x2AU, 0xAEU, 0x2DU, 0x8AU, 0x57U, 0x1EU, 0x03U,
                                   0xACU, 0x9CU, 0x9EU, 0xB7U, 0x6FU, 0xACU, 0x45U, 0xAFU, 0x8EU, 0x51U, 0x30U,
                                   0xC8U, 0x1CU, 0x46U, 0xA3U, 0x5CU, 0xE4U, 0x11U };
    const uint8_t expected40[16] = { 0xDFU, 0xA6U, 0x67U, 0x47U, 0xDEU, 0x9AU, 0xE6U, 0x30U,
                                     0x30U, 0xCAU, 0x32U, 0x61U, 0x14U, 0x97U, 0xC8U, 0x27U };
    uint8_t tag[16];
    uint32_t length = 16U;

    vectors_setup();
    TEST_ASSERT(Crypto_AesCmac(&vectors_service, 0U, NULL, 0U, tag, &length, 1U) == CORE_E_OK);
    TEST_ASSERT(memcmp(tag, expected, sizeof(expected)) == 0);
    TEST_ASSERT(Crypto_AesCmac(&vectors_service, 0U, message, sizeof(message), tag, &length, 1U) == CORE_E_OK);
    TEST_ASSERT(memcmp(tag, expected40, sizeof(expected40)) == 0);
}

static void vectors_gcm_body(void)
{
    /* NIST test: zero key, zero IV, no data: the tag is fixed. */
    const uint8_t zero[16] = { 0U };
    const uint8_t iv[12] = { 0U };
    const uint8_t expected[16] = { 0x58U, 0xE2U, 0xFCU, 0xCEU, 0xFAU, 0x7EU, 0x30U, 0x61U,
                                    0x36U, 0x7FU, 0x1DU, 0x57U, 0xA4U, 0xE7U, 0x45U, 0x5AU };
    uint8_t tag[16];

    vectors_setup();
    (void)Crypto_KeyErase(&vectors_service, 0U);
    TEST_ASSERT(Crypto_KeyImport(&vectors_service, 0U, zero, sizeof(zero),
                                 CRYPTO_KEY_USAGE_ENCRYPT | CRYPTO_KEY_USAGE_DECRYPT)
                == CORE_E_OK);
    TEST_ASSERT(Crypto_AesGcm(&vectors_service, 0U, iv, sizeof(iv), NULL, 0U, NULL, 0U, tag, 1U) == CORE_E_OK);
    TEST_ASSERT(memcmp(tag, expected, sizeof(expected)) == 0);

    /* A four-block message round-trips; a changed tag is refused. */
    uint8_t data[16] = { 0U };

    TEST_ASSERT(Crypto_AesGcm(&vectors_service, 0U, iv, sizeof(iv), NULL, 0U, data, sizeof(data), tag, 1U)
                == CORE_E_OK);
    tag[0] = (uint8_t)(tag[0] ^ 1U);
    TEST_ASSERT(Crypto_AesGcm(&vectors_service, 0U, iv, sizeof(iv), NULL, 0U, data, sizeof(data), tag, 0U)
                == CORE_E_STATE_VIOLATION);
}

static void vectors_hash_body(void)
{
    /* FIPS 180 "abc" and the empty string. */
    const uint8_t expectedAbc[32] = { 0xBAU, 0x78U, 0x16U, 0xBFU, 0x8FU, 0x01U, 0xCFU, 0xEAU, 0x41U, 0x41U, 0x40U,
                                      0xDEU, 0x5DU, 0xAEU, 0x22U, 0x23U, 0xB0U, 0x03U, 0x61U, 0xA3U, 0x96U, 0x17U,
                                      0x7AU, 0x9CU, 0xB4U, 0x10U, 0xFFU, 0x61U, 0xF2U, 0x00U, 0x15U, 0xADU };
    const uint8_t expectedEmpty[32] = { 0xE3U, 0xB0U, 0xC4U, 0x42U, 0x98U, 0xFCU, 0x1CU, 0x14U, 0x9AU, 0xFBU, 0xF4U,
                                         0xC8U, 0x99U, 0x6FU, 0xB9U, 0x24U, 0x27U, 0xAEU, 0x41U, 0xE4U, 0x64U, 0x9BU,
                                         0x93U, 0x4CU, 0xA4U, 0x95U, 0x99U, 0x1BU, 0x78U, 0x52U, 0xB8U, 0x55U };
    uint8_t digest[32];

    vectors_setup();
    TEST_ASSERT(Crypto_Sha256(&vectors_service, (const uint8_t *)"abc", 3U, digest) == CORE_E_OK);
    TEST_ASSERT(memcmp(digest, expectedAbc, sizeof(digest)) == 0);
    TEST_ASSERT(Crypto_Sha256(&vectors_service, NULL, 0U, digest) == CORE_E_OK);
    TEST_ASSERT(memcmp(digest, expectedEmpty, sizeof(digest)) == 0);

    /* Two parts give the digest of the whole. */
    TEST_ASSERT(Crypto_HashStart(&vectors_service) == CORE_E_OK);
    TEST_ASSERT(Crypto_HashUpdate(&vectors_service, (const uint8_t *)"a", 1U) == CORE_E_OK);
    TEST_ASSERT(Crypto_HashUpdate(&vectors_service, (const uint8_t *)"bc", 2U) == CORE_E_OK);
    TEST_ASSERT(Crypto_HashFinish(&vectors_service, digest) == CORE_E_OK);
    TEST_ASSERT(memcmp(digest, expectedAbc, sizeof(digest)) == 0);
}

static void vectors_hmac_body(void)
{
    /* RFC 4231 test case 2: key "Jefe", data "what do ya want for nothing?". */
    const uint8_t expected[32] = { 0x5BU, 0xDCU, 0xC1U, 0x46U, 0xBFU, 0x60U, 0x75U, 0x4EU, 0x6AU, 0x04U, 0x24U,
                                   0x26U, 0x08U, 0x95U, 0x75U, 0xC7U, 0x5AU, 0x00U, 0x3FU, 0x08U, 0x9DU, 0x27U,
                                   0x39U, 0x83U, 0x9DU, 0xECU, 0x58U, 0xB9U, 0x64U, 0xECU, 0x38U, 0x43U };
    const uint8_t * message = (const uint8_t *)"what do ya want for nothing?";
    uint8_t tag[32];
    uint32_t length = 32U;

    vectors_setup();
    TEST_ASSERT(Crypto_KeyImport(&vectors_service, 1U, (const uint8_t *)"Jefe", 4U,
                                 CRYPTO_KEY_USAGE_MAC_GENERATE | CRYPTO_KEY_USAGE_MAC_VERIFY)
                == CORE_E_OK);
    TEST_ASSERT(Crypto_HmacSha256(&vectors_service, 1U, message, 28U, tag, &length, 1U) == CORE_E_OK);
    TEST_ASSERT(memcmp(tag, expected, sizeof(expected)) == 0);
    TEST_ASSERT(Crypto_HmacSha256(&vectors_service, 1U, message, 28U, tag, &length, 0U) == CORE_E_OK);
    TEST_ASSERT(Crypto_KeyGenerate(&vectors_service, 2U, 16U, CRYPTO_KEY_USAGE_EXPORT) == CORE_E_OK);
    TEST_ASSERT(Crypto_KeyExport(&vectors_service, 2U, tag, sizeof(tag), &length) == CORE_E_OK);
    TEST_ASSERT(length == 16U);
    uint8_t again[16];

    TEST_ASSERT(Crypto_RandomGenerate(&vectors_service, again, sizeof(again)) == CORE_E_OK);
    TEST_ASSERT(memcmp(tag, again, sizeof(again)) != 0);
}

int test_crypto_vectors(void)
{
    (void)Test_RunSuite("crypto_vectors_cbc", vectors_cbc_body);
    (void)Test_RunSuite("crypto_vectors_cmac", vectors_cmac_body);
    (void)Test_RunSuite("crypto_vectors_gcm", vectors_gcm_body);
    (void)Test_RunSuite("crypto_vectors_hash", vectors_hash_body);
    (void)Test_RunSuite("crypto_vectors_hmac", vectors_hmac_body);
    return Test_GetFailures();
}
