/**
 * @file test_iam.c
 * @module Test
 * @brief Unit tests of the access control and the Sm access hook.
 * @srs SRS_Iam_00001, SRS_Iam_00002, SRS_Iam_00003, SRS_Iam_00004, SRS_Sm_00011
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */
#include <string.h>

#include "Core_Error.h"
#include "Iam.h"
#include "Log.h"
#include "Sm.h"
#include "harness.h"
#include "tests.h"

#define IAM_TEST_SERVICE 0x1102U
#define IAM_TEST_METHOD 0x0001U
#define IAM_TEST_EVENT 0x8001U
#define IAM_TEST_FRAME_MAX 4U

typedef struct
{
    uint8_t data[SOMEIP_HEADER_SIZE + SM_MESSAGE_PAYLOAD_MAX];
    uint32_t length;
    uint32_t count;
} Iam_TestTransportType;

static Iam_Type iam_testIam;
static Iam_TestTransportType iam_testTransport;
static Sm_BindingType iam_testBinding;
static Sm_SkeletonType iam_testSkeleton;
static Sm_ProxyType iam_testProxy;

static Core_ErrorType iam_testSend(void * context, const uint8_t * message, uint32_t length)
{
    Iam_TestTransportType * transport = (Iam_TestTransportType *)context;

    if ((transport->count < IAM_TEST_FRAME_MAX) && (length <= sizeof(transport->data)))
    {
        (void)memcpy(transport->data, message, length);
        transport->length = length;
        transport->count++;
    }

    return CORE_E_OK;
}

static void iam_testSetup(uint16_t process)
{
    Sm_ServiceIdType service;

    (void)memset(&iam_testTransport, 0, sizeof(iam_testTransport));
    service.service = IAM_TEST_SERVICE;
    service.instance = 1U;
    (void)Sm_BindingInit(&iam_testBinding, iam_testSend, &iam_testTransport);
    (void)Sm_BindingSetProcess(&iam_testBinding, process);
    (void)Sm_BindingSetAccess(&iam_testBinding, Iam_SmAccess, &iam_testIam);
    (void)Sm_SkeletonCreate(&iam_testSkeleton, service, 1U);
    (void)Sm_BindingRegisterSkeleton(&iam_testBinding, &iam_testSkeleton);
    (void)Sm_SkeletonSetOffered(&iam_testSkeleton, 1U);
    (void)Sm_ProxyCreate(&iam_testProxy, service, 1U, 1U);
    (void)Sm_BindingRegisterProxy(&iam_testBinding, &iam_testProxy);
    (void)Sm_ProxySetAvailable(&iam_testProxy, 1U);
}

