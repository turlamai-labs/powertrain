/**
 * @file test_gw.c
 * @module Test
 * @brief Host tests of the service gateway.
 * @description
 *   Two loopback bindings stand for the DDS binding (far) and the Bridge
 *   binding to the MCU (near); a skeleton of the MCU service sits on the
 *   near binding, a proxy of a DDS participant on the far binding. The
 *   checks cover the route table, the request from the far binding to the
 *   skeleton, the response and the event back to the far proxy, messages
 *   without a route, a target binding that refuses, the target binding's
 *   access hook and the de-initialization.
 * @srs SRS_Gw_00002, SRS_Gw_00003, SRS_Gw_00004, SRS_Sm_00012
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 */

#include <string.h>

#include "Core_Error.h"
#include "Gw.h"
#include "Sm.h"
#include "SomeIp.h"
#include "harness.h"
#include "tests.h"

#define GW_TEST_SERVICE 0x1102U
#define GW_TEST_OTHER 0x1103U
#define GW_TEST_METHOD 0x0001U
#define GW_TEST_EVENT 0x8001U
#define GW_TEST_CLIENT 0x0001U
#define GW_TEST_FRAME_MAX 8U

/* Captured frame of a loopback transport. */
typedef struct
{
    uint32_t length;
    uint8_t data[SOMEIP_HEADER_SIZE + SM_MESSAGE_PAYLOAD_MAX];
} Gw_TestFrameType;

/* Loopback transport: every sent frame is captured, the test feeds it back. */
typedef struct
{
    Gw_TestFrameType frames[GW_TEST_FRAME_MAX];
    uint32_t count;
    uint32_t failAfter; /* Every send after this many frames fails. */
    uint32_t sent;
} Gw_TestTransportType;

static Gw_TestTransportType gw_testFar;   /* The transport of the DDS binding. */
static Gw_TestTransportType gw_testNear;  /* The transport of the Bridge binding. */
static Sm_BindingType gw_testFarBinding;
static Sm_BindingType gw_testNearBinding;
static Sm_SkeletonType gw_testSkeleton;
static Sm_ProxyType gw_testProxy;
static Gw_Type gw_testGateway;
static uint8_t gw_testDenied;  /* Service the access hook of the near binding denies. */

static const Gw_RouteType gw_testRoutes[2] =
{
    { &gw_testFarBinding, GW_TEST_SERVICE, &gw_testNearBinding },  /* Requests to the MCU. */
    { &gw_testNearBinding, GW_TEST_SERVICE, &gw_testFarBinding }   /* Responses and events back. */
};
static const Gw_ConfigType gw_testConfig = { gw_testRoutes, 2U };

