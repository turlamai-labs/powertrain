/**
 * @file test_sm.c
 * @module Test
 * @brief Unit tests of the SOME/IP service runtime.
 * @srs SRS_Sm_00001, SRS_Sm_00002, SRS_Sm_00003, SRS_Sm_00004, SRS_Sm_00005,
 *      SRS_Sm_00006, SRS_Sm_00007, SRS_Sm_00008, SRS_Sm_00009
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */
#include <string.h>

#include "Core_Error.h"
#include "Log.h"
#include "Sm.h"
#include "SomeIp.h"
#include "harness.h"
#include "tests.h"

#define SM_TEST_SERVICE 0x1102U
#define SM_TEST_METHOD 0x0001U
#define SM_TEST_EVENT 0x8001U
#define SM_TEST_CLIENT 0x0001U
#define SM_TEST_CLIENT2 0x0002U
#define SM_TEST_FRAME_MAX 8U

/* Captured frame of the loopback transport. */
typedef struct
{
    uint32_t length;
    uint8_t data[SOMEIP_HEADER_SIZE + SM_MESSAGE_PAYLOAD_MAX];
} Sm_TestFrameType;

/* Loopback transport: every sent frame is captured, the test feeds it back. */
typedef struct
{
    Sm_TestFrameType frames[SM_TEST_FRAME_MAX];
    uint32_t count;
    uint32_t failAfter; /* Every send after this many frames fails. */
    uint32_t sent;
} Sm_TestTransportType;

static Sm_TestTransportType sm_testTransport;
static Sm_BindingType sm_testBinding;
static Sm_SkeletonType sm_testSkeleton;
static Sm_ProxyType sm_testProxy;
static Sm_ProxyType sm_testProxy2;

static Core_ErrorType sm_testSend(void * context, const uint8_t * message, uint32_t length)
{
    Sm_TestTransportType * transport = (Sm_TestTransportType *)context;
    Core_ErrorType result = CORE_E_COMMUNICATION_ERROR;

    (void)context;
    if (transport->sent < transport->failAfter)
    {
        transport->sent++;
        if ((transport->count < SM_TEST_FRAME_MAX) && (length <= sizeof(transport->frames[0].data)))
        {
            transport->frames[transport->count].length = length;
            (void)memcpy(transport->frames[transport->count].data, message, length);
            transport->count++;
        }
        result = CORE_E_OK;
    }
    else
    {
        transport->sent++;
    }

    return result;
}

/* Feeds every captured frame back to the binding, as the transport would. */
static void sm_testPump(void)
{
    while (sm_testTransport.count != 0U)
    {
        Sm_TestFrameType frame;

        frame = sm_testTransport.frames[0];
        for (uint32_t index = 1U; index < sm_testTransport.count; index++)
        {
            sm_testTransport.frames[index - 1U] = sm_testTransport.frames[index];
        }
        sm_testTransport.count--;
        (void)Sm_BindingReceive(&sm_testBinding, frame.data, frame.length);
    }
}

static void sm_testSetup(void)
{
    Sm_ServiceIdType service;

    (void)memset(&sm_testTransport, 0, sizeof(sm_testTransport));
    sm_testTransport.failAfter = 0xFFFFFFFFU;
    service.service = SM_TEST_SERVICE;
    service.instance = 1U;
    (void)Sm_BindingInit(&sm_testBinding, sm_testSend, &sm_testTransport);
    (void)Sm_SkeletonCreate(&sm_testSkeleton, service, 1U);
    (void)Sm_BindingRegisterSkeleton(&sm_testBinding, &sm_testSkeleton);
    (void)Sm_SkeletonSetOffered(&sm_testSkeleton, 1U);
    (void)Sm_ProxyCreate(&sm_testProxy, service, SM_TEST_CLIENT, 1U);
    (void)Sm_BindingRegisterProxy(&sm_testBinding, &sm_testProxy);
    (void)Sm_ProxySetAvailable(&sm_testProxy, 1U);
    (void)Sm_ProxyCreate(&sm_testProxy2, service, SM_TEST_CLIENT2, 1U);
    (void)Sm_BindingRegisterProxy(&sm_testBinding, &sm_testProxy2);
    (void)Sm_ProxySetAvailable(&sm_testProxy2, 1U);
}

