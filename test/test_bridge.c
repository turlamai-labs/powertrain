/**
 * @file test_bridge.c
 * @module Test
 * @brief Host tests of the link to the MCU.
 * @description
 *   One end of the link plays both sides over a capture buffer and, in one
 *   case, over the host UDP transport. The checks cover the documented
 *   layout of a frame (down to the CRC32 of a fixed message, the same
 *   frame the MCU end produces in chassis), the dispatch of a frame to
 *   the binding of the link and to the local binding (a proxy of a MCU
 *   service sends through the link and receives its response; a request
 *   of the MCU reaches a local skeleton), noise before a frame, a
 *   corrupted frame that costs one byte while the frame after it still
 *   arrives, a malformed header, sequence gaps, an unrouted channel, the
 *   E2E trailer hooks, a full receive ring, a polled transport, the UDP
 *   transport and the development errors.
 * @srs SRS_Bridge_00003, SRS_Bridge_00004, SRS_Bridge_00005, SRS_Bridge_00006,
 *      SRS_Bridge_00007, SRS_Bridge_00008, SRS_Bridge_00009, SRS_Bridge_00010,
 *      SRS_Bridge_00011
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */

#include <string.h>
#include <unistd.h>
#include "harness.h"
#include "Bridge.h"
#include "Bridge_Types.h"
#include "Bridge_Udp.h"
#include "Core_Error.h"
#include "Crc.h"
#include "SomeIp.h"
#include "Sm.h"
#include "tests.h"

/* The routing table lives in the configuration file; the configuration
 * header cannot declare it (it is included by Bridge_Types.h). */
extern const Bridge_RouteType Bridge_RoutesConfig[BRIDGE_ROUTE_COUNT];

/* The frame Bridge_Send must build: channel 0x8100, nine bytes of payload,
 * sequence zero, time stamp 0x0102030405060708 and the CRC32. The MCU end
 * of the link builds exactly these bytes in its own test. */
static const uint8_t GoldenFrame[] =
{
    0xB5U, 0x5AU, 0xC3U, 0x3CU, 0x01U, 0x00U, 0x81U, 0x00U,
    0x00U, 0x09U, 0x00U, 0x00U, 0x01U, 0x02U, 0x03U, 0x04U,
    0x05U, 0x06U, 0x07U, 0x08U, 0x31U, 0x32U, 0x33U, 0x34U,
    0x35U, 0x36U, 0x37U, 0x38U, 0x39U, 0xC9U, 0xCBU, 0xCEU,
    0x8FU
};

#define BRIDGE_TEST_METHOD      (1U)
#define BRIDGE_TEST_CLIENT      (0x0001U)

static uint8_t TxCatch[256];
static uint32_t TxLength;
static uint8_t TxReject;
static uint8_t PollBytes[300];
static uint32_t PollLength;
static uint32_t PollReturns;
static uint8_t LocalCatch[256];
static uint32_t LocalLength;
static uint64_t FixedTimestamp;
static Sm_BindingType LocalBinding;

/**
 * @brief Capture one frame the module wrote.
 */
static Core_ErrorType CaptureWrite(void * context, const uint8_t * data, uint16_t length)
{
    (void)context;
    if (TxReject != 0U)
    {
        return CORE_E_COMMUNICATION_ERROR;
    }
    memcpy(TxCatch, data, (size_t)length);
    TxLength = length;
    return CORE_E_OK;
}

/**
 * @brief Hand the test's bytes back to the poll.
 */
static uint16_t PollRead(void * context, uint8_t * buffer, uint16_t capacity)
{
    (void)context;
    if (PollReturns == 0U)
    {
        return 0U;
    }
    PollReturns--;
    memcpy(buffer, PollBytes, (size_t)PollLength);
    return (uint16_t)((PollLength < capacity) ? PollLength : capacity);
}

/**
 * @brief Return a fixed synchronized time.
 */
static uint64_t FixedTime(void * context)
{
    (void)context;
    return FixedTimestamp;
}

/**
 * @brief Capture one message the local binding sent.
 */
