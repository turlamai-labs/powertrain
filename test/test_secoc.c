/**
 * @file test_secoc.c
 * @module Test
 * @brief Unit tests of the secure on-board communication on Ethernet.
 * @srs SRS_SecOC_00001, SRS_SecOC_00002, SRS_SecOC_00003, SRS_SecOC_00004,
 *      SRS_SecOC_00005, SRS_SecOC_00006, SRS_Sm_00010
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */
#include <string.h>

#include "Core_Error.h"
#include "Crypto.h"
#include "SecOC.h"
#include "SomeIp.h"
#include "harness.h"
#include "tests.h"

#define SECOC_TEST_SERVICE 0x1103U
#define SECOC_TEST_METHOD 0x0001U
#define SECOC_TEST_CLIENT 0x0001U
#define SECOC_TEST_FRAME_MAX 4U
#define SECOC_TEST_TAG 8U
#define SECOC_TEST_PAYLOAD "secoc"

/* Captured frame of the loopback transport. */
typedef struct
{
    uint32_t length;
    uint8_t data[SOMEIP_HEADER_SIZE + SM_MESSAGE_PAYLOAD_MAX + SM_SECURITY_EXTRA];
} SecOC_TestFrameType;

/* Loopback transport: the test feeds the captured frame back. */
typedef struct
{
    SecOC_TestFrameType frames[SECOC_TEST_FRAME_MAX];
    uint32_t count;
} SecOC_TestTransportType;

static SecOC_TestTransportType secoc_testTransport;
static Sm_BindingType secoc_testBinding;
static Sm_SkeletonType secoc_testSkeleton;
static Sm_ProxyType secoc_testProxy;
static Crypto_Type secoc_testCrypto;
static SecOC_Type secoc_testSecoc;
static SecOC_Type secoc_testPeer;

/* Deterministic CMAC for the tests: folds every block into the key. */
static Core_ErrorType secoc_testCmac(const uint8_t key[16], const uint8_t * input, uint32_t length, uint8_t mac[16])
{
    for (uint32_t index = 0U; index < 16U; index++)
    {
        uint8_t sum = 0U;

        for (uint32_t offset = index; offset < length; offset += 16U)
        {
            sum = (uint8_t)(sum ^ input[offset]);
        }
        mac[index] = (uint8_t)(key[index] ^ sum ^ (length & 0xFFU));
    }
    return CORE_E_OK;
}

static Crypto_EngineType secoc_testEngine = { 0U, 0U, NULL, secoc_testCmac, NULL, NULL, NULL, NULL, NULL, NULL };

static Core_ErrorType secoc_testSend(void * context, const uint8_t * message, uint32_t length)
{
    SecOC_TestTransportType * transport = (SecOC_TestTransportType *)context;

    if ((transport->count < SECOC_TEST_FRAME_MAX) && (length <= sizeof(transport->frames[0].data)))
    {
        transport->frames[transport->count].length = length;
        (void)memcpy(transport->frames[transport->count].data, message, length);
        transport->count++;
    }
    return CORE_E_OK;
}

/* Feeds the captured frames back to the binding. */
static void secoc_testPump(void)
{
    while (secoc_testTransport.count != 0U)
    {
        SecOC_TestFrameType frame = secoc_testTransport.frames[0];

        for (uint32_t index = 1U; index < secoc_testTransport.count; index++)
        {
            secoc_testTransport.frames[index - 1U] = secoc_testTransport.frames[index];
        }
        secoc_testTransport.count--;
        (void)Sm_BindingReceive(&secoc_testBinding, frame.data, frame.length);
    }
}

