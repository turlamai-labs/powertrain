/**
 * @file test_keym.c
 * @module Test
 * @brief Unit tests of the key management.
 * @srs SRS_KeyM_00001, SRS_KeyM_00002, SRS_KeyM_00003, SRS_KeyM_00004,
 *      SRS_KeyM_00005, SRS_KeyM_00006, SRS_KeyM_00007, SRS_KeyM_00008,
 *      SRS_KeyM_00009
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */
#include <string.h>

#include "Core_Error.h"
#include "Crypto.h"
#include "KeyM.h"
#include "harness.h"
#include "tests.h"

#define KEYM_TEST_MASTER 0U
#define KEYM_TEST_KEK 1U
#define KEYM_TEST_APP 2U
#define KEYM_TEST_NEW 3U
#define KEYM_TEST_OWNER 7U
#define KEYM_TEST_AES 0x07U /* ENCRYPT | DECRYPT | MAC_GENERATE */

/* Deterministic GCM: a stream xor that the decrypt reverses. */
static Core_ErrorType keym_testGcm(const uint8_t key[16], const uint8_t * iv, uint32_t ivLength,
                                   const uint8_t * aad, uint32_t aadLength, const uint8_t * input, uint32_t length,
                                   uint8_t * output, uint8_t tag[16], uint8_t encrypt)
{
    uint8_t stream = (uint8_t)(key[0] ^ ((ivLength != 0U) ? iv[0] : 0U));
    Core_ErrorType result = CORE_E_OK;

    (void)aad;
    (void)aadLength;

    for (uint32_t index = 0U; index < length; index++)
    {
        output[index] = (uint8_t)(input[index] ^ (uint8_t)(stream + index));
    }
    /* The tag covers the plaintext so that encrypt and decrypt agree. */
    for (uint32_t index = 0U; index < 16U; index++)
    {
        uint8_t sum = (uint8_t)(key[index] ^ (length & 0xFFU));

        for (uint32_t offset = index; offset < length; offset += 16U)
        {
            sum = (uint8_t)(sum ^ ((encrypt != 0U) ? input[offset] : output[offset]));
        }
        if (encrypt != 0U)
        {
            tag[index] = sum;
        }
        else
        {
            /* The engine checks the tag on decryption. */
            result = ((tag[index] == sum) && (result == CORE_E_OK)) ? CORE_E_OK : CORE_E_STATE_VIOLATION;
        }
    }
    return result;
}

/* Workspace of the deterministic hash. */
typedef struct
{
    uint8_t sum;
    uint32_t length;
} KeyM_TestHashType;

static Core_ErrorType keym_testHashInit(void * context)
{
    ((KeyM_TestHashType *)context)->sum = 0U;
    ((KeyM_TestHashType *)context)->length = 0U;
    return CORE_E_OK;
}

static Core_ErrorType keym_testHashUpdate(void * context, const uint8_t * input, uint32_t length)
{
    KeyM_TestHashType * hash = (KeyM_TestHashType *)context;

    for (uint32_t index = 0U; index < length; index++)
    {
        hash->sum = (uint8_t)(hash->sum ^ input[index]);
    }
    hash->length += length;
    return CORE_E_OK;
}

static Core_ErrorType keym_testHashFinish(void * context, uint8_t digest[32])
{
    KeyM_TestHashType * hash = (KeyM_TestHashType *)context;

    (void)memset(digest, (uint8_t)(hash->sum ^ (hash->length & 0xFFU)), 32U);
    return CORE_E_OK;
}

/* Deterministic HMAC: folds the key and the input together. */
static Core_ErrorType keym_testHmac(const uint8_t * key, uint32_t keyLength, const uint8_t * input, uint32_t length,
                                    uint8_t mac[32])
{
    uint8_t value = (uint8_t)(length & 0xFFU);

    for (uint32_t index = 0U; index < keyLength; index++)
    {
        value = (uint8_t)(value ^ key[index]);
    }
    for (uint32_t index = 0U; index < length; index++)
    {
        value = (uint8_t)(value ^ input[index]);
    }
    for (uint32_t index = 0U; index < 32U; index++)
    {
        mac[index] = (uint8_t)(value ^ index);
    }
    return CORE_E_OK;
}