static void sm_binding_body(void)
{
    Sm_ProxyType proxies[SM_BINDING_PROXY_MAX];
    Sm_ServiceIdType service;

    sm_testSetup();
    TEST_ASSERT(Sm_BindingInit(NULL, sm_testSend, NULL) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Sm_BindingInit(&sm_testBinding, NULL, NULL) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Sm_BindingInit(&sm_testBinding, sm_testSend, NULL) == CORE_E_OK);

    service.service = 3U;
    service.instance = 1U;
    for (uint32_t index = 0U; index < SM_BINDING_PROXY_MAX; index++)
    {
        (void)Sm_ProxyCreate(&proxies[index], service, (uint16_t)index, 1U);
        TEST_ASSERT(Sm_BindingRegisterProxy(&sm_testBinding, &proxies[index]) == CORE_E_OK);
    }
    TEST_ASSERT(Sm_BindingRegisterProxy(&sm_testBinding, &proxies[0]) == CORE_E_OK); /* Idempotent. */
    TEST_ASSERT(Sm_BindingRegisterProxy(NULL, &proxies[0]) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Sm_BindingRegisterProxy(&sm_testBinding, NULL) == CORE_E_INVALID_ARG);
    TEST_ASSERT(sm_testBinding.proxyCount == SM_BINDING_PROXY_MAX);

    /* Removing from the middle keeps the order of the others. */
    TEST_ASSERT(Sm_BindingUnregisterProxy(&sm_testBinding, &proxies[1]) == CORE_E_OK);
    TEST_ASSERT(Sm_BindingUnregisterProxy(&sm_testBinding, &proxies[1]) == CORE_E_NOT_FOUND);
    TEST_ASSERT(sm_testBinding.proxies[0] == &proxies[0]);
    TEST_ASSERT(sm_testBinding.proxies[1] == &proxies[2]);
    TEST_ASSERT(proxies[1].binding == NULL);
    TEST_ASSERT(Sm_BindingUnregisterProxy(&sm_testBinding, &sm_testProxy) == CORE_E_NOT_FOUND);
}

static void sm_request_body(void)
{
    uint32_t requestId = 0U;
    uint8_t buffer[SM_MESSAGE_PAYLOAD_MAX];
    uint32_t length = 0U;
    uint8_t returnCode = 0xFFU;
    SomeIp_HeaderType header = { 0 };

    sm_testSetup();

    /* A method call reaches the skeleton with the proxy's identifiers. */
    TEST_ASSERT(Sm_ProxyRequest(&sm_testProxy, SM_TEST_METHOD, (const uint8_t *)"ping", 4U, 10U, &requestId)
                == CORE_E_OK);
    TEST_ASSERT(requestId == (((uint32_t)SM_TEST_CLIENT << 16) | 1U));
    TEST_ASSERT(sm_testTransport.count == 1U);
    TEST_ASSERT(sm_testTransport.frames[0].length == (SOMEIP_HEADER_SIZE + 4U));
    sm_testPump();
    TEST_ASSERT(sm_testSkeleton.requestCount == 1U);
    TEST_ASSERT(Sm_SkeletonGetRequest(&sm_testSkeleton, &header, buffer, sizeof(buffer), &length) == CORE_E_OK);
    TEST_ASSERT(header.messageId == (((uint32_t)SM_TEST_SERVICE << 16) | SM_TEST_METHOD));
    TEST_ASSERT(header.requestId == requestId);
    TEST_ASSERT(header.messageType == (uint8_t)SOMEIP_MESSAGE_REQUEST);
    TEST_ASSERT(header.interfaceVersion == 1U);
    TEST_ASSERT(length == 4U);
    TEST_ASSERT(memcmp(buffer, "ping", 4U) == 0);
    TEST_ASSERT(Sm_SkeletonGetRequest(&sm_testSkeleton, &header, buffer, sizeof(buffer), &length) == CORE_E_BUSY);

    /* No response yet, then the response clears the slot. */
    TEST_ASSERT(Sm_ProxyGetReply(&sm_testProxy, requestId, &returnCode, buffer, sizeof(buffer), &length)
                == CORE_E_BUSY);
    TEST_ASSERT(Sm_SkeletonSendResponse(&sm_testSkeleton, &header, SOMEIP_RETURN_E_OK, (const uint8_t *)"pong", 4U)
                == CORE_E_OK);
    sm_testPump();
    TEST_ASSERT(Sm_ProxyGetReply(&sm_testProxy, requestId, &returnCode, buffer, sizeof(buffer), &length) == CORE_E_OK);
    TEST_ASSERT(returnCode == (uint8_t)SOMEIP_RETURN_E_OK);
    TEST_ASSERT(length == 4U);
    TEST_ASSERT(memcmp(buffer, "pong", 4U) == 0);
    TEST_ASSERT(Sm_ProxyGetReply(&sm_testProxy, requestId, &returnCode, buffer, sizeof(buffer), &length)
                == CORE_E_NOT_FOUND);

    /* The response of a service method error is an error message. */
    TEST_ASSERT(Sm_ProxyRequest(&sm_testProxy, SM_TEST_METHOD, NULL, 0U, 10U, &requestId) == CORE_E_OK);
    TEST_ASSERT(requestId == (((uint32_t)SM_TEST_CLIENT << 16) | 2U)); /* Session counts up. */
    sm_testPump();
    TEST_ASSERT(Sm_SkeletonGetRequest(&sm_testSkeleton, &header, buffer, sizeof(buffer), &length) == CORE_E_OK);
    TEST_ASSERT(length == 0U);
    TEST_ASSERT(Sm_SkeletonSendResponse(&sm_testSkeleton, &header, SOMEIP_RETURN_E_UNKNOWN_METHOD, NULL, 0U)
                == CORE_E_OK);
    TEST_ASSERT(sm_testTransport.frames[0].data[14] == (uint8_t)SOMEIP_MESSAGE_ERROR);
    TEST_ASSERT(sm_testTransport.frames[0].data[15] == (uint8_t)SOMEIP_RETURN_E_UNKNOWN_METHOD);
    sm_testPump();
    TEST_ASSERT(Sm_ProxyGetReply(&sm_testProxy, requestId, &returnCode, buffer, sizeof(buffer), &length)
                == CORE_E_NOT_OK);
    TEST_ASSERT(returnCode == (uint8_t)SOMEIP_RETURN_E_UNKNOWN_METHOD);
    TEST_ASSERT(length == 0U);

    /* A buffer that is too small keeps the response. */
    TEST_ASSERT(Sm_ProxyRequest(&sm_testProxy, SM_TEST_METHOD, NULL, 0U, 10U, &requestId) == CORE_E_OK);
    sm_testPump();
    TEST_ASSERT(Sm_SkeletonGetRequest(&sm_testSkeleton, &header, buffer, sizeof(buffer), &length) == CORE_E_OK);
    TEST_ASSERT(Sm_SkeletonGetRequest(&sm_testSkeleton, &header, buffer, 3U, &length) == CORE_E_BUSY);
    TEST_ASSERT(Sm_SkeletonSendResponse(&sm_testSkeleton, &header, SOMEIP_RETURN_E_OK, (const uint8_t *)"12345", 5U)
                == CORE_E_OK);
    sm_testPump();
    TEST_ASSERT(Sm_ProxyGetReply(&sm_testProxy, requestId, &returnCode, buffer, 4U, &length) == CORE_E_OUT_OF_RANGE);
    TEST_ASSERT(Sm_ProxyGetReply(&sm_testProxy, requestId, NULL, buffer, 5U, &length) == CORE_E_OK);
    TEST_ASSERT(Sm_ProxyGetReply(&sm_testProxy, requestId, &returnCode, buffer, sizeof(buffer), &length)
                == CORE_E_NOT_FOUND);

    /* Fire and forget is delivered and not answered. */
    TEST_ASSERT(Sm_ProxySendNoReturn(&sm_testProxy, SM_TEST_METHOD, (const uint8_t *)"set", 3U) == CORE_E_OK);
    sm_testPump();
    TEST_ASSERT(Sm_SkeletonGetRequest(&sm_testSkeleton, &header, buffer, sizeof(buffer), &length) == CORE_E_OK);
    TEST_ASSERT(header.messageType == (uint8_t)SOMEIP_MESSAGE_REQUEST_NO_RETURN);
    TEST_ASSERT(Sm_SkeletonSendResponse(&sm_testSkeleton, &header, SOMEIP_RETURN_E_OK, NULL, 0U) == CORE_E_OK);
    TEST_ASSERT(sm_testTransport.count == 0U);
}

