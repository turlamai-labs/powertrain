/**
 * @file test_ucm.c
 * @module Test
 * @brief Unit tests of the update manager.
 * @srs SRS_Ucm_00001, SRS_Ucm_00002, SRS_Ucm_00003, SRS_Ucm_00004
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */
#include <string.h>

#include "Core_Error.h"
#include "Crypto.h"
#include "KeyM.h"
#include "Log.h"
#include "Persistency.h"
#include "Ucm.h"
#include "harness.h"
#include "tests.h"

#define UCM_TEST_CERT "ucm-test-certificate"
#define UCM_TEST_BANK_SIZE 64U
#define UCM_TEST_COMPONENT_ID 7U

/* Hash stub: byte-wise XOR fold, independent of the chunk boundaries. */
typedef struct
{
    uint8_t sum;
    uint32_t length;
} Ucm_TestHashType;

static uint8_t ucm_testSum(const uint8_t * data, uint32_t length)
{
    uint8_t sum = (uint8_t)(length & 0xFFU);
    uint32_t index;

    for (index = 0U; index < length; index++)
    {
        sum = (uint8_t)(sum ^ data[index]);
    }
    return sum;
}

static Core_ErrorType ucm_testHashInit(void * context)
{
    ((Ucm_TestHashType *)context)->sum = 0U;
    ((Ucm_TestHashType *)context)->length = 0U;
    return CORE_E_OK;
}

static Core_ErrorType ucm_testHashUpdate(void * context, const uint8_t * input, uint32_t length)
{
    Ucm_TestHashType * hash = (Ucm_TestHashType *)context;
    uint32_t index;

    for (index = 0U; index < length; index++)
    {
        hash->sum = (uint8_t)(hash->sum ^ input[index]);
    }
    hash->length += length;
    return CORE_E_OK;
}

static Core_ErrorType ucm_testHashFinish(void * context, uint8_t digest[32])
{
    Ucm_TestHashType * hash = (Ucm_TestHashType *)context;

    (void)memset(digest, (uint8_t)(hash->sum ^ (hash->length & 0xFFU)), 32U);
    return CORE_E_OK;
}

static Crypto_EngineType ucm_testEngine = { 0U, sizeof(Ucm_TestHashType), NULL, NULL, NULL,
                                            ucm_testHashInit,  ucm_testHashUpdate, ucm_testHashFinish,
                                            NULL, NULL };

static Core_ErrorType ucm_testVerify(void * context, const uint8_t * certificate, uint32_t certificateLength,
                                     const uint8_t * data, uint32_t dataLength, const uint8_t * signature,
                                     uint32_t signatureLength)
{
    const uint8_t expected = (uint8_t)(ucm_testSum(data, dataLength) ^ ucm_testSum(certificate, certificateLength));

    (void)context;
    return ((signatureLength == 1U) && (signature[0] == expected)) ? CORE_E_OK : CORE_E_STATE_VIOLATION;
}

/* RAM backend for the update state, as in the persistency tests. */
typedef struct
{
    uint8_t data[PERSISTENCY_BLOCK_MAX * PERSISTENCY_BLOCK_SIZE];
} Ucm_TestRamType;

static Core_ErrorType ucm_testRamRead(void * context, uint32_t offset, uint8_t * data, uint32_t length)
{
    (void)memcpy(data, &((Ucm_TestRamType *)context)->data[offset], length);
    return CORE_E_OK;
}

static Core_ErrorType ucm_testRamWrite(void * context, uint32_t offset, const uint8_t * data, uint32_t length)
{
    (void)memcpy(&((Ucm_TestRamType *)context)->data[offset], data, length);
    return CORE_E_OK;
}

static Core_ErrorType ucm_testRamErase(void * context, uint32_t offset, uint32_t length)
{
    (void)memset(&((Ucm_TestRamType *)context)->data[offset], 0xFF, length);
    return CORE_E_OK;
}

static Core_ErrorType ucm_testRamFlush(void * context)
{
    (void)context;
    return CORE_E_OK;
}

