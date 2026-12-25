/**
 * @file test_secboot.c
 * @module Test
 * @brief Unit tests of the secure boot.
 * @srs SRS_SecBoot_00001, SRS_SecBoot_00002, SRS_SecBoot_00003, SRS_SecBoot_00004,
 *      SRS_SecBoot_00005
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */
#include <string.h>

#include "Core_Error.h"
#include "Crypto.h"
#include "KeyM.h"
#include "SecBoot.h"
#include "harness.h"
#include "tests.h"

#define SECBOOT_TEST_CERT "root-cert"
#define SECBOOT_TEST_IMAGE "application image, 24 bytes"

/* Workspace of the deterministic hash. */
typedef struct
{
    uint8_t sum;
    uint32_t length;
} SecBoot_TestHashType;

static uint8_t secboot_testSum(const uint8_t * data, uint32_t length)
{
    uint8_t sum = (uint8_t)(length & 0xFFU);

    for (uint32_t index = 0U; index < length; index++)
    {
        sum = (uint8_t)(sum ^ data[index]);
    }
    return sum;
}

static Core_ErrorType secboot_testHashInit(void * context)
{
    ((SecBoot_TestHashType *)context)->sum = 0U;
    ((SecBoot_TestHashType *)context)->length = 0U;
    return CORE_E_OK;
}

static Core_ErrorType secboot_testHashUpdate(void * context, const uint8_t * input, uint32_t length)
{
    SecBoot_TestHashType * hash = (SecBoot_TestHashType *)context;

    /* Byte-wise XOR: independent of the chunk boundaries. */
    for (uint32_t index = 0U; index < length; index++)
    {
        hash->sum = (uint8_t)(hash->sum ^ input[index]);
    }
    hash->length += length;
    return CORE_E_OK;
}

static Core_ErrorType secboot_testHashFinish(void * context, uint8_t digest[32])
{
    SecBoot_TestHashType * hash = (SecBoot_TestHashType *)context;

    (void)memset(digest, (uint8_t)(hash->sum ^ (hash->length & 0xFFU)), 32U);
    return CORE_E_OK;
}

static Crypto_EngineType secboot_testEngine = { 0U, sizeof(SecBoot_TestHashType), NULL, NULL, NULL,
                                                secboot_testHashInit, secboot_testHashUpdate, secboot_testHashFinish,
                                                NULL, NULL };

/* The port's "signature": the fold of the signed bytes, keyed by the certificate. */
static uint8_t secboot_testSign(const uint8_t * data, uint32_t length, const uint8_t * certificate,
                                uint32_t certificateLength)
{
    return (uint8_t)(secboot_testSum(data, length) ^ secboot_testSum(certificate, certificateLength));
}

static Core_ErrorType secboot_testVerify(void * context, const uint8_t * certificate, uint32_t certificateLength,
                                         const uint8_t * data, uint32_t dataLength, const uint8_t * signature,
                                         uint32_t signatureLength)
{
    (void)context;
    return ((signatureLength == 1U) && (signature[0] == secboot_testSign(data, dataLength, certificate, certificateLength)))
               ? CORE_E_OK
               : CORE_E_STATE_VIOLATION;
}

static Crypto_Type secboot_testCrypto;
static KeyM_Type secboot_testKeym;
static SecBoot_Type secboot_testService;
static SecBoot_PortType secboot_testPort = { secboot_testVerify, NULL };