static void sm_reject_body(void)
{
    uint32_t requestId = 0U;
    uint8_t buffer[SM_MESSAGE_PAYLOAD_MAX];
    uint32_t length = 0U;
    uint8_t returnCode = 0U;
    SomeIp_HeaderType header = { 0 };
    Sm_ServiceIdType unknown;

    sm_testSetup();

    /* A service nobody offers is answered with E_UNKNOWN_SERVICE. */
    unknown.service = 0x9999U;
    unknown.instance = 1U;
    sm_testProxy2.service = unknown;
    TEST_ASSERT(Sm_ProxyRequest(&sm_testProxy2, SM_TEST_METHOD, NULL, 0U, 0U, &requestId) == CORE_E_OK);
    sm_testPump();
    TEST_ASSERT(Sm_ProxyGetReply(&sm_testProxy2, requestId, &returnCode, buffer, sizeof(buffer), &length)
                == CORE_E_NOT_OK);
    TEST_ASSERT(returnCode == (uint8_t)SOMEIP_RETURN_E_UNKNOWN_SERVICE);

    /* Not offered: the same answer. */
    (void)Sm_SkeletonSetOffered(&sm_testSkeleton, 0U);
    TEST_ASSERT(Sm_ProxyRequest(&sm_testProxy, SM_TEST_METHOD, NULL, 0U, 0U, &requestId) == CORE_E_OK);
    sm_testPump();
    TEST_ASSERT(Sm_ProxyGetReply(&sm_testProxy, requestId, &returnCode, buffer, sizeof(buffer), &length)
                == CORE_E_NOT_OK);
    TEST_ASSERT(returnCode == (uint8_t)SOMEIP_RETURN_E_UNKNOWN_SERVICE);
    TEST_ASSERT(Sm_SkeletonGetDroppedCount(&sm_testSkeleton) == 0U);

    /* Wrong interface version: E_WRONG_INTERFACE_VERSION. */
    (void)Sm_SkeletonSetOffered(&sm_testSkeleton, 1U);
    sm_testProxy.interfaceVersion = 7U;
    TEST_ASSERT(Sm_ProxyRequest(&sm_testProxy, SM_TEST_METHOD, NULL, 0U, 0U, &requestId) == CORE_E_OK);
    sm_testPump();
    TEST_ASSERT(Sm_ProxyGetReply(&sm_testProxy, requestId, &returnCode, buffer, sizeof(buffer), &length)
                == CORE_E_NOT_OK);
    TEST_ASSERT(returnCode == (uint8_t)SOMEIP_RETURN_E_WRONG_INTERFACE_VERSION);
    sm_testProxy.interfaceVersion = 1U;

    /* Fire and forget to an unknown service is dropped silently. */
    (void)Sm_SkeletonSetOffered(&sm_testSkeleton, 0U);
    TEST_ASSERT(Sm_ProxySendNoReturn(&sm_testProxy, SM_TEST_METHOD, NULL, 0U) == CORE_E_OK);
    TEST_ASSERT(sm_testTransport.count == 1U);
    sm_testPump();
    TEST_ASSERT(sm_testTransport.count == 0U);
    TEST_ASSERT(Sm_SkeletonSendResponse(&sm_testSkeleton, &header, SOMEIP_RETURN_E_OK, NULL, 0U)
                == CORE_E_NOT_ALLOWED);
    TEST_ASSERT(Sm_SkeletonNotify(&sm_testSkeleton, SM_TEST_EVENT, NULL, 0U) == CORE_E_NOT_ALLOWED);

    /* A proxy that has not found the service cannot send. */
    (void)Sm_ProxySetAvailable(&sm_testProxy, 0U);
    TEST_ASSERT(Sm_ProxyRequest(&sm_testProxy, SM_TEST_METHOD, NULL, 0U, 0U, &requestId) == CORE_E_NOT_ALLOWED);
    TEST_ASSERT(Sm_ProxySendNoReturn(&sm_testProxy, SM_TEST_METHOD, NULL, 0U) == CORE_E_NOT_ALLOWED);
    TEST_ASSERT(Sm_ProxySubscribe(&sm_testProxy, SM_TEST_EVENT) == CORE_E_NOT_ALLOWED);
}

