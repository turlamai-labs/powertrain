/**
 * @file test_dds.c
 * @module Test
 * @brief Host tests of the DDS binding.
 * @description
 *   Two participants face each other over a recording transport that either
 *   hands every datagram to the peer at once or keeps it for the test to
 *   replay. The checks cover the validation of the configuration, the
 *   documented bytes of a DATA datagram, in-order delivery with duplicate
 *   detection, a gap requested with ACKNACK and closed by retransmission,
 *   the heartbeat, the GAP submessage, best-effort readers, the deadline,
 *   a request and its response through Sm, the polled transport, the UDP
 *   transport and the development errors.
 * @srs SRS_Dds_00003, SRS_Dds_00004, SRS_Dds_00005, SRS_Dds_00006, SRS_Dds_00007,
 *      SRS_Dds_00008, SRS_Dds_00009, SRS_Dds_00010
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */

#include <string.h>
#include <unistd.h>

#include "harness.h"
#include "tests.h"
#include "Dds.h"
#include "Dds_Udp.h"
#include "Sm.h"
#include "SomeIp.h"

/* The sample configuration of the two participants. */
extern Dds_ConfigType Dds_ConfigRequester;
extern Dds_ConfigType Dds_ConfigResponder;
extern Dds_ReaderConfigType Dds_ReadersRequester[1];
extern Dds_ReaderConfigType Dds_ReadersResponder[1];
extern const Dds_LocatorType Dds_LocatorRequester;
extern const Dds_LocatorType Dds_LocatorResponder;
extern const Dds_EntityIdType Dds_EntityRequestReader;
extern const Dds_EntityIdType Dds_EntityRequestWriter;

/** One recorded datagram. */
typedef struct
{
    uint8_t data[DDS_DATAGRAM_MAX];
    uint32_t length;
    Dds_LocatorType from;
    Dds_LocatorType to;
} Test_FrameType;

/** The transport of the tests: a recording bus between two ports. */
typedef struct
{
    Test_FrameType frames[16];
    uint32_t count;
    uint32_t queueToRequester[16];
    uint32_t queueToResponder[16];
    uint32_t queueCountRequester;
    uint32_t queueCountResponder;
    uint8_t autoDeliver;
    uint8_t reject;
} Test_BusType;

/** One end of the bus. */
typedef struct
{
    Test_BusType * bus;
    Dds_LocatorType me;
} Test_PortType;

static Test_BusType Bus;
static Test_PortType PortRequester;
static Test_PortType PortResponder;
static Dds_Type Requester;
static Dds_Type Responder;
static Dds_ConfigType ConfigRequester;
static Dds_ConfigType ConfigResponder;

/* What the listeners saw. */
static uint8_t Catch[8][DDS_PAYLOAD_MAX];
static uint32_t CatchLength[8];
static uint32_t CatchCount;
static uint32_t StatusCount;
static Dds_StatusCodeType StatusSeen;

/* The Sm sides of the request/response case. */
static Sm_BindingType BindingRequester;
static Sm_BindingType BindingResponder;

/**
 * @brief Send callback of the recording transport.
 */
static Core_ErrorType BusSend(void * context, const Dds_LocatorType * locator, const uint8_t * data, uint32_t length)
{
    Test_PortType * port = (Test_PortType *)context;
    Test_BusType * bus = port->bus;
    Core_ErrorType result = CORE_E_COMMUNICATION_ERROR;

    if ((bus->reject == 0U) && (bus->count < 16U) && (length <= DDS_DATAGRAM_MAX))
    {
        Test_FrameType * frame = &bus->frames[bus->count];

        memcpy(frame->data, data, (size_t)length);
        frame->length = length;
        frame->from = port->me;
        frame->to = *locator;
        if (bus->autoDeliver != 0U)
        {
            if (locator->port == Dds_LocatorResponder.port)
            {
                bus->queueToResponder[bus->queueCountResponder++] = bus->count;
            }
            else
            {
                bus->queueToRequester[bus->queueCountRequester++] = bus->count;
            }
        }
        bus->count++;
        result = CORE_E_OK;
    }
    return result;
}