static Core_ErrorType LocalSend(void * context, const uint8_t * message, uint32_t length)
{
    (void)context;
    memcpy(LocalCatch, message, (size_t)length);
    LocalLength = length;
    return CORE_E_OK;
}

/* The configuration of the capture tests. */
static Bridge_ConfigType Config =
{
    BRIDGE_ROUTE_COUNT, Bridge_RoutesConfig, CaptureWrite, NULL, FixedTime, &LocalBinding, NULL
};

static Bridge_Type Link;

/**
 * @brief Build a frame the way the sender does, for the receive tests.
 */
static uint16_t BuildFrame(uint8_t * frame, uint16_t channel, uint16_t sequence, const uint8_t * payload, uint16_t length, uint8_t flags)
{
    uint16_t total = (uint16_t)(BRIDGE_HEADER_SIZE + length + BRIDGE_CRC_SIZE);
    uint32_t crc;

    frame[0] = BRIDGE_SOF_0;
    frame[1] = BRIDGE_SOF_1;
    frame[2] = BRIDGE_SOF_2;
    frame[3] = BRIDGE_SOF_3;
    frame[4] = BRIDGE_VERSION;
    frame[5] = flags;
    frame[6] = (uint8_t)(channel >> 8);
    frame[7] = (uint8_t)channel;
    frame[8] = (uint8_t)(length >> 8);
    frame[9] = (uint8_t)length;
    frame[10] = (uint8_t)(sequence >> 8);
    frame[11] = (uint8_t)sequence;
    (void)memset(&frame[12], 0, 8U);
    memcpy(&frame[BRIDGE_HEADER_SIZE], payload, (size_t)length);
    crc = Crc_CalculateCRC32(&frame[4], (uint32_t)(total - BRIDGE_CRC_SIZE - 4U), 0xFFFFFFFFU, 1U);
    frame[total - 4U] = (uint8_t)(crc >> 24);
    frame[total - 3U] = (uint8_t)(crc >> 16);
    frame[total - 2U] = (uint8_t)(crc >> 8);
    frame[total - 1U] = (uint8_t)crc;
    return total;
}

/**
 * @brief Repair the CRC32 of a frame the test changed.
 */
static void RepairCrc(uint8_t * frame, uint16_t total)
{
    const uint32_t crc = Crc_CalculateCRC32(&frame[4], (uint32_t)(total - 8U), 0xFFFFFFFFU, 1U);

    frame[total - 4U] = (uint8_t)(crc >> 24);
    frame[total - 3U] = (uint8_t)(crc >> 16);
    frame[total - 2U] = (uint8_t)(crc >> 8);
    frame[total - 1U] = (uint8_t)crc;
}

/**
 * @brief Build a SOME/IP request message with a one byte payload.
 */
static uint32_t BuildRequest(uint8_t * message, uint16_t service, uint16_t method, uint32_t requestId)
{
    message[0] = (uint8_t)(service >> 8);
    message[1] = (uint8_t)service;
    message[2] = (uint8_t)(method >> 8);
    message[3] = (uint8_t)method;
    message[4] = 0U;
    message[5] = 0U;
    message[6] = 0U;
    message[7] = 9U; /* length: request id, version, type, code and one byte */
    message[8] = (uint8_t)(requestId >> 24);
    message[9] = (uint8_t)(requestId >> 16);
    message[10] = (uint8_t)(requestId >> 8);
    message[11] = (uint8_t)requestId;
    message[12] = 1U; /* protocol version */
    message[13] = 1U; /* interface version */
    message[14] = 0x00U; /* message type: request */
    message[15] = 0U; /* return code */
    message[16] = 0x72U; /* one byte of payload */
    return 17U;
}

/**
 * @brief Reset the link and the catches.
 */
static void Reset(void)
{
    TxLength = 0U;
    TxReject = 0U;
    PollLength = 0U;
    PollReturns = 0U;
    LocalLength = 0U;
    FixedTimestamp = 0x0102030405060708ULL;
    Config.Write = CaptureWrite;
    Config.Read = NULL;
    Config.Time = FixedTime;
    Config.Context = NULL;
    (void)Sm_BindingInit(&LocalBinding, LocalSend, NULL);
    TEST_ASSERT(Bridge_Init(&Link, &Config) == CORE_E_OK);
}