static void sm_transport_body(void)
{
    uint32_t requestId = 0U;
    uint32_t firstId = 0U;
    uint8_t buffer[SM_MESSAGE_PAYLOAD_MAX];
    SomeIp_HeaderType header;
    Sm_ProxyType orphan;

    sm_testSetup();

    /* A transport failure leaves the call slot free. */
    sm_testTransport.failAfter = 0U;
    TEST_ASSERT(Sm_ProxyRequest(&sm_testProxy, SM_TEST_METHOD, NULL, 0U, 0U, &requestId) == CORE_E_COMMUNICATION_ERROR);
    TEST_ASSERT(Sm_ProxyGetReply(&sm_testProxy, requestId, NULL, NULL, 0U, &requestId) == CORE_E_NOT_FOUND);
    sm_testTransport.failAfter = 0xFFFFFFFFU;
    TEST_ASSERT(Sm_ProxyRequest(&sm_testProxy, SM_TEST_METHOD, NULL, 0U, 0U, &requestId) == CORE_E_OK);

    /* A payload larger than the message buffer is not sent. */
    (void)memset(buffer, 0, sizeof(buffer));
    TEST_ASSERT(Sm_ProxyRequest(&sm_testProxy, SM_TEST_METHOD, buffer, SM_MESSAGE_PAYLOAD_MAX + 1U, 0U, &requestId)
                == CORE_E_COMMUNICATION_ERROR);

    /* Every call slot can be used; the next one is refused. */
    TEST_ASSERT(Sm_ProxyRequest(&sm_testProxy, SM_TEST_METHOD, NULL, 0U, 0U, &firstId) == CORE_E_OK);
    for (uint32_t index = 2U; index < SM_PROXY_CALL_MAX; index++)
    {
        TEST_ASSERT(Sm_ProxyRequest(&sm_testProxy, SM_TEST_METHOD, NULL, 0U, 0U, &requestId) == CORE_E_OK);
    }
    TEST_ASSERT(Sm_ProxyRequest(&sm_testProxy, SM_TEST_METHOD, NULL, 0U, 0U, &requestId) == CORE_E_RESOURCE_UNAVAILABLE);
    TEST_ASSERT(Sm_ProxyCancel(&sm_testProxy, firstId) == CORE_E_OK);
    TEST_ASSERT(Sm_ProxyCancel(&sm_testProxy, firstId) == CORE_E_NOT_FOUND);
    TEST_ASSERT(Sm_ProxyRequest(&sm_testProxy, SM_TEST_METHOD, NULL, 0U, 0U, &requestId) == CORE_E_OK);

    /* A proxy without a binding cannot send. */
    (void)Sm_ProxyCreate(&orphan, sm_testProxy.service, 5U, 1U);
    (void)Sm_ProxySetAvailable(&orphan, 1U);
    TEST_ASSERT(Sm_ProxyRequest(&orphan, SM_TEST_METHOD, NULL, 0U, 0U, &requestId) == CORE_E_STATE_VIOLATION);

    /* A response nobody waits for is reported and dropped. */
    TEST_ASSERT(sm_testTransport.count == (SM_PROXY_CALL_MAX + 1U));
    sm_testPump();
    header.messageId = 1U;
    header.length = 8U;
    header.requestId = 0x12345678U;
    header.protocolVersion = 1U;
    header.interfaceVersion = 1U;
    header.messageType = (uint8_t)SOMEIP_MESSAGE_RESPONSE;
    header.returnCode = 0U;
    (void)SomeIp_SerializeHeader(&header, sm_testTransport.frames[0].data, SOMEIP_HEADER_SIZE);
    sm_testTransport.frames[0].length = SOMEIP_HEADER_SIZE;
    sm_testTransport.count = 1U;
    TEST_ASSERT(Sm_BindingReceive(&sm_testBinding, sm_testTransport.frames[0].data, SOMEIP_HEADER_SIZE)
                == CORE_E_NOT_FOUND);
}