static Crypto_EngineType keym_testEngine = { 0U, sizeof(KeyM_TestHashType), NULL, NULL, keym_testGcm,
                                              keym_testHashInit,  keym_testHashUpdate, keym_testHashFinish,
                                              keym_testHmac,      NULL };

static Crypto_Type keym_testCrypto;
static KeyM_Type keym_testService;
static const uint8_t keym_testKek[16] = { 0xB0U, 1U, 2U, 3U, 4U, 5U, 6U, 7U, 8U, 9U, 10U, 11U, 12U, 13U, 14U, 15U };

static void keym_testSetup(void)
{
    const uint8_t master[16] = { 0xA0U, 1U, 2U, 3U, 4U, 5U, 6U, 7U, 8U, 9U, 10U, 11U, 12U, 13U, 14U, 15U };

    (void)memset(&keym_testCrypto, 0, sizeof(keym_testCrypto));
    TEST_ASSERT(Crypto_Init(&keym_testCrypto, &keym_testEngine) == CORE_E_OK);
    TEST_ASSERT(KeyM_Init(&keym_testService, &keym_testCrypto) == CORE_E_OK);
    TEST_ASSERT(KeyM_KeyProvision(&keym_testService, KEYM_TEST_MASTER, KEYM_OWNER_SYSTEM, master, sizeof(master),
                                  CRYPTO_KEY_USAGE_MAC_GENERATE | CRYPTO_KEY_USAGE_DERIVE) == CORE_E_OK);
    TEST_ASSERT(KeyM_KeyProvision(&keym_testService, KEYM_TEST_KEK, KEYM_OWNER_SYSTEM, keym_testKek, 16U,
                                  KEYM_TEST_AES | CRYPTO_KEY_USAGE_EXPORT) == CORE_E_OK);
}


/* Wraps a key the way Ucm would: GCM ciphertext followed by the tag. */
static uint32_t keym_testWrap(uint8_t * wrapped, const uint8_t * kek, const uint8_t * key, uint32_t length)
{
    const uint8_t iv[12] = { 9U };

    (void)keym_testGcm(kek, iv, sizeof(iv), NULL, 0U, key, length, wrapped, &wrapped[length], 1U);
    return length + CRYPTO_AES_BLOCK_SIZE;
}

static void keym_init_body(void)
{
    uint8_t state = 0xFFU;

    keym_testSetup();
    TEST_ASSERT(KeyM_Init(NULL, &keym_testCrypto) == CORE_E_INVALID_ARG);
    TEST_ASSERT(KeyM_Init(&keym_testService, NULL) == CORE_E_INVALID_ARG);
    TEST_ASSERT(KeyM_Init(&keym_testService, &keym_testCrypto) == CORE_E_OK);
    TEST_ASSERT(KeyM_GetKeyState(&keym_testService, KEYM_TEST_APP, &state) == CORE_E_OK);
    TEST_ASSERT(state == (uint8_t)KEYM_SLOT_EMPTY);
    TEST_ASSERT(KeyM_GetKeyState(NULL, 0U, &state) == CORE_E_INVALID_ARG);
    TEST_ASSERT(KeyM_GetKeyState(&keym_testService, 0U, NULL) == CORE_E_INVALID_ARG);
    TEST_ASSERT(KeyM_GetKeyState(&keym_testService, KEYM_SLOT_MAX, &state) == CORE_E_OUT_OF_RANGE);
    TEST_ASSERT(KeyM_TrustAnchorVerify(&keym_testService, (const uint8_t *)"cert", 4U, NULL)
                == CORE_E_STATE_VIOLATION); /* No anchor installed. */
}

