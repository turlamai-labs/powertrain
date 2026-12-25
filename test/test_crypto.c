/**
 * @file test_crypto.c
 * @brief Tests of the cryptographic service with a deterministic stub engine.
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 */
#include <stdio.h>
#include <string.h>

#include "Crypto.h"
#include "harness.h"
#include "tests.h"

/* ----------------------------------------------------------------------- */
/* Stub engine                                                             */
/* ----------------------------------------------------------------------- */

typedef struct
{
    uint32_t calls; /* Operations run so far. */
    uint32_t lastLength; /* Length handed to the last operation. */
    uint8_t hashRunning; /* 1 between init and finish. */
    uint8_t hashAccumulator; /* XOR of every byte fed into the hash. */
} Crypto_TestEngineType;

static Crypto_TestEngineType crypto_testEngine;

static Core_ErrorType crypto_testCbc(void * context, const uint8_t key[16], const uint8_t iv[16],
                                     const uint8_t * input, uint32_t length, uint8_t * output, uint8_t encrypt)
{
    (void)context;
    (void)iv;
    crypto_testEngine.calls++;
    crypto_testEngine.lastLength = length;
    for (uint32_t index = 0U; index < length; index++)
    {
        output[index] = (uint8_t)(input[index] ^ key[index % 16U] ^ encrypt);
    }
    return CORE_E_OK;
}

static Core_ErrorType crypto_testCmac(const uint8_t key[16], const uint8_t * input, uint32_t length,
                                      uint8_t mac[16])
{
    crypto_testEngine.calls++;
    crypto_testEngine.lastLength = length;
    for (uint32_t index = 0U; index < 16U; index++)
    {
        mac[index] = (uint8_t)(key[index] ^ (length & 0xFFU));
    }
    (void)input;
    return CORE_E_OK;
}

static Core_ErrorType crypto_testGcm(const uint8_t key[16], const uint8_t * iv, uint32_t ivLength,
                                     const uint8_t * aad, uint32_t aadLength, const uint8_t * input,
                                     uint32_t length, uint8_t * output, uint8_t tag[16], uint8_t encrypt)
{
    crypto_testEngine.calls++;
    crypto_testEngine.lastLength = length;
    for (uint32_t index = 0U; index < length; index++)
    {
        output[index] = (uint8_t)(input[index] ^ key[0U]);
    }
    for (uint32_t index = 0U; index < 16U; index++)
    {
        tag[index] = (uint8_t)(key[index] ^ ((encrypt != 0U) ? 0xA5U : 0x5AU));
    }
    (void)iv;
    (void)ivLength;
    (void)aad;
    (void)aadLength;
    return CORE_E_OK;
}

static Core_ErrorType crypto_testShaInit(void * context)
{
    Crypto_TestEngineType * engine = (Crypto_TestEngineType *)context;

    engine->hashRunning = 1U;
    engine->hashAccumulator = 0U;
    return CORE_E_OK;
}

static Core_ErrorType crypto_testShaUpdate(void * context, const uint8_t * input, uint32_t length)
{
    Crypto_TestEngineType * engine = (Crypto_TestEngineType *)context;

    for (uint32_t index = 0U; index < length; index++)
    {
        engine->hashAccumulator = (uint8_t)(engine->hashAccumulator ^ input[index]);
    }
    return CORE_E_OK;
}

static Core_ErrorType crypto_testShaFinish(void * context, uint8_t digest[32])
{
    Crypto_TestEngineType * engine = (Crypto_TestEngineType *)context;

    engine->hashRunning = 0U;
    (void)memset(digest, engine->hashAccumulator, 32U);
    return CORE_E_OK;
}