static void secoc_testSetup(void)
{
    const uint8_t key[16] = { 0U, 1U, 2U, 3U, 4U, 5U, 6U, 7U, 8U, 9U, 10U, 11U, 12U, 13U, 14U, 15U };
    Sm_ServiceIdType service;

    (void)memset(&secoc_testTransport, 0, sizeof(secoc_testTransport));
    TEST_ASSERT(Crypto_Init(&secoc_testCrypto, &secoc_testEngine) == CORE_E_OK);
    TEST_ASSERT(Crypto_KeyImport(&secoc_testCrypto, 0U, key, sizeof(key),
                                  CRYPTO_KEY_USAGE_MAC_GENERATE | CRYPTO_KEY_USAGE_MAC_VERIFY) == CORE_E_OK);
    TEST_ASSERT(SecOC_Init(&secoc_testSecoc, &secoc_testCrypto, 0U, SECOC_TEST_TAG) == CORE_E_OK);
    TEST_ASSERT(SecOC_Init(&secoc_testPeer, &secoc_testCrypto, 0U, SECOC_TEST_TAG) == CORE_E_OK);

    service.service = SECOC_TEST_SERVICE;
    service.instance = 1U;
    TEST_ASSERT(Sm_BindingInit(&secoc_testBinding, secoc_testSend, &secoc_testTransport) == CORE_E_OK);
    TEST_ASSERT(Sm_SkeletonCreate(&secoc_testSkeleton, service, 1U) == CORE_E_OK);
    TEST_ASSERT(Sm_BindingRegisterSkeleton(&secoc_testBinding, &secoc_testSkeleton) == CORE_E_OK);
    TEST_ASSERT(Sm_SkeletonSetOffered(&secoc_testSkeleton, 1U) == CORE_E_OK);
    TEST_ASSERT(Sm_ProxyCreate(&secoc_testProxy, service, SECOC_TEST_CLIENT, 1U) == CORE_E_OK);
    TEST_ASSERT(Sm_BindingRegisterProxy(&secoc_testBinding, &secoc_testProxy) == CORE_E_OK);
    TEST_ASSERT(Sm_ProxySetAvailable(&secoc_testProxy, 1U) == CORE_E_OK);
}

static void secoc_init_body(void)
{
    TEST_ASSERT(SecOC_Init(NULL, &secoc_testCrypto, 0U, SECOC_TEST_TAG) == CORE_E_INVALID_ARG);
    TEST_ASSERT(SecOC_Init(&secoc_testSecoc, NULL, 0U, SECOC_TEST_TAG) == CORE_E_INVALID_ARG);
    TEST_ASSERT(SecOC_Init(&secoc_testSecoc, &secoc_testCrypto, 0U, 0U) == CORE_E_OUT_OF_RANGE);
    TEST_ASSERT(SecOC_Init(&secoc_testSecoc, &secoc_testCrypto, 0U, SECOC_AUTHENTICATOR_MAX + 1U)
                == CORE_E_OUT_OF_RANGE);
    TEST_ASSERT(SecOC_Init(&secoc_testSecoc, &secoc_testCrypto, 0U, SECOC_AUTHENTICATOR_MAX) == CORE_E_OK);
    TEST_ASSERT(SecOC_GetDropCount(&secoc_testSecoc) == 0U);
    TEST_ASSERT(SecOC_GetDropCount(NULL) == 0U);
}

static void secoc_protect_body(void)
{
    uint8_t protectedFrame[32U];
    uint32_t protectedLength = 0U;

    secoc_testSetup();
    TEST_ASSERT(SecOC_Protect(NULL, (const uint8_t *)"a", 1U, protectedFrame, sizeof(protectedFrame),
                              &protectedLength) == CORE_E_INVALID_ARG);
    TEST_ASSERT(SecOC_Protect(&secoc_testSecoc, NULL, 1U, protectedFrame, sizeof(protectedFrame), &protectedLength)
                == CORE_E_INVALID_ARG);
    TEST_ASSERT(SecOC_Protect(&secoc_testSecoc, (const uint8_t *)"a", 1U, protectedFrame, 8U, &protectedLength)
                == CORE_E_RESOURCE_UNAVAILABLE);
    TEST_ASSERT(SecOC_Protect(&secoc_testSecoc, (const uint8_t *)SECOC_TEST_PAYLOAD, 5U, protectedFrame,
                              sizeof(protectedFrame), &protectedLength) == CORE_E_OK);
    /* Message, 4 bytes freshness, truncated CMAC. */
    TEST_ASSERT(protectedLength == (5U + SECOC_FRESHNESS_SIZE + SECOC_TEST_TAG));
    TEST_ASSERT(memcmp(protectedFrame, SECOC_TEST_PAYLOAD, 5U) == 0);
    TEST_ASSERT(protectedFrame[5] == 0U);
    TEST_ASSERT(protectedFrame[8] == 1U); /* Freshness counts from 1. */

    /* Not initialized: the structure was cleared by a failed init. */
    (void)memset(&secoc_testSecoc, 0, sizeof(secoc_testSecoc));
    TEST_ASSERT(SecOC_Protect(&secoc_testSecoc, (const uint8_t *)"a", 1U, protectedFrame, sizeof(protectedFrame),
                              &protectedLength) == CORE_E_NOT_INITIALIZED);
}

