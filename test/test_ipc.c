/**
 * @file test_ipc.c
 * @module Test
 * @brief Unit tests of the inter-process channel.
 * @srs SRS_Ipc_00002, SRS_Ipc_00003, SRS_Ipc_00004, SRS_Ipc_00005
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */
#include <stddef.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#include "Core_Error.h"
#include "Ipc.h"
#include "Osal.h"
#include "harness.h"
#include "tests.h"

#define IPC_TEST_MESSAGES 2000U
#define IPC_TEST_SHM_NAME "/powertrain-test-ipc"

static Ipc_RegionType ipc_testRegion;

typedef struct
{
    Ipc_ChannelType *sender;
    uint32_t sent;
} Ipc_TestProducerType;

typedef struct
{
    Ipc_ChannelType *receiver;
    uint32_t received;
    uint32_t checksum;
} Ipc_TestConsumerType;

/**
 * @brief Produces IPC_TEST_MESSAGES messages with retry on a full channel.
 * @param argument Pointer to the producer data.
 */
static void ipc_produceThread(void *argument)
{
    Ipc_TestProducerType *producer = (Ipc_TestProducerType *)argument;
    uint32_t index;

    for (index = 0U; index < IPC_TEST_MESSAGES; index++)
    {
        uint8_t message[4];
        Core_ErrorType result;
        message[0] = (uint8_t)(index & 0xFFU);
        message[1] = (uint8_t)((index >> 8) & 0xFFU);
        message[2] = (uint8_t)((index >> 16) & 0xFFU);
        message[3] = (uint8_t)((index >> 24) & 0xFFU);
        do
        {
            result = Ipc_Send(producer->sender, message, 4U);
        } while (result == CORE_E_BUSY);
        producer->sent++;
    }
}

/**
 * @brief Consumes IPC_TEST_MESSAGES messages with retry on an empty channel.
 * @param argument Pointer to the consumer data.
 */
static void ipc_consumeThread(void *argument)
{
    Ipc_TestConsumerType *consumer = (Ipc_TestConsumerType *)argument;

    while (consumer->received < IPC_TEST_MESSAGES)
    {
        uint8_t message[4] = { 0U, 0U, 0U, 0U };
        uint32_t length = 0U;
        Core_ErrorType result = Ipc_Receive(consumer->receiver, message, 4U, &length);
        if (result == CORE_E_OK)
        {
            consumer->checksum += ((uint32_t)message[0]) + ((uint32_t)message[1] << 8)
                                  + ((uint32_t)message[2] << 16) + ((uint32_t)message[3] << 24);
            consumer->received++;
        }
    }
}

static void ipc_basic_body(void)
{
    Ipc_ChannelType sender;
    Ipc_ChannelType receiver;
    uint8_t buffer[IPC_SLOT_SIZE];
    uint32_t length = 0U;
    uint32_t index;

    TEST_ASSERT(Ipc_CreateRegion(&ipc_testRegion) == CORE_E_OK);
    TEST_ASSERT(Ipc_OpenSender(&sender, &ipc_testRegion) == CORE_E_OK);
    TEST_ASSERT(Ipc_OpenReceiver(&receiver, &ipc_testRegion) == CORE_E_OK);

    TEST_ASSERT(Ipc_Receive(&receiver, buffer, sizeof(buffer), &length) == CORE_E_BUSY);

    for (index = 0U; index < (IPC_SLOT_COUNT - 1U); index++)
    {
        (void)memset(buffer, (int)index, IPC_SLOT_SIZE);
        TEST_ASSERT(Ipc_Send(&sender, buffer, IPC_SLOT_SIZE) == CORE_E_OK);
    }
    TEST_ASSERT(Ipc_Send(&sender, buffer, 1U) == CORE_E_BUSY);

    for (index = 0U; index < (IPC_SLOT_COUNT - 1U); index++)
    {
        TEST_ASSERT(Ipc_Receive(&receiver, buffer, sizeof(buffer), &length) == CORE_E_OK);
        TEST_ASSERT(length == IPC_SLOT_SIZE);
        TEST_ASSERT(buffer[0] == (uint8_t)index);
    }
    TEST_ASSERT(Ipc_Receive(&receiver, buffer, sizeof(buffer), &length) == CORE_E_BUSY);

    /* The ring wraps around and keeps the order. */
    for (index = 0U; index < (IPC_SLOT_COUNT + 2U); index++)
    {
        buffer[0] = (uint8_t)index;
        TEST_ASSERT(Ipc_Send(&sender, buffer, 1U) == CORE_E_OK);
        TEST_ASSERT(Ipc_Receive(&receiver, buffer, sizeof(buffer), &length) == CORE_E_OK);
        TEST_ASSERT(buffer[0] == (uint8_t)index);
    }
}

