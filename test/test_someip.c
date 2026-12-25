/**
 * @file test_someip.c
 * @module Test
 * @brief Unit tests of the SOME/IP header and payload serialization.
 * @srs SRS_SomeIp_00001, SRS_SomeIp_00002, SRS_SomeIp_00003, SRS_SomeIp_00004,
 *      SRS_SomeIp_00005
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */
#include <stddef.h>
#include <string.h>

#include "Core_Error.h"
#include "SomeIp.h"
#include "harness.h"
#include "tests.h"

#define SOMEIP_TEST_BUFFER_SIZE 128U

/* Header of an empty request, written out by hand from the specification. */
static const uint8_t someip_testHeader[SOMEIP_HEADER_SIZE] =
{
    0x11U, 0x22U, 0x33U, 0x44U, /* message id 0x11223344 */
    0x00U, 0x00U, 0x00U, 0x08U, /* length 8: no payload */
    0x00U, 0x00U, 0x00U, 0x01U, /* request id 1 */
    0x01U, /* protocol version */
    0x02U, /* interface version */
    0x00U, /* request */
    0x00U /* E_OK */
};

static void someip_header_body(void)
{
    SomeIp_HeaderType header;
    SomeIp_HeaderType parsed;
    uint8_t buffer[SOMEIP_TEST_BUFFER_SIZE];

    header.messageId = 0x11223344U;
    header.length = 8U; /* No payload: 8 bytes of header after the length field. */
    header.requestId = 1U;
    header.protocolVersion = SOMEIP_PROTOCOL_VERSION;
    header.interfaceVersion = 2U;
    header.messageType = (uint8_t)SOMEIP_MESSAGE_REQUEST;
    header.returnCode = (uint8_t)SOMEIP_RETURN_E_OK;

    TEST_ASSERT(SomeIp_SerializeHeader(&header, buffer, sizeof(buffer)) == CORE_E_OK);
    TEST_ASSERT(memcmp(buffer, someip_testHeader, SOMEIP_HEADER_SIZE) == 0);

    TEST_ASSERT(SomeIp_DeserializeHeader(buffer, sizeof(buffer), &parsed) == CORE_E_OK);
    TEST_ASSERT(parsed.messageId == 0x11223344U);
    TEST_ASSERT(parsed.length == 8U);
    TEST_ASSERT(parsed.requestId == 1U);
    TEST_ASSERT(parsed.protocolVersion == 1U);
    TEST_ASSERT(parsed.interfaceVersion == 2U);
    TEST_ASSERT(parsed.messageType == (uint8_t)SOMEIP_MESSAGE_REQUEST);
    TEST_ASSERT(parsed.returnCode == (uint8_t)SOMEIP_RETURN_E_OK);

    TEST_ASSERT(SomeIp_SerializeHeader(&header, buffer, 15U) == CORE_E_OUT_OF_RANGE);
    TEST_ASSERT(SomeIp_SerializeHeader(NULL, buffer, sizeof(buffer)) == CORE_E_INVALID_ARG);
    TEST_ASSERT(SomeIp_SerializeHeader(&header, NULL, sizeof(buffer)) == CORE_E_INVALID_ARG);
    TEST_ASSERT(SomeIp_DeserializeHeader(buffer, 15U, &parsed) == CORE_E_NOT_OK);
    TEST_ASSERT(SomeIp_DeserializeHeader(NULL, 16U, &parsed) == CORE_E_INVALID_ARG);
    TEST_ASSERT(SomeIp_DeserializeHeader(buffer, 16U, NULL) == CORE_E_INVALID_ARG);
}