static void sm_timeout_body(void)
{
    uint32_t requestId = 0U;
    uint32_t foreverId = 0U;
    uint8_t buffer[4];
    uint32_t length = 0U;

    sm_testSetup();
    TEST_ASSERT(Sm_ProxyRequest(&sm_testProxy, SM_TEST_METHOD, NULL, 0U, 3U, &requestId) == CORE_E_OK);
    TEST_ASSERT(Sm_ProxyRequest(&sm_testProxy, SM_TEST_METHOD, NULL, 0U, 0U, &foreverId) == CORE_E_OK);

    for (uint32_t tick = 0U; tick < 2U; tick++)
    {
        TEST_ASSERT(Sm_ProxyMainFunction(&sm_testProxy) == CORE_E_OK);
        TEST_ASSERT(Sm_ProxyGetReply(&sm_testProxy, requestId, NULL, buffer, sizeof(buffer), &length) == CORE_E_BUSY);
    }
    TEST_ASSERT(Sm_ProxyMainFunction(&sm_testProxy) == CORE_E_OK);
    TEST_ASSERT(Sm_ProxyGetReply(&sm_testProxy, requestId, NULL, buffer, sizeof(buffer), &length) == CORE_E_TIMEOUT);
    TEST_ASSERT(Sm_ProxyGetReply(&sm_testProxy, requestId, NULL, buffer, sizeof(buffer), &length) == CORE_E_NOT_FOUND);

    /* A timeout of 0 waits forever. */
    for (uint32_t tick = 0U; tick < 100U; tick++)
    {
        (void)Sm_ProxyMainFunction(&sm_testProxy);
    }
    TEST_ASSERT(Sm_ProxyGetReply(&sm_testProxy, foreverId, NULL, buffer, sizeof(buffer), &length) == CORE_E_BUSY);

    /* Losing the service ends every pending call. */
    (void)Sm_ProxySetAvailable(&sm_testProxy, 0U);
    TEST_ASSERT(Sm_ProxyGetReply(&sm_testProxy, foreverId, NULL, buffer, sizeof(buffer), &length) == CORE_E_TIMEOUT);
    TEST_ASSERT(Sm_ProxyMainFunction(NULL) == CORE_E_INVALID_ARG);
}