/* Project port: two banks, counters for the boot switch calls, failure injection. */
typedef struct
{
    uint8_t bank[16U][UCM_TEST_BANK_SIZE]; /* Indexed by component id. */
    uint32_t activateCount;
    uint32_t confirmCount;
    uint32_t rollbackCount;
    uint8_t failWrite; /* write fails when set. */
    uint8_t failActivate; /* activate fails when set. */
} Ucm_TestPortType;

static Crypto_Type ucm_testCrypto;
static KeyM_Type ucm_testKeym;
static Ucm_TestRamType ucm_testRam;
static Persistency_Type ucm_testPersistency;
static Ucm_TestPortType ucm_testTarget;
static Ucm_Type ucm_testUcm;

static Core_ErrorType ucm_testWrite(void * context, uint16_t component, uint32_t offset, const uint8_t * data,
                                    uint32_t length)
{
    Ucm_TestPortType * target = (Ucm_TestPortType *)context;

    if ((target->failWrite != 0U) || (component >= 16U) || ((offset + length) > UCM_TEST_BANK_SIZE))
    {
        return CORE_E_COMMUNICATION_ERROR;
    }
    (void)memcpy(&target->bank[component][offset], data, length);
    return CORE_E_OK;
}

static Core_ErrorType ucm_testActivate(void * context)
{
    ((Ucm_TestPortType *)context)->activateCount++;
    return (((Ucm_TestPortType *)context)->failActivate != 0U) ? CORE_E_NOT_OK : CORE_E_OK;
}

static Core_ErrorType ucm_testConfirm(void * context)
{
    ((Ucm_TestPortType *)context)->confirmCount++;
    return CORE_E_OK;
}

static Core_ErrorType ucm_testRollback(void * context)
{
    ((Ucm_TestPortType *)context)->rollbackCount++;
    return CORE_E_OK;
}

static void ucm_testSetup(void)
{
    Persistency_PortType ramPort;
    Ucm_PortType port;

    ramPort.read = ucm_testRamRead;
    ramPort.write = ucm_testRamWrite;
    ramPort.erase = ucm_testRamErase;
    ramPort.flush = ucm_testRamFlush;
    ramPort.context = &ucm_testRam;
    ramPort.size = sizeof(ucm_testRam.data);

    port.write = ucm_testWrite;
    port.activate = ucm_testActivate;
    port.confirm = ucm_testConfirm;
    port.rollback = ucm_testRollback;
    port.verifySignature = ucm_testVerify;
    port.context = &ucm_testTarget;

    (void)memset(&ucm_testTarget, 0, sizeof(ucm_testTarget));
    (void)Crypto_Init(&ucm_testCrypto, &ucm_testEngine);
    (void)KeyM_Init(&ucm_testKeym, &ucm_testCrypto);
    (void)KeyM_TrustAnchorInstall(&ucm_testKeym, 0U, (const uint8_t *)UCM_TEST_CERT, sizeof(UCM_TEST_CERT) - 1U);
    (void)Persistency_Init(&ucm_testPersistency, &ramPort);
    (void)Ucm_Init(&ucm_testUcm, &ucm_testCrypto, &ucm_testKeym, &ucm_testPersistency, &port);
}

static void ucm_testWrite16(uint8_t * data, uint32_t offset, uint16_t value)
{
    data[offset] = (uint8_t)(value >> 8U);
    data[offset + 1U] = (uint8_t)value;
}

static void ucm_testWrite32(uint8_t * data, uint32_t offset, uint32_t value)
{
    data[offset] = (uint8_t)(value >> 24U);
    data[offset + 1U] = (uint8_t)(value >> 16U);
    data[offset + 2U] = (uint8_t)(value >> 8U);
    data[offset + 3U] = (uint8_t)value;
}

/* Image hash under the stub engine: every byte the same fold. */
static void ucm_testImageHash(const uint8_t * image, uint32_t length, uint8_t * digest)
{
    (void)memset(digest, (uint8_t)ucm_testSum(image, length), CRYPTO_SHA256_DIGEST_SIZE);
}