static void keym_provision_body(void)
{
    const uint8_t key[16] = { 1U };
    Crypto_KeyInfoType info;
    uint8_t state = 0U;

    keym_testSetup();
    TEST_ASSERT(KeyM_KeyProvision(NULL, KEYM_TEST_APP, KEYM_TEST_OWNER, key, sizeof(key), KEYM_TEST_AES)
                == CORE_E_INVALID_ARG);
    TEST_ASSERT(KeyM_KeyProvision(&keym_testService, KEYM_SLOT_MAX, KEYM_TEST_OWNER, key, sizeof(key), KEYM_TEST_AES)
                == CORE_E_OUT_OF_RANGE);
    TEST_ASSERT(KeyM_KeyProvision(&keym_testService, KEYM_TEST_APP, KEYM_TEST_OWNER, key, 0U, KEYM_TEST_AES)
                == CORE_E_OUT_OF_RANGE);
    TEST_ASSERT(KeyM_KeyProvision(&keym_testService, KEYM_TEST_APP, KEYM_TEST_OWNER, key, KEYM_KEY_LENGTH_MAX + 1U,
                                  KEYM_TEST_AES) == CORE_E_OUT_OF_RANGE);
    TEST_ASSERT(KeyM_KeyProvision(&keym_testService, KEYM_TEST_APP, KEYM_TEST_OWNER, key, sizeof(key), 0U)
                == CORE_E_INVALID_ARG);
    TEST_ASSERT(KeyM_KeyProvision(&keym_testService, KEYM_TEST_APP, KEYM_TEST_OWNER, key, sizeof(key), KEYM_TEST_AES)
                == CORE_E_OK);
    TEST_ASSERT(KeyM_GetKeyState(&keym_testService, KEYM_TEST_APP, &state) == CORE_E_OK);
    TEST_ASSERT(state == (uint8_t)KEYM_SLOT_READY);
    /* Never in place. */
    TEST_ASSERT(KeyM_KeyProvision(&keym_testService, KEYM_TEST_APP, KEYM_TEST_OWNER, key, sizeof(key), KEYM_TEST_AES)
                == CORE_E_STATE_VIOLATION);
    TEST_ASSERT(Crypto_KeyInfo(&keym_testCrypto, KEYM_TEST_APP, &info) == CORE_E_OK);
    TEST_ASSERT(info.length == sizeof(key));

    /* Permission: owner and usage. */
    TEST_ASSERT(KeyM_KeyCheckPermission(&keym_testService, KEYM_TEST_APP, KEYM_TEST_OWNER, CRYPTO_KEY_USAGE_ENCRYPT)
                == CORE_E_OK);
    TEST_ASSERT(KeyM_KeyCheckPermission(&keym_testService, KEYM_TEST_APP, KEYM_TEST_OWNER + 1U,
                                        CRYPTO_KEY_USAGE_ENCRYPT) == CORE_E_NOT_ALLOWED);
    TEST_ASSERT(KeyM_KeyCheckPermission(&keym_testService, KEYM_TEST_APP, KEYM_TEST_OWNER,
                                        CRYPTO_KEY_USAGE_MAC_VERIFY) == CORE_E_NOT_ALLOWED);
    TEST_ASSERT(KeyM_KeyCheckPermission(&keym_testService, KEYM_TEST_NEW, KEYM_TEST_OWNER,
                                        CRYPTO_KEY_USAGE_ENCRYPT) == CORE_E_NOT_FOUND);
    TEST_ASSERT(KeyM_KeyCheckPermission(&keym_testService, KEYM_SLOT_MAX, KEYM_TEST_OWNER, 0U) == CORE_E_OUT_OF_RANGE);

    /* Remove: owner only. */
    TEST_ASSERT(KeyM_KeyRemove(&keym_testService, KEYM_TEST_APP, KEYM_TEST_OWNER + 1U) == CORE_E_NOT_ALLOWED);
    TEST_ASSERT(KeyM_KeyRemove(&keym_testService, KEYM_TEST_APP, KEYM_TEST_OWNER) == CORE_E_OK);
    TEST_ASSERT(Crypto_KeyInfo(&keym_testCrypto, KEYM_TEST_APP, &info) == CORE_E_OK);
    TEST_ASSERT(info.used == 0U);
    TEST_ASSERT(KeyM_KeyRemove(&keym_testService, KEYM_TEST_APP, KEYM_TEST_OWNER) == CORE_E_NOT_FOUND);

    /* Any owner may use a shared key. */
    TEST_ASSERT(KeyM_KeyProvision(&keym_testService, KEYM_TEST_APP, KEYM_OWNER_ANY, key, sizeof(key), KEYM_TEST_AES)
                == CORE_E_OK);
    TEST_ASSERT(KeyM_KeyCheckPermission(&keym_testService, KEYM_TEST_APP, 999U, CRYPTO_KEY_USAGE_ENCRYPT)
                == CORE_E_OK);
}