static void iam_rules_body(void)
{
    Iam_RuleType initial[2];
    uint8_t permission = 0xFFU;
    uint32_t index;

    (void)memset(initial, 0, sizeof(initial));
    initial[0].process = 1U;
    initial[0].resource = 0x10001U;
    initial[0].permission = IAM_PERMISSION_READ | IAM_PERMISSION_WRITE;
    initial[1].process = 2U;
    initial[1].resource = 0x10002U;
    initial[1].permission = 0U; /* Skipped. */

    TEST_ASSERT(Iam_Init(NULL, initial, 2U) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Iam_Init(&iam_testIam, NULL, 1U) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Iam_Init(&iam_testIam, initial, 2U) == CORE_E_OK);
    TEST_ASSERT(Iam_Check(&iam_testIam, 1U, 0x10001U, IAM_PERMISSION_READ) == CORE_E_OK);
    TEST_ASSERT(Iam_Check(&iam_testIam, 1U, 0x10001U, IAM_PERMISSION_READ | IAM_PERMISSION_WRITE) == CORE_E_OK);
    TEST_ASSERT(Iam_Check(&iam_testIam, 1U, 0x10001U, IAM_PERMISSION_INVOKE) == CORE_E_NOT_ALLOWED);
    TEST_ASSERT(Iam_Check(&iam_testIam, 2U, 0x10002U, IAM_PERMISSION_READ) == CORE_E_NOT_ALLOWED);
    TEST_ASSERT(Iam_Check(&iam_testIam, 3U, 0x10001U, IAM_PERMISSION_READ) == CORE_E_NOT_ALLOWED);
    TEST_ASSERT(Iam_Check(NULL, 1U, 0x10001U, IAM_PERMISSION_READ) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Iam_Check(&iam_testIam, 1U, 0x10001U, 0U) == CORE_E_NOT_ALLOWED);
    TEST_ASSERT(Iam_GetDeniedCount(&iam_testIam) == 4U);
    TEST_ASSERT(Iam_GetDeniedCount(NULL) == 0U);

    TEST_ASSERT(Iam_GetPermission(&iam_testIam, 1U, 0x10001U, &permission) == CORE_E_OK);
    TEST_ASSERT(permission == (IAM_PERMISSION_READ | IAM_PERMISSION_WRITE));
    TEST_ASSERT(Iam_GetPermission(&iam_testIam, 3U, 0x10001U, &permission) == CORE_E_OK);
    TEST_ASSERT(permission == 0U);
    TEST_ASSERT(Iam_GetPermission(&iam_testIam, 1U, 0x10001U, NULL) == CORE_E_INVALID_ARG);

    /* Grant adds bits to the existing rule and creates missing rules. */
    TEST_ASSERT(Iam_Grant(&iam_testIam, 1U, 0x10001U, IAM_PERMISSION_INVOKE) == CORE_E_OK);
    TEST_ASSERT(Iam_Check(&iam_testIam, 1U, 0x10001U, IAM_PERMISSION_INVOKE) == CORE_E_OK);
    TEST_ASSERT(Iam_Grant(&iam_testIam, 3U, 0x10001U, IAM_PERMISSION_READ) == CORE_E_OK);
    TEST_ASSERT(Iam_Check(&iam_testIam, 3U, 0x10001U, IAM_PERMISSION_READ) == CORE_E_OK);
    TEST_ASSERT(Iam_Grant(&iam_testIam, 3U, 0x10001U, 0U) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Iam_Grant(NULL, 3U, 0x10001U, IAM_PERMISSION_READ) == CORE_E_INVALID_ARG);

    /* Revoke removes bits and deletes empty rules. */
    TEST_ASSERT(Iam_Revoke(&iam_testIam, 1U, 0x10001U, IAM_PERMISSION_WRITE) == CORE_E_OK);
    TEST_ASSERT(Iam_Check(&iam_testIam, 1U, 0x10001U, IAM_PERMISSION_WRITE) == CORE_E_NOT_ALLOWED);
    TEST_ASSERT(Iam_Check(&iam_testIam, 1U, 0x10001U, IAM_PERMISSION_READ) == CORE_E_OK);
    TEST_ASSERT(Iam_Revoke(&iam_testIam, 3U, 0x10001U, IAM_PERMISSION_READ) == CORE_E_OK);
    TEST_ASSERT(Iam_Revoke(&iam_testIam, 3U, 0x10001U, IAM_PERMISSION_READ) == CORE_E_NOT_FOUND);
    TEST_ASSERT(Iam_Revoke(NULL, 3U, 0x10001U, IAM_PERMISSION_READ) == CORE_E_INVALID_ARG);

    /* The table holds IAM_RULE_MAX rules. */
    TEST_ASSERT(Iam_Init(&iam_testIam, NULL, 0U) == CORE_E_OK);
    for (index = 0U; index < IAM_RULE_MAX; index++)
    {
        TEST_ASSERT(Iam_Grant(&iam_testIam, (uint16_t)index, index, IAM_PERMISSION_READ) == CORE_E_OK);
    }
    TEST_ASSERT(Iam_Grant(&iam_testIam, 99U, 99U, IAM_PERMISSION_READ) == CORE_E_RESOURCE_UNAVAILABLE);
    /* Granting to an existing rule still works when the table is full. */
    TEST_ASSERT(Iam_Grant(&iam_testIam, 0U, 0U, IAM_PERMISSION_WRITE) == CORE_E_OK);
    TEST_ASSERT(Iam_Init(&iam_testIam, initial, 1U) == CORE_E_OK);
}