/* Builds a package with one component; the flags tamper with it. */
static uint32_t ucm_testPackage(uint8_t * package, const uint8_t * image, uint32_t imageLength, uint8_t badSignature,
                                uint8_t badHash, uint8_t badVersion)
{
    const uint8_t certificate[] = UCM_TEST_CERT;
    const uint32_t certificateLength = sizeof(certificate) - 1U;
    const uint32_t manifestLength = UCM_ENTRY_SIZE;
    const uint32_t signedLength = UCM_HEADER_SIZE + manifestLength;

    (void)memset(package, 0, UCM_HEADER_SIZE + manifestLength + certificateLength + 1U);
    ucm_testWrite32(package, 0U, 0x50575550U);
    ucm_testWrite16(package, 4U, (uint16_t)((badVersion != 0U) ? 2U : 1U));
    ucm_testWrite16(package, 6U, 1U);
    ucm_testWrite32(package, 8U, manifestLength);
    ucm_testWrite32(package, 12U, certificateLength);
    ucm_testWrite32(package, 16U, 1U);
    ucm_testWrite16(package, UCM_HEADER_SIZE, 7U);
    package[UCM_HEADER_SIZE + 2U] = UCM_SLOT_ANY;
    ucm_testWrite32(package, UCM_HEADER_SIZE + 4U, imageLength);
    ucm_testImageHash(image, imageLength, &package[UCM_HEADER_SIZE + 8U]);
    if (badHash != 0U)
    {
        package[UCM_HEADER_SIZE + 8U] ^= 0xFFU;
    }
    (void)memcpy(&package[signedLength], certificate, certificateLength);
    package[signedLength + certificateLength] =
        (uint8_t)(ucm_testSum(package, signedLength) ^ ucm_testSum(certificate, certificateLength));
    if (badSignature != 0U)
    {
        package[signedLength + certificateLength] ^= 0xFFU;
    }
    return signedLength + certificateLength + 1U;
}