static void keym_derive_body(void)
{
    Crypto_KeyInfoType info;

    keym_testSetup();
    TEST_ASSERT(KeyM_KeyDerive(&keym_testService, KEYM_TEST_MASTER, KEYM_TEST_APP, KEYM_TEST_OWNER,
                               (const uint8_t *)"app-1", 5U, CRYPTO_KEY_USAGE_ENCRYPT | CRYPTO_KEY_USAGE_EXPORT)
                == CORE_E_OK);
    TEST_ASSERT(Crypto_KeyInfo(&keym_testCrypto, KEYM_TEST_APP, &info) == CORE_E_OK);
    TEST_ASSERT(info.length == 16U);
    /* EXPORT is never granted to a derived key. */
    TEST_ASSERT((info.usage & CRYPTO_KEY_USAGE_EXPORT) == 0U);
    TEST_ASSERT((info.usage & CRYPTO_KEY_USAGE_ENCRYPT) != 0U);
    TEST_ASSERT(KeyM_KeyDerive(&keym_testService, KEYM_TEST_MASTER, KEYM_TEST_APP, KEYM_TEST_OWNER,
                               (const uint8_t *)"app-1", 5U, CRYPTO_KEY_USAGE_ENCRYPT) == CORE_E_STATE_VIOLATION);
    /* The master must exist and may derive. */
    TEST_ASSERT(KeyM_KeyDerive(&keym_testService, KEYM_TEST_NEW, KEYM_TEST_NEW, KEYM_TEST_OWNER,
                               (const uint8_t *)"x", 1U, CRYPTO_KEY_USAGE_ENCRYPT) == CORE_E_NOT_FOUND);
    TEST_ASSERT(KeyM_KeyDerive(&keym_testService, KEYM_TEST_KEK, KEYM_TEST_NEW, KEYM_TEST_OWNER,
                               (const uint8_t *)"x", 1U, CRYPTO_KEY_USAGE_ENCRYPT) == CORE_E_NOT_ALLOWED);
    TEST_ASSERT(KeyM_KeyDerive(&keym_testService, KEYM_SLOT_MAX, KEYM_TEST_NEW, KEYM_TEST_OWNER,
                               (const uint8_t *)"x", 1U, CRYPTO_KEY_USAGE_ENCRYPT) == CORE_E_OUT_OF_RANGE);
}

