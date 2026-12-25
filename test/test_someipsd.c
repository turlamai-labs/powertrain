/**
 * @file test_someipsd.c
 * @module Test
 * @brief Unit tests of the SOME/IP service discovery.
 * @srs SRS_SomeIpSd_00001, SRS_SomeIpSd_00002, SRS_SomeIpSd_00003,
 *      SRS_SomeIpSd_00004, SRS_SomeIpSd_00005, SRS_SomeIpSd_00006,
 *      SRS_SomeIpSd_00007, SRS_SomeIpSd_00008, SRS_SomeIpSd_00009,
 *      SRS_SomeIpSd_00010, SRS_SomeIpSd_00011
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */
#include <string.h>

#include "Core_Error.h"
#include "Sm.h"
#include "SomeIp.h"
#include "SomeIpSd.h"
#include "harness.h"
#include "tests.h"

#define SD_TEST_FRAME_MAX 16U
#define SD_TEST_SERVICE 0x1102U
#define SD_TEST_INSTANCE 1U
#define SD_TEST_GROUP 1U
#define SD_TEST_EVENT 0x8001U
#define SD_TEST_TTL 3U
#define SD_TEST_TTL_TICKS ((SD_TEST_TTL * 1000U) / SOMEIPSD_TICK_MS)
#define SD_TEST_CLIENT 0x0002U

/* Captured frame of a loopback transport. */
typedef struct
{
    uint32_t length;
    uint8_t data[SOMEIPSD_MESSAGE_MAX_SIZE];
} Sd_TestFrameType;

/* Loopback transport of one agent: sent frames wait for the test. */
typedef struct
{
    Sd_TestFrameType frames[SD_TEST_FRAME_MAX];
    uint32_t count;
    uint32_t fail; /* 1 when every send fails. */
    uint32_t sent; /* Frames ever sent, also when the queue was drained. */
    Sd_TestFrameType last[8]; /* Last frame of every entry kind, also when delivered. */
} Sd_TestTransportType;

static Sd_TestTransportType sd_testTransportA; /* Server agent. */
static Sd_TestTransportType sd_testTransportB; /* Client agent. */
static Sd_TestTransportType sd_testTransportM; /* Service runtime of the test. */
static SomeIpSdType sd_testServer;
static SomeIpSdType sd_testClient;
static Sm_SkeletonType sd_testSkeleton;
static Sm_ProxyType sd_testProxy;
static Sm_BindingType sd_testBinding;
static uint8_t sd_testMulticastAddress[4];
static uint16_t sd_testMulticastPort;
static uint32_t sd_testMulticastCalls;

static Core_ErrorType sd_testSend(void * context, const uint8_t * message, uint32_t length)
{
    Sd_TestTransportType * transport = (Sd_TestTransportType *)context;
    Core_ErrorType result = CORE_E_COMMUNICATION_ERROR;

    if ((transport->fail == 0U) && (transport->count < SD_TEST_FRAME_MAX) && (length <= SOMEIPSD_MESSAGE_MAX_SIZE))
    {
        transport->frames[transport->count].length = length;
        (void)memcpy(transport->frames[transport->count].data, message, length);
        transport->count++;
        transport->sent++;
        (void)memcpy(&transport->last[message[20] & 7U], &transport->frames[transport->count - 1U], sizeof(Sd_TestFrameType));
        result = CORE_E_OK;
    }

    return result;
}

static void sd_testMulticast(void * context, uint16_t service, uint16_t eventgroup, const uint8_t address[4],
                             uint16_t port)
{
    (void)context;
    TEST_ASSERT(service == SD_TEST_SERVICE);
    TEST_ASSERT(eventgroup == SD_TEST_GROUP);
    (void)memcpy(sd_testMulticastAddress, address, 4U);
    sd_testMulticastPort = port;
    sd_testMulticastCalls++;
}