/* Capture of one transport. */
static Core_ErrorType gw_testSend(void * context, const uint8_t * message, uint32_t length)
{
    Gw_TestTransportType * transport = (Gw_TestTransportType *)context;
    Core_ErrorType result = CORE_E_COMMUNICATION_ERROR;

    if (transport->sent < transport->failAfter)
    {
        transport->sent++;
        if ((transport->count < GW_TEST_FRAME_MAX) && (length <= sizeof(transport->frames[0].data)))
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

/* The access hook of the near binding denies one service. */
static Core_ErrorType gw_testAccess(void * context, uint16_t process, uint16_t service, uint16_t method,
                                   uint8_t permission)
{
    (void)context;
    (void)process;
    (void)method;
    (void)permission;
    return ((service == GW_TEST_OTHER) && (gw_testDenied != 0U)) ? CORE_E_NOT_ALLOWED : CORE_E_OK;
}

/* Delivers every captured frame of a transport to its binding. */
static void gw_testPump(Gw_TestTransportType * transport, Sm_BindingType * binding)
{
    while (transport->count != 0U)
    {
        Gw_TestFrameType frame;

        frame = transport->frames[0];
        for (uint32_t index = 1U; index < transport->count; index++)
        {
            transport->frames[index - 1U] = transport->frames[index];
        }
        transport->count--;
        (void)Sm_BindingReceive(binding, frame.data, frame.length);
    }
}

static void gw_testSetup(void)
{
    Sm_ServiceIdType service;

    (void)memset(&gw_testFar, 0, sizeof(gw_testFar));
    (void)memset(&gw_testNear, 0, sizeof(gw_testNear));
    gw_testFar.failAfter = 0xFFFFFFFFU;
    gw_testNear.failAfter = 0xFFFFFFFFU;
    gw_testDenied = 0U;
    service.service = GW_TEST_SERVICE;
    service.instance = 1U;
    (void)Sm_BindingInit(&gw_testFarBinding, gw_testSend, &gw_testFar);
    (void)Sm_BindingInit(&gw_testNearBinding, gw_testSend, &gw_testNear);
    (void)Sm_BindingSetAccess(&gw_testNearBinding, gw_testAccess, NULL);
    (void)Sm_SkeletonCreate(&gw_testSkeleton, service, 1U);
    (void)Sm_BindingRegisterSkeleton(&gw_testNearBinding, &gw_testSkeleton);
    (void)Sm_SkeletonSetOffered(&gw_testSkeleton, 1U);
    (void)Sm_ProxyCreate(&gw_testProxy, service, GW_TEST_CLIENT, 1U);
    (void)Sm_BindingRegisterProxy(&gw_testFarBinding, &gw_testProxy);
    (void)Sm_ProxySetAvailable(&gw_testProxy, 1U);
    (void)memset(&gw_testGateway, 0, sizeof(gw_testGateway));
}

/* Builds a message of a service on a buffer; the header is the caller's. */
static uint32_t gw_testBuild(SomeIp_HeaderType * header, uint8_t * buffer, uint32_t size)
{
    uint32_t written = 0U;

    (void)SomeIp_SerializeMessage(header, NULL, 0U, buffer, size, &written);
    return written;
}

static void gw_route_body(void)
{
    Gw_RouteType routes[2];
    Gw_ConfigType broken;
    uint32_t count = 0U;

    gw_testSetup();
    TEST_ASSERT(Gw_Init(NULL, &gw_testConfig) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Gw_Init(&gw_testGateway, NULL) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Gw_DeInit(&gw_testGateway) == CORE_E_NOT_INITIALIZED);

    /* No routes, no bindings, a binding to itself, service zero, a duplicate. */
    broken.GwRoutes = NULL;
    broken.GwRouteCount = 1U;
    TEST_ASSERT(Gw_Init(&gw_testGateway, &broken) == CORE_E_STATE_VIOLATION);
    broken.GwRoutes = gw_testRoutes;
    broken.GwRouteCount = 0U;
    TEST_ASSERT(Gw_Init(&gw_testGateway, &broken) == CORE_E_STATE_VIOLATION);
    broken.GwRouteCount = (uint32_t)GW_ROUTE_MAX + 1U;
    TEST_ASSERT(Gw_Init(&gw_testGateway, &broken) == CORE_E_STATE_VIOLATION);
    broken.GwRouteCount = 1U;
    TEST_ASSERT(Gw_Init(&gw_testGateway, &broken) == CORE_E_OK);
    TEST_ASSERT(Gw_DeInit(&gw_testGateway) == CORE_E_OK);
    (void)memcpy(routes, gw_testRoutes, sizeof(routes));
    broken.GwRouteCount = 2U;
    routes[0].GwTarget = routes[0].GwSource;
    broken.GwRoutes = routes;
    TEST_ASSERT(Gw_Init(&gw_testGateway, &broken) == CORE_E_STATE_VIOLATION);
    routes[0] = gw_testRoutes[0];
    routes[1].GwSource = NULL;
    TEST_ASSERT(Gw_Init(&gw_testGateway, &broken) == CORE_E_STATE_VIOLATION);
    routes[1] = gw_testRoutes[1];
    routes[1].GwServiceId = 0U;
    TEST_ASSERT(Gw_Init(&gw_testGateway, &broken) == CORE_E_STATE_VIOLATION);
    routes[1].GwServiceId = GW_TEST_SERVICE;
    routes[1].GwSource = routes[0].GwSource; /* Same source and service twice. */
    TEST_ASSERT(Gw_Init(&gw_testGateway, &broken) == CORE_E_STATE_VIOLATION);
    /* A rejected configuration leaves the hooks untouched. */
    TEST_ASSERT(gw_testFarBinding.unrouted == NULL);
    TEST_ASSERT(gw_testNearBinding.unrouted == NULL);

    /* The routes are counted per route. */
    TEST_ASSERT(Gw_Init(&gw_testGateway, &gw_testConfig) == CORE_E_OK);
    TEST_ASSERT(gw_testFarBinding.unrouted != NULL);
    TEST_ASSERT(gw_testNearBinding.unrouted != NULL);
    TEST_ASSERT(Gw_GetForwardedCount(&gw_testGateway, 0U, &count) == CORE_E_OK);
    TEST_ASSERT(count == 0U);
    TEST_ASSERT(Gw_GetForwardedCount(&gw_testGateway, 2U, &count) == CORE_E_OUT_OF_RANGE);
    TEST_ASSERT(Gw_GetForwardedCount(&gw_testGateway, 0U, NULL) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Gw_GetForwardedCount(NULL, 0U, &count) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Gw_DeInit(&gw_testGateway) == CORE_E_OK);
    TEST_ASSERT(gw_testFarBinding.unrouted == NULL);
    TEST_ASSERT(gw_testNearBinding.unrouted == NULL);
    TEST_ASSERT(Gw_GetForwardedCount(&gw_testGateway, 0U, &count) == CORE_E_NOT_INITIALIZED);
}

static void gw_request_body(void)
{
    SomeIp_HeaderType header;
    uint8_t buffer[SM_MESSAGE_PAYLOAD_MAX];
    uint32_t length = 0U;
    uint32_t requestId = 0U;
    uint8_t returnCode = 0xFFU;
    uint32_t count = 0U;

    gw_testSetup();
    TEST_ASSERT(Gw_Init(&gw_testGateway, &gw_testConfig) == CORE_E_OK);

    /* A request of the DDS proxy leaves the far binding; the gateway routes it to the MCU skeleton. */
    TEST_ASSERT(Sm_ProxyRequest(&gw_testProxy, GW_TEST_METHOD, (const uint8_t *)"ping", 4U, 10U, &requestId)
                == CORE_E_OK);
    TEST_ASSERT(gw_testFar.count == 1U);
    gw_testPump(&gw_testFar, &gw_testFarBinding);
    TEST_ASSERT(gw_testFar.count == 0U);
    TEST_ASSERT(gw_testNear.count == 1U);  /* The same message on the Bridge binding. */
    TEST_ASSERT(Gw_GetForwardedCount(&gw_testGateway, 0U, &count) == CORE_E_OK);
    TEST_ASSERT(count == 1U);
    gw_testPump(&gw_testNear, &gw_testNearBinding);
    TEST_ASSERT(gw_testSkeleton.requestCount == 1U);
    TEST_ASSERT(Sm_SkeletonGetRequest(&gw_testSkeleton, &header, buffer, sizeof(buffer), &length) == CORE_E_OK);
    TEST_ASSERT(header.messageId == (((uint32_t)GW_TEST_SERVICE << 16) | GW_TEST_METHOD));
    TEST_ASSERT(length == 4U);
    TEST_ASSERT(memcmp(buffer, "ping", 4U) == 0);

    /* The response of the MCU leaves the near binding; the gateway routes it to the DDS proxy. */
    TEST_ASSERT(Sm_SkeletonSendResponse(&gw_testSkeleton, &header, SOMEIP_RETURN_E_OK, (const uint8_t *)"pong", 4U)
                == CORE_E_OK);
    TEST_ASSERT(gw_testNear.count == 1U);
    gw_testPump(&gw_testNear, &gw_testNearBinding);
    TEST_ASSERT(Gw_GetForwardedCount(&gw_testGateway, 1U, &count) == CORE_E_OK);
    TEST_ASSERT(count == 1U);
    TEST_ASSERT(gw_testFar.count == 1U);
    gw_testPump(&gw_testFar, &gw_testFarBinding);
    TEST_ASSERT(Sm_ProxyGetReply(&gw_testProxy, requestId, &returnCode, buffer, sizeof(buffer), &length) == CORE_E_OK);
    TEST_ASSERT(returnCode == (uint8_t)SOMEIP_RETURN_E_OK);
    TEST_ASSERT(length == 4U);
    TEST_ASSERT(memcmp(buffer, "pong", 4U) == 0);

    /* An event of the MCU reaches the subscribed proxy the same way. */
    TEST_ASSERT(Sm_ProxySubscribe(&gw_testProxy, GW_TEST_EVENT) == CORE_E_OK);
    TEST_ASSERT(Sm_ProxySetSubscribed(&gw_testProxy, GW_TEST_EVENT, (uint8_t)SM_SUBSCRIPTION_ACTIVE) == CORE_E_OK);
    TEST_ASSERT(Sm_SkeletonAddClient(&gw_testSkeleton, GW_TEST_CLIENT) == CORE_E_OK);
    TEST_ASSERT(Sm_SkeletonNotify(&gw_testSkeleton, GW_TEST_EVENT, (const uint8_t *)"evt", 3U) == CORE_E_OK);
    gw_testPump(&gw_testNear, &gw_testNearBinding);
    TEST_ASSERT(gw_testFar.count == 1U);
    gw_testPump(&gw_testFar, &gw_testFarBinding);
    TEST_ASSERT(Sm_ProxyGetEvent(&gw_testProxy, GW_TEST_EVENT, buffer, sizeof(buffer), &length) == CORE_E_OK);
    TEST_ASSERT(length == 3U);
    TEST_ASSERT(memcmp(buffer, "evt", 3U) == 0);
    TEST_ASSERT(Gw_GetForwardedCount(&gw_testGateway, 1U, &count) == CORE_E_OK);
    TEST_ASSERT(count == 2U);

    /* A message of a service without a route stays unhandled. */
    header.messageId = ((uint32_t)GW_TEST_OTHER << 16) | GW_TEST_METHOD;
    header.requestId = 1U;
    header.protocolVersion = SOMEIP_PROTOCOL_VERSION;
    header.interfaceVersion = 1U;
    header.messageType = (uint8_t)SOMEIP_MESSAGE_REQUEST_NO_RETURN;
    header.returnCode = 0U;
    header.length = 0U;
    length = gw_testBuild(&header, buffer, sizeof(buffer));
    TEST_ASSERT(Sm_BindingReceive(&gw_testFarBinding, buffer, length) == CORE_E_NOT_FOUND);
    TEST_ASSERT(gw_testGateway.unrouted == 1U);
    TEST_ASSERT(gw_testNear.count == 0U);

    /* A request without a route gets the unknown-service error on its binding. */
    header.messageType = (uint8_t)SOMEIP_MESSAGE_REQUEST;
    length = gw_testBuild(&header, buffer, sizeof(buffer));
    TEST_ASSERT(Sm_BindingReceive(&gw_testFarBinding, buffer, length) == CORE_E_NOT_FOUND);
    TEST_ASSERT(gw_testGateway.unrouted == 2U);
    TEST_ASSERT(gw_testFar.count == 1U);
    TEST_ASSERT(gw_testFar.frames[0].data[14] == (uint8_t)SOMEIP_MESSAGE_ERROR);
    TEST_ASSERT(gw_testFar.frames[0].data[15] == (uint8_t)SOMEIP_RETURN_E_UNKNOWN_SERVICE);
    gw_testFar.count = 0U;

    /* A target binding that refuses the message counts the failure. */
    gw_testNear.failAfter = gw_testNear.sent;
    header.messageId = ((uint32_t)GW_TEST_SERVICE << 16) | GW_TEST_METHOD;
    length = gw_testBuild(&header, buffer, sizeof(buffer));
    TEST_ASSERT(Sm_BindingReceive(&gw_testFarBinding, buffer, length) == CORE_E_COMMUNICATION_ERROR);
    TEST_ASSERT(gw_testGateway.failed == 1U);
    gw_testNear.failAfter = 0xFFFFFFFFU;

    /* The access hook of the target binding decides over the forwarded message. */
    gw_testDenied = 1U;
    header.messageId = ((uint32_t)GW_TEST_OTHER << 16) | GW_TEST_METHOD;
    length = gw_testBuild(&header, buffer, sizeof(buffer));
    TEST_ASSERT(Sm_BindingForward(&gw_testNearBinding, buffer, length) == CORE_E_NOT_ALLOWED);
    TEST_ASSERT(Sm_BindingForward(NULL, buffer, length) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Sm_BindingForward(&gw_testNearBinding, buffer, 4U) == CORE_E_STATE_VIOLATION);
    gw_testDenied = 0U;
    TEST_ASSERT(Sm_BindingForward(&gw_testNearBinding, buffer, length) == CORE_E_OK);

    /* The hook itself is set and cleared by the binding service. */
    TEST_ASSERT(Sm_BindingSetUnrouted(NULL, NULL, NULL) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Gw_DeInit(&gw_testGateway) == CORE_E_OK);
    TEST_ASSERT(gw_testFarBinding.unrouted == NULL);
    TEST_ASSERT(Gw_DeInit(&gw_testGateway) == CORE_E_NOT_INITIALIZED);
}

int test_gw(void)
{
    int failures = Test_RunSuite("gw_route", gw_route_body);
    failures += Test_RunSuite("gw_request", gw_request_body);

    return failures;
}