/**
 * @brief Receive callback of the recording transport: one queued datagram per call.
 */
static uint32_t BusReceive(void * context, Dds_LocatorType * locator, uint8_t * buffer, uint32_t capacity)
{
    Test_PortType * port = (Test_PortType *)context;
    Test_BusType * bus = port->bus;
    uint32_t * queue = (port->me.port == Dds_LocatorRequester.port) ? bus->queueToRequester : bus->queueToResponder;
    uint32_t * count = (port->me.port == Dds_LocatorRequester.port) ? &bus->queueCountRequester : &bus->queueCountResponder;
    uint32_t result = 0UL;

    if (*count > 0UL)
    {
        const Test_FrameType * frame = &bus->frames[queue[0]];

        *locator = frame->from;
        memcpy(buffer, frame->data, (size_t)frame->length);
        result = (frame->length < capacity) ? frame->length : capacity;
        (void)memmove(queue, &queue[1], (size_t)(*count - 1UL) * sizeof(uint32_t));
        (*count)--;
    }
    return result;
}

/**
 * @brief Listener that records every sample.
 */
static void CatchListener(void * context, uint16_t writer, const uint8_t * data, uint32_t length)
{
    (void)context;
    (void)writer;
    if (CatchCount < 8U)
    {
        memcpy(Catch[CatchCount], data, (size_t)length);
        CatchLength[CatchCount] = length;
        CatchCount++;
    }
}

/**
 * @brief Status listener that counts the events.
 */
static void StatusListener(void * context, Dds_StatusCodeType status)
{
    (void)context;
    StatusSeen = status;
    StatusCount++;
}

/**
 * @brief Build the requester and the responder on the recording bus.
 * @param[in] autoDeliver 1 when the bus hands every datagram over at once.
 */
static void SetUp(uint8_t autoDeliver)
{
    (void)memset(&Bus, 0, sizeof(Bus));
    Bus.autoDeliver = autoDeliver;
    PortRequester.bus = &Bus;
    PortRequester.me = Dds_LocatorRequester;
    PortResponder.bus = &Bus;
    PortResponder.me = Dds_LocatorResponder;
    CatchCount = 0U;
    StatusCount = 0U;

    ConfigRequester = Dds_ConfigRequester;
    ConfigRequester.send = BusSend;
    ConfigRequester.receive = BusReceive;
    ConfigRequester.context = &PortRequester;
    Dds_ReadersRequester[0].listener = CatchListener;
    Dds_ReadersRequester[0].status = StatusListener;
    ConfigResponder = Dds_ConfigResponder;
    ConfigResponder.send = BusSend;
    ConfigResponder.receive = BusReceive;
    ConfigResponder.context = &PortResponder;
    Dds_ReadersResponder[0].listener = CatchListener;
    Dds_ReadersResponder[0].status = StatusListener;
    TEST_ASSERT(Dds_Init(&Requester, &ConfigRequester) == CORE_E_OK);
    TEST_ASSERT(Dds_Init(&Responder, &ConfigResponder) == CORE_E_OK);
}

/**
 * @brief Deliver a recorded datagram to the participant it was sent to.
 */
static void Replay(uint32_t index)
{
    const Test_FrameType * frame = &Bus.frames[index];

    if (frame->to.port == Dds_LocatorResponder.port)
    {
        TEST_ASSERT(Dds_Receive(&Responder, &frame->from, frame->data, frame->length) == CORE_E_OK);
    }
    else
    {
        TEST_ASSERT(Dds_Receive(&Requester, &frame->from, frame->data, frame->length) == CORE_E_OK);
    }
}

/**
 * @brief Drain both queues of an automatic bus.
 */
static void Drain(void)
{
    TEST_ASSERT(Dds_MainFunction(&Requester) == CORE_E_OK);
    TEST_ASSERT(Dds_MainFunction(&Responder) == CORE_E_OK);
    TEST_ASSERT(Dds_MainFunction(&Requester) == CORE_E_OK);
}