static Core_ErrorType crypto_testHmac(const uint8_t * key, uint32_t keyLength, const uint8_t * input,
                                      uint32_t length, uint8_t mac[32])
{
    uint8_t value = 0U;

    crypto_testEngine.calls++;
    crypto_testEngine.lastLength = length;
    for (uint32_t index = 0U; index < keyLength; index++)
    {
        value = (uint8_t)(value ^ key[index]);
    }
    for (uint32_t index = 0U; index < length; index++)
    {
        value = (uint8_t)(value ^ input[index]);
    }
    (void)memset(mac, value, 32U);
    return CORE_E_OK;
}

static Core_ErrorType crypto_testRandom(uint8_t * output, uint32_t length)
{
    crypto_testEngine.calls++;
    crypto_testEngine.lastLength = length;
    for (uint32_t index = 0U; index < length; index++)
    {
        output[index] = (uint8_t)(0xC0U ^ index);
    }
    return CORE_E_OK;
}

/* The stub keeps its own state in the service workspace. */
static Crypto_EngineType crypto_stub = { 0U, sizeof(Crypto_TestEngineType), crypto_testCbc, crypto_testCmac,
                                         crypto_testGcm,   crypto_testShaInit,         crypto_testShaUpdate,
                                         crypto_testShaFinish, crypto_testHmac,    crypto_testRandom };

static Crypto_Type crypto_testService;

/* ----------------------------------------------------------------------- */
/* Helpers                                                                 */
/* ----------------------------------------------------------------------- */

/* Returns the stub's state, which lives in the hash workspace of the service. */
static Crypto_TestEngineType * crypto_state(void)
{
    return (Crypto_TestEngineType *)crypto_testService.hashContext;
}

static void crypto_setup(void)
{
    (void)memset(&crypto_testEngine, 0, sizeof(crypto_testEngine));
    (void)memset(&crypto_testService, 0, sizeof(crypto_testService));
    TEST_ASSERT(Crypto_Init(&crypto_testService, &crypto_stub) == CORE_E_OK);
}

static void crypto_importAes(uint32_t keyId, uint8_t usage)
{
    const uint8_t key[16] = { 0U, 1U, 2U, 3U, 4U, 5U, 6U, 7U, 8U, 9U, 10U, 11U, 12U, 13U, 14U, 15U };

    TEST_ASSERT(Crypto_KeyImport(&crypto_testService, keyId, key, sizeof(key), usage) == CORE_E_OK);
}

/* ----------------------------------------------------------------------- */
/* Suites                                                                  */
/* ----------------------------------------------------------------------- */

static void crypto_init_body(void)
{
    TEST_ASSERT(Crypto_Init(NULL, &crypto_stub) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Crypto_Init(&crypto_testService, NULL) == CORE_E_INVALID_ARG);
    crypto_setup();
    TEST_ASSERT(Crypto_GetEngine(&crypto_testService) == &crypto_stub);
    TEST_ASSERT(Crypto_GetEngine(NULL) == NULL);
}