static void ucm_package_body(void)
{
    uint8_t package[96U];
    uint8_t image[16U];
    uint32_t packageLength;
    Ucm_ComponentInfoType info;

    ucm_testSetup();
    (void)memset(image, 0x5AU, sizeof(image));
    packageLength = ucm_testPackage(package, image, sizeof(image), 0U, 0U, 0U);

    TEST_ASSERT(Ucm_GetState(NULL) == (uint8_t)UCM_STATE_IDLE);
    TEST_ASSERT(Ucm_GetRejectedCount(NULL) == 0U);
    TEST_ASSERT(Ucm_GetComponentCount(NULL) == 0U);
    TEST_ASSERT(Ucm_LoadPackage(&ucm_testUcm, package, packageLength) == CORE_E_OK);
    TEST_ASSERT(Ucm_GetComponentCount(&ucm_testUcm) == 1U);
    TEST_ASSERT(Ucm_GetComponent(&ucm_testUcm, 0U, &info) == CORE_E_OK);
    TEST_ASSERT((info.id == 7U) && (info.slot == UCM_SLOT_ANY) && (info.length == sizeof(image)));
    TEST_ASSERT(info.state == (uint8_t)UCM_COMPONENT_PENDING);
    TEST_ASSERT(Ucm_GetComponent(&ucm_testUcm, 1U, &info) == CORE_E_OUT_OF_RANGE);
    TEST_ASSERT(Ucm_GetComponent(NULL, 0U, &info) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Ucm_GetComponent(&ucm_testUcm, 0U, NULL) == CORE_E_INVALID_ARG);

    /* Nothing may be activated before every component is verified. */
    TEST_ASSERT(Ucm_Activate(&ucm_testUcm) == CORE_E_NOT_ALLOWED);

    /* Stream the image in two chunks. */
    TEST_ASSERT(Ucm_WriteImage(&ucm_testUcm, 9U, image, 1U) == CORE_E_NOT_FOUND);
    TEST_ASSERT(Ucm_WriteImage(&ucm_testUcm, 7U, NULL, 1U) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Ucm_WriteImage(&ucm_testUcm, 7U, &image[0], 6U) == CORE_E_OK);
    TEST_ASSERT(Ucm_WriteImage(&ucm_testUcm, 7U, &image[6], sizeof(image) - 6U) == CORE_E_OK);
    TEST_ASSERT(memcmp(ucm_testTarget.bank[UCM_TEST_COMPONENT_ID], image, sizeof(image)) == 0);
    TEST_ASSERT(Ucm_GetComponent(&ucm_testUcm, 0U, &info) == CORE_E_OK);
    TEST_ASSERT((info.state == (uint8_t)UCM_COMPONENT_WRITING) && (info.written == sizeof(image)));

    /* More bytes than the manifest length fail the component. */
    TEST_ASSERT(Ucm_WriteImage(&ucm_testUcm, 7U, image, 1U) == CORE_E_STATE_VIOLATION);
    TEST_ASSERT(Ucm_WriteImage(&ucm_testUcm, 7U, image, 1U) == CORE_E_NOT_ALLOWED);
    TEST_ASSERT(Ucm_VerifyImage(&ucm_testUcm, 7U) == CORE_E_STATE_VIOLATION);
    TEST_ASSERT(Ucm_GetRejectedCount(&ucm_testUcm) == 2U);
    TEST_ASSERT(Ucm_Activate(&ucm_testUcm) == CORE_E_NOT_ALLOWED);

    TEST_ASSERT(Ucm_LoadPackage(&ucm_testUcm, package, packageLength) == CORE_E_OK);
    ucm_testTarget.failWrite = 1U;
    TEST_ASSERT(Ucm_WriteImage(&ucm_testUcm, 7U, image, sizeof(image)) == CORE_E_COMMUNICATION_ERROR);
    ucm_testTarget.failWrite = 0U;
    TEST_ASSERT(Ucm_GetComponent(&ucm_testUcm, 0U, &info) == CORE_E_OK);
    TEST_ASSERT(info.state == (uint8_t)UCM_COMPONENT_FAILED);

    /* The complete flow: load, write, verify, activate, confirm. */
    TEST_ASSERT(Ucm_LoadPackage(&ucm_testUcm, package, packageLength) == CORE_E_OK);
    TEST_ASSERT(Ucm_WriteImage(&ucm_testUcm, 7U, image, sizeof(image)) == CORE_E_OK);
    TEST_ASSERT(Ucm_VerifyImage(&ucm_testUcm, 7U) == CORE_E_OK);
    TEST_ASSERT(Ucm_VerifyImage(&ucm_testUcm, 7U) == CORE_E_OK); /* Idempotent. */
    TEST_ASSERT(Ucm_GetComponent(&ucm_testUcm, 0U, &info) == CORE_E_OK);
    TEST_ASSERT(info.state == (uint8_t)UCM_COMPONENT_VERIFIED);
    TEST_ASSERT(Ucm_Confirm(&ucm_testUcm) == CORE_E_NOT_ALLOWED);
    TEST_ASSERT(Ucm_Rollback(&ucm_testUcm) == CORE_E_NOT_ALLOWED);
    ucm_testTarget.failActivate = 1U;
    TEST_ASSERT(Ucm_Activate(&ucm_testUcm) == CORE_E_COMMUNICATION_ERROR);
    TEST_ASSERT(Ucm_GetState(&ucm_testUcm) == (uint8_t)UCM_STATE_IDLE);
    ucm_testTarget.failActivate = 0U;
    TEST_ASSERT(Ucm_Activate(&ucm_testUcm) == CORE_E_OK);
    TEST_ASSERT(ucm_testTarget.activateCount == 2U);
    TEST_ASSERT(Ucm_GetState(&ucm_testUcm) == (uint8_t)UCM_STATE_ACTIVATED);
    TEST_ASSERT(Ucm_LoadPackage(&ucm_testUcm, package, packageLength) == CORE_E_BUSY);
    TEST_ASSERT(Ucm_Confirm(&ucm_testUcm) == CORE_E_OK);
    TEST_ASSERT(ucm_testTarget.confirmCount == 1U);
    TEST_ASSERT(Ucm_GetState(&ucm_testUcm) == (uint8_t)UCM_STATE_IDLE);
    TEST_ASSERT(Ucm_GetComponentCount(&ucm_testUcm) == 0U);
}