static void TestInitRejectsBrokenConfiguration(void)
{
    Dds_ConfigType bad;

    TEST_ASSERT(Dds_Init(NULL, &ConfigRequester) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Dds_Init(&Requester, NULL) == CORE_E_INVALID_ARG);
    bad = ConfigRequester;
    bad.send = NULL;
    TEST_ASSERT(Dds_Init(&Requester, &bad) == CORE_E_INVALID_ARG);
    bad = ConfigRequester;
    bad.heartbeatTicks = 0U;
    TEST_ASSERT(Dds_Init(&Requester, &bad) == CORE_E_INVALID_ARG);
    bad = ConfigRequester;
    bad.writerCount = DDS_WRITER_MAX + 1U;
    TEST_ASSERT(Dds_Init(&Requester, &bad) == CORE_E_INVALID_ARG);
    bad = ConfigRequester;
    Dds_ReadersRequester[0].listener = NULL;
    TEST_ASSERT(Dds_Init(&Requester, &bad) == CORE_E_INVALID_ARG);
    Dds_ReadersRequester[0].listener = CatchListener;
    (void)Dds_DeInit(&Requester);
}

static void TestDataDatagramIsWellFormed(void)
{
    const uint8_t payload[3] = { 0x31U, 0x32U, 0x33U };

    SetUp(0U);
    TEST_ASSERT(Dds_Write(&Requester, 0U, payload, sizeof(payload)) == CORE_E_OK);
    TEST_ASSERT(Bus.count == 1UL);
    TEST_ASSERT(Bus.frames[0].length == DDS_HEADER_SIZE + DDS_SUBHEADER_SIZE + DDS_DATA_INLINE_SIZE + sizeof(payload));
    TEST_ASSERT(memcmp(&Bus.frames[0].data[0], "RTPS", 4U) == 0);
    TEST_ASSERT(Bus.frames[0].data[4] == 2U);
    TEST_ASSERT(Bus.frames[0].data[5] == 3U);
    TEST_ASSERT(Bus.frames[0].data[8] == 0x0AU); /* GUID prefix of the requester */
    TEST_ASSERT(Bus.frames[0].data[20] == 0x15U); /* DATA */
    TEST_ASSERT(Bus.frames[0].data[21] == 0x02U); /* big endian */
    TEST_ASSERT(Bus.frames[0].data[22] == 0U); /* length: 16 + 3 */
    TEST_ASSERT(Bus.frames[0].data[23] == DDS_DATA_INLINE_SIZE + 3U);
    TEST_ASSERT(Bus.frames[0].data[31] == 0x04U); /* reader entity kind */
    TEST_ASSERT(Bus.frames[0].data[35] == 0x03U); /* writer entity kind */
    TEST_ASSERT(Bus.frames[0].data[43] == 1U); /* sequence number one */
    TEST_ASSERT(memcmp(&Bus.frames[0].data[44], payload, sizeof(payload)) == 0);
    TEST_ASSERT(Bus.frames[0].to.port == Dds_LocatorResponder.port);
}

static void TestInOrderDeliveryAndDuplicates(void)
{
    const uint8_t payload[2] = { 0x01U, 0x02U };
    Dds_ReaderStatsType stats;

    SetUp(0U);
    TEST_ASSERT(Dds_Write(&Requester, 0U, payload, sizeof(payload)) == CORE_E_OK);
    TEST_ASSERT(Dds_Write(&Requester, 0U, payload, sizeof(payload)) == CORE_E_OK);
    TEST_ASSERT(Dds_Write(&Requester, 0U, payload, sizeof(payload)) == CORE_E_OK);
    TEST_ASSERT(Bus.count == 3UL);
    Replay(0U);
    Replay(1U);
    Replay(2U);
    TEST_ASSERT(CatchCount == 3UL);
    TEST_ASSERT(Dds_GetReaderStats(&Responder, 0U, &stats) == CORE_E_OK);
    TEST_ASSERT(stats.received == 3UL);
    TEST_ASSERT(stats.delivered == 3UL);
    TEST_ASSERT(stats.duplicates == 0UL);
    /* The first datagram again: a duplicate, not delivered. */
    Replay(0U);
    TEST_ASSERT(CatchCount == 3UL);
    TEST_ASSERT(Dds_GetReaderStats(&Responder, 0U, &stats) == CORE_E_OK);
    TEST_ASSERT(stats.duplicates == 1UL);
}