static void keym_update_body(void)
{
    const uint8_t newKey[16] = { 0x42U };
    const uint8_t iv[12] = { 9U };
    uint8_t wrapped[KEYM_KEY_LENGTH_MAX + CRYPTO_AES_BLOCK_SIZE];
    uint8_t exported[KEYM_KEY_LENGTH_MAX];
    uint32_t exportLength = 0U;
    uint32_t wrappedLength;
    Crypto_KeyInfoType info;
    uint8_t state = 0U;
    int stageResult;

    keym_testSetup();
    wrappedLength = keym_testWrap(wrapped, keym_testKek, newKey, sizeof(newKey));

    /* A key can be staged into a ready slot and the old key stays in use. */
    TEST_ASSERT(Crypto_KeyInfo(&keym_testCrypto, KEYM_TEST_KEK, &info) == CORE_E_OK);
    TEST_ASSERT(info.generation == 1U);
    stageResult = (int)KeyM_KeyStage(&keym_testService, KEYM_TEST_KEK, KEYM_TEST_KEK, iv, sizeof(iv), wrapped,
                                     wrappedLength, KEYM_TEST_AES);
    TEST_ASSERT(stageResult == (int)CORE_E_OK);
    TEST_ASSERT(KeyM_GetKeyState(&keym_testService, KEYM_TEST_KEK, &state) == CORE_E_OK);
    TEST_ASSERT(state == (uint8_t)KEYM_SLOT_STAGED);
    TEST_ASSERT(Crypto_KeyExport(&keym_testCrypto, KEYM_TEST_KEK, exported, sizeof(exported), &exportLength)
                == CORE_E_OK);
    TEST_ASSERT(exported[0] == 0xB0U); /* Still the old key. */

    /* Staging again while staged is refused; abort keeps the old key. */
    TEST_ASSERT(KeyM_KeyStage(&keym_testService, KEYM_TEST_KEK, KEYM_TEST_KEK, iv, sizeof(iv), wrapped,
                              wrappedLength, KEYM_TEST_AES) == CORE_E_STATE_VIOLATION);
    TEST_ASSERT(KeyM_KeyAbort(&keym_testService, KEYM_TEST_KEK) == CORE_E_OK);
    TEST_ASSERT(KeyM_GetKeyState(&keym_testService, KEYM_TEST_KEK, &state) == CORE_E_OK);
    TEST_ASSERT(state == (uint8_t)KEYM_SLOT_READY);
    TEST_ASSERT(KeyM_KeyAbort(&keym_testService, KEYM_TEST_KEK) == CORE_E_STATE_VIOLATION);
    TEST_ASSERT(KeyM_KeyCommit(&keym_testService, KEYM_TEST_KEK) == CORE_E_STATE_VIOLATION);

    /* Stage and commit: the new key is in use and the generation moved on. */
    TEST_ASSERT(KeyM_KeyStage(&keym_testService, KEYM_TEST_KEK, KEYM_TEST_KEK, iv, sizeof(iv), wrapped,
                              wrappedLength, KEYM_TEST_AES) == CORE_E_OK);
    TEST_ASSERT(KeyM_KeyCommit(&keym_testService, KEYM_TEST_KEK) == CORE_E_OK);
    TEST_ASSERT(KeyM_GetKeyState(&keym_testService, KEYM_TEST_KEK, &state) == CORE_E_OK);
    TEST_ASSERT(state == (uint8_t)KEYM_SLOT_READY);
    TEST_ASSERT(Crypto_KeyInfo(&keym_testCrypto, KEYM_TEST_KEK, &info) == CORE_E_OK);
    TEST_ASSERT(info.generation == 3U); /* Erase and import each move it on. */
    TEST_ASSERT((info.usage & CRYPTO_KEY_USAGE_EXPORT) == 0U); /* The staged usage applies. */

    /* A tampered tag is rejected and leaves nothing staged. */
    wrapped[wrappedLength - 1U] ^= 0x01U;
    TEST_ASSERT(KeyM_KeyStage(&keym_testService, KEYM_TEST_KEK, KEYM_TEST_KEK, iv, sizeof(iv), wrapped,
                              wrappedLength, KEYM_TEST_AES) == CORE_E_STATE_VIOLATION);
    TEST_ASSERT(KeyM_GetKeyState(&keym_testService, KEYM_TEST_KEK, &state) == CORE_E_OK);
    TEST_ASSERT(state == (uint8_t)KEYM_SLOT_READY);

    /* A first install into an empty slot, aborted, returns to empty. */
    wrappedLength = keym_testWrap(wrapped, newKey, newKey, sizeof(newKey));
    TEST_ASSERT(KeyM_KeyStage(&keym_testService, KEYM_TEST_NEW, KEYM_TEST_KEK, iv, sizeof(iv), wrapped,
                              wrappedLength, KEYM_TEST_AES) == CORE_E_OK);
    TEST_ASSERT(KeyM_KeyAbort(&keym_testService, KEYM_TEST_NEW) == CORE_E_OK);
    TEST_ASSERT(KeyM_GetKeyState(&keym_testService, KEYM_TEST_NEW, &state) == CORE_E_OK);
    TEST_ASSERT(state == (uint8_t)KEYM_SLOT_EMPTY);

    /* Commit into an empty slot installs the key. */
    TEST_ASSERT(KeyM_KeyStage(&keym_testService, KEYM_TEST_NEW, KEYM_TEST_KEK, iv, sizeof(iv), wrapped,
                              wrappedLength, KEYM_TEST_AES) == CORE_E_OK);
    TEST_ASSERT(KeyM_KeyCommit(&keym_testService, KEYM_TEST_NEW) == CORE_E_OK);
    TEST_ASSERT(Crypto_KeyInfo(&keym_testCrypto, KEYM_TEST_NEW, &info) == CORE_E_OK);
    TEST_ASSERT(info.length == sizeof(newKey));

    /* Argument checks. */
    TEST_ASSERT(KeyM_KeyStage(&keym_testService, KEYM_TEST_APP, KEYM_TEST_KEK, iv, sizeof(iv), wrapped, 16U,
                              CRYPTO_KEY_USAGE_ENCRYPT) == CORE_E_OUT_OF_RANGE); /* Tag only. */
    TEST_ASSERT(KeyM_KeyStage(&keym_testService, KEYM_SLOT_MAX, KEYM_TEST_KEK, iv, sizeof(iv), wrapped,
                              wrappedLength, CRYPTO_KEY_USAGE_ENCRYPT) == CORE_E_OUT_OF_RANGE);
    TEST_ASSERT(KeyM_KeyStage(NULL, 0U, 0U, iv, sizeof(iv), wrapped, wrappedLength, 1U) == CORE_E_INVALID_ARG);
    TEST_ASSERT(KeyM_KeyCommit(&keym_testService, KEYM_SLOT_MAX) == CORE_E_OUT_OF_RANGE);
    TEST_ASSERT(KeyM_KeyCommit(NULL, 0U) == CORE_E_INVALID_ARG);
}