static void sd_testSetup(void)
{
    const uint8_t serverAddress[4] = { 10U, 0U, 0U, 1U };
    const uint8_t clientAddress[4] = { 10U, 0U, 0U, 2U };
    const uint8_t multicast[4] = { 239U, 0U, 0U, 1U };
    const uint32_t events[1] = { SD_TEST_EVENT };
    Sm_ServiceIdType service;

    (void)memset(&sd_testTransportA, 0, sizeof(sd_testTransportA));
    (void)memset(&sd_testTransportB, 0, sizeof(sd_testTransportB));
    (void)memset(&sd_testTransportM, 0, sizeof(sd_testTransportM));
    (void)memset(sd_testMulticastAddress, 0, sizeof(sd_testMulticastAddress));
    sd_testMulticastPort = 0U;
    sd_testMulticastCalls = 0U;

    service.service = SD_TEST_SERVICE;
    service.instance = SD_TEST_INSTANCE;
    (void)Sm_SkeletonCreate(&sd_testSkeleton, service, 1U);
    (void)Sm_ProxyCreate(&sd_testProxy, service, SD_TEST_CLIENT, 1U);
    (void)Sm_BindingInit(&sd_testBinding, sd_testSend, &sd_testTransportM);
    (void)Sm_BindingRegisterSkeleton(&sd_testBinding, &sd_testSkeleton);
    (void)Sm_BindingRegisterProxy(&sd_testBinding, &sd_testProxy);

    (void)SomeIpSd_Init(&sd_testServer, sd_testSend, &sd_testTransportA, 7U);
    (void)SomeIpSd_SetOwnEndpoint(&sd_testServer, serverAddress, 30490U, 30500U);
    (void)SomeIpSd_AddProvidedService(&sd_testServer, SD_TEST_SERVICE, SD_TEST_INSTANCE, 1U, SD_TEST_TTL,
                                     &sd_testSkeleton);
    (void)SomeIpSd_AddProvidedEventgroup(&sd_testServer, SD_TEST_SERVICE, SD_TEST_GROUP, multicast, 30501U);
    (void)SomeIpSd_AddKnownClient(&sd_testServer, SD_TEST_SERVICE, clientAddress, SD_TEST_CLIENT);

    (void)SomeIpSd_Init(&sd_testClient, sd_testSend, &sd_testTransportB, 42U);
    (void)SomeIpSd_SetOwnEndpoint(&sd_testClient, clientAddress, 30490U, 30502U);
    (void)SomeIpSd_SetMulticastHandler(&sd_testClient, sd_testMulticast, NULL);
    (void)SomeIpSd_AddRequiredService(&sd_testClient, SD_TEST_SERVICE, 0xFFFFU, 0U, &sd_testProxy);
    (void)SomeIpSd_AddRequiredEventgroup(&sd_testClient, SD_TEST_SERVICE, SD_TEST_GROUP, events, 1U);
}

/* Delivers every frame of one transport to the other agent. */
static void sd_testDeliver(Sd_TestTransportType * from, SomeIpSdType * to)
{
    while (from->count != 0U)
    {
        Sd_TestFrameType frame = from->frames[0];

        for (uint32_t index = 1U; index < from->count; index++)
        {
            from->frames[index - 1U] = from->frames[index];
        }
        from->count--;
        TEST_ASSERT(SomeIpSd_Receive(to, frame.data, frame.length) == CORE_E_OK);
    }
}

/* Runs the network until both transports are empty. */
static void sd_testPump(void)
{
    for (uint32_t round = 0U; ((sd_testTransportA.count != 0U) || (sd_testTransportB.count != 0U)) && (round < 8U);
         round++)
    {
        sd_testDeliver(&sd_testTransportA, &sd_testClient);
        sd_testDeliver(&sd_testTransportB, &sd_testServer);
    }
    TEST_ASSERT(sd_testTransportA.count == 0U);
    TEST_ASSERT(sd_testTransportB.count == 0U);
}

/* Ticks both agents without delivering anything. */
static void sd_testTickOnly(uint32_t ticks)
{
    for (uint32_t tick = 0U; tick < ticks; tick++)
    {
        TEST_ASSERT(SomeIpSd_MainFunction(&sd_testServer) == CORE_E_OK);
        TEST_ASSERT(SomeIpSd_MainFunction(&sd_testClient) == CORE_E_OK);
    }
}

/* Ticks both agents and runs the network. */
static void sd_testTick(uint32_t ticks)
{
    for (uint32_t tick = 0U; tick < ticks; tick++)
    {
        TEST_ASSERT(SomeIpSd_MainFunction(&sd_testServer) == CORE_E_OK);
        TEST_ASSERT(SomeIpSd_MainFunction(&sd_testClient) == CORE_E_OK);
        sd_testPump();
    }
}