static void TestGapIsRequestedAndRetransmitted(void)
{
    const uint8_t payload[2] = { 0x0AU, 0x0BU };
    Dds_ReaderStatsType readerStats;
    Dds_WriterStatsType writerStats;

    SetUp(0U);
    TEST_ASSERT(Dds_Write(&Requester, 0U, payload, sizeof(payload)) == CORE_E_OK);
    TEST_ASSERT(Dds_Write(&Requester, 0U, payload, sizeof(payload)) == CORE_E_OK);
    TEST_ASSERT(Dds_Write(&Requester, 0U, payload, sizeof(payload)) == CORE_E_OK);
    /* The third sample arrives first: the reader asks for one and two. */
    Replay(2U);
    TEST_ASSERT(CatchCount == 0UL);
    TEST_ASSERT(Dds_GetReaderStats(&Responder, 0U, &readerStats) == CORE_E_OK);
    TEST_ASSERT(readerStats.gaps == 1UL);
    TEST_ASSERT(Bus.count == 4UL); /* the ACKNACK */
    TEST_ASSERT(Bus.frames[3].data[20] == 0x06U);
    TEST_ASSERT(Bus.frames[3].to.port == Dds_LocatorRequester.port);
    /* The writer retransmits one, two and three from its history. */
    Replay(3U);
    TEST_ASSERT(Dds_GetWriterStats(&Requester, 0U, &writerStats) == CORE_E_OK);
    TEST_ASSERT(writerStats.retransmissions == 3UL);
    TEST_ASSERT(Bus.count == 7UL);
    /* The retransmitted samples arrive in order. */
    Replay(4U);
    Replay(5U);
    TEST_ASSERT(CatchCount == 2UL);
    Replay(6U);
    TEST_ASSERT(CatchCount == 3UL);
    /* The datagram kept from before is a duplicate now. */
    Replay(2U);
    TEST_ASSERT(CatchCount == 3UL);
    TEST_ASSERT(Dds_GetReaderStats(&Responder, 0U, &readerStats) == CORE_E_OK);
    TEST_ASSERT(readerStats.delivered == 3UL);
}

static void TestHeartbeatReportsMissingSamples(void)
{
    const uint8_t payload[1] = { 0x07U };

    SetUp(0U);
    TEST_ASSERT(Dds_Write(&Requester, 0U, payload, sizeof(payload)) == CORE_E_OK);
    TEST_ASSERT(Dds_Write(&Requester, 0U, payload, sizeof(payload)) == CORE_E_OK);
    Replay(0U);
    /* Four main function calls: the heartbeat period of the configuration. */
    TEST_ASSERT(Dds_MainFunction(&Requester) == CORE_E_OK);
    TEST_ASSERT(Bus.count == 2UL);
    TEST_ASSERT(Dds_MainFunction(&Requester) == CORE_E_OK);
    TEST_ASSERT(Dds_MainFunction(&Requester) == CORE_E_OK);
    TEST_ASSERT(Dds_MainFunction(&Requester) == CORE_E_OK);
    TEST_ASSERT(Bus.count == 3UL);
    TEST_ASSERT(Bus.frames[2].data[20] == 0x07U); /* HEARTBEAT */
    /* The heartbeat names samples one and two; the reader has one, so it
     * asks for two. */
    Replay(2U);
    TEST_ASSERT(Bus.count == 4UL);
    TEST_ASSERT(Bus.frames[3].data[20] == 0x06U);
    /* The retransmission completes the reader. */
    Replay(3U);
    TEST_ASSERT(Bus.count == 5UL);
    Replay(4U);
    TEST_ASSERT(CatchCount == 2UL);
}