/**
 * @brief A trailer of one byte: the sum of the payload.
 */
static uint32_t SumProtect(void * context, const uint8_t * data, uint16_t length, uint8_t * trailer, uint32_t capacity)
{
    uint16_t index;
    uint8_t sum = 0U;

    (void)context;
    if (capacity < 1U)
    {
        return 0U;
    }
    for (index = 0U; index < length; index++)
    {
        sum = (uint8_t)(sum + data[index]);
    }
    trailer[0] = sum;
    return 1U;
}

/**
 * @brief Verify the sum trailer.
 */
static uint8_t SumCheck(void * context, const uint8_t * data, uint16_t length, uint16_t * dataLength)
{
    uint16_t index;
    uint8_t sum = 0U;

    (void)context;
    if (length < 2U)
    {
        return 0U;
    }
    for (index = 0U; index < (uint16_t)(length - 1U); index++)
    {
        sum = (uint8_t)(sum + data[index]);
    }
    *dataLength = (uint16_t)(length - 1U);
    return (sum == data[length - 1U]) ? 1U : 0U;
}

/**
 * @brief The frame of a fixed message is the one documented for both ends.
 */
static void TestGoldenFrame(void)
{
    Reset();
    TEST_ASSERT(Bridge_Send(&Link, BRIDGE_SERVICE_FBL, (const uint8_t *)"123456789", 9U, 0U) == CORE_E_OK);
    TEST_ASSERT(TxLength == sizeof(GoldenFrame));
    TEST_ASSERT(memcmp(TxCatch, GoldenFrame, sizeof(GoldenFrame)) == 0);
    (void)Bridge_DeInit(&Link);
}

/**
 * @brief A proxy of a MCU service sends through the link and gets its response.
 */
static void TestProxyRoundTrip(void)
{
    Sm_ProxyType proxy;
    const Sm_ServiceIdType service = { BRIDGE_SERVICE_FBL, 0U };
    uint32_t requestId = 0U;
    uint8_t frame[64];
    uint8_t reply[17];
    uint8_t payload[8];
    const uint8_t RequestPayload[1] = { 0x72U };
    uint32_t payloadLength = 0U;
    uint8_t returnCode = 0U;
    Bridge_StatisticsType statistics;

    Reset();
    TEST_ASSERT(Sm_ProxyCreate(&proxy, service, BRIDGE_TEST_CLIENT, 1U) == CORE_E_OK);
    TEST_ASSERT(Sm_BindingRegisterProxy(&Link.Binding, &proxy) == CORE_E_OK);
    TEST_ASSERT(Sm_ProxySetAvailable(&proxy, 1U) == CORE_E_OK);
    TEST_ASSERT(Sm_ProxyRequest(&proxy, BRIDGE_TEST_METHOD, RequestPayload, 1U, 10U, &requestId) == CORE_E_OK);
    /* The frame carries the request under the channel of the service. */
    TEST_ASSERT(TxLength == (uint32_t)(BRIDGE_HEADER_SIZE + 17U + BRIDGE_CRC_SIZE));
    TEST_ASSERT(TxCatch[6] == 0x81U);
    TEST_ASSERT(TxCatch[7] == 0x00U);
    TEST_ASSERT(TxCatch[11] == 0x00U); /* sequence zero, low byte */
    TEST_ASSERT(TxCatch[BRIDGE_HEADER_SIZE] == 0x81U); /* message id of the request */

    /* The MCU answers with the same message id and request id, as a response. */
    memcpy(reply, &TxCatch[BRIDGE_HEADER_SIZE], 17U);
    reply[14] = 0x80U; /* message type: response */
    reply[16] = 0x61U;
    (void)BuildFrame(frame, BRIDGE_SERVICE_FBL, 0U, reply, 17U, 0U);
    TEST_ASSERT(Bridge_Receive(&Link, frame, (uint32_t)(BRIDGE_HEADER_SIZE + 17U + BRIDGE_CRC_SIZE)) == CORE_E_OK);
    TEST_ASSERT(Sm_ProxyGetReply(&proxy, requestId, &returnCode, payload, sizeof(payload), &payloadLength) == CORE_E_OK);
    TEST_ASSERT(payloadLength == 1U);
    TEST_ASSERT(payload[0] == 0x61U);
    TEST_ASSERT(Bridge_GetStatistics(&Link, &statistics) == CORE_E_OK);
    TEST_ASSERT(statistics.FramesSent == 1U);
    TEST_ASSERT(statistics.FramesReceived == 1U);
    (void)Sm_BindingUnregisterProxy(&Link.Binding, &proxy);
    (void)Bridge_DeInit(&Link);
}