static void ucm_reject_body(void)
{
    uint8_t package[96U];
    uint8_t image[4U];
    uint32_t packageLength;

    ucm_testSetup();
    (void)memset(image, 0x11U, sizeof(image));

    packageLength = ucm_testPackage(package, image, sizeof(image), 0U, 0U, 0U);
    TEST_ASSERT(Ucm_LoadPackage(&ucm_testUcm, NULL, packageLength) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Ucm_LoadPackage(&ucm_testUcm, package, 4U) == CORE_E_STATE_VIOLATION);
    package[0] ^= 0xFFU;
    TEST_ASSERT(Ucm_LoadPackage(&ucm_testUcm, package, packageLength) == CORE_E_STATE_VIOLATION);
    package[0] ^= 0xFFU;
    TEST_ASSERT(Ucm_LoadPackage(&ucm_testUcm, package, packageLength - 1U) == CORE_E_STATE_VIOLATION);

    packageLength = ucm_testPackage(package, image, sizeof(image), 0U, 0U, 1U);
    TEST_ASSERT(Ucm_LoadPackage(&ucm_testUcm, package, packageLength) == CORE_E_NOT_SUPPORTED);

    packageLength = ucm_testPackage(package, image, sizeof(image), 1U, 0U, 0U);
    TEST_ASSERT(Ucm_LoadPackage(&ucm_testUcm, package, packageLength) == CORE_E_STATE_VIOLATION);
    TEST_ASSERT(Ucm_GetComponentCount(&ucm_testUcm) == 0U);
    TEST_ASSERT(Ucm_GetRejectedCount(&ucm_testUcm) == 5U);

    /* A wrong image hash is caught at verification, never activated. */
    packageLength = ucm_testPackage(package, image, sizeof(image), 0U, 1U, 0U);
    TEST_ASSERT(Ucm_LoadPackage(&ucm_testUcm, package, packageLength) == CORE_E_OK);
    TEST_ASSERT(Ucm_WriteImage(&ucm_testUcm, 7U, image, sizeof(image)) == CORE_E_OK);
    TEST_ASSERT(Ucm_VerifyImage(&ucm_testUcm, 7U) == CORE_E_STATE_VIOLATION);
    TEST_ASSERT(Ucm_Activate(&ucm_testUcm) == CORE_E_NOT_ALLOWED);
    TEST_ASSERT(ucm_testTarget.activateCount == 0U);

    /* A truncated image fails the length check. */
    packageLength = ucm_testPackage(package, image, sizeof(image), 0U, 0U, 0U);
    TEST_ASSERT(Ucm_LoadPackage(&ucm_testUcm, package, packageLength) == CORE_E_OK);
    TEST_ASSERT(Ucm_WriteImage(&ucm_testUcm, 7U, image, sizeof(image) - 1U) == CORE_E_OK);
    TEST_ASSERT(Ucm_VerifyImage(&ucm_testUcm, 7U) == CORE_E_STATE_VIOLATION);
    TEST_ASSERT(Ucm_WriteImage(&ucm_testUcm, 9U, image, 1U) == CORE_E_NOT_FOUND);
    TEST_ASSERT(Ucm_VerifyImage(&ucm_testUcm, 9U) == CORE_E_NOT_FOUND);
}