static void TestGapSubmessageAdvancesTheExpectedSequence(void)
{
    const uint8_t payload[1] = { 0x08U };
    uint8_t gap[DDS_HEADER_SIZE + DDS_SUBHEADER_SIZE + DDS_GAP_SIZE];
    Dds_SequenceType start = 2UL;
    uint32_t body = DDS_HEADER_SIZE + DDS_SUBHEADER_SIZE;

    SetUp(0U);
    (void)memcpy(gap, "RTPS", 4U);
    gap[4] = 2U;
    gap[5] = 3U;
    (void)memset(&gap[6], 0, 14U);
    gap[8] = 0x0AU; /* GUID prefix of the requester */
    gap[19] = 0x01U;
    gap[20] = 0x08U; /* GAP */
    gap[21] = 0x02U;
    gap[22] = 0U;
    gap[23] = DDS_GAP_SIZE;
    (void)memcpy(&gap[body], Dds_EntityRequestReader.key, 3U);
    gap[body + 3U] = Dds_EntityRequestReader.kind;
    (void)memcpy(&gap[body + 4U], Dds_EntityRequestWriter.key, 3U);
    gap[body + 7U] = Dds_EntityRequestWriter.kind;
    (void)memset(&gap[body + 8U], 0, 8U);
    gap[body + 15U] = (uint8_t)start;
    TEST_ASSERT(Dds_Receive(&Responder, &Dds_LocatorRequester, gap, sizeof(gap)) == CORE_E_OK);
    /* Sample two is now the expected one; it is delivered. */
    TEST_ASSERT(Dds_Write(&Requester, 0U, payload, sizeof(payload)) == CORE_E_OK);
    TEST_ASSERT(Dds_Write(&Requester, 0U, payload, sizeof(payload)) == CORE_E_OK);
    TEST_ASSERT(Bus.count == 2UL);
    Replay(1U);
    TEST_ASSERT(CatchCount == 1UL);
}

static void TestBestEffortReaderDeliversWhatArrives(void)
{
    const uint8_t payload[1] = { 0x09U };
    Dds_ReaderStatsType stats;

    SetUp(0U);
    (void)Dds_DeInit(&Responder);
    Dds_ReadersResponder[0].reliability = DDS_BEST_EFFORT;
    TEST_ASSERT(Dds_Init(&Responder, &ConfigResponder) == CORE_E_OK);
    TEST_ASSERT(Dds_Write(&Requester, 0U, payload, sizeof(payload)) == CORE_E_OK);
    TEST_ASSERT(Dds_Write(&Requester, 0U, payload, sizeof(payload)) == CORE_E_OK);
    /* The second sample alone, then the first: both delivered, no ACKNACK. */
    Replay(1U);
    Replay(0U);
    TEST_ASSERT(CatchCount == 2UL);
    TEST_ASSERT(Bus.count == 2UL);
    TEST_ASSERT(Dds_GetReaderStats(&Responder, 0U, &stats) == CORE_E_OK);
    TEST_ASSERT(stats.gaps == 0UL);
    Dds_ReadersResponder[0].reliability = DDS_RELIABLE;
}