/**
 * @brief A request of the MCU for a local service reaches the local skeleton.
 */
static void TestRequestFromMcuReachesSkeleton(void)
{
    Sm_SkeletonType skeleton;
    const Sm_ServiceIdType service = { BRIDGE_SERVICE_DIAG, 0U };
    uint8_t message[17];
    uint8_t frame[64];
    uint8_t payload[8];
    uint32_t payloadLength = 0U;
    SomeIp_HeaderType header;

    Reset();
    TEST_ASSERT(Sm_SkeletonCreate(&skeleton, service, 1U) == CORE_E_OK);
    TEST_ASSERT(Sm_BindingRegisterSkeleton(&LocalBinding, &skeleton) == CORE_E_OK);
    TEST_ASSERT(Sm_SkeletonSetOffered(&skeleton, 1U) == CORE_E_OK);
    (void)BuildRequest(message, BRIDGE_SERVICE_DIAG, BRIDGE_TEST_METHOD, 7U);
    (void)BuildFrame(frame, BRIDGE_SERVICE_DIAG, 0U, message, 17U, 0U);
    TEST_ASSERT(Bridge_Receive(&Link, frame, (uint32_t)(BRIDGE_HEADER_SIZE + 17U + BRIDGE_CRC_SIZE)) == CORE_E_OK);
    TEST_ASSERT(Sm_SkeletonGetRequest(&skeleton, &header, payload, sizeof(payload), &payloadLength) == CORE_E_OK);
    TEST_ASSERT(header.requestId == 7U);
    TEST_ASSERT(payloadLength == 1U);
    TEST_ASSERT(payload[0] == 'r');
    /* The response goes back through the local binding; the application
     * hands it to the link under the channel of the service. */
    TEST_ASSERT(Sm_SkeletonSendResponse(&skeleton, &header, 0U, (const uint8_t *)"ok", 2U) == CORE_E_OK);
    TEST_ASSERT(LocalLength == 18U);
    TEST_ASSERT(Bridge_Send(&Link, BRIDGE_SERVICE_DIAG, LocalCatch, LocalLength, 0U) == CORE_E_OK);
    TEST_ASSERT(TxCatch[6] == 0x82U);
    TEST_ASSERT(TxCatch[7] == 0x00U);
    (void)Sm_BindingUnregisterSkeleton(&LocalBinding, &skeleton);
    (void)Bridge_DeInit(&Link);
}

/**
 * @brief Frames arrive whole, byte by byte and after noise.
 */
static void TestReceiveShapes(void)
{
    uint32_t index;
    uint8_t stream[40];
    Bridge_StatisticsType statistics;

    Reset();
    TEST_ASSERT(Bridge_Receive(&Link, GoldenFrame, sizeof(GoldenFrame)) == CORE_E_OK);
    for (index = 0U; index < sizeof(GoldenFrame); index++)
    {
        TEST_ASSERT(Bridge_Receive(&Link, &GoldenFrame[index], 1U) == CORE_E_OK);
    }
    (void)memset(stream, 0xEE, sizeof(stream));
    memcpy(&stream[7], GoldenFrame, sizeof(GoldenFrame));
    TEST_ASSERT(Bridge_Receive(&Link, stream, (uint32_t)(7U + sizeof(GoldenFrame))) == CORE_E_OK);
    TEST_ASSERT(Bridge_GetStatistics(&Link, &statistics) == CORE_E_OK);
    /* The golden frame is not routed on this end (channel 0x8100 is routed);
     * the frames were dispatched to the binding, where no proxy waited. */
    TEST_ASSERT(statistics.FramesCorrupted == 0U);
    TEST_ASSERT(statistics.FramesOutOfSequence == 2U);
    (void)Bridge_DeInit(&Link);
}