static void sd_testSetupRunning(void)
{
    sd_testSetup();
    TEST_ASSERT(SomeIpSd_StartProviding(&sd_testServer, SD_TEST_SERVICE) == CORE_E_OK);
    TEST_ASSERT(SomeIpSd_StartRequiring(&sd_testClient, SD_TEST_SERVICE) == CORE_E_OK);
    sd_testTick(SOMEIPSD_INITIAL_DELAY_MAX_TICKS + 1U);
    TEST_ASSERT(sd_testProxy.state != (uint8_t)SM_PROXY_INITIAL);
}

static void sd_offer_body(void)
{
    const Sd_TestFrameType * frame;

    sd_testSetup();
    TEST_ASSERT(SomeIpSd_StartProviding(&sd_testServer, SD_TEST_SERVICE) == CORE_E_OK);
    TEST_ASSERT(sd_testSkeleton.offered == 1U);

    /* Nothing before the random delay; the first offer leaves within its maximum. */
    sd_testTickOnly(SOMEIPSD_INITIAL_DELAY_MIN_TICKS - 1U);
    TEST_ASSERT(sd_testTransportA.count == 0U);
    for (uint32_t tick = 0U; (tick < SOMEIPSD_INITIAL_DELAY_MAX_TICKS) && (sd_testTransportA.count == 0U); tick++)
    {
        sd_testTickOnly(1U);
    }
    TEST_ASSERT(sd_testTransportA.count == 1U);

    /* Offer: header, reboot flag, one entry with an endpoint option. */
    frame = &sd_testTransportA.frames[0];
    TEST_ASSERT(frame->length == 53U);
    TEST_ASSERT(frame->data[0] == 0xFFU);
    TEST_ASSERT(frame->data[1] == 0xFFU);
    TEST_ASSERT(frame->data[2] == 0x81U);
    TEST_ASSERT(frame->data[3] == 0x00U);
    TEST_ASSERT(frame->data[4] == 0x00U);
    TEST_ASSERT(frame->data[7] == 45U); /* 8 + 4 flags + 16 entry + 4 + 13 option. */
    TEST_ASSERT(frame->data[11] == 0x00U); /* Request id 0. */
    TEST_ASSERT(frame->data[12] == 1U);
    TEST_ASSERT(frame->data[14] == (uint8_t)SOMEIP_MESSAGE_REQUEST);
    TEST_ASSERT(frame->data[16] == SOMEIPSD_FLAG_REBOOT);
    TEST_ASSERT(frame->data[20] == (uint8_t)SOMEIPSD_ENTRY_OFFER_SERVICE);
    TEST_ASSERT(frame->data[21] == 1U); /* One option. */
    TEST_ASSERT(frame->data[22] == 0U); /* Index 0. */
    TEST_ASSERT(frame->data[23] == 0x11U);
    TEST_ASSERT(frame->data[24] == 0x02U);
    TEST_ASSERT(frame->data[25] == 0x00U);
    TEST_ASSERT(frame->data[26] == 0x01U);
    TEST_ASSERT(frame->data[27] == 1U); /* Major version. */
    TEST_ASSERT(frame->data[28] == 0U);
    TEST_ASSERT(frame->data[29] == 0U);
    TEST_ASSERT(frame->data[30] == SD_TEST_TTL);
    TEST_ASSERT(frame->data[36] == 0U);
    TEST_ASSERT(frame->data[37] == 0U);
    TEST_ASSERT(frame->data[38] == 0U);
    TEST_ASSERT(frame->data[39] == 13U); /* Options array length. */
    TEST_ASSERT(frame->data[40] == 0x00U);
    TEST_ASSERT(frame->data[41] == 0x09U); /* Option length. */
    TEST_ASSERT(frame->data[42] == 0x00U);
    TEST_ASSERT(frame->data[43] == (uint8_t)SOMEIPSD_OPTION_IPV4_ENDPOINT);
    TEST_ASSERT(frame->data[45] == 10U);
    TEST_ASSERT(frame->data[46] == 0U);
    TEST_ASSERT(frame->data[47] == 0U);
    TEST_ASSERT(frame->data[48] == 1U);
    TEST_ASSERT(frame->data[50] == SOMEIPSD_PROTOCOL_UDP);
    TEST_ASSERT(frame->data[51] == 0x77U); /* Port 30500. */
    TEST_ASSERT(frame->data[52] == 0x24U);

    /* Repetition: base interval, doubled, then the main phase. */
    sd_testTransportA.count = 0U;
    sd_testTickOnly(4U);
    TEST_ASSERT(sd_testTransportA.count == 0U);
    sd_testTickOnly(1U);
    TEST_ASSERT(sd_testTransportA.count == 1U);
    sd_testTransportA.count = 0U;
    sd_testTickOnly(9U);
    TEST_ASSERT(sd_testTransportA.count == 0U);
    sd_testTickOnly(1U);
    TEST_ASSERT(sd_testTransportA.count == 1U); /* Interval 10. */
    sd_testTransportA.count = 0U;
    sd_testTickOnly(SOMEIPSD_CYCLIC_TICKS - 1U);
    TEST_ASSERT(sd_testTransportA.count == 0U);
    sd_testTickOnly(1U);
    TEST_ASSERT(sd_testTransportA.count == 1U); /* The doubled interval reaches the maximum: main phase. */

    /* The stop offer carries a time to live of 0 and ends the phase. */
    sd_testTransportA.count = 0U;
    TEST_ASSERT(SomeIpSd_StopProviding(&sd_testServer, SD_TEST_SERVICE) == CORE_E_OK);
    TEST_ASSERT(sd_testTransportA.count == 1U);
    TEST_ASSERT(sd_testTransportA.frames[0].data[30] == 0U);
    TEST_ASSERT(sd_testSkeleton.offered == 0U);
    sd_testTransportA.count = 0U;
    TEST_ASSERT(SomeIpSd_StopProviding(&sd_testServer, SD_TEST_SERVICE) == CORE_E_OK);
    TEST_ASSERT(sd_testTransportA.count == 0U);
    sd_testTickOnly(SOMEIPSD_CYCLIC_TICKS + 1U);
    TEST_ASSERT(sd_testTransportA.count == 0U);
}