static void sm_event_body(void)
{
    uint8_t buffer[SM_MESSAGE_PAYLOAD_MAX];
    uint32_t length = 0U;

    sm_testSetup();

    /* A pending subscription stores nothing. */
    TEST_ASSERT(Sm_ProxySubscribe(&sm_testProxy, SM_TEST_EVENT) == CORE_E_OK);
    TEST_ASSERT(sm_testProxy.state == (uint8_t)SM_PROXY_SUBSCRIBED);
    TEST_ASSERT(Sm_SkeletonAddClient(&sm_testSkeleton, SM_TEST_CLIENT) == CORE_E_OK);
    TEST_ASSERT(Sm_SkeletonAddClient(&sm_testSkeleton, SM_TEST_CLIENT) == CORE_E_OK); /* Idempotent. */
    TEST_ASSERT(Sm_SkeletonNotify(&sm_testSkeleton, SM_TEST_EVENT, (const uint8_t *)"evt", 3U) == CORE_E_OK);
    TEST_ASSERT(sm_testTransport.count == 1U);
    sm_testPump();
    TEST_ASSERT(Sm_ProxyGetEvent(&sm_testProxy, SM_TEST_EVENT, buffer, sizeof(buffer), &length) == CORE_E_BUSY);

    /* Once active, the notification is stored until fetched. */
    TEST_ASSERT(Sm_ProxySetSubscribed(&sm_testProxy, SM_TEST_EVENT, (uint8_t)SM_SUBSCRIPTION_ACTIVE) == CORE_E_OK);
    TEST_ASSERT(Sm_SkeletonNotify(&sm_testSkeleton, SM_TEST_EVENT, (const uint8_t *)"evt", 3U) == CORE_E_OK);
    TEST_ASSERT(sm_testTransport.frames[0].data[12] == 1U);
    TEST_ASSERT(sm_testTransport.frames[0].data[14] == (uint8_t)SOMEIP_MESSAGE_NOTIFICATION);
    TEST_ASSERT(sm_testTransport.frames[0].data[2] == 0x80U); /* Method 0x8001: event bit set. */
    TEST_ASSERT(sm_testTransport.frames[0].data[3] == 0x01U);
    TEST_ASSERT(sm_testTransport.frames[0].data[8] == (uint8_t)(SM_TEST_CLIENT >> 8));
    sm_testPump();
    TEST_ASSERT(Sm_ProxyGetEvent(&sm_testProxy, SM_TEST_EVENT, buffer, sizeof(buffer), &length) == CORE_E_OK);
    TEST_ASSERT(length == 3U);
    TEST_ASSERT(memcmp(buffer, "evt", 3U) == 0);
    TEST_ASSERT(Sm_ProxyGetEvent(&sm_testProxy, SM_TEST_EVENT, buffer, sizeof(buffer), &length) == CORE_E_BUSY);

    /* The newest notification replaces an unfetched one. */
    TEST_ASSERT(Sm_SkeletonNotify(&sm_testSkeleton, SM_TEST_EVENT, (const uint8_t *)"a", 1U) == CORE_E_OK);
    sm_testPump();
    TEST_ASSERT(Sm_SkeletonNotify(&sm_testSkeleton, SM_TEST_EVENT, (const uint8_t *)"bb", 2U) == CORE_E_OK);
    sm_testPump();
    TEST_ASSERT(Sm_ProxyGetEvent(&sm_testProxy, SM_TEST_EVENT, buffer, sizeof(buffer), &length) == CORE_E_OK);
    TEST_ASSERT(length == 2U);
    TEST_ASSERT(Sm_ProxyGetEvent(&sm_testProxy, SM_TEST_EVENT, buffer, 1U, &length) == CORE_E_BUSY);

    /* A second client with an active subscription receives the same event. */
    TEST_ASSERT(Sm_ProxySubscribe(&sm_testProxy2, SM_TEST_EVENT) == CORE_E_OK);
    TEST_ASSERT(Sm_ProxySetSubscribed(&sm_testProxy2, SM_TEST_EVENT, (uint8_t)SM_SUBSCRIPTION_ACTIVE) == CORE_E_OK);
    TEST_ASSERT(Sm_SkeletonAddClient(&sm_testSkeleton, SM_TEST_CLIENT2) == CORE_E_OK);
    TEST_ASSERT(Sm_SkeletonNotify(&sm_testSkeleton, SM_TEST_EVENT, (const uint8_t *)"both", 4U) == CORE_E_OK);
    TEST_ASSERT(sm_testTransport.count == 2U);
    sm_testPump();
    TEST_ASSERT(Sm_ProxyGetEvent(&sm_testProxy, SM_TEST_EVENT, buffer, sizeof(buffer), &length) == CORE_E_OK);
    TEST_ASSERT(Sm_ProxyGetEvent(&sm_testProxy2, SM_TEST_EVENT, buffer, sizeof(buffer), &length) == CORE_E_OK);
    TEST_ASSERT(length == 4U);

    /* A removed client, or a stopped subscription, receives nothing. */
    TEST_ASSERT(Sm_SkeletonRemoveClient(&sm_testSkeleton, SM_TEST_CLIENT) == CORE_E_OK);
    TEST_ASSERT(Sm_SkeletonRemoveClient(&sm_testSkeleton, SM_TEST_CLIENT) == CORE_E_NOT_FOUND);
    TEST_ASSERT(Sm_SkeletonSetOffered(&sm_testSkeleton, 0U) == CORE_E_OK); /* Clears the client list. */
    TEST_ASSERT(Sm_SkeletonSetOffered(&sm_testSkeleton, 1U) == CORE_E_OK);
    TEST_ASSERT(Sm_SkeletonNotify(&sm_testSkeleton, SM_TEST_EVENT, NULL, 0U) == CORE_E_OK);
    TEST_ASSERT(sm_testTransport.count == 0U);
    TEST_ASSERT(Sm_ProxySetSubscribed(&sm_testProxy2, SM_TEST_EVENT, (uint8_t)SM_SUBSCRIPTION_STOPPED) == CORE_E_OK);
    TEST_ASSERT(Sm_SkeletonAddClient(&sm_testSkeleton, SM_TEST_CLIENT2) == CORE_E_OK);
    TEST_ASSERT(Sm_SkeletonNotify(&sm_testSkeleton, SM_TEST_EVENT, NULL, 0U) == CORE_E_OK);
    sm_testPump();
    TEST_ASSERT(Sm_ProxyGetEvent(&sm_testProxy2, SM_TEST_EVENT, buffer, sizeof(buffer), &length) == CORE_E_BUSY);

    /* Unsubscribe frees the slot; the event is unknown afterwards. */
    TEST_ASSERT(Sm_ProxyUnsubscribe(&sm_testProxy2, SM_TEST_EVENT) == CORE_E_OK);
    TEST_ASSERT(Sm_ProxyUnsubscribe(&sm_testProxy2, SM_TEST_EVENT) == CORE_E_NOT_FOUND);
    TEST_ASSERT(Sm_ProxyGetEvent(&sm_testProxy2, SM_TEST_EVENT, buffer, sizeof(buffer), &length) == CORE_E_NOT_FOUND);
    TEST_ASSERT(Sm_ProxySetSubscribed(&sm_testProxy2, SM_TEST_EVENT, (uint8_t)SM_SUBSCRIPTION_ACTIVE)
                == CORE_E_NOT_FOUND);
    TEST_ASSERT(Sm_ProxySetSubscribed(&sm_testProxy, SM_TEST_EVENT, 9U) == CORE_E_OUT_OF_RANGE);

    /* Every subscription slot can be used; the next one is refused. */
    for (uint16_t event = 0x8002U; event < (uint16_t)(0x8002U + SM_PROXY_SUBSCRIPTION_MAX - 1U); event++)
    {
        TEST_ASSERT(Sm_ProxySubscribe(&sm_testProxy, event) == CORE_E_OK);
    }
    TEST_ASSERT(Sm_ProxySubscribe(&sm_testProxy, 0x8100U) == CORE_E_RESOURCE_UNAVAILABLE);

    /* Losing the service stops every subscription. */
    (void)Sm_ProxySetAvailable(&sm_testProxy, 0U);
    /* The last notification (empty, to client 2 only) reached proxy 1 too. */
    TEST_ASSERT(Sm_ProxyGetEvent(&sm_testProxy, SM_TEST_EVENT, buffer, sizeof(buffer), &length) == CORE_E_OK);
    TEST_ASSERT(length == 0U);
    TEST_ASSERT(Sm_ProxyGetEvent(&sm_testProxy, SM_TEST_EVENT, buffer, sizeof(buffer), &length) == CORE_E_BUSY);
    TEST_ASSERT(Sm_ProxyUnsubscribe(&sm_testProxy, SM_TEST_EVENT) == CORE_E_OK); /* Still known. */
}