static void someip_id_body(void)
{
    TEST_ASSERT(SomeIp_GetServiceId(0x11223344U) == 0x1122U);
    TEST_ASSERT(SomeIp_GetMethodId(0x11223344U) == 0x3344U);
    TEST_ASSERT(SomeIp_BuildMessageId(0x1122U, 0x8344U) == 0x11228344U);
    TEST_ASSERT(SomeIp_BuildMessageId(0x11112222U, 0x33334444U) == 0x22224444U);
    TEST_ASSERT(SomeIp_IsReply((uint8_t)SOMEIP_MESSAGE_RESPONSE) == 1U);
    TEST_ASSERT(SomeIp_IsReply((uint8_t)SOMEIP_MESSAGE_ERROR) == 1U);
    TEST_ASSERT(SomeIp_IsReply((uint8_t)SOMEIP_MESSAGE_REQUEST) == 0U);
    TEST_ASSERT(SomeIp_IsReply((uint8_t)SOMEIP_MESSAGE_NOTIFICATION) == 0U);
}

/* Every scalar type round-trips through the writer and the reader. */
static void someip_scalars_body(void)
{
    uint8_t buffer[SOMEIP_TEST_BUFFER_SIZE];
    SomeIp_WriterType writer;
    SomeIp_ReaderType reader;
    uint8_t u8 = 0U;
    uint16_t u16 = 0U;
    uint32_t u32 = 0U;
    uint64_t u64 = 0U;
    int8_t s8 = 0;
    int16_t s16 = 0;
    int32_t s32 = 0;
    int64_t s64 = 0;
    float f = 0.0F;
    double d = 0.0;

    TEST_ASSERT(SomeIp_WriterStart(&writer, buffer, sizeof(buffer)) == CORE_E_OK);
    TEST_ASSERT(SomeIp_WriteUint8(&writer, 0xABU) == CORE_E_OK);
    TEST_ASSERT(SomeIp_WriteUint16(&writer, 0x1234U) == CORE_E_OK);
    TEST_ASSERT(SomeIp_WriteUint32(&writer, 0x89ABCDEFU) == CORE_E_OK);
    TEST_ASSERT(SomeIp_WriteUint64(&writer, 0x0102030405060708ULL) == CORE_E_OK);
    TEST_ASSERT(SomeIp_WriteInt8(&writer, -2) == CORE_E_OK);
    TEST_ASSERT(SomeIp_WriteInt16(&writer, -300) == CORE_E_OK);
    TEST_ASSERT(SomeIp_WriteInt32(&writer, -70000) == CORE_E_OK);
    TEST_ASSERT(SomeIp_WriteInt64(&writer, -5000000000LL) == CORE_E_OK);
    TEST_ASSERT(SomeIp_WriteFloat(&writer, 1.5F) == CORE_E_OK);
    TEST_ASSERT(SomeIp_WriteDouble(&writer, -2.25) == CORE_E_OK);
    TEST_ASSERT(writer.position == 42U);

    /* Big endian: the uint16 is stored as 12 34. */
    TEST_ASSERT(buffer[1] == 0x12U);
    TEST_ASSERT(buffer[2] == 0x34U);
    TEST_ASSERT(buffer[3] == 0x89U);
    TEST_ASSERT(buffer[6] == 0xEFU);

    TEST_ASSERT(SomeIp_ReaderStart(&reader, buffer, writer.position) == CORE_E_OK);
    TEST_ASSERT(SomeIp_ReadUint8(&reader, &u8) == CORE_E_OK);
    TEST_ASSERT(u8 == 0xABU);
    TEST_ASSERT(SomeIp_ReadUint16(&reader, &u16) == CORE_E_OK);
    TEST_ASSERT(u16 == 0x1234U);
    TEST_ASSERT(SomeIp_ReadUint32(&reader, &u32) == CORE_E_OK);
    TEST_ASSERT(u32 == 0x89ABCDEFU);
    TEST_ASSERT(SomeIp_ReadUint64(&reader, &u64) == CORE_E_OK);
    TEST_ASSERT(u64 == 0x0102030405060708ULL);
    TEST_ASSERT(SomeIp_ReadInt8(&reader, &s8) == CORE_E_OK);
    TEST_ASSERT(s8 == -2);
    TEST_ASSERT(SomeIp_ReadInt16(&reader, &s16) == CORE_E_OK);
    TEST_ASSERT(s16 == -300);
    TEST_ASSERT(SomeIp_ReadInt32(&reader, &s32) == CORE_E_OK);
    TEST_ASSERT(s32 == -70000);
    TEST_ASSERT(SomeIp_ReadInt64(&reader, &s64) == CORE_E_OK);
    TEST_ASSERT(s64 == -5000000000LL);
    TEST_ASSERT(SomeIp_ReadFloat(&reader, &f) == CORE_E_OK);
    TEST_ASSERT(f == 1.5F);
    TEST_ASSERT(SomeIp_ReadDouble(&reader, &d) == CORE_E_OK);
    TEST_ASSERT(d == -2.25);
    TEST_ASSERT(reader.position == writer.position);

    /* The payload ended: every further read fails without moving. */
    TEST_ASSERT(SomeIp_ReadUint8(&reader, &u8) == CORE_E_NOT_OK);
    TEST_ASSERT(reader.position == writer.position);
}