static void secoc_verify_body(void)
{
    uint8_t frame[32U];
    uint8_t plain[32U];
    uint32_t frameLength = 0U;
    uint32_t plainLength = 0U;

    secoc_testSetup();
    TEST_ASSERT(SecOC_Verify(NULL, frame, 1U, plain, sizeof(plain), &plainLength) == CORE_E_INVALID_ARG);
    TEST_ASSERT(SecOC_Verify(&secoc_testSecoc, frame, 1U, plain, sizeof(plain), &plainLength)
                == CORE_E_STATE_VIOLATION); /* Too short for the appended fields. */
    TEST_ASSERT(SecOC_GetDropCount(&secoc_testSecoc) == 1U);

    /* Round trip between two instances sharing the key. */
    TEST_ASSERT(SecOC_Protect(&secoc_testSecoc, (const uint8_t *)SECOC_TEST_PAYLOAD, 5U, frame, sizeof(frame),
                              &frameLength) == CORE_E_OK);
    TEST_ASSERT(SecOC_Verify(&secoc_testPeer, frame, frameLength, plain, 4U, &plainLength)
                == CORE_E_RESOURCE_UNAVAILABLE);
    TEST_ASSERT(SecOC_Verify(&secoc_testPeer, frame, frameLength, plain, sizeof(plain), &plainLength) == CORE_E_OK);
    TEST_ASSERT(plainLength == 5U);
    TEST_ASSERT(memcmp(plain, SECOC_TEST_PAYLOAD, 5U) == 0);

    /* Replay of the same frame. */
    TEST_ASSERT(SecOC_Verify(&secoc_testPeer, frame, frameLength, plain, sizeof(plain), &plainLength)
                == CORE_E_STATE_VIOLATION);

    /* Tampered payload. */
    TEST_ASSERT(SecOC_Protect(&secoc_testSecoc, (const uint8_t *)SECOC_TEST_PAYLOAD, 5U, frame, sizeof(frame),
                              &frameLength) == CORE_E_OK);
    frame[0] ^= 0xFFU;
    TEST_ASSERT(SecOC_Verify(&secoc_testPeer, frame, frameLength, plain, sizeof(plain), &plainLength)
                == CORE_E_STATE_VIOLATION);
    TEST_ASSERT(SecOC_GetDropCount(&secoc_testPeer) == 2U);

    /* Tampered authenticator. */
    TEST_ASSERT(SecOC_Protect(&secoc_testSecoc, (const uint8_t *)SECOC_TEST_PAYLOAD, 5U, frame, sizeof(frame),
                              &frameLength) == CORE_E_OK);
    frame[frameLength - 1U] ^= 0x01U;
    TEST_ASSERT(SecOC_Verify(&secoc_testPeer, frame, frameLength, plain, sizeof(plain), &plainLength)
                == CORE_E_STATE_VIOLATION);

    /* The sender restarted: the receiver must lower its freshness. */
    TEST_ASSERT(SecOC_Init(&secoc_testSecoc, &secoc_testCrypto, 0U, SECOC_TEST_TAG) == CORE_E_OK);
    TEST_ASSERT(SecOC_Protect(&secoc_testSecoc, (const uint8_t *)SECOC_TEST_PAYLOAD, 5U, frame, sizeof(frame),
                              &frameLength) == CORE_E_OK);
    TEST_ASSERT(SecOC_Verify(&secoc_testPeer, frame, frameLength, plain, sizeof(plain), &plainLength)
                == CORE_E_STATE_VIOLATION);
    TEST_ASSERT(SecOC_SetReceiveFreshness(NULL, 0U) == CORE_E_INVALID_ARG);
    TEST_ASSERT(SecOC_SetReceiveFreshness(&secoc_testPeer, 0U) == CORE_E_OK);
}