static void crypto_key_body(void)
{
    const uint8_t key[16] = { 0U, 1U, 2U, 3U, 4U, 5U, 6U, 7U, 8U, 9U, 10U, 11U, 12U, 13U, 14U, 15U };
    const uint8_t other[4] = { 9U, 9U, 9U, 9U };
    uint8_t exported[16];
    uint32_t length = 0U;
    Crypto_KeyInfoType info;

    /* Before Init every call is refused. */
    (void)memset(&crypto_testService, 0, sizeof(crypto_testService));
    TEST_ASSERT(Crypto_KeyImport(&crypto_testService, 0U, key, 16U, 1U) == CORE_E_NOT_INITIALIZED);
    crypto_setup();

    /* Import: limits and usage. */
    TEST_ASSERT(Crypto_KeyImport(&crypto_testService, 0U, NULL, 16U, 1U) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Crypto_KeyImport(&crypto_testService, 0U, key, 0U, 1U) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Crypto_KeyImport(&crypto_testService, 0U, key, CRYPTO_KEY_LENGTH_MAX + 1U, 1U)
                == CORE_E_INVALID_ARG);
    TEST_ASSERT(Crypto_KeyImport(&crypto_testService, 0U, key, 16U, 0U) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Crypto_KeyImport(&crypto_testService, CRYPTO_KEY_SLOT_MAX, key, 16U, 1U)
                == CORE_E_OUT_OF_RANGE);
    crypto_importAes(0U, CRYPTO_KEY_USAGE_ENCRYPT | CRYPTO_KEY_USAGE_EXPORT);
    TEST_ASSERT(Crypto_KeyImport(&crypto_testService, 0U, other, sizeof(other), 1U)
                == CORE_E_RESOURCE_UNAVAILABLE);
    TEST_ASSERT(Crypto_KeyInfo(&crypto_testService, 0U, &info) == CORE_E_OK);
    TEST_ASSERT(info.used == 1U);
    TEST_ASSERT(info.length == 16U);
    TEST_ASSERT(info.generation == 1U);
    TEST_ASSERT(info.origin == (uint8_t)CRYPTO_KEY_ORIGIN_IMPORTED);

    /* Copy needs the export flag and an empty target. */
    TEST_ASSERT(Crypto_KeyCopy(&crypto_testService, 0U, 1U, CRYPTO_KEY_USAGE_ENCRYPT) == CORE_E_OK);
    TEST_ASSERT(Crypto_KeyCopy(&crypto_testService, 1U, 2U, CRYPTO_KEY_USAGE_ENCRYPT) == CORE_E_NOT_ALLOWED);
    TEST_ASSERT(Crypto_KeyCopy(&crypto_testService, 0U, 0U, CRYPTO_KEY_USAGE_ENCRYPT)
                == CORE_E_RESOURCE_UNAVAILABLE);
    TEST_ASSERT(Crypto_KeyCopy(&crypto_testService, 7U, 2U, 1U) == CORE_E_OUT_OF_RANGE);
    TEST_ASSERT(Crypto_KeyInfo(&crypto_testService, 1U, &info) == CORE_E_OK);
    TEST_ASSERT(info.generation == 1U);

    /* Export needs the flag and a large enough buffer. */
    TEST_ASSERT(Crypto_KeyExport(&crypto_testService, 0U, exported, sizeof(exported), &length) == CORE_E_OK);
    TEST_ASSERT(length == 16U);
    TEST_ASSERT(memcmp(exported, key, 16U) == 0);
    TEST_ASSERT(Crypto_KeyExport(&crypto_testService, 0U, exported, 8U, &length) == CORE_E_OUT_OF_RANGE);
    TEST_ASSERT(Crypto_KeyExport(&crypto_testService, 1U, exported, sizeof(exported), &length)
                == CORE_E_NOT_ALLOWED);
    TEST_ASSERT(Crypto_KeyExport(&crypto_testService, 2U, exported, sizeof(exported), &length)
                == CORE_E_NOT_FOUND);

    /* Erase: the generation counter survives and the slot is reusable. */
    TEST_ASSERT(Crypto_KeyErase(&crypto_testService, 1U) == CORE_E_OK);
    TEST_ASSERT(Crypto_KeyInfo(&crypto_testService, 1U, &info) == CORE_E_OK);
    TEST_ASSERT(info.used == 0U);
    TEST_ASSERT(info.generation == 2U);
    TEST_ASSERT(Crypto_KeyErase(&crypto_testService, 1U) == CORE_E_NOT_FOUND);
    TEST_ASSERT(Crypto_KeyErase(&crypto_testService, 9U) == CORE_E_OUT_OF_RANGE);
    TEST_ASSERT(Crypto_KeyImport(&crypto_testService, 1U, other, sizeof(other), 1U) == CORE_E_OK);
    TEST_ASSERT(Crypto_KeyInfo(&crypto_testService, 1U, &info) == CORE_E_OK);
    TEST_ASSERT(info.length == 4U);
    TEST_ASSERT(info.generation == 3U);
    TEST_ASSERT(Crypto_KeyInfo(&crypto_testService, 9U, &info) == CORE_E_OUT_OF_RANGE);
    TEST_ASSERT(Crypto_KeyInfo(&crypto_testService, 0U, NULL) == CORE_E_INVALID_ARG);
}