/* Strings, byte fields and vectors carry their length prefix. */
static void someip_variable_body(void)
{
    uint8_t buffer[SOMEIP_TEST_BUFFER_SIZE];
    SomeIp_WriterType writer;
    SomeIp_ReaderType reader;
    char text[16];
    uint16_t textLength = 0U;
    uint8_t raw[8];
    uint32_t rawLength = 0U;
    uint8_t bytes[4];
    uint32_t words[3] = { 1U, 2U, 3U };
    uint32_t word = 0U;

    TEST_ASSERT(SomeIp_WriterStart(&writer, buffer, sizeof(buffer)) == CORE_E_OK);
    TEST_ASSERT(SomeIp_WriteString(&writer, "abc", 3U) == CORE_E_OK);
    TEST_ASSERT(buffer[0] == 0x00U);
    TEST_ASSERT(buffer[1] == 0x03U);
    TEST_ASSERT(SomeIp_WriteString(&writer, NULL, 0U) == CORE_E_OK);
    TEST_ASSERT(SomeIp_WriteRaw(&writer, raw, 0U) == CORE_E_OK);
    TEST_ASSERT(SomeIp_WriteUint8Vector(&writer, bytes, 0U) == CORE_E_OK);
    TEST_ASSERT(SomeIp_WriteUint32Vector(&writer, words, 0U) == CORE_E_OK);
    TEST_ASSERT(SomeIp_WriteUint32Vector(&writer, words, 3U) == CORE_E_OK);
    TEST_ASSERT(SomeIp_WriteUint32Vector(&writer, NULL, 3U) == CORE_E_INVALID_ARG);
    TEST_ASSERT(SomeIp_WriteString(&writer, NULL, 2U) == CORE_E_INVALID_ARG);

    TEST_ASSERT(SomeIp_ReaderStart(&reader, buffer, writer.position) == CORE_E_OK);
    TEST_ASSERT(SomeIp_ReadString(&reader, text, sizeof(text), &textLength) == CORE_E_OK);
    TEST_ASSERT(textLength == 3U);
    TEST_ASSERT(strcmp(text, "abc") == 0);
    TEST_ASSERT(SomeIp_ReadString(&reader, text, sizeof(text), &textLength) == CORE_E_OK);
    TEST_ASSERT(textLength == 0U);
    TEST_ASSERT(SomeIp_ReadRaw(&reader, raw, sizeof(raw), &rawLength) == CORE_E_OK);
    TEST_ASSERT(rawLength == 0U);
    TEST_ASSERT(SomeIp_ReadRaw(&reader, raw, sizeof(raw), &rawLength) == CORE_E_OK);
    TEST_ASSERT(rawLength == 0U);
    TEST_ASSERT(SomeIp_ReadRaw(&reader, raw, sizeof(raw), &rawLength) == CORE_E_OK);
    TEST_ASSERT(rawLength == 0U);
    TEST_ASSERT(SomeIp_ReadUint32(&reader, &word) == CORE_E_OK);
    TEST_ASSERT(word == 3U);
    TEST_ASSERT(SomeIp_ReadUint32(&reader, &word) == CORE_E_OK);
    TEST_ASSERT(word == 1U);
    TEST_ASSERT(SomeIp_ReadUint32(&reader, &word) == CORE_E_OK);
    TEST_ASSERT(word == 2U);
    TEST_ASSERT(SomeIp_ReadUint32(&reader, &word) == CORE_E_OK);
    TEST_ASSERT(word == 3U);
}