static void sd_discover_body(void)
{
    const Sd_TestFrameType * frame;
    uint8_t payload[8];
    uint32_t length = 0U;
    uint8_t savedFrame[SOMEIPSD_MESSAGE_MAX_SIZE];
    uint32_t savedLength;

    sd_testSetup();
    TEST_ASSERT(SomeIpSd_StartRequiring(&sd_testClient, SD_TEST_SERVICE) == CORE_E_OK);
    sd_testTickOnly(1U);
    for (uint32_t tick = 0U; (tick < SOMEIPSD_INITIAL_DELAY_MAX_TICKS) && (sd_testTransportB.count == 0U); tick++)
    {
        sd_testTickOnly(1U);
    }

    /* The search names the service with a wildcard instance and version. */
    TEST_ASSERT(sd_testTransportB.count == 1U);
    frame = &sd_testTransportB.frames[0];
    TEST_ASSERT(frame->data[20] == (uint8_t)SOMEIPSD_ENTRY_FIND_SERVICE);
    TEST_ASSERT(frame->data[21] == 0U);
    TEST_ASSERT(frame->data[23] == 0x11U);
    TEST_ASSERT(frame->data[25] == 0xFFU);
    TEST_ASSERT(frame->data[26] == 0xFFU);
    TEST_ASSERT(frame->data[27] == 0U);
    TEST_ASSERT(frame->data[30] == SOMEIPSD_FIND_TTL_SECONDS);
    TEST_ASSERT(frame->length == 40U); /* No options. */

    /* Nothing answers: the server is not providing yet. */
    TEST_ASSERT(sd_testTransportA.count == 0U);
    TEST_ASSERT(sd_testProxy.state == (uint8_t)SM_PROXY_INITIAL);

    /* The server starts: its offer reaches the client, which subscribes. */
    TEST_ASSERT(SomeIpSd_StartProviding(&sd_testServer, SD_TEST_SERVICE) == CORE_E_OK);
    sd_testTick(SOMEIPSD_INITIAL_DELAY_MAX_TICKS + 1U);
    TEST_ASSERT(sd_testProxy.state != (uint8_t)SM_PROXY_INITIAL);
    sd_testTick(SOMEIPSD_INITIAL_DELAY_MAX_TICKS + 1U);

    /* Subscribe: event group in the reserved bytes, the client's endpoint. */
    TEST_ASSERT(sd_testProxy.state != (uint8_t)SM_PROXY_INITIAL);
    frame = &sd_testTransportB.last[SOMEIPSD_ENTRY_SUBSCRIBE & 7U];
    TEST_ASSERT(frame->length == 53U);
    TEST_ASSERT(frame->data[20] == (uint8_t)SOMEIPSD_ENTRY_SUBSCRIBE);
    TEST_ASSERT(frame->data[31] == 0x00U);
    TEST_ASSERT(frame->data[32] == SD_TEST_GROUP);
    TEST_ASSERT(frame->data[30] == SD_TEST_TTL);
    TEST_ASSERT(frame->data[39] == 13U);
    TEST_ASSERT(frame->data[43] == (uint8_t)SOMEIPSD_OPTION_IPV4_ENDPOINT);
    TEST_ASSERT(frame->data[45] == 10U);
    TEST_ASSERT(frame->data[48] == 2U);
    TEST_ASSERT(frame->data[51] == 0x77U); /* Port 30502. */
    TEST_ASSERT(frame->data[52] == 0x26U);
    TEST_ASSERT(frame->data[16] == 0U); /* A refresh follows a received message. */

    /* The server grants it: the client is on the skeleton's list, the
     * acknowledgement carries the multicast address. */
    TEST_ASSERT(sd_testSkeleton.clientCount == 1U);
    TEST_ASSERT(sd_testSkeleton.clients[0] == SD_TEST_CLIENT);
    frame = &sd_testTransportA.last[SOMEIPSD_ENTRY_SUBSCRIBE_ACK & 7U];
    TEST_ASSERT(frame->length == 53U);
    TEST_ASSERT(frame->data[31] == 0x00U);
    TEST_ASSERT(frame->data[32] == SD_TEST_GROUP);
    TEST_ASSERT(frame->data[30] == SD_TEST_TTL);
    TEST_ASSERT(frame->data[43] == (uint8_t)SOMEIPSD_OPTION_IPV4_MULTICAST);
    TEST_ASSERT(frame->data[45] == 239U);
    TEST_ASSERT(frame->data[51] == 0x77U); /* Port 30501. */
    TEST_ASSERT(frame->data[52] == 0x25U);

/* The client activated the subscription and reported the group. */
    TEST_ASSERT(sd_testMulticastCalls >= 1U);
    TEST_ASSERT(sd_testMulticastAddress[0] == 239U);
    TEST_ASSERT(sd_testMulticastAddress[3] == 1U);
    TEST_ASSERT(sd_testMulticastPort == 30501U);

    /* A notification through the service runtime reaches the proxy. */
    TEST_ASSERT(Sm_SkeletonNotify(&sd_testSkeleton, SD_TEST_EVENT, (const uint8_t *)"evt", 3U) == CORE_E_OK);
    TEST_ASSERT(sd_testTransportM.count == 1U);
    savedLength = sd_testTransportM.frames[0].length;
    (void)memcpy(savedFrame, sd_testTransportM.frames[0].data, savedLength);
    sd_testTransportM.count = 0U;
    TEST_ASSERT(Sm_BindingReceive(&sd_testBinding, savedFrame, savedLength) == CORE_E_OK);
    TEST_ASSERT(sd_testTransportM.count == 0U); /* The notification went to the proxy. */
    TEST_ASSERT(Sm_ProxyGetEvent(&sd_testProxy, SD_TEST_EVENT, payload, sizeof(payload), &length) == CORE_E_OK);
    TEST_ASSERT(length == 3U);
    TEST_ASSERT(memcmp(payload, "evt", 3U) == 0);

    /* Once the reboot flag of an agent was cleared it stays cleared. */
    TEST_ASSERT(sd_testServer.rebootFlag == 0U);
    TEST_ASSERT(sd_testClient.rebootFlag == 0U);
}