static void crypto_generate_body(void)
{
    uint8_t key[4];
    uint32_t length = 0U;
    Crypto_KeyInfoType info;

    crypto_setup();
    TEST_ASSERT(Crypto_KeyGenerate(&crypto_testService, 0U, 4U, CRYPTO_KEY_USAGE_MAC_GENERATE) == CORE_E_OK);
    TEST_ASSERT(Crypto_KeyInfo(&crypto_testService, 0U, &info) == CORE_E_OK);
    TEST_ASSERT(info.origin == (uint8_t)CRYPTO_KEY_ORIGIN_GENERATED);
    TEST_ASSERT(info.length == 4U);
    TEST_ASSERT(Crypto_KeyExport(&crypto_testService, 0U, key, sizeof(key), &length)
                == CORE_E_NOT_ALLOWED);
    TEST_ASSERT(Crypto_KeyGenerate(&crypto_testService, 0U, 4U, 1U) == CORE_E_RESOURCE_UNAVAILABLE);
    TEST_ASSERT(Crypto_KeyGenerate(&crypto_testService, 1U, 0U, 1U) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Crypto_KeyGenerate(&crypto_testService, 1U, 4U, 0U) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Crypto_KeyGenerate(&crypto_testService, 9U, 4U, 1U) == CORE_E_OUT_OF_RANGE);

    /* Without a generator the operation is not supported and the slot stays empty. */
    crypto_stub.random = NULL;
    TEST_ASSERT(Crypto_KeyGenerate(&crypto_testService, 1U, 4U, 1U) == CORE_E_NOT_SUPPORTED);
    TEST_ASSERT(Crypto_KeyInfo(&crypto_testService, 1U, &info) == CORE_E_OK);
    TEST_ASSERT(info.used == 0U);
    TEST_ASSERT(Crypto_RandomGenerate(&crypto_testService, key, sizeof(key)) == CORE_E_NOT_SUPPORTED);
    crypto_stub.random = crypto_testRandom;

    TEST_ASSERT(Crypto_RandomGenerate(&crypto_testService, key, sizeof(key)) == CORE_E_OK);
    TEST_ASSERT(key[0] == 0xC0U);
    TEST_ASSERT(key[3] == 0xC3U);
    TEST_ASSERT(Crypto_RandomGenerate(&crypto_testService, NULL, 4U) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Crypto_RandomGenerate(&crypto_testService, key, 0U) == CORE_E_INVALID_ARG);
}