static void sm_queue_body(void)
{
    uint32_t requestId = 0U;
    uint8_t buffer[4];
    uint32_t length = 0U;
    uint8_t returnCode = 0U;
    SomeIp_HeaderType header = { 0 };

    sm_testSetup();
    for (uint32_t index = 0U; index < SM_SKELETON_QUEUE_MAX; index++)
    {
        TEST_ASSERT(Sm_ProxyRequest(&sm_testProxy, SM_TEST_METHOD, (const uint8_t *)"abcd", 4U, 0U, &requestId)
                    == CORE_E_OK);
    }
    sm_testPump();
    TEST_ASSERT(sm_testSkeleton.requestCount == SM_SKELETON_QUEUE_MAX);

    /* The next request is dropped and answered with E_NOT_OK. */
    TEST_ASSERT(Sm_ProxyCancel(&sm_testProxy, requestId) == CORE_E_OK);
    TEST_ASSERT(Sm_ProxyRequest(&sm_testProxy, SM_TEST_METHOD, NULL, 0U, 0U, &requestId) == CORE_E_OK);
    sm_testPump();
    TEST_ASSERT(Sm_SkeletonGetDroppedCount(&sm_testSkeleton) == 1U);
    TEST_ASSERT(Sm_ProxyGetReply(&sm_testProxy, requestId, &returnCode, buffer, sizeof(buffer), &length)
                == CORE_E_NOT_OK);
    TEST_ASSERT(returnCode == (uint8_t)SOMEIP_RETURN_E_NOT_OK);

    /* Requests come out in the order they came in. */
    for (uint32_t index = 0U; index < SM_SKELETON_QUEUE_MAX; index++)
    {
        TEST_ASSERT(Sm_SkeletonGetRequest(&sm_testSkeleton, &header, buffer, sizeof(buffer), &length) == CORE_E_OK);
        TEST_ASSERT(header.requestId == (((uint32_t)SM_TEST_CLIENT << 16) | (index + 1U)));
        TEST_ASSERT(length == 4U);
    }
    TEST_ASSERT(Sm_SkeletonGetRequest(&sm_testSkeleton, &header, buffer, sizeof(buffer), &length) == CORE_E_BUSY);

    /* Stop offering drops what is queued. */
    (void)Sm_ProxyRequest(&sm_testProxy, SM_TEST_METHOD, NULL, 0U, 0U, &requestId);
    sm_testPump();
    (void)Sm_SkeletonSetOffered(&sm_testSkeleton, 0U);
    TEST_ASSERT(Sm_SkeletonGetRequest(&sm_testSkeleton, &header, buffer, sizeof(buffer), &length) == CORE_E_BUSY);
    TEST_ASSERT(Sm_SkeletonCreate(NULL, sm_testProxy.service, 1U) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Sm_SkeletonSetOffered(NULL, 1U) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Sm_SkeletonGetDroppedCount(NULL) == 0U);
}