static void sd_expiry_body(void)
{
    sd_testSetupRunning();
    TEST_ASSERT(sd_testSkeleton.clientCount == 1U);

    /* Offers stop without a stop offer: the time to live of the offer and
     * of the subscription runs out on both sides. */
    sd_testServer.provided[0].phase = SOMEIPSD_PHASE_DOWN;
    sd_testTick(SOMEIPSD_CYCLIC_TICKS);
    TEST_ASSERT(sd_testProxy.state != (uint8_t)SM_PROXY_INITIAL);
    TEST_ASSERT(sd_testSkeleton.clientCount == 1U);
    sd_testTick(SD_TEST_TTL_TICKS + SOMEIPSD_CYCLIC_TICKS);
    TEST_ASSERT(sd_testProxy.state == (uint8_t)SM_PROXY_INITIAL);
    TEST_ASSERT(sd_testSkeleton.clientCount == 0U);

    /* Stop offering: the final offer ends the service at once. */
    sd_testSetupRunning();
    TEST_ASSERT(SomeIpSd_StopProviding(&sd_testServer, SD_TEST_SERVICE) == CORE_E_OK);
    sd_testPump();
    TEST_ASSERT(sd_testProxy.state == (uint8_t)SM_PROXY_INITIAL);

    /* Stop using: the end of the subscription reaches the server. */
    sd_testSetupRunning();
    TEST_ASSERT(SomeIpSd_StopRequiring(&sd_testClient, SD_TEST_SERVICE) == CORE_E_OK);
    TEST_ASSERT(sd_testProxy.state == (uint8_t)SM_PROXY_INITIAL);
    sd_testPump();
    TEST_ASSERT(sd_testSkeleton.clientCount == 0U);
    TEST_ASSERT(sd_testTransportB.last[SOMEIPSD_ENTRY_SUBSCRIBE & 7U].length == 53U); /* End of subscription. */
    TEST_ASSERT(sd_testTransportB.last[SOMEIPSD_ENTRY_SUBSCRIBE & 7U].data[30] == 0U);
    TEST_ASSERT(sd_testTransportA.last[SOMEIPSD_ENTRY_SUBSCRIBE_ACK & 7U].length == 40U); /* Acknowledgement with ttl 0. */
    TEST_ASSERT(sd_testTransportA.last[SOMEIPSD_ENTRY_SUBSCRIBE_ACK & 7U].data[30] == 0U);
    sd_testPump();
    TEST_ASSERT(SomeIpSd_StopRequiring(&sd_testClient, SD_TEST_SERVICE) == CORE_E_OK);
}