static void crypto_cbc_body(void)
{
    const uint8_t iv[16] = { 0U };
    uint8_t data[32];

    crypto_setup();
    (void)memset(data, 0x55U, sizeof(data));
    crypto_importAes(0U, CRYPTO_KEY_USAGE_ENCRYPT);

    /* Whole blocks only, with the right usage. */
    TEST_ASSERT(Crypto_AesCbc(&crypto_testService, 0U, iv, data, 15U, 1U) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Crypto_AesCbc(&crypto_testService, 0U, iv, data, 0U, 1U) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Crypto_AesCbc(&crypto_testService, 0U, NULL, data, 16U, 1U) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Crypto_AesCbc(&crypto_testService, 0U, iv, data, 32U, 0U) == CORE_E_NOT_ALLOWED);
    TEST_ASSERT(Crypto_AesCbc(&crypto_testService, 2U, iv, data, 32U, 1U) == CORE_E_NOT_FOUND);
    TEST_ASSERT(Crypto_AesCbc(&crypto_testService, 9U, iv, data, 32U, 1U) == CORE_E_OUT_OF_RANGE);

    TEST_ASSERT(Crypto_AesCbc(&crypto_testService, 0U, iv, data, 32U, 1U) == CORE_E_OK);
    TEST_ASSERT(data[0] == (uint8_t)(0x55U ^ 0U ^ 1U));
    TEST_ASSERT(data[15] == (uint8_t)(0x55U ^ 15U ^ 1U));
    TEST_ASSERT(data[16] == (uint8_t)(0x55U ^ 0U ^ 1U));
    TEST_ASSERT(crypto_testEngine.lastLength == 32U);

    /* A key of another length is refused before the engine runs. */
    const uint8_t shortKey[4] = { 1U, 2U, 3U, 4U };

    TEST_ASSERT(Crypto_KeyImport(&crypto_testService, 1U, shortKey, sizeof(shortKey), CRYPTO_KEY_USAGE_ENCRYPT)
                == CORE_E_OK);
    TEST_ASSERT(Crypto_AesCbc(&crypto_testService, 1U, iv, data, 16U, 1U) == CORE_E_NOT_ALLOWED);

    /* An engine without the algorithm answers NOT_SUPPORTED. */
    crypto_stub.aesCbc = NULL;
    TEST_ASSERT(Crypto_AesCbc(&crypto_testService, 0U, iv, data, 16U, 1U) == CORE_E_NOT_SUPPORTED);
}

static void crypto_mac_body(void)
{
    uint8_t tag[16];
    uint32_t length = 16U;
    const uint8_t message[5] = { 1U, 2U, 3U, 4U, 5U };

    crypto_setup();
    crypto_importAes(0U, CRYPTO_KEY_USAGE_MAC_GENERATE | CRYPTO_KEY_USAGE_MAC_VERIFY);

    /* CMAC generation truncates to the requested length. */
    TEST_ASSERT(Crypto_AesCmac(&crypto_testService, 0U, message, sizeof(message), tag, &length, 1U)
                == CORE_E_OK);
    TEST_ASSERT(tag[0] == (uint8_t)(0U ^ 5U));
    TEST_ASSERT(tag[15] == (uint8_t)(15U ^ 5U));
    length = 4U;
    TEST_ASSERT(Crypto_AesCmac(&crypto_testService, 0U, message, sizeof(message), tag, &length, 1U)
                == CORE_E_OK);
    TEST_ASSERT(tag[3] == (uint8_t)(3U ^ 5U));
    TEST_ASSERT(length == 4U);

    /* Verification of a prefix: right tag passes, a changed byte fails. */
    TEST_ASSERT(Crypto_AesCmac(&crypto_testService, 0U, message, sizeof(message), tag, &length, 0U)
                == CORE_E_OK);
    tag[2] = (uint8_t)(tag[2] ^ 1U);
    TEST_ASSERT(Crypto_AesCmac(&crypto_testService, 0U, message, sizeof(message), tag, &length, 0U)
                == CORE_E_STATE_VIOLATION);

    /* Limits. */
    length = 0U;
    TEST_ASSERT(Crypto_AesCmac(&crypto_testService, 0U, message, sizeof(message), tag, &length, 1U)
                == CORE_E_INVALID_ARG);
    length = 17U;
    TEST_ASSERT(Crypto_AesCmac(&crypto_testService, 0U, message, sizeof(message), tag, &length, 1U)
                == CORE_E_INVALID_ARG);
    length = 8U;
    TEST_ASSERT(Crypto_AesCmac(&crypto_testService, 0U, message, sizeof(message), NULL, &length, 0U)
                == CORE_E_INVALID_ARG);
    TEST_ASSERT(Crypto_AesCmac(&crypto_testService, 0U, NULL, 1U, tag, &length, 1U) == CORE_E_INVALID_ARG);
    crypto_importAes(1U, CRYPTO_KEY_USAGE_ENCRYPT);
    TEST_ASSERT(Crypto_AesCmac(&crypto_testService, 1U, message, sizeof(message), tag, &length, 1U)
                == CORE_E_NOT_ALLOWED);
    crypto_stub.aesCmac = NULL;
    TEST_ASSERT(Crypto_AesCmac(&crypto_testService, 0U, message, sizeof(message), tag, &length, 1U)
                == CORE_E_NOT_SUPPORTED);
}