static void ipc_invalid_body(void)
{
    Ipc_ChannelType sender;
    Ipc_ChannelType receiver;
    Ipc_RegionType notCreated;
    uint8_t buffer[IPC_SLOT_SIZE];
    uint32_t length = 0U;

    (void)memset(&notCreated, 0, sizeof(notCreated));
    TEST_ASSERT(Ipc_CreateRegion(NULL) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Ipc_OpenSender(NULL, &ipc_testRegion) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Ipc_OpenReceiver(&receiver, NULL) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Ipc_OpenSender(&sender, &notCreated) == CORE_E_INVALID_ARG);

    TEST_ASSERT(Ipc_OpenSender(&sender, &ipc_testRegion) == CORE_E_OK);
    TEST_ASSERT(Ipc_OpenReceiver(&receiver, &ipc_testRegion) == CORE_E_OK);

    TEST_ASSERT(Ipc_Send(NULL, buffer, 1U) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Ipc_Send(&sender, NULL, 1U) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Ipc_Send(&sender, buffer, IPC_SLOT_SIZE + 1U) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Ipc_Receive(&receiver, NULL, 1U, &length) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Ipc_Receive(&receiver, buffer, 1U, NULL) == CORE_E_INVALID_ARG);

    /* A message that does not fit the buffer is dropped, not left behind. */
    TEST_ASSERT(Ipc_Send(&sender, buffer, 4U) == CORE_E_OK);
    TEST_ASSERT(Ipc_Receive(&receiver, buffer, 3U, &length) == CORE_E_NOT_OK);
    TEST_ASSERT(Ipc_Receive(&receiver, buffer, 4U, &length) == CORE_E_BUSY);

    /* A zero-length message is a valid message. */
    TEST_ASSERT(Ipc_Send(&sender, NULL, 0U) == CORE_E_OK);
    TEST_ASSERT(Ipc_Receive(&receiver, buffer, 4U, &length) == CORE_E_OK);
    TEST_ASSERT(length == 0U);
}

/* Producer and consumer threads exchange every message without a lock. */
static void ipc_threads_body(void)
{
    Ipc_ChannelType sender;
    Ipc_ChannelType receiver;
    Osal_ThreadType producerThread;
    Osal_ThreadType consumerThread;
    Ipc_TestProducerType producer;
    Ipc_TestConsumerType consumer;
    uint32_t expected = 0U;
    uint32_t index;

    TEST_ASSERT(Ipc_CreateRegion(&ipc_testRegion) == CORE_E_OK);
    TEST_ASSERT(Ipc_OpenSender(&sender, &ipc_testRegion) == CORE_E_OK);
    TEST_ASSERT(Ipc_OpenReceiver(&receiver, &ipc_testRegion) == CORE_E_OK);

    producer.sender = &sender;
    producer.sent = 0U;
    consumer.receiver = &receiver;
    consumer.received = 0U;
    consumer.checksum = 0U;

    TEST_ASSERT(Osal_ThreadCreate(&consumerThread, ipc_consumeThread, &consumer, "ipc-consumer") == CORE_E_OK);
    TEST_ASSERT(Osal_ThreadCreate(&producerThread, ipc_produceThread, &producer, "ipc-producer") == CORE_E_OK);
    TEST_ASSERT(Osal_ThreadJoin(&producerThread) == CORE_E_OK);
    TEST_ASSERT(Osal_ThreadJoin(&consumerThread) == CORE_E_OK);

    for (index = 0U; index < IPC_TEST_MESSAGES; index++)
    {
        expected += index;
    }
    TEST_ASSERT(producer.sent == IPC_TEST_MESSAGES);
    TEST_ASSERT(consumer.received == IPC_TEST_MESSAGES);
    TEST_ASSERT(consumer.checksum == expected);
}