static void sd_reject_body(void)
{
    const uint32_t events[1] = { SD_TEST_EVENT };
    uint8_t frame[SOMEIPSD_MESSAGE_MAX_SIZE];
    SomeIpSdType * server = &sd_testServer;
    uint8_t address[4] = { 10U, 9U, 9U, 9U };

    sd_testSetupRunning();

    /* The known client leaves before an unknown one arrives. */
    TEST_ASSERT(SomeIpSd_StopRequiring(&sd_testClient, SD_TEST_SERVICE) == CORE_E_OK);
    sd_testPump();
    TEST_ASSERT(sd_testSkeleton.clientCount == 0U);

    /* An unknown client address is refused: acknowledgement with ttl 0. */
    TEST_ASSERT(SomeIpSd_Init(&sd_testClient, sd_testSend, &sd_testTransportB, 42U) == CORE_E_OK);
    TEST_ASSERT(SomeIpSd_SetOwnEndpoint(&sd_testClient, address, 30490U, 30502U) == CORE_E_OK);
    (void)SomeIpSd_AddRequiredService(&sd_testClient, SD_TEST_SERVICE, 0xFFFFU, 0U, &sd_testProxy);
    TEST_ASSERT(SomeIpSd_AddRequiredEventgroup(&sd_testClient, SD_TEST_SERVICE, SD_TEST_GROUP, events, 1U) == CORE_E_OK);
    TEST_ASSERT(SomeIpSd_StartRequiring(&sd_testClient, SD_TEST_SERVICE) == CORE_E_OK);
    sd_testTick(SOMEIPSD_INITIAL_DELAY_MAX_TICKS + 1U);
    TEST_ASSERT(sd_testSkeleton.clientCount == 0U); /* Nobody subscribed yet. */
    sd_testTick(SOMEIPSD_CYCLIC_TICKS);
    /* The unknown client's subscribe was answered with ttl 0. */
    TEST_ASSERT(sd_testTransportA.last[SOMEIPSD_ENTRY_SUBSCRIBE_ACK & 7U].length == 40U);
    TEST_ASSERT(sd_testTransportA.last[SOMEIPSD_ENTRY_SUBSCRIBE_ACK & 7U].data[30] == 0U);
    TEST_ASSERT(sd_testSkeleton.clientCount == 0U); /* Nothing was granted. */

    /* An unknown event group is refused the same way. */
    (void)SomeIpSd_AddRequiredEventgroup(&sd_testClient, SD_TEST_SERVICE, 99U, NULL, 0U);
    sd_testTransportA.count = 0U;
    sd_testTransportB.count = 0U;
    sd_testTick(SOMEIPSD_CYCLIC_TICKS + 1U);
    TEST_ASSERT(sd_testTransportA.last[SOMEIPSD_ENTRY_SUBSCRIBE_ACK & 7U].length == 40U);

    /* A malformed discovery message is refused. */
    (void)memset(frame, 0, sizeof(frame));
    TEST_ASSERT(SomeIpSd_Receive(server, frame, 4U) != CORE_E_OK);
    frame[12] = 1U;
    TEST_ASSERT(SomeIpSd_Receive(server, frame, SOMEIP_HEADER_SIZE) == CORE_E_STATE_VIOLATION);
    TEST_ASSERT(SomeIpSd_Receive(server, frame, SOMEIP_HEADER_SIZE + 8U) == CORE_E_STATE_VIOLATION);

    /* A search for another service is not answered. */
    sd_testTransportA.count = 0U;
    frame[0] = 0xFFU;
    frame[1] = 0xFFU;
    frame[2] = 0x81U;
    frame[3] = 0x00U;
    frame[7] = 8U + 4U + 16U + 4U;
    frame[12] = 1U;
    frame[20] = (uint8_t)SOMEIPSD_ENTRY_FIND_SERVICE;
    frame[23] = 0x77U;
    TEST_ASSERT(SomeIpSd_Receive(server, frame, SOMEIP_HEADER_SIZE + 24U) == CORE_E_OK);
    TEST_ASSERT(sd_testTransportA.count == 0U);
    frame[23] = 0x11U;
    frame[24] = 0x02U;
    frame[25] = 0xFFU; /* Any instance. */
    frame[26] = 0xFFU;
    TEST_ASSERT(SomeIpSd_Receive(server, frame, SOMEIP_HEADER_SIZE + 24U) == CORE_E_OK);
    TEST_ASSERT(sd_testTransportA.count == 1U); /* Matching search is answered. */

    /* A transport failure is reported. */
    sd_testTransportA.fail = 1U;
    TEST_ASSERT(SomeIpSd_Receive(server, frame, SOMEIP_HEADER_SIZE + 24U) == CORE_E_COMMUNICATION_ERROR);
    TEST_ASSERT(SomeIpSd_StopProviding(server, SD_TEST_SERVICE) == CORE_E_COMMUNICATION_ERROR);
    sd_testTransportA.fail = 0U;
}