static void keym_anchor_body(void)
{
    uint32_t anchor = 99U;

    keym_testSetup();
    TEST_ASSERT(KeyM_TrustAnchorInstall(&keym_testService, 0U, (const uint8_t *)"root", 4U) == CORE_E_OK);
    TEST_ASSERT(KeyM_TrustAnchorInstall(&keym_testService, KEYM_ANCHOR_MAX, (const uint8_t *)"root", 4U)
                == CORE_E_OUT_OF_RANGE);
    TEST_ASSERT(KeyM_TrustAnchorInstall(&keym_testService, 1U, NULL, 4U) == CORE_E_INVALID_ARG);
    TEST_ASSERT(KeyM_TrustAnchorVerify(&keym_testService, (const uint8_t *)"root", 4U, &anchor) == CORE_E_OK);
    TEST_ASSERT(anchor == 0U);
    TEST_ASSERT(KeyM_TrustAnchorVerify(&keym_testService, (const uint8_t *)"rooT", 4U, &anchor)
                == CORE_E_STATE_VIOLATION);
    TEST_ASSERT(KeyM_TrustAnchorVerify(&keym_testService, (const uint8_t *)"root", 5U, NULL)
                == CORE_E_STATE_VIOLATION); /* Length is part of the fingerprint. */
    TEST_ASSERT(KeyM_TrustAnchorVerify(NULL, (const uint8_t *)"root", 4U, NULL) == CORE_E_INVALID_ARG);
}

int test_keym(void)
{
    (void)Test_RunSuite("keym_init", keym_init_body);
    (void)Test_RunSuite("keym_provision", keym_provision_body);
    (void)Test_RunSuite("keym_derive", keym_derive_body);
    (void)Test_RunSuite("keym_update", keym_update_body);
    (void)Test_RunSuite("keym_anchor", keym_anchor_body);
    return Test_GetFailures();
}