/* Buffers that are too small and payloads that end early are reported. */
static void someip_bounds_body(void)
{
    uint8_t buffer[4];
    SomeIp_WriterType writer;
    SomeIp_ReaderType reader;
    uint8_t small[2];
    uint32_t smallLength = 0U;
    char text[2];
    uint16_t textLength = 0U;

    TEST_ASSERT(SomeIp_WriterStart(&writer, buffer, sizeof(buffer)) == CORE_E_OK);
    TEST_ASSERT(SomeIp_WriteUint32(&writer, 1U) == CORE_E_OK);
    TEST_ASSERT(SomeIp_WriteUint8(&writer, 1U) == CORE_E_OUT_OF_RANGE);
    TEST_ASSERT(writer.position == 4U);
    TEST_ASSERT(SomeIp_WriteString(&writer, "abc", 3U) == CORE_E_OUT_OF_RANGE);
    TEST_ASSERT(writer.position == 4U);
    TEST_ASSERT(SomeIp_WriterStart(NULL, buffer, 4U) == CORE_E_INVALID_ARG);
    TEST_ASSERT(SomeIp_WriteUint32(NULL, 1U) == CORE_E_INVALID_ARG);

    TEST_ASSERT(SomeIp_ReaderStart(&reader, buffer, 4U) == CORE_E_OK);
    TEST_ASSERT(SomeIp_ReadUint64(&reader, NULL) == CORE_E_INVALID_ARG);
    TEST_ASSERT(SomeIp_ReadUint32(&reader, &smallLength) == CORE_E_OK);
    TEST_ASSERT(SomeIp_ReadUint32(&reader, &smallLength) == CORE_E_NOT_OK);
    TEST_ASSERT(reader.position == 4U);
    TEST_ASSERT(SomeIp_ReaderStart(NULL, buffer, 4U) == CORE_E_INVALID_ARG);

    /* A string whose length exceeds the buffer is rejected before reading. */
    buffer[0] = 0x00U;
    buffer[1] = 0x05U;
    TEST_ASSERT(SomeIp_ReaderStart(&reader, buffer, 2U) == CORE_E_OK);
    TEST_ASSERT(SomeIp_ReadString(&reader, text, sizeof(text), &textLength) == CORE_E_OUT_OF_RANGE);
    TEST_ASSERT(SomeIp_ReaderStart(&reader, buffer, 2U) == CORE_E_OK);
    TEST_ASSERT(SomeIp_ReadRaw(&reader, small, sizeof(small), &smallLength) == CORE_E_NOT_OK);
}