static void crypto_gcm_body(void)
{
    const uint8_t iv[12] = { 0U };
    const uint8_t aad[4] = { 1U, 2U, 3U, 4U };
    uint8_t data[16];
    uint8_t tag[16];

    crypto_setup();
    (void)memset(data, 0x0FU, sizeof(data));
    crypto_importAes(0U, CRYPTO_KEY_USAGE_ENCRYPT | CRYPTO_KEY_USAGE_DECRYPT);
    TEST_ASSERT(Crypto_AesGcm(&crypto_testService, 0U, iv, sizeof(iv), aad, sizeof(aad), data, sizeof(data), tag,
                              1U)
                == CORE_E_OK);
    TEST_ASSERT(data[0] == (uint8_t)(0x0FU ^ 0U));
    TEST_ASSERT(tag[0] == (uint8_t)(0U ^ 0xA5U));
    TEST_ASSERT(Crypto_AesGcm(&crypto_testService, 0U, iv, sizeof(iv), aad, sizeof(aad), data, sizeof(data), tag,
                              0U)
                == CORE_E_OK);
    TEST_ASSERT(data[0] == (uint8_t)(0x0FU ^ 0U ^ 0U));
    TEST_ASSERT(Crypto_AesGcm(&crypto_testService, 0U, iv, 0U, aad, sizeof(aad), data, sizeof(data), tag, 1U)
                == CORE_E_INVALID_ARG);
    TEST_ASSERT(Crypto_AesGcm(&crypto_testService, 0U, iv, CRYPTO_GCM_IV_MAX_SIZE + 1U, aad, sizeof(aad), data,
                              sizeof(data), tag, 1U)
                == CORE_E_INVALID_ARG);
    TEST_ASSERT(Crypto_AesGcm(&crypto_testService, 0U, iv, sizeof(iv), NULL, 1U, data, sizeof(data), tag, 1U)
                == CORE_E_INVALID_ARG);
    TEST_ASSERT(Crypto_AesGcm(&crypto_testService, 0U, iv, sizeof(iv), NULL, 0U, NULL, 0U, tag, 1U) == CORE_E_OK);
}

static void crypto_hash_body(void)
{
    const uint8_t part1[3] = { 0x01U, 0x02U, 0x04U };
    const uint8_t part2[2] = { 0x08U, 0x10U };
    uint8_t digest[32];

    crypto_setup();
    TEST_ASSERT(Crypto_Sha256(&crypto_testService, part1, sizeof(part1), digest) == CORE_E_OK);
    TEST_ASSERT(digest[0] == 0x07U);

    /* Multi-part hash: the same result as the one-shot hash of the parts. */
    TEST_ASSERT(Crypto_HashStart(&crypto_testService) == CORE_E_OK);
    TEST_ASSERT(Crypto_HashStart(&crypto_testService) == CORE_E_BUSY);
    TEST_ASSERT(Crypto_Sha256(&crypto_testService, part1, sizeof(part1), digest) == CORE_E_BUSY);
    TEST_ASSERT(Crypto_HashUpdate(&crypto_testService, part1, sizeof(part1)) == CORE_E_OK);
    TEST_ASSERT(Crypto_HashUpdate(&crypto_testService, part2, sizeof(part2)) == CORE_E_OK);
    TEST_ASSERT(Crypto_HashFinish(&crypto_testService, digest) == CORE_E_OK);
    TEST_ASSERT(digest[0] == (uint8_t)(0x01U ^ 0x02U ^ 0x04U ^ 0x08U ^ 0x10U));
    TEST_ASSERT(crypto_state()->hashRunning == 0U);

    /* Outside a hash: update and finish are not allowed. */
    TEST_ASSERT(Crypto_HashUpdate(&crypto_testService, part1, sizeof(part1)) == CORE_E_NOT_ALLOWED);
    TEST_ASSERT(Crypto_HashFinish(&crypto_testService, digest) == CORE_E_NOT_ALLOWED);
    TEST_ASSERT(Crypto_Sha256(&crypto_testService, NULL, 1U, digest) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Crypto_Sha256(&crypto_testService, part1, sizeof(part1), NULL) == CORE_E_INVALID_ARG);
    crypto_stub.sha256Init = NULL;
    TEST_ASSERT(Crypto_Sha256(&crypto_testService, part1, sizeof(part1), digest) == CORE_E_NOT_SUPPORTED);
    TEST_ASSERT(Crypto_HashStart(&crypto_testService) == CORE_E_NOT_SUPPORTED);
}