static void ucm_state_body(void)
{
    uint8_t package[96U];
    uint8_t image[8U];
    uint32_t packageLength;
    Persistency_PortType ramPort;
    Ucm_PortType port;
    Ucm_Type fresh;

    ucm_testSetup();
    (void)memset(image, 0x22U, sizeof(image));
    packageLength = ucm_testPackage(package, image, sizeof(image), 0U, 0U, 0U);

    /* An activated update survives a reset; the next boot rolls back. */
    TEST_ASSERT(Ucm_LoadPackage(&ucm_testUcm, package, packageLength) == CORE_E_OK);
    TEST_ASSERT(Ucm_WriteImage(&ucm_testUcm, 7U, image, sizeof(image)) == CORE_E_OK);
    TEST_ASSERT(Ucm_VerifyImage(&ucm_testUcm, 7U) == CORE_E_OK);
    TEST_ASSERT(Ucm_Activate(&ucm_testUcm) == CORE_E_OK);

    ramPort.read = ucm_testRamRead;
    ramPort.write = ucm_testRamWrite;
    ramPort.erase = ucm_testRamErase;
    ramPort.flush = ucm_testRamFlush;
    ramPort.context = &ucm_testRam;
    ramPort.size = sizeof(ucm_testRam.data);
    port.write = ucm_testWrite;
    port.activate = ucm_testActivate;
    port.confirm = ucm_testConfirm;
    port.rollback = ucm_testRollback;
    port.verifySignature = ucm_testVerify;
    port.context = &ucm_testTarget;

    TEST_ASSERT(Persistency_Init(&ucm_testPersistency, &ramPort) == CORE_E_OK);
    TEST_ASSERT(Ucm_Init(&fresh, &ucm_testCrypto, &ucm_testKeym, &ucm_testPersistency, &port) == CORE_E_OK);
    TEST_ASSERT(Ucm_GetState(&fresh) == (uint8_t)UCM_STATE_ACTIVATED);
    TEST_ASSERT(Ucm_Rollback(&fresh) == CORE_E_OK);
    TEST_ASSERT(ucm_testTarget.rollbackCount == 1U);
    TEST_ASSERT(Ucm_GetState(&fresh) == (uint8_t)UCM_STATE_IDLE);

    /* Without a persistency service the state lives in RAM only. */
    TEST_ASSERT(Ucm_Init(&fresh, &ucm_testCrypto, &ucm_testKeym, NULL, &port) == CORE_E_OK);
    TEST_ASSERT(Ucm_GetState(&fresh) == (uint8_t)UCM_STATE_IDLE);
    TEST_ASSERT(Ucm_Init(NULL, &ucm_testCrypto, &ucm_testKeym, NULL, &port) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Ucm_Init(&fresh, NULL, &ucm_testKeym, NULL, &port) == CORE_E_INVALID_ARG);
    port.verifySignature = NULL;
    TEST_ASSERT(Ucm_Init(&fresh, &ucm_testCrypto, &ucm_testKeym, NULL, &port) == CORE_E_INVALID_ARG);

    /* Calls before Ucm_Init are refused. */
    (void)memset(&fresh, 0, sizeof(fresh));
    TEST_ASSERT(Ucm_LoadPackage(&fresh, package, packageLength) == CORE_E_NOT_INITIALIZED);
    TEST_ASSERT(Ucm_WriteImage(&fresh, 7U, image, sizeof(image)) == CORE_E_NOT_INITIALIZED);
    TEST_ASSERT(Ucm_VerifyImage(&fresh, 7U) == CORE_E_NOT_INITIALIZED);
    TEST_ASSERT(Ucm_Activate(&fresh) == CORE_E_NOT_INITIALIZED);
    TEST_ASSERT(Ucm_Confirm(&fresh) == CORE_E_NOT_INITIALIZED);
    TEST_ASSERT(Ucm_Rollback(&fresh) == CORE_E_NOT_INITIALIZED);
}

int test_ucm(void)
{
    return Test_RunSuite("Ucm package", ucm_package_body) + Test_RunSuite("Ucm reject", ucm_reject_body) +
           Test_RunSuite("Ucm state", ucm_state_body);
}