/* The region works across processes when it lives in shared memory. */
static void ipc_process_body(void)
{
    Osal_SharedMemoryType memory;
    Ipc_ChannelType sender;
    Ipc_ChannelType receiver;
    uint8_t buffer[IPC_SLOT_SIZE];
    uint32_t length = 0U;
    pid_t child;
    Ipc_RegionType *region;

    (void)Osal_SharedMemoryUnlink(IPC_TEST_SHM_NAME);
    TEST_ASSERT(Osal_SharedMemoryOpen(&memory, IPC_TEST_SHM_NAME, (uint32_t)sizeof(Ipc_RegionType), 1U) == CORE_E_OK);
    region = (Ipc_RegionType *)memory.address;
    TEST_ASSERT(Ipc_CreateRegion(region) == CORE_E_OK);

    child = fork();
    if (child == 0)
    {
        /* Child: sender. */
        uint8_t message[3] = { 1U, 2U, 3U };
        Core_ErrorType result;
        TEST_ASSERT(Ipc_OpenSender(&sender, region) == CORE_E_OK);
        result = Ipc_Send(&sender, message, 3U);
        TEST_ASSERT(result == CORE_E_OK);
        (void)Osal_SleepMs(50U);
        _exit(0);
    }

    TEST_ASSERT(Ipc_OpenReceiver(&receiver, region) == CORE_E_OK);
    TEST_ASSERT(Osal_SleepMs(100U) == CORE_E_OK);
    TEST_ASSERT(Ipc_Receive(&receiver, buffer, sizeof(buffer), &length) == CORE_E_OK);
    TEST_ASSERT(length == 3U);
    TEST_ASSERT((buffer[0] == 1U) && (buffer[1] == 2U) && (buffer[2] == 3U));
    (void)waitpid(child, NULL, 0);

    TEST_ASSERT(Osal_SharedMemoryOpen(&memory, "/powertrain-test-ipc-missing", 16U, 0U) == CORE_E_NOT_FOUND);
    TEST_ASSERT(Osal_SharedMemoryOpen(NULL, IPC_TEST_SHM_NAME, 16U, 1U) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Osal_SharedMemoryOpen(&memory, NULL, 16U, 1U) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Osal_SharedMemoryOpen(&memory, IPC_TEST_SHM_NAME, 0U, 1U) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Osal_SharedMemoryClose(&memory) == CORE_E_OK);
    TEST_ASSERT(Osal_SharedMemoryUnlink(IPC_TEST_SHM_NAME) == CORE_E_OK);
    TEST_ASSERT(Osal_SharedMemoryUnlink(IPC_TEST_SHM_NAME) == CORE_E_NOT_FOUND);
    TEST_ASSERT(Osal_SharedMemoryClose(NULL) == CORE_E_INVALID_ARG);
    TEST_ASSERT(Osal_SharedMemoryUnlink(NULL) == CORE_E_INVALID_ARG);
}

int test_ipc(void)
{
    int failures = Test_RunSuite("ipc_basic", ipc_basic_body);
    failures += Test_RunSuite("ipc_invalid", ipc_invalid_body);
    failures += Test_RunSuite("ipc_threads", ipc_threads_body);
    failures += Test_RunSuite("ipc_process", ipc_process_body);

    return failures;
}