/* Builds a manifest for the image; badSignature or badHash tamper it. */
static uint32_t secboot_testManifest(uint8_t * manifest, const uint8_t * image, uint32_t imageLength,
                                     uint8_t badSignature, uint8_t badHash)
{
    const uint8_t certificate[] = SECBOOT_TEST_CERT;
    const uint32_t certificateLength = sizeof(certificate) - 1U;
    uint32_t total = SECBOOT_HEADER_SIZE + certificateLength + 1U;
    uint8_t digest[CRYPTO_SHA256_DIGEST_SIZE];
    SecBoot_TestHashType hash;

    (void)memset(manifest, 0, SECBOOT_MANIFEST_MAX);
    manifest[0] = 'P';
    manifest[1] = 'W';
    manifest[2] = 'S';
    manifest[3] = 'B';
    manifest[4] = (uint8_t)(total >> 24);
    manifest[5] = (uint8_t)(total >> 16);
    manifest[6] = (uint8_t)(total >> 8);
    manifest[7] = (uint8_t)total;
    manifest[8] = (uint8_t)(imageLength >> 24);
    manifest[9] = (uint8_t)(imageLength >> 16);
    manifest[10] = (uint8_t)(imageLength >> 8);
    manifest[11] = (uint8_t)imageLength;
    (void)secboot_testHashInit(&hash);
    (void)secboot_testHashUpdate(&hash, image, imageLength);
    (void)secboot_testHashFinish(&hash, digest);
    if (badHash != 0U)
    {
        digest[0] ^= 0xFFU;
    }
    (void)memcpy(&manifest[12], digest, CRYPTO_SHA256_DIGEST_SIZE);
    manifest[44] = (uint8_t)(certificateLength >> 24);
    manifest[45] = (uint8_t)(certificateLength >> 16);
    manifest[46] = (uint8_t)(certificateLength >> 8);
    manifest[47] = (uint8_t)certificateLength;
    manifest[48] = 0U;
    manifest[49] = 0U;
    manifest[50] = 0U;
    manifest[51] = 1U;
    (void)memcpy(&manifest[SECBOOT_HEADER_SIZE], certificate, certificateLength);
    manifest[SECBOOT_HEADER_SIZE + certificateLength] =
        (uint8_t)(secboot_testSign(manifest, SECBOOT_HEADER_SIZE, certificate, certificateLength) ^ badSignature);
    return total;
}

static void secboot_testSetup(void)
{
    (void)memset(&secboot_testCrypto, 0, sizeof(secboot_testCrypto));
    (void)memset(&secboot_testKeym, 0, sizeof(secboot_testKeym));
    TEST_ASSERT(Crypto_Init(&secboot_testCrypto, &secboot_testEngine) == CORE_E_OK);
    TEST_ASSERT(KeyM_Init(&secboot_testKeym, &secboot_testCrypto) == CORE_E_OK);
    TEST_ASSERT(KeyM_TrustAnchorInstall(&secboot_testKeym, 0U, (const uint8_t *)SECBOOT_TEST_CERT,
                                        sizeof(SECBOOT_TEST_CERT) - 1U) == CORE_E_OK);
    TEST_ASSERT(SecBoot_Init(&secboot_testService, &secboot_testCrypto, &secboot_testKeym, &secboot_testPort)
                == CORE_E_OK);
}

static void secboot_init_body(void)
{
    SecBoot_SlotType record;

    secboot_testSetup();
    TEST_ASSERT(SecBoot_Init(NULL, &secboot_testCrypto, &secboot_testKeym, &secboot_testPort) == CORE_E_INVALID_ARG);
    TEST_ASSERT(SecBoot_Init(&secboot_testService, NULL, &secboot_testKeym, &secboot_testPort) == CORE_E_INVALID_ARG);
    TEST_ASSERT(SecBoot_Init(&secboot_testService, &secboot_testCrypto, NULL, &secboot_testPort)
                == CORE_E_INVALID_ARG);
    TEST_ASSERT(SecBoot_Init(&secboot_testService, &secboot_testCrypto, &secboot_testKeym, NULL)
                == CORE_E_INVALID_ARG);
    TEST_ASSERT(SecBoot_SlotGet(&secboot_testService, 0U, &record) == CORE_E_OK);
    TEST_ASSERT(record.state == (uint8_t)SECBOOT_SLOT_EMPTY);
    TEST_ASSERT(SecBoot_SlotGet(&secboot_testService, 2U, &record) == CORE_E_OUT_OF_RANGE);
    TEST_ASSERT(SecBoot_SlotGet(&secboot_testService, 0U, NULL) == CORE_E_INVALID_ARG);
    TEST_ASSERT(SecBoot_GetRejectedCount(&secboot_testService) == 0U);
    TEST_ASSERT(SecBoot_GetRejectedCount(NULL) == 0U);
}