static void sm_invalid_body(void)
{
    uint32_t requestId = 0U;
    uint32_t length = 0U;
    uint8_t frame[SOMEIP_HEADER_SIZE];
    SomeIp_HeaderType header = { 0 };

    sm_testSetup();
    TEST_ASSERT(Sm_ProxyCreate(NULL, sm_testProxy.service, 1U, 1U) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Sm_ProxySetAvailable(NULL, 1U) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Sm_ProxyRequest(NULL, 1U, NULL, 0U, 0U, &requestId) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Sm_ProxyRequest(&sm_testProxy, 1U, NULL, 0U, 0U, NULL) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Sm_ProxyRequest(&sm_testProxy, 1U, NULL, 2U, 0U, &requestId) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Sm_ProxySendNoReturn(&sm_testProxy, 1U, NULL, 2U) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Sm_ProxyGetReply(&sm_testProxy, 1U, NULL, NULL, 0U, NULL) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Sm_ProxyGetReply(NULL, 1U, NULL, NULL, 0U, &length) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Sm_ProxyCancel(NULL, 1U) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Sm_ProxySubscribe(NULL, 1U) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Sm_ProxySetSubscribed(NULL, 1U, (uint8_t)SM_SUBSCRIPTION_ACTIVE) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Sm_ProxyUnsubscribe(NULL, 1U) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Sm_ProxyGetEvent(NULL, 1U, NULL, 0U, &length) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Sm_ProxyGetEvent(&sm_testProxy, 1U, NULL, 0U, NULL) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Sm_SkeletonCreate(&sm_testSkeleton, sm_testProxy.service, 1U) == CORE_E_OK);
    TEST_ASSERT(Sm_SkeletonGetRequest(NULL, &header, NULL, 0U, &length) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Sm_SkeletonGetRequest(&sm_testSkeleton, NULL, NULL, 0U, &length) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Sm_SkeletonGetRequest(&sm_testSkeleton, &header, NULL, 0U, NULL) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Sm_SkeletonSendResponse(NULL, &header, SOMEIP_RETURN_E_OK, NULL, 0U) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Sm_SkeletonSendResponse(&sm_testSkeleton, NULL, SOMEIP_RETURN_E_OK, NULL, 0U) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Sm_SkeletonSendResponse(&sm_testSkeleton, &header, SOMEIP_RETURN_E_OK, NULL, 1U) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Sm_SkeletonAddClient(NULL, 1U) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Sm_SkeletonRemoveClient(NULL, 1U) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Sm_SkeletonNotify(NULL, 1U, NULL, 0U) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Sm_SkeletonNotify(&sm_testSkeleton, 1U, NULL, 1U) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Sm_BindingReceive(NULL, NULL, 0U) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Sm_BindingReceive(&sm_testBinding, NULL, 0U) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Sm_BindingRegisterSkeleton(NULL, &sm_testSkeleton) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Sm_BindingRegisterSkeleton(&sm_testBinding, NULL) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Sm_BindingUnregisterSkeleton(NULL, &sm_testSkeleton) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Sm_BindingUnregisterSkeleton(&sm_testBinding, NULL) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Sm_BindingUnregisterSkeleton(&sm_testBinding, &sm_testSkeleton) == CORE_E_OK);
    TEST_ASSERT(Sm_BindingUnregisterSkeleton(&sm_testBinding, &sm_testSkeleton) == CORE_E_NOT_FOUND);
    TEST_ASSERT(Sm_BindingRegisterSkeleton(&sm_testBinding, &sm_testSkeleton) == CORE_E_OK);

    /* A malformed or unknown message is refused. */
    TEST_ASSERT(Sm_BindingReceive(&sm_testBinding, frame, 4U) == CORE_E_STATE_VIOLATION);
    header.messageId = 1U;
    header.length = 8U;
    header.requestId = 1U;
    header.protocolVersion = 1U;
    header.interfaceVersion = 1U;
    header.messageType = 0x7FU;
    header.returnCode = 0U;
    TEST_ASSERT(SomeIp_SerializeHeader(&header, frame, sizeof(frame)) == CORE_E_OK);
    TEST_ASSERT(Sm_BindingReceive(&sm_testBinding, frame, sizeof(frame)) == CORE_E_STATE_VIOLATION);

    /* The client list and the proxy list of a binding are bounded. */
    for (uint32_t index = 0U; index < SM_SKELETON_CLIENT_MAX; index++)
    {
        TEST_ASSERT(Sm_SkeletonAddClient(&sm_testSkeleton, (uint16_t)(index + 1U)) == CORE_E_OK);
    }
    TEST_ASSERT(Sm_SkeletonAddClient(&sm_testSkeleton, 0x1234U) == CORE_E_RESOURCE_UNAVAILABLE);
}

int test_sm(void)
{
    int failures = Test_RunSuite("sm_binding", sm_binding_body);
    failures += Test_RunSuite("sm_request", sm_request_body);
    failures += Test_RunSuite("sm_reject", sm_reject_body);
    failures += Test_RunSuite("sm_transport", sm_transport_body);
    failures += Test_RunSuite("sm_timeout", sm_timeout_body);
    failures += Test_RunSuite("sm_event", sm_event_body);
    failures += Test_RunSuite("sm_queue", sm_queue_body);
    failures += Test_RunSuite("sm_invalid", sm_invalid_body);

    return failures;
}