static void secoc_binding_body(void)
{
    uint8_t payload[4U] = { 1U, 2U, 3U, 4U };
    uint8_t reply[SM_PROXY_REPLY_SIZE];

    uint32_t requestId = 0U;
    SomeIp_HeaderType header;
    uint32_t plainLength = 0U;

    secoc_testSetup();
    TEST_ASSERT(SecOC_Bind(NULL, &secoc_testBinding) == CORE_E_INVALID_ARG);
    TEST_ASSERT(SecOC_Bind(&secoc_testSecoc, NULL) == CORE_E_INVALID_ARG);
    TEST_ASSERT(SecOC_Bind(&secoc_testSecoc, &secoc_testBinding) == CORE_E_OK);

    /* The hook pair must be complete. */
    TEST_ASSERT(Sm_BindingSetSecurity(&secoc_testBinding, NULL, secoc_testBinding.verify, NULL)
                == CORE_E_INVALID_ARG);
    TEST_ASSERT(Sm_BindingSetSecurity(NULL, NULL, NULL, NULL) == CORE_E_INVALID_ARG);

    /* A request is sent with freshness and authenticator appended. */
    TEST_ASSERT(Sm_ProxyRequest(&secoc_testProxy, SECOC_TEST_METHOD, payload, sizeof(payload), 10U, &requestId) == CORE_E_OK);
    TEST_ASSERT(secoc_testTransport.count == 1U);
    TEST_ASSERT(secoc_testTransport.frames[0].length == (SOMEIP_HEADER_SIZE + sizeof(payload)
                                                         + SECOC_FRESHNESS_SIZE + SECOC_TEST_TAG));

    /* Tampered frame: dropped before it reaches the skeleton. */
    secoc_testTransport.frames[0].data[SOMEIP_HEADER_SIZE] ^= 0xFFU;
    secoc_testPump();
    TEST_ASSERT(SecOC_GetDropCount(&secoc_testSecoc) == 1U);
    TEST_ASSERT(Sm_SkeletonGetRequest(&secoc_testSkeleton, &header, reply, sizeof(reply), &plainLength)
                == CORE_E_BUSY); /* Nothing reached the skeleton. */

    /* Untampered request: delivered to the skeleton. */
    TEST_ASSERT(Sm_ProxyRequest(&secoc_testProxy, SECOC_TEST_METHOD, payload, sizeof(payload), 10U, &requestId) == CORE_E_OK);
    secoc_testPump();
    TEST_ASSERT(Sm_SkeletonGetRequest(&secoc_testSkeleton, &header, reply, sizeof(reply), &plainLength) == CORE_E_OK);
    TEST_ASSERT(plainLength == sizeof(payload));
    TEST_ASSERT(memcmp(reply, payload, sizeof(payload)) == 0);
    TEST_ASSERT(header.requestId == requestId);

    /* Removing the protection sends plain messages again. */
    TEST_ASSERT(Sm_BindingSetSecurity(&secoc_testBinding, NULL, NULL, NULL) == CORE_E_OK);
    TEST_ASSERT(Sm_ProxyRequest(&secoc_testProxy, SECOC_TEST_METHOD, payload, sizeof(payload), 10U, &requestId) == CORE_E_OK);
    TEST_ASSERT(secoc_testTransport.frames[secoc_testTransport.count - 1U].length
                == (SOMEIP_HEADER_SIZE + sizeof(payload)));
}

int test_secoc(void)
{
    (void)Test_RunSuite("secoc_init", secoc_init_body);
    (void)Test_RunSuite("secoc_protect", secoc_protect_body);
    (void)Test_RunSuite("secoc_verify", secoc_verify_body);
    (void)Test_RunSuite("secoc_binding", secoc_binding_body);
    return Test_GetFailures();
}