static void secboot_manifest_body(void)
{
    const uint8_t image[] = SECBOOT_TEST_IMAGE;
    uint8_t manifest[SECBOOT_MANIFEST_MAX];
    uint32_t manifestLength;
    uint32_t imageLength = 0U;

    secboot_testSetup();
    manifestLength = secboot_testManifest(manifest, image, sizeof(image) - 1U, 0U, 0U);
    TEST_ASSERT(SecBoot_Start(NULL, manifest, manifestLength, NULL) == CORE_E_INVALID_ARG);
    TEST_ASSERT(SecBoot_Start(&secboot_testService, NULL, manifestLength, NULL) == CORE_E_INVALID_ARG);
    TEST_ASSERT(SecBoot_Start(&secboot_testService, manifest, 10U, NULL) == CORE_E_STATE_VIOLATION); /* Too short. */
    manifest[0] = 'X';
    TEST_ASSERT(SecBoot_Start(&secboot_testService, manifest, manifestLength, NULL) == CORE_E_STATE_VIOLATION);
    manifest[0] = 'P';
    manifest[4] ^= 0x01U; /* Length field does not match. */
    TEST_ASSERT(SecBoot_Start(&secboot_testService, manifest, manifestLength, NULL) == CORE_E_STATE_VIOLATION);
    TEST_ASSERT(SecBoot_GetRejectedCount(&secboot_testService) == 3U);

    /* Unknown certificate. */
    manifestLength = secboot_testManifest(manifest, image, sizeof(image) - 1U, 0U, 0U);
    manifest[SECBOOT_HEADER_SIZE] ^= 0x01U;
    manifest[SECBOOT_HEADER_SIZE + sizeof(SECBOOT_TEST_CERT) - 1U] =
        (uint8_t)secboot_testSign(manifest, SECBOOT_HEADER_SIZE, &manifest[SECBOOT_HEADER_SIZE],
                                 sizeof(SECBOOT_TEST_CERT) - 1U);
    TEST_ASSERT(SecBoot_Start(&secboot_testService, manifest, manifestLength, NULL) == CORE_E_STATE_VIOLATION);

    /* Bad signature. */
    manifestLength = secboot_testManifest(manifest, image, sizeof(image) - 1U, 1U, 0U);
    TEST_ASSERT(SecBoot_Start(&secboot_testService, manifest, manifestLength, NULL) == CORE_E_STATE_VIOLATION);
    TEST_ASSERT(SecBoot_GetRejectedCount(&secboot_testService) == 5U);

    /* Good manifest. */
    manifestLength = secboot_testManifest(manifest, image, sizeof(image) - 1U, 0U, 0U);
    TEST_ASSERT(SecBoot_Start(&secboot_testService, manifest, manifestLength, &imageLength) == CORE_E_OK);
    TEST_ASSERT(imageLength == (sizeof(image) - 1U));
    TEST_ASSERT(SecBoot_Start(&secboot_testService, manifest, manifestLength, NULL) == CORE_E_BUSY);
    TEST_ASSERT(SecBoot_Update(NULL, image, 1U) == CORE_E_INVALID_ARG);
    TEST_ASSERT(SecBoot_Finish(&secboot_testService) == CORE_E_STATE_VIOLATION); /* Nothing fed. */

    /* Streaming calls outside an image. */
    TEST_ASSERT(SecBoot_Update(&secboot_testService, image, 1U) == CORE_E_NOT_ALLOWED);
    TEST_ASSERT(SecBoot_Finish(&secboot_testService) == CORE_E_NOT_ALLOWED);
}