/**
 * @brief A corrupted frame costs one byte; the next frame still arrives.
 */
static void TestResync(void)
{
    uint8_t stream[70];
    Bridge_StatisticsType statistics;

    Reset();
    memcpy(stream, GoldenFrame, sizeof(GoldenFrame));
    stream[22] = (uint8_t)(stream[22] ^ 0xFFU);
    memcpy(&stream[sizeof(GoldenFrame)], GoldenFrame, sizeof(GoldenFrame));
    TEST_ASSERT(Bridge_Receive(&Link, stream, (uint32_t)(2U * sizeof(GoldenFrame))) == CORE_E_OK);
    TEST_ASSERT(Bridge_GetStatistics(&Link, &statistics) == CORE_E_OK);
    TEST_ASSERT(statistics.FramesCorrupted == 1U);
    TEST_ASSERT(statistics.FramesOutOfSequence == 0U);
    stream[4] = 0x02U; /* version the receiver does not know */
    TEST_ASSERT(Bridge_Receive(&Link, stream, sizeof(GoldenFrame)) == CORE_E_OK);
    TEST_ASSERT(Bridge_GetStatistics(&Link, &statistics) == CORE_E_OK);
    TEST_ASSERT(statistics.FramesCorrupted == 2U);
    (void)Bridge_DeInit(&Link);
}

/**
 * @brief A channel outside the routing table is refused on both sides.
 */
static void TestUnroutedChannel(void)
{
    uint8_t frame[64];
    const uint8_t payload[2] = { 0x00U, 0x00U };
    Bridge_StatisticsType statistics;

    Reset();
    TEST_ASSERT(Bridge_Send(&Link, 0x7777U, payload, 2U, 0U) == CORE_E_NOT_FOUND);
    (void)BuildFrame(frame, 0x7777U, 0U, payload, 2U, 0U);
    TEST_ASSERT(Bridge_Receive(&Link, frame, (uint32_t)BRIDGE_HEADER_SIZE + 6U) == CORE_E_OK);
    TEST_ASSERT(Bridge_GetStatistics(&Link, &statistics) == CORE_E_OK);
    TEST_ASSERT(statistics.FramesRejected == 2U);
    TEST_ASSERT(TxLength == 0U);
    (void)Bridge_DeInit(&Link);
}

/**
 * @brief The protection hooks add and check a trailer.
 */
static void TestProtection(void)
{
    Bridge_StatisticsType statistics;

    Reset();
    TEST_ASSERT(Bridge_SetProtection(&Link, SumProtect, SumCheck, NULL) == CORE_E_OK);
    TEST_ASSERT(Bridge_Send(&Link, BRIDGE_CHANNEL_IMAGE, (const uint8_t *)"abc", 3U, 1U) == CORE_E_OK);
    TEST_ASSERT(TxLength == (uint32_t)(BRIDGE_HEADER_SIZE + 4U + BRIDGE_CRC_SIZE));
    TEST_ASSERT(TxCatch[5] == (BRIDGE_FLAG_RAW | BRIDGE_FLAG_E2E));
    TEST_ASSERT(TxCatch[9] == 4U);
    TEST_ASSERT(TxCatch[23] == (uint8_t)('a' + 'b' + 'c'));
    /* A frame with the raw channel is routed; the binding of the link takes
     * it as a message and finds no endpoint, so the counter of received
     * frames stays at the result of the dispatch. */
    TEST_ASSERT(Bridge_Receive(&Link, TxCatch, (uint32_t)TxLength) == CORE_E_OK);
    TEST_ASSERT(Bridge_GetStatistics(&Link, &statistics) == CORE_E_OK);
    TEST_ASSERT(statistics.FramesUnprotected == 0U);
    TxCatch[21] = (uint8_t)(TxCatch[21] + 1U);
    RepairCrc(TxCatch, (uint16_t)TxLength);
    TEST_ASSERT(Bridge_Receive(&Link, TxCatch, (uint32_t)TxLength) == CORE_E_OK);
    TEST_ASSERT(Bridge_GetStatistics(&Link, &statistics) == CORE_E_OK);
    TEST_ASSERT(statistics.FramesUnprotected == 1U);
    TEST_ASSERT(Bridge_SetProtection(&Link, NULL, NULL, NULL) == CORE_E_OK);
    (void)Bridge_DeInit(&Link);
}