static void iam_hook_body(void)
{
    uint32_t requestId = 0U;
    SomeIp_HeaderType header;
    uint8_t payload[SM_MESSAGE_PAYLOAD_MAX];
    uint32_t length = 0U;
    uint8_t returnCode = 0U;

    TEST_ASSERT(Iam_SmAccess(NULL, 1U, IAM_TEST_SERVICE, IAM_TEST_METHOD, SM_PERMISSION_INVOKE) ==
                CORE_E_INVALID_ARG);

    /* Process 1 may call the method and receive the event, process 2 nothing. */
    TEST_ASSERT(Iam_Init(&iam_testIam, NULL, 0U) == CORE_E_OK);
    TEST_ASSERT(Iam_Grant(&iam_testIam, 1U, IAM_RESOURCE_SERVICE(IAM_TEST_SERVICE, IAM_TEST_METHOD),
                           IAM_PERMISSION_INVOKE) == CORE_E_OK);
    /* Event 0x8001 maps to the resource of id 1 with the notify bit. */
    TEST_ASSERT(Iam_Grant(&iam_testIam, 1U, IAM_RESOURCE_SERVICE(IAM_TEST_SERVICE, IAM_TEST_EVENT & 0x7FFFU),
                           IAM_PERMISSION_NOTIFY) == CORE_E_OK);

    iam_testSetup(2U);
    TEST_ASSERT(Sm_ProxyRequest(&iam_testProxy, IAM_TEST_METHOD, NULL, 0U, 10U, &requestId) == CORE_E_NOT_ALLOWED);
    TEST_ASSERT(iam_testTransport.count == 0U);
    TEST_ASSERT(Iam_GetDeniedCount(&iam_testIam) == 1U);

    iam_testSetup(1U);
    TEST_ASSERT(Sm_ProxyRequest(&iam_testProxy, IAM_TEST_METHOD, NULL, 0U, 10U, &requestId) == CORE_E_OK);
    TEST_ASSERT(iam_testTransport.count == 1U);
    /* The loopback frame is a request; process 1 may invoke, so it is delivered. */
    TEST_ASSERT(Sm_BindingReceive(&iam_testBinding, iam_testTransport.data, iam_testTransport.length) == CORE_E_OK);
    TEST_ASSERT(Sm_SkeletonGetRequest(&iam_testSkeleton, &header, payload, sizeof(payload), &length) == CORE_E_OK);
    TEST_ASSERT(Sm_SkeletonSendResponse(&iam_testSkeleton, &header, SOMEIP_RETURN_E_OK, NULL, 0U) == CORE_E_OK);
    TEST_ASSERT(iam_testTransport.count == 2U);
    TEST_ASSERT(Sm_BindingReceive(&iam_testBinding, iam_testTransport.data, iam_testTransport.length) == CORE_E_OK);
    TEST_ASSERT(Sm_ProxyGetReply(&iam_testProxy, requestId, &returnCode, payload, sizeof(payload), &length) ==
                CORE_E_OK);

    /* Subscribe the proxy to the event; the subscription frames pass the hook too. */
    TEST_ASSERT(Sm_SkeletonAddClient(&iam_testSkeleton, 1U) == CORE_E_OK);
    TEST_ASSERT(Sm_ProxySubscribe(&iam_testProxy, IAM_TEST_EVENT) == CORE_E_OK);
    TEST_ASSERT(Sm_ProxySetSubscribed(&iam_testProxy, IAM_TEST_EVENT, (uint8_t)SM_SUBSCRIPTION_ACTIVE) == CORE_E_OK);
    iam_testTransport.count = 0U;

    /* An event notification passes the sender; the receiving process 2 is refused. */
        TEST_ASSERT(Sm_SkeletonNotify(&iam_testSkeleton, IAM_TEST_EVENT, NULL, 0U) == CORE_E_OK);
    TEST_ASSERT(iam_testTransport.count == 1U);
    TEST_ASSERT(Sm_BindingSetProcess(&iam_testBinding, 2U) == CORE_E_OK);
    TEST_ASSERT(Sm_BindingReceive(&iam_testBinding, iam_testTransport.data, iam_testTransport.length) ==
                CORE_E_NOT_ALLOWED);
    TEST_ASSERT(Iam_GetDeniedCount(&iam_testIam) == 2U);
    TEST_ASSERT(Sm_BindingSetProcess(&iam_testBinding, 1U) == CORE_E_OK);
    TEST_ASSERT(Sm_BindingReceive(&iam_testBinding, iam_testTransport.data, iam_testTransport.length) == CORE_E_OK);

    /* A notification without the notify bit is refused before sending. */
    TEST_ASSERT(Iam_Revoke(&iam_testIam, 1U, IAM_RESOURCE_SERVICE(IAM_TEST_SERVICE, 1U), IAM_PERMISSION_NOTIFY) ==
                CORE_E_OK);
    TEST_ASSERT(Sm_SkeletonNotify(&iam_testSkeleton, IAM_TEST_EVENT, NULL, 0U) == CORE_E_COMMUNICATION_ERROR);
    TEST_ASSERT(iam_testTransport.count == 1U);
    TEST_ASSERT(Iam_GetDeniedCount(&iam_testIam) == 3U);
    TEST_ASSERT(Iam_Grant(&iam_testIam, 1U, IAM_RESOURCE_SERVICE(IAM_TEST_SERVICE, 1U), IAM_PERMISSION_NOTIFY) ==
                CORE_E_OK);
    TEST_ASSERT(Iam_GetDeniedCount(&iam_testIam) == 3U);

    /* Fetch the stored event so the next one finds an empty slot. */
    TEST_ASSERT(Sm_ProxyGetEvent(&iam_testProxy, IAM_TEST_EVENT, payload, sizeof(payload), &length) == CORE_E_OK);
    /* Without the access hook everything passes. */
    TEST_ASSERT(Sm_BindingSetAccess(&iam_testBinding, NULL, NULL) == CORE_E_OK);
    TEST_ASSERT(Sm_SkeletonNotify(&iam_testSkeleton, IAM_TEST_EVENT, NULL, 0U) == CORE_E_OK);
    TEST_ASSERT(Sm_BindingReceive(&iam_testBinding, iam_testTransport.data, iam_testTransport.length) == CORE_E_OK);
    TEST_ASSERT(Iam_GetDeniedCount(&iam_testIam) == 3U);
}

int test_iam(void)
{
    return Test_RunSuite("Iam", iam_rules_body) + Test_RunSuite("Iam Sm hook", iam_hook_body);
}