static void TestDeadlineMissedIsReported(void)
{
    const uint8_t payload[1] = { 0x0AU };

    SetUp(0U);
    (void)Dds_DeInit(&Responder);
    Dds_ReadersResponder[0].deadlineTicks = 3U;
    TEST_ASSERT(Dds_Init(&Responder, &ConfigResponder) == CORE_E_OK);
    /* Nothing seen yet: no deadline is watched. */
    TEST_ASSERT(Dds_MainFunction(&Responder) == CORE_E_OK);
    TEST_ASSERT(Dds_MainFunction(&Responder) == CORE_E_OK);
    TEST_ASSERT(Dds_MainFunction(&Responder) == CORE_E_OK);
    TEST_ASSERT(StatusCount == 0UL);
    /* A sample starts the watch; three silent ticks miss the deadline. */
    TEST_ASSERT(Dds_Write(&Requester, 0U, payload, sizeof(payload)) == CORE_E_OK);
    Replay(0U);
    TEST_ASSERT(Dds_MainFunction(&Responder) == CORE_E_OK);
    TEST_ASSERT(Dds_MainFunction(&Responder) == CORE_E_OK);
    TEST_ASSERT(StatusCount == 0UL);
    TEST_ASSERT(Dds_MainFunction(&Responder) == CORE_E_OK);
    TEST_ASSERT(StatusCount == 1UL);
    TEST_ASSERT(StatusSeen == DDS_DEADLINE_MISSED);
    /* A heartbeat of the writer counts as life. */
    TEST_ASSERT(Dds_MainFunction(&Requester) == CORE_E_OK);
    TEST_ASSERT(Dds_MainFunction(&Requester) == CORE_E_OK);
    TEST_ASSERT(Dds_MainFunction(&Requester) == CORE_E_OK);
    TEST_ASSERT(Dds_MainFunction(&Requester) == CORE_E_OK);
    TEST_ASSERT(Bus.count == 2UL);
    Replay(1U);
    TEST_ASSERT(StatusCount == 1UL);
    Dds_ReadersResponder[0].deadlineTicks = 0U;
}

static void TestRequestAndResponseThroughSm(void)
{
    Sm_ProxyType proxy;
    Sm_SkeletonType skeleton;
    const Sm_ServiceIdType service = { 0x8300U, 0U };
    const uint8_t payload[1] = { 0x72U };
    uint32_t requestId = 0U;
    uint8_t reply[8];
    uint32_t replyLength = 0U;
    uint8_t returnCode = 0U;
    SomeIp_HeaderType header;
    uint8_t request[8];
    uint32_t requestLength = 0U;

    SetUp(1U);
    /* The requester sends requests through its writer and receives the
     * responses on the same binding; the responder mirrors it and its
     * listener forwards every request to the binding of its skeletons. */
    TEST_ASSERT(Dds_BindingInit(&BindingRequester, &Requester, 0U) == CORE_E_OK);
    TEST_ASSERT(Dds_BindingInit(&BindingResponder, &Responder, 0U) == CORE_E_OK);
    Dds_ReadersRequester[0].listener = Dds_ForwardToBinding;
    Dds_ReadersRequester[0].context = &BindingRequester;
    Dds_ReadersResponder[0].listener = Dds_ForwardToBinding;
    Dds_ReadersResponder[0].context = &BindingResponder;

    TEST_ASSERT(Sm_SkeletonCreate(&skeleton, service, 1U) == CORE_E_OK);
    TEST_ASSERT(Sm_BindingRegisterSkeleton(&BindingResponder, &skeleton) == CORE_E_OK);
    TEST_ASSERT(Sm_SkeletonSetOffered(&skeleton, 1U) == CORE_E_OK);
    TEST_ASSERT(Sm_ProxyCreate(&proxy, service, 1U, 1U) == CORE_E_OK);
    TEST_ASSERT(Sm_BindingRegisterProxy(&BindingRequester, &proxy) == CORE_E_OK);
    TEST_ASSERT(Sm_ProxySetAvailable(&proxy, 1U) == CORE_E_OK);

    TEST_ASSERT(Sm_ProxyRequest(&proxy, 1U, payload, 1U, 10U, &requestId) == CORE_E_OK);
    TEST_ASSERT(Bus.count == 1UL);
    Drain();
    TEST_ASSERT(Sm_SkeletonGetRequest(&skeleton, &header, request, sizeof(request), &requestLength) == CORE_E_OK);
    TEST_ASSERT(requestLength == 1UL);
    TEST_ASSERT(request[0] == 0x72U);
    TEST_ASSERT(Sm_SkeletonSendResponse(&skeleton, &header, 0U, (const uint8_t *)"ok", 2U) == CORE_E_OK);
    TEST_ASSERT(Bus.count == 2UL);
    Drain();
    TEST_ASSERT(Sm_ProxyGetReply(&proxy, requestId, &returnCode, reply, sizeof(reply), &replyLength) == CORE_E_OK);
    TEST_ASSERT(replyLength == 2UL);
    TEST_ASSERT(memcmp(reply, "ok", 2U) == 0);
    (void)Sm_BindingUnregisterProxy(&BindingRequester, &proxy);
    (void)Sm_BindingUnregisterSkeleton(&BindingResponder, &skeleton);
}