/* A message is a header whose length field counts the payload. */
static void someip_message_body(void)
{
    SomeIp_HeaderType header;
    SomeIp_HeaderType parsed;
    uint8_t buffer[SOMEIP_TEST_BUFFER_SIZE];
    const uint8_t *payload = NULL;
    uint32_t payloadLength = 0U;
    uint32_t written = 0U;

    header.messageId = SomeIp_BuildMessageId(0x1102U, 0x0001U);
    header.length = 0U;
    header.requestId = 0x00010005U;
    header.protocolVersion = SOMEIP_PROTOCOL_VERSION;
    header.interfaceVersion = 1U;
    header.messageType = (uint8_t)SOMEIP_MESSAGE_RESPONSE;
    header.returnCode = (uint8_t)SOMEIP_RETURN_E_OK;

    TEST_ASSERT(SomeIp_SerializeMessage(&header, (const uint8_t *)"hello", 5U, buffer, sizeof(buffer), &written) == CORE_E_OK);
    TEST_ASSERT(written == (SOMEIP_HEADER_SIZE + 5U));
    TEST_ASSERT(buffer[4] == 0x00U);
    TEST_ASSERT(buffer[5] == 0x00U);
    TEST_ASSERT(buffer[6] == 0x00U);
    TEST_ASSERT(buffer[7] == 13U);
    TEST_ASSERT(memcmp(&buffer[SOMEIP_HEADER_SIZE], "hello", 5U) == 0);

    TEST_ASSERT(SomeIp_DeserializeMessage(buffer, written, &parsed, &payload, &payloadLength) == CORE_E_OK);
    TEST_ASSERT(parsed.length == 13U);
    TEST_ASSERT(payloadLength == 5U);
    TEST_ASSERT(memcmp(payload, "hello", 5U) == 0);
    TEST_ASSERT(SomeIp_IsReply(parsed.messageType) == 1U);

    /* An incomplete message and a wrong protocol version are rejected. */
    TEST_ASSERT(SomeIp_DeserializeMessage(buffer, written - 1U, &parsed, &payload, &payloadLength) == CORE_E_NOT_OK);
    buffer[12] = 2U;
    TEST_ASSERT(SomeIp_DeserializeMessage(buffer, written, &parsed, &payload, &payloadLength) == CORE_E_STATE_VIOLATION);
    buffer[12] = 1U;

    /* An empty payload gives a NULL view. */
    TEST_ASSERT(SomeIp_SerializeMessage(&header, NULL, 0U, buffer, sizeof(buffer), &written) == CORE_E_OK);
    TEST_ASSERT(written == SOMEIP_HEADER_SIZE);
    TEST_ASSERT(SomeIp_DeserializeMessage(buffer, written, &parsed, &payload, &payloadLength) == CORE_E_OK);
    TEST_ASSERT(payloadLength == 0U);
    TEST_ASSERT(payload == NULL);

    TEST_ASSERT(SomeIp_SerializeMessage(&header, NULL, 1U, buffer, sizeof(buffer), &written) == CORE_E_INVALID_ARG);
    TEST_ASSERT(SomeIp_SerializeMessage(&header, NULL, 0U, buffer, 16U, &written) == CORE_E_OK);
    TEST_ASSERT(SomeIp_SerializeMessage(&header, (const uint8_t *)"x", 1U, buffer, 16U, &written) == CORE_E_OUT_OF_RANGE);
    TEST_ASSERT(SomeIp_SerializeMessage(NULL, NULL, 0U, buffer, 16U, &written) == CORE_E_INVALID_ARG);
    TEST_ASSERT(SomeIp_SerializeMessage(&header, NULL, 0U, NULL, 16U, &written) == CORE_E_INVALID_ARG);
    TEST_ASSERT(SomeIp_SerializeMessage(&header, NULL, 0U, buffer, 16U, NULL) == CORE_E_INVALID_ARG);
    TEST_ASSERT(SomeIp_DeserializeMessage(buffer, written, &parsed, NULL, &payloadLength) == CORE_E_INVALID_ARG);
    TEST_ASSERT(SomeIp_DeserializeMessage(buffer, written, &parsed, &payload, NULL) == CORE_E_INVALID_ARG);
}

int test_someip(void)
{
    int failures = Test_RunSuite("someip_header", someip_header_body);
    failures += Test_RunSuite("someip_id", someip_id_body);
    failures += Test_RunSuite("someip_scalars", someip_scalars_body);
    failures += Test_RunSuite("someip_variable", someip_variable_body);
    failures += Test_RunSuite("someip_bounds", someip_bounds_body);
    failures += Test_RunSuite("someip_message", someip_message_body);

    return failures;
}