/**
 * @brief A full receive ring drops what it holds and recovers.
 */
static void TestOverflow(void)
{
    uint8_t noise[300];
    Bridge_StatisticsType statistics;

    Reset();
    (void)memset(noise, 0x11, sizeof(noise));
    TEST_ASSERT(Bridge_Receive(&Link, noise, sizeof(noise)) == CORE_E_RESOURCE_UNAVAILABLE);
    TEST_ASSERT(Bridge_GetStatistics(&Link, &statistics) == CORE_E_OK);
    TEST_ASSERT(statistics.BytesOverflown > 0U);
    TEST_ASSERT(Bridge_Receive(&Link, GoldenFrame, sizeof(GoldenFrame)) == CORE_E_OK);
    TEST_ASSERT(Bridge_GetStatistics(&Link, &statistics) == CORE_E_OK);
    TEST_ASSERT(statistics.FramesCorrupted == 0U);
    (void)Bridge_DeInit(&Link);
}

/**
 * @brief A polled transport feeds the receiver through Bridge_MainFunction.
 */
static void TestPolledTransport(void)
{
    Reset();
    Config.Read = PollRead;
    (void)Bridge_DeInit(&Link);
    TEST_ASSERT(Bridge_Init(&Link, &Config) == CORE_E_OK);
    memcpy(PollBytes, GoldenFrame, sizeof(GoldenFrame));
    PollLength = sizeof(GoldenFrame);
    PollReturns = 1U;
    TEST_ASSERT(Bridge_MainFunction(&Link) == CORE_E_OK);
    TEST_ASSERT(Bridge_MainFunction(&Link) == CORE_E_OK);
    (void)Bridge_DeInit(&Link);
}

/**
 * @brief The UDP transport of the host carries a frame.
 */
static void TestUdpTransport(void)
{
    Bridge_UdpType mcu;
    Bridge_UdpType soc;
    uint16_t datagram = 0U;
    uint32_t attempt;

    Reset();
    TEST_ASSERT(Bridge_UdpOpen(&mcu, 0U, 0x7F000001U, 0U) == CORE_E_OK);
    TEST_ASSERT(Bridge_UdpOpen(&soc, 0U, 0x7F000001U, 0U) == CORE_E_OK);
    mcu.PeerPort = Bridge_UdpLocalPort(&soc);
    Config.Write = Bridge_UdpWrite;
    Config.Context = &mcu;
    TEST_ASSERT(Bridge_Send(&Link, BRIDGE_SERVICE_FBL, (const uint8_t *)"123456789", 9U, 0U) == CORE_E_OK);
    /* The loopback datagram may need a moment to arrive. */
    for (attempt = 0U; attempt < 100U; attempt++)
    {
        datagram = Bridge_UdpRead(&soc, PollBytes, (uint16_t)sizeof(PollBytes));
        if (datagram > 0U)
        {
            break;
        }
        (void)usleep(1000U);
    }
    TEST_ASSERT(datagram == (uint16_t)sizeof(GoldenFrame));
    TEST_ASSERT(memcmp(PollBytes, GoldenFrame, sizeof(GoldenFrame)) == 0);
    TEST_ASSERT(Bridge_Receive(&Link, PollBytes, datagram) == CORE_E_OK);
    Bridge_UdpClose(&mcu);
    Bridge_UdpClose(&soc);
    (void)Bridge_DeInit(&Link);
}