static void TestPolledTransportFeedsBothSides(void)
{
    const uint8_t payload[1] = { 0x0BU };

    SetUp(1U);
    TEST_ASSERT(Dds_Write(&Requester, 0U, payload, sizeof(payload)) == CORE_E_OK);
    /* The queues are drained by the main functions; the listener saw the sample. */
    TEST_ASSERT(CatchCount == 0UL);
    TEST_ASSERT(Dds_MainFunction(&Responder) == CORE_E_OK);
    TEST_ASSERT(CatchCount == 1UL);
    /* A datagram that is not RTPS is rejected and counted. */
    TEST_ASSERT(Dds_Receive(&Responder, &Dds_LocatorRequester, payload, 1U) == CORE_E_OUT_OF_RANGE);
    TEST_ASSERT(Requester.rejected == 0UL);
}

static void TestUdpTransportCarriesADatagram(void)
{
    Dds_UdpType socketRequester;
    Dds_UdpType socketResponder;
    Dds_ConfigType configRequester = Dds_ConfigRequester;
    Dds_ConfigType configResponder = Dds_ConfigResponder;
    Dds_Type requester;
    Dds_Type responder;
    const uint8_t payload[1] = { 0x0CU };
    uint32_t attempt;
    uint8_t buffer[DDS_DATAGRAM_MAX];
    Dds_LocatorType from;

    TEST_ASSERT(Dds_UdpOpen(&socketRequester, Dds_LocatorRequester.port) == CORE_E_OK);
    TEST_ASSERT(Dds_UdpOpen(&socketResponder, Dds_LocatorResponder.port) == CORE_E_OK);
    configRequester.send = Dds_UdpSend;
    configRequester.context = &socketRequester;
    configResponder.send = Dds_UdpSend;
    configResponder.context = &socketResponder;
    Dds_ReadersResponder[0].listener = CatchListener;
    CatchCount = 0U;
    TEST_ASSERT(Dds_Init(&requester, &configRequester) == CORE_E_OK);
    TEST_ASSERT(Dds_Init(&responder, &configResponder) == CORE_E_OK);
    TEST_ASSERT(Dds_Write(&requester, 0U, payload, sizeof(payload)) == CORE_E_OK);
    for (attempt = 0U; attempt < 100U; attempt++)
    {
        if (Dds_UdpReceive(&socketResponder, &from, buffer, sizeof(buffer)) > 0UL)
        {
            break;
        }
        (void)usleep(1000U);
    }
    TEST_ASSERT(attempt < 100U);
    TEST_ASSERT(from.port == Dds_LocatorRequester.port);
    TEST_ASSERT(Dds_Receive(&responder, &from, buffer, DDS_HEADER_SIZE + DDS_SUBHEADER_SIZE + DDS_DATA_INLINE_SIZE + 1U) == CORE_E_OK);
    TEST_ASSERT(CatchCount == 1UL);
    Dds_UdpClose(&socketRequester);
    Dds_UdpClose(&socketResponder);
}