static void secboot_image_body(void)
{
    const uint8_t image[] = SECBOOT_TEST_IMAGE;
    const uint32_t imageLength = sizeof(image) - 1U;
    uint8_t manifest[SECBOOT_MANIFEST_MAX];
    uint32_t manifestLength;

    secboot_testSetup();
    /* The image in two chunks of odd sizes. */
    manifestLength = secboot_testManifest(manifest, image, imageLength, 0U, 0U);
    TEST_ASSERT(SecBoot_Start(&secboot_testService, manifest, manifestLength, NULL) == CORE_E_OK);
    TEST_ASSERT(SecBoot_Update(&secboot_testService, image, 7U) == CORE_E_OK);
    TEST_ASSERT(SecBoot_Update(&secboot_testService, &image[7], imageLength - 7U) == CORE_E_OK);
    TEST_ASSERT(SecBoot_Finish(&secboot_testService) == CORE_E_OK);

    /* Tampered image. */
    TEST_ASSERT(SecBoot_Start(&secboot_testService, manifest, manifestLength, NULL) == CORE_E_OK);
    TEST_ASSERT(SecBoot_Update(&secboot_testService, image, imageLength - 1U) == CORE_E_OK);
    { const uint8_t zero = 0U; TEST_ASSERT(SecBoot_Update(&secboot_testService, &zero, 1U) == CORE_E_OK); }
    TEST_ASSERT(SecBoot_Finish(&secboot_testService) == CORE_E_STATE_VIOLATION);
    TEST_ASSERT(SecBoot_GetRejectedCount(&secboot_testService) == 1U);

    /* Manifest with a wrong hash. */
    manifestLength = secboot_testManifest(manifest, image, imageLength, 0U, 1U);
    TEST_ASSERT(SecBoot_Start(&secboot_testService, manifest, manifestLength, NULL) == CORE_E_OK);
    TEST_ASSERT(SecBoot_Update(&secboot_testService, image, imageLength) == CORE_E_OK);
    TEST_ASSERT(SecBoot_Finish(&secboot_testService) == CORE_E_STATE_VIOLATION);

    /* Too many bytes: rejected before the end, further updates refused. */
    manifestLength = secboot_testManifest(manifest, image, imageLength, 0U, 0U);
    TEST_ASSERT(SecBoot_Start(&secboot_testService, manifest, manifestLength, NULL) == CORE_E_OK);
    TEST_ASSERT(SecBoot_Update(&secboot_testService, image, imageLength + 1U) == CORE_E_STATE_VIOLATION);
    TEST_ASSERT(SecBoot_Update(&secboot_testService, image, 1U) == CORE_E_NOT_ALLOWED);
    TEST_ASSERT(SecBoot_GetRejectedCount(&secboot_testService) == 3U);
}