/**
 * @brief The services report development errors.
 */
static void TestDevelopmentErrors(void)
{
    Bridge_ConfigType bad;
    uint8_t payload[BRIDGE_PAYLOAD_MAX + 1U];

    (void)memset(&Link, 0, sizeof(Link));
    TEST_ASSERT(Bridge_Init(NULL, &Config) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Bridge_Init(&Link, NULL) == CORE_E_INVALID_ARG);
    bad = Config;
    bad.Write = NULL;
    TEST_ASSERT(Bridge_Init(&Link, &bad) == CORE_E_INVALID_ARG);
    bad = Config;
    bad.Local = NULL;
    TEST_ASSERT(Bridge_Init(&Link, &bad) == CORE_E_INVALID_ARG);
    bad = Config;
    bad.RouteCount = 2U;
    bad.Routes = NULL;
    TEST_ASSERT(Bridge_Init(&Link, &bad) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Bridge_Send(&Link, BRIDGE_SERVICE_FBL, (const uint8_t *)"a", 1U, 0U) == CORE_E_NOT_INITIALIZED);
    TEST_ASSERT(Bridge_Receive(&Link, GoldenFrame, sizeof(GoldenFrame)) == CORE_E_NOT_INITIALIZED);
    TEST_ASSERT(Bridge_MainFunction(&Link) == CORE_E_NOT_INITIALIZED);
    TEST_ASSERT(Bridge_SetProtection(&Link, SumProtect, NULL, NULL) == CORE_E_NOT_INITIALIZED);
    TEST_ASSERT(Bridge_GetStatistics(&Link, NULL) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Bridge_DeInit(NULL) == CORE_E_INVALID_ARG);
    Reset();
    TEST_ASSERT(Bridge_Send(&Link, BRIDGE_SERVICE_FBL, NULL, 1U, 0U) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Bridge_Send(&Link, BRIDGE_SERVICE_FBL, (const uint8_t *)"a", 0U, 0U) == CORE_E_OUT_OF_RANGE);
    (void)memset(payload, 'x', sizeof(payload));
    TEST_ASSERT(Bridge_Send(&Link, BRIDGE_SERVICE_FBL, payload, (uint32_t)BRIDGE_PAYLOAD_MAX, 0U) == CORE_E_OK);
    TEST_ASSERT(Bridge_Send(&Link, BRIDGE_SERVICE_FBL, payload, sizeof(payload), 0U) == CORE_E_OUT_OF_RANGE);
    TEST_ASSERT(Bridge_Receive(&Link, NULL, 1U) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Bridge_SetProtection(&Link, SumProtect, NULL, NULL) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Bridge_SetProtection(&Link, NULL, SumCheck, NULL) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Bridge_GetStatistics(&Link, NULL) == CORE_E_INVALID_ARG);
    TxReject = 1U;
    TEST_ASSERT(Bridge_Send(&Link, BRIDGE_SERVICE_FBL, (const uint8_t *)"a", 1U, 0U) == CORE_E_COMMUNICATION_ERROR);
    (void)Bridge_DeInit(&Link);
}

int test_bridge(void)
{
    int failures = Test_RunSuite("bridge_golden_frame", TestGoldenFrame);
    failures += Test_RunSuite("bridge_proxy_round_trip", TestProxyRoundTrip);
    failures += Test_RunSuite("bridge_request_to_skeleton", TestRequestFromMcuReachesSkeleton);
    failures += Test_RunSuite("bridge_receive_shapes", TestReceiveShapes);
    failures += Test_RunSuite("bridge_resync", TestResync);
    failures += Test_RunSuite("bridge_unrouted_channel", TestUnroutedChannel);
    failures += Test_RunSuite("bridge_protection", TestProtection);
    failures += Test_RunSuite("bridge_overflow", TestOverflow);
    failures += Test_RunSuite("bridge_polled_transport", TestPolledTransport);
    failures += Test_RunSuite("bridge_udp_transport", TestUdpTransport);
    failures += Test_RunSuite("bridge_development_errors", TestDevelopmentErrors);
    return failures;
}