static void TestDevelopmentErrors(void)
{
    Dds_Type fresh;

    (void)memset(&fresh, 0, sizeof(fresh));
    TEST_ASSERT(Dds_DeInit(NULL) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Dds_Write(NULL, 0U, (const uint8_t *)"a", 1U) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Dds_Write(&fresh, 0U, (const uint8_t *)"a", 1U) == CORE_E_NOT_INITIALIZED);
    TEST_ASSERT(Dds_Receive(&fresh, &Dds_LocatorRequester, (const uint8_t *)"RTPS", 4U) == CORE_E_NOT_INITIALIZED);
    TEST_ASSERT(Dds_MainFunction(&fresh) == CORE_E_NOT_INITIALIZED);
    TEST_ASSERT(Dds_GetWriterStats(&fresh, 0U, (Dds_WriterStatsType[1]){ { 0U } }) == CORE_E_NOT_INITIALIZED);
    TEST_ASSERT(Dds_BindingInit(&BindingRequester, &fresh, 0U) == CORE_E_NOT_INITIALIZED);
    SetUp(0U);
    TEST_ASSERT(Dds_Write(&Requester, 9U, (const uint8_t *)"a", 1U) == CORE_E_NOT_FOUND);
    TEST_ASSERT(Dds_Write(&Requester, 0U, NULL, 1U) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Dds_Write(&Requester, 0U, (const uint8_t *)"a", 0U) == CORE_E_OUT_OF_RANGE);
    TEST_ASSERT(Dds_Write(&Requester, 0U, (const uint8_t *)"a", DDS_PAYLOAD_MAX + 1U) == CORE_E_OUT_OF_RANGE);
    TEST_ASSERT(Dds_GetWriterStats(&Requester, 0U, NULL) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Dds_GetReaderStats(&Requester, 0U, NULL) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Dds_GetReaderStats(&Requester, 9U, (Dds_ReaderStatsType[1]){ { 0U } }) == CORE_E_NOT_FOUND);
    TEST_ASSERT(Dds_BindingInit(&BindingRequester, &Requester, 9U) == CORE_E_NOT_FOUND);
    Bus.reject = 1U;
    TEST_ASSERT(Dds_Write(&Requester, 0U, (const uint8_t *)"a", 1U) == CORE_E_COMMUNICATION_ERROR);
    TEST_ASSERT(Dds_Receive(&Requester, NULL, (const uint8_t *)"RTPS", 4U) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Dds_Receive(&Requester, &Dds_LocatorRequester, NULL, 4U) == CORE_E_INVALID_ARG);
    (void)Dds_DeInit(&Requester);
    (void)Dds_DeInit(&Responder);
}

int test_dds(void)
{
    int failures = Test_RunSuite("dds_init_rejects_broken_configuration", TestInitRejectsBrokenConfiguration);
    failures += Test_RunSuite("dds_data_datagram_is_well_formed", TestDataDatagramIsWellFormed);
    failures += Test_RunSuite("dds_in_order_delivery_and_duplicates", TestInOrderDeliveryAndDuplicates);
    failures += Test_RunSuite("dds_gap_is_requested_and_retransmitted", TestGapIsRequestedAndRetransmitted);
    failures += Test_RunSuite("dds_heartbeat_reports_missing_samples", TestHeartbeatReportsMissingSamples);
    failures += Test_RunSuite("dds_gap_submessage_advances_the_expected_sequence", TestGapSubmessageAdvancesTheExpectedSequence);
    failures += Test_RunSuite("dds_best_effort_reader_delivers_what_arrives", TestBestEffortReaderDeliversWhatArrives);
    failures += Test_RunSuite("dds_deadline_missed_is_reported", TestDeadlineMissedIsReported);
    failures += Test_RunSuite("dds_request_and_response_through_sm", TestRequestAndResponseThroughSm);
    failures += Test_RunSuite("dds_polled_transport_feeds_both_sides", TestPolledTransportFeedsBothSides);
    failures += Test_RunSuite("dds_udp_transport_carries_a_datagram", TestUdpTransportCarriesADatagram);
    failures += Test_RunSuite("dds_development_errors", TestDevelopmentErrors);
    return failures;
}