static void secboot_slot_body(void)
{
    SecBoot_SlotType record;
    uint32_t slot = 99U;
    uint32_t attempts;

    secboot_testSetup();
    TEST_ASSERT(SecBoot_SlotSelect(&secboot_testService, &slot) == CORE_E_NOT_FOUND); /* Nothing to boot. */
    TEST_ASSERT(SecBoot_SlotSelect(NULL, &slot) == CORE_E_INVALID_ARG);
    TEST_ASSERT(SecBoot_SlotSelect(&secboot_testService, NULL) == CORE_E_INVALID_ARG);

    /* Slot A is confirmed, slot B gets a new image. */
    TEST_ASSERT(SecBoot_SlotSetTrial(&secboot_testService, 0U) == CORE_E_OK);
    TEST_ASSERT(SecBoot_SlotSelect(&secboot_testService, &slot) == CORE_E_OK);
    TEST_ASSERT(slot == 0U);
    TEST_ASSERT(SecBoot_SlotConfirm(&secboot_testService, 0U) == CORE_E_OK);
    TEST_ASSERT(SecBoot_SlotSetTrial(&secboot_testService, 1U) == CORE_E_OK);
    TEST_ASSERT(SecBoot_SlotSetTrial(&secboot_testService, 2U) == CORE_E_OUT_OF_RANGE);

    /* The trial slot is preferred; each selection counts an attempt. */
    for (attempts = 1U; attempts < SECBOOT_TRIAL_MAX; attempts++)
    {
        TEST_ASSERT(SecBoot_SlotSelect(&secboot_testService, &slot) == CORE_E_OK);
        TEST_ASSERT(slot == 1U);
        TEST_ASSERT(SecBoot_SlotGet(&secboot_testService, 1U, &record) == CORE_E_OK);
        TEST_ASSERT(record.attempts == attempts);
    }

    /* Confirmation makes it the valid slot. */
    TEST_ASSERT(SecBoot_SlotConfirm(&secboot_testService, 1U) == CORE_E_OK);
    TEST_ASSERT(SecBoot_SlotGet(&secboot_testService, 1U, &record) == CORE_E_OK);
    TEST_ASSERT(record.state == (uint8_t)SECBOOT_SLOT_VALID);
    TEST_ASSERT(SecBoot_SlotConfirm(&secboot_testService, 0U) == CORE_E_OK); /* A stays valid too. */

    /* The trial slot used up its attempts: the valid slot is booted. */
    TEST_ASSERT(SecBoot_SlotSetTrial(&secboot_testService, 0U) == CORE_E_OK);
    (void)SecBoot_SlotGet(&secboot_testService, 0U, &record);
    record.attempts = SECBOOT_TRIAL_MAX;
    TEST_ASSERT(SecBoot_SlotSet(&secboot_testService, 0U, &record) == CORE_E_OK);
    TEST_ASSERT(SecBoot_SlotSelect(&secboot_testService, &slot) == CORE_E_OK);
    TEST_ASSERT(slot == 1U);

    /* A failed slot is never selected; with no valid slot recovery starts. */
    TEST_ASSERT(SecBoot_SlotReportFailure(&secboot_testService, 0U) == CORE_E_OK);
    TEST_ASSERT(SecBoot_SlotGet(&secboot_testService, 0U, &record) == CORE_E_OK);
    TEST_ASSERT(record.state == (uint8_t)SECBOOT_SLOT_BAD);
    TEST_ASSERT(SecBoot_SlotSelect(&secboot_testService, &slot) == CORE_E_OK);
    TEST_ASSERT(slot == 1U);
    TEST_ASSERT(SecBoot_SlotReportFailure(&secboot_testService, 1U) == CORE_E_OK);
    TEST_ASSERT(SecBoot_SlotSelect(&secboot_testService, &slot) == CORE_E_NOT_FOUND);
    TEST_ASSERT(SecBoot_SlotConfirm(&secboot_testService, 1U) == CORE_E_STATE_VIOLATION); /* BAD. */

    /* Records round trip through the port's storage. */
    record.state = (uint8_t)SECBOOT_SLOT_VALID;
    record.attempts = 0U;
    TEST_ASSERT(SecBoot_SlotSet(&secboot_testService, 1U, &record) == CORE_E_OK);
    TEST_ASSERT(SecBoot_SlotSet(&secboot_testService, 1U, NULL) == CORE_E_INVALID_ARG);
    TEST_ASSERT(SecBoot_SlotSet(NULL, 1U, &record) == CORE_E_INVALID_ARG);
    record.state = 9U;
    TEST_ASSERT(SecBoot_SlotSet(&secboot_testService, 1U, &record) == CORE_E_OUT_OF_RANGE);
    TEST_ASSERT(SecBoot_SlotSetTrial(NULL, 0U) == CORE_E_INVALID_ARG);
    TEST_ASSERT(SecBoot_SlotConfirm(NULL, 0U) == CORE_E_INVALID_ARG);
    TEST_ASSERT(SecBoot_SlotReportFailure(NULL, 0U) == CORE_E_INVALID_ARG);
    TEST_ASSERT(SecBoot_SlotReportFailure(&secboot_testService, 2U) == CORE_E_OUT_OF_RANGE);
}

int test_secboot(void)
{
    (void)Test_RunSuite("secboot_init", secboot_init_body);
    (void)Test_RunSuite("secboot_manifest", secboot_manifest_body);
    (void)Test_RunSuite("secboot_image", secboot_image_body);
    (void)Test_RunSuite("secboot_slot", secboot_slot_body);
    return Test_GetFailures();
}