static void crypto_hmac_body(void)
{
    const uint8_t key[4] = { 0x0FU, 0xF0U, 0xAAU, 0x55U };
    const uint8_t message[3] = { 1U, 1U, 1U };
    uint8_t tag[32];
    uint32_t length = 32U;

    crypto_setup();
    TEST_ASSERT(Crypto_KeyImport(&crypto_testService, 0U, key, sizeof(key), CRYPTO_KEY_USAGE_MAC_GENERATE)
                == CORE_E_OK);
    TEST_ASSERT(Crypto_HmacSha256(&crypto_testService, 0U, message, sizeof(message), tag, &length, 1U)
                == CORE_E_OK);
    /* Every byte is the XOR of key and message. */
    TEST_ASSERT(tag[0] == (uint8_t)(0x0FU ^ 0xF0U ^ 0xAAU ^ 0x55U ^ 1U));
    TEST_ASSERT(Crypto_HmacSha256(&crypto_testService, 0U, message, sizeof(message), tag, &length, 0U)
                == CORE_E_NOT_ALLOWED);
    TEST_ASSERT(Crypto_KeyErase(&crypto_testService, 0U) == CORE_E_OK);
    TEST_ASSERT(Crypto_KeyImport(&crypto_testService, 0U, key, sizeof(key),
                                 CRYPTO_KEY_USAGE_MAC_GENERATE | CRYPTO_KEY_USAGE_MAC_VERIFY)
                == CORE_E_OK);
    TEST_ASSERT(Crypto_HmacSha256(&crypto_testService, 0U, message, sizeof(message), tag, &length, 0U)
                == CORE_E_OK);
    tag[5] = (uint8_t)(tag[5] ^ 0x01U);
    TEST_ASSERT(Crypto_HmacSha256(&crypto_testService, 0U, message, sizeof(message), tag, &length, 0U)
                == CORE_E_STATE_VIOLATION);
    length = 33U;
    TEST_ASSERT(Crypto_HmacSha256(&crypto_testService, 0U, message, sizeof(message), tag, &length, 1U)
                == CORE_E_INVALID_ARG);
    crypto_stub.hmacSha256 = NULL;
    length = 8U;
    TEST_ASSERT(Crypto_HmacSha256(&crypto_testService, 0U, message, sizeof(message), tag, &length, 1U)
                == CORE_E_NOT_SUPPORTED);
}

int test_crypto(void)
{
    (void)Test_RunSuite("crypto_init", crypto_init_body);
    (void)Test_RunSuite("crypto_key", crypto_key_body);
    (void)Test_RunSuite("crypto_generate", crypto_generate_body);
    (void)Test_RunSuite("crypto_cbc", crypto_cbc_body);
    (void)Test_RunSuite("crypto_mac", crypto_mac_body);
    (void)Test_RunSuite("crypto_gcm", crypto_gcm_body);
    (void)Test_RunSuite("crypto_hash", crypto_hash_body);
    (void)Test_RunSuite("crypto_hmac", crypto_hmac_body);
    return Test_GetFailures();
}