static void sd_invalid_body(void)
{
    const uint8_t address[4] = { 1U, 2U, 3U, 4U };
    const uint32_t events[SOMEIPSD_EVENTS_PER_GROUP_MAX + 1U] = { 0U };
    Sm_ProxyType proxy;
    Sm_ServiceIdType service;

    TEST_ASSERT(SomeIpSd_Init(NULL, sd_testSend, NULL, 1U) == CORE_E_INVALID_ARG);
    TEST_ASSERT(SomeIpSd_Init(&sd_testServer, NULL, NULL, 1U) == CORE_E_INVALID_ARG);
    TEST_ASSERT(SomeIpSd_SetOwnEndpoint(NULL, address, 1U, 1U) == CORE_E_INVALID_ARG);
    TEST_ASSERT(SomeIpSd_SetOwnEndpoint(&sd_testServer, NULL, 1U, 1U) == CORE_E_INVALID_ARG);
    TEST_ASSERT(SomeIpSd_SetMulticastHandler(NULL, NULL, NULL) == CORE_E_INVALID_ARG);
    TEST_ASSERT(SomeIpSd_Receive(NULL, NULL, 0U) == CORE_E_INVALID_ARG);
    TEST_ASSERT(SomeIpSd_MainFunction(NULL) == CORE_E_INVALID_ARG);

    sd_testSetup();
    TEST_ASSERT(SomeIpSd_AddProvidedService(NULL, 1U, 1U, 1U, 1U, &sd_testSkeleton) == CORE_E_INVALID_ARG);
    TEST_ASSERT(SomeIpSd_AddProvidedService(&sd_testServer, 1U, 1U, 1U, 1U, NULL) == CORE_E_INVALID_ARG);
    TEST_ASSERT(SomeIpSd_AddProvidedEventgroup(&sd_testServer, 0x1234U, 1U, NULL, 0U) == CORE_E_NOT_FOUND);
    TEST_ASSERT(SomeIpSd_AddKnownClient(&sd_testServer, 0x1234U, address, 1U) == CORE_E_NOT_FOUND);
    TEST_ASSERT(SomeIpSd_AddKnownClient(&sd_testServer, SD_TEST_SERVICE, NULL, 1U) == CORE_E_INVALID_ARG);
    TEST_ASSERT(SomeIpSd_StartProviding(&sd_testServer, 0x1234U) == CORE_E_NOT_FOUND);
    TEST_ASSERT(SomeIpSd_StopProviding(&sd_testServer, 0x1234U) == CORE_E_NOT_FOUND);
    TEST_ASSERT(SomeIpSd_AddRequiredEventgroup(&sd_testServer, 0x1234U, 1U, NULL, 0U) == CORE_E_NOT_FOUND);
    TEST_ASSERT(SomeIpSd_AddRequiredEventgroup(&sd_testClient, SD_TEST_SERVICE, 1U, NULL, 1U) == CORE_E_INVALID_ARG);
    TEST_ASSERT(SomeIpSd_AddRequiredEventgroup(&sd_testClient, SD_TEST_SERVICE, 1U, events,
                                              (SOMEIPSD_EVENTS_PER_GROUP_MAX + 1U)) == CORE_E_RESOURCE_UNAVAILABLE);
    TEST_ASSERT(SomeIpSd_StartRequiring(&sd_testClient, 0x1234U) == CORE_E_NOT_FOUND);
    TEST_ASSERT(SomeIpSd_StopRequiring(&sd_testClient, 0x1234U) == CORE_E_NOT_FOUND);
    TEST_ASSERT(SomeIpSd_StopRequiring(&sd_testClient, SD_TEST_SERVICE) == CORE_E_OK);

    /* Every table is bounded. */
    service.service = 5U;
    service.instance = 1U;
    (void)Sm_ProxyCreate(&proxy, service, 9U, 1U);
    TEST_ASSERT(SomeIpSd_AddRequiredService(&sd_testClient, 5U, 1U, 1U, &proxy) == CORE_E_OK);
    service.service = 6U;
    (void)Sm_ProxyCreate(&proxy, service, 9U, 1U);
    TEST_ASSERT(SomeIpSd_AddRequiredService(&sd_testClient, 6U, 1U, 1U, &proxy) == CORE_E_RESOURCE_UNAVAILABLE);
    TEST_ASSERT(SomeIpSd_AddProvidedEventgroup(&sd_testServer, SD_TEST_SERVICE, 2U, NULL, 0U) == CORE_E_OK);
    TEST_ASSERT(SomeIpSd_AddProvidedEventgroup(&sd_testServer, SD_TEST_SERVICE, 3U, NULL, 0U)
                == CORE_E_RESOURCE_UNAVAILABLE);
    TEST_ASSERT(SomeIpSd_AddKnownClient(&sd_testServer, SD_TEST_SERVICE, address, 0x0100U) == CORE_E_OK);
    TEST_ASSERT(SomeIpSd_AddKnownClient(&sd_testServer, SD_TEST_SERVICE, address, 0x0101U) == CORE_E_RESOURCE_UNAVAILABLE);
}

int test_someipsd(void)
{
    int failures = Test_RunSuite("sd_offer", sd_offer_body);
    failures += Test_RunSuite("sd_discover", sd_discover_body);
    failures += Test_RunSuite("sd_expiry", sd_expiry_body);
    failures += Test_RunSuite("sd_reject", sd_reject_body);
    failures += Test_RunSuite("sd_invalid", sd_invalid_body);

    return failures;
}
