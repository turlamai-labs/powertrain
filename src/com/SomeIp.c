/**
 * @file SomeIp.c
 * @module SomeIp
 * @brief SOME/IP message header and payload serialization.
 * @description
 *   All multi-byte values are big endian on the wire. The writer and the
 *   reader check the bounds on every access and never move past the end of
 *   the buffer, so a malformed message stops the reader with an error
 *   instead of reading garbage. Floating point values travel as their
 *   IEEE 754 bit patterns.
 * @srs SRS_SomeIp_00001, SRS_SomeIp_00002, SRS_SomeIp_00003, SRS_SomeIp_00004,
 *      SRS_SomeIp_00005
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */
#include <string.h>

#include "SomeIp.h"

/* Byte sizes of the fixed-size values. */
#define SOMEIP_SIZE_16 2U
#define SOMEIP_SIZE_32 4U
#define SOMEIP_SIZE_64 8U

/* Length field of the header that is not part of the payload. */
#define SOMEIP_HEADER_REST 8U

/**
 * @brief Puts an unsigned value of one, two, four or eight bytes in big-endian order.
 * @param buffer Target buffer, not NULL, with size bytes free.
 * @param value Value to store.
 * @param size Number of bytes, 1, 2, 4 or 8.
 */
static void SomeIp_putBigEndian(uint8_t * buffer, uint64_t value, uint32_t size)
{
    uint32_t index;

    for (index = 0U; index < size; index++)
    {
        buffer[index] = (uint8_t)(value >> ((size - 1U - index) * 8U));
    }
}

/**
 * @brief Gets an unsigned value of one, two, four or eight bytes in big-endian order.
 * @param buffer Source buffer, not NULL, with size bytes available.
 * @param size Number of bytes, 1, 2, 4 or 8.
 * @return The value.
 */
static uint64_t SomeIp_getBigEndian(const uint8_t * buffer, uint32_t size)
{
    uint64_t value = 0U;
    uint32_t index;

    for (index = 0U; index < size; index++)
    {
        value = (value << 8) | (uint64_t)buffer[index];
    }

    return value;
}

/**
 * @brief Writes bytes to the writer.
 * @param writer Writer, not NULL.
 * @param bytes Bytes to copy, not NULL when count is not 0.
 * @param count Number of bytes.
 * @return CORE_E_OK or CORE_E_OUT_OF_RANGE when the buffer is full.
 */
static Core_ErrorType SomeIp_writeBytes(SomeIp_WriterType * writer, const uint8_t * bytes, uint32_t count)
{
    Core_ErrorType result = CORE_E_OK;

    if (count > (writer->capacity - writer->position))
    {
        result = CORE_E_OUT_OF_RANGE;
    }
    else
    {
        if (count != 0U)
        {
            (void)memcpy(&writer->buffer[writer->position], bytes, (size_t)count);
        }
        writer->position += count;
    }

    return result;
}

/**
 * @brief Reads bytes from the reader.
 * @param reader Reader, not NULL.
 * @param bytes Target buffer, not NULL when count is not 0.
 * @param count Number of bytes.
 * @return CORE_E_OK or CORE_E_NOT_OK when the payload ended.
 */
static Core_ErrorType SomeIp_readBytes(SomeIp_ReaderType * reader, uint8_t * bytes, uint32_t count)
{
    Core_ErrorType result = CORE_E_OK;

    if (count > (reader->length - reader->position))
    {
        result = CORE_E_NOT_OK;
    }
    else
    {
        if (count != 0U)
        {
            (void)memcpy(bytes, &reader->data[reader->position], (size_t)count);
        }
        reader->position += count;
    }

    return result;
}

/**
 * @brief Writes a fixed-size unsigned value.
 * @param writer Writer, not NULL.
 * @param value Value.
 * @param size Number of bytes, 1, 2, 4 or 8.
 * @return CORE_E_OK, CORE_E_INVALID_ARG or CORE_E_OUT_OF_RANGE.
 */
static Core_ErrorType SomeIp_writeUint(SomeIp_WriterType * writer, uint64_t value, uint32_t size)
{
    Core_ErrorType result = CORE_E_OK;

    if (writer == NULL)
    {
        result = CORE_E_INVALID_ARG;
    }
    else if (size > (writer->capacity - writer->position))
    {
        result = CORE_E_OUT_OF_RANGE;
    }
    else
    {
        SomeIp_putBigEndian(&writer->buffer[writer->position], value, size);
        writer->position += size;
    }

    return result;
}

/**
 * @brief Reads a fixed-size unsigned value.
 * @param reader Reader, not NULL.
 * @param value Value read, not NULL.
 * @param size Number of bytes, 1, 2, 4 or 8.
 * @return CORE_E_OK, CORE_E_INVALID_ARG or CORE_E_NOT_OK.
 */
static Core_ErrorType SomeIp_readUint(SomeIp_ReaderType * reader, uint64_t * value, uint32_t size)
{
    Core_ErrorType result = CORE_E_OK;

    if ((reader == NULL) || (value == NULL))
    {
        result = CORE_E_INVALID_ARG;
    }
    else if (size > (reader->length - reader->position))
    {
        result = CORE_E_NOT_OK;
    }
    else
    {
        *value = SomeIp_getBigEndian(&reader->data[reader->position], size);
        reader->position += size;
    }

    return result;
}

uint32_t SomeIp_GetServiceId(uint32_t messageId)
{
    return messageId >> 16;
}

uint32_t SomeIp_GetMethodId(uint32_t messageId)
{
    return messageId & 0xFFFFU;
}

uint32_t SomeIp_BuildMessageId(uint32_t serviceId, uint32_t methodId)
{
    return ((serviceId & 0xFFFFU) << 16) | (methodId & 0xFFFFU);
}

uint8_t SomeIp_IsReply(uint8_t messageType)
{
    return (uint8_t)((messageType == (uint8_t)SOMEIP_MESSAGE_RESPONSE)
                     || (messageType == (uint8_t)SOMEIP_MESSAGE_ERROR));
}

Core_ErrorType SomeIp_WriterStart(SomeIp_WriterType *writer, uint8_t *buffer, uint32_t capacity)
{
    Core_ErrorType result = CORE_E_OK;

    if (writer == NULL)
    {
        result = CORE_E_INVALID_ARG;
    }
    else
    {
        writer->buffer = buffer;
        writer->capacity = capacity;
        writer->position = 0U;
    }

    return result;
}

Core_ErrorType SomeIp_WriteUint8(SomeIp_WriterType *writer, uint8_t value)
{
    return SomeIp_writeUint(writer, (uint64_t)value, 1U);
}

Core_ErrorType SomeIp_WriteUint16(SomeIp_WriterType *writer, uint16_t value)
{
    return SomeIp_writeUint(writer, (uint64_t)value, SOMEIP_SIZE_16);
}

Core_ErrorType SomeIp_WriteUint32(SomeIp_WriterType *writer, uint32_t value)
{
    return SomeIp_writeUint(writer, (uint64_t)value, SOMEIP_SIZE_32);
}

Core_ErrorType SomeIp_WriteUint64(SomeIp_WriterType *writer, uint64_t value)
{
    return SomeIp_writeUint(writer, value, SOMEIP_SIZE_64);
}

Core_ErrorType SomeIp_WriteInt8(SomeIp_WriterType *writer, int8_t value)
{
    return SomeIp_writeUint(writer, (uint64_t)(uint8_t)value, 1U);
}

Core_ErrorType SomeIp_WriteInt16(SomeIp_WriterType *writer, int16_t value)
{
    return SomeIp_writeUint(writer, (uint64_t)(uint16_t)value, SOMEIP_SIZE_16);
}

Core_ErrorType SomeIp_WriteInt32(SomeIp_WriterType *writer, int32_t value)
{
    return SomeIp_writeUint(writer, (uint64_t)(uint32_t)value, SOMEIP_SIZE_32);
}

Core_ErrorType SomeIp_WriteInt64(SomeIp_WriterType *writer, int64_t value)
{
    return SomeIp_writeUint(writer, (uint64_t)value, SOMEIP_SIZE_64);
}

Core_ErrorType SomeIp_WriteFloat(SomeIp_WriterType *writer, float value)
{
    uint32_t bits = 0U;

    (void)memcpy(&bits, &value, sizeof(bits));
    return SomeIp_writeUint(writer, (uint64_t)bits, SOMEIP_SIZE_32);
}

Core_ErrorType SomeIp_WriteDouble(SomeIp_WriterType *writer, double value)
{
    uint64_t bits = 0U;

    (void)memcpy(&bits, &value, sizeof(bits));
    return SomeIp_writeUint(writer, bits, SOMEIP_SIZE_64);
}

Core_ErrorType SomeIp_WriteString(SomeIp_WriterType *writer, const char *text, uint16_t length)
{
    Core_ErrorType result = CORE_E_OK;

    if ((length != 0U) && (text == NULL))
    {
        result = CORE_E_INVALID_ARG;
    }
    else
    {
        result = SomeIp_WriteUint16(writer, length);
        if (result == CORE_E_OK)
        {
            result = SomeIp_writeBytes(writer, (const uint8_t *)text, (uint32_t)length);
        }
    }

    return result;
}

Core_ErrorType SomeIp_WriteRaw(SomeIp_WriterType *writer, const uint8_t *data, uint32_t length)
{
    Core_ErrorType result = CORE_E_OK;

    if ((length != 0U) && (data == NULL))
    {
        result = CORE_E_INVALID_ARG;
    }
    else
    {
        result = SomeIp_WriteUint32(writer, length);
        if (result == CORE_E_OK)
        {
            result = SomeIp_writeBytes(writer, data, length);
        }
    }

    return result;
}

Core_ErrorType SomeIp_WriteUint8Vector(SomeIp_WriterType *writer, const uint8_t *values, uint32_t count)
{
    Core_ErrorType result = CORE_E_OK;

    if ((count != 0U) && (values == NULL))
    {
        result = CORE_E_INVALID_ARG;
    }
    else
    {
        result = SomeIp_WriteUint32(writer, count);
        if (result == CORE_E_OK)
        {
            result = SomeIp_writeBytes(writer, values, count);
        }
    }

    return result;
}

Core_ErrorType SomeIp_WriteUint32Vector(SomeIp_WriterType *writer, const uint32_t *values, uint32_t count)
{
    Core_ErrorType result = CORE_E_OK;
    uint32_t index;

    if ((count != 0U) && (values == NULL))
    {
        result = CORE_E_INVALID_ARG;
    }
    else
    {
        result = SomeIp_WriteUint32(writer, count);
        for (index = 0U; (index < count) && (result == CORE_E_OK); index++)
        {
            result = SomeIp_WriteUint32(writer, values[index]);
        }
    }

    return result;
}

Core_ErrorType SomeIp_ReaderStart(SomeIp_ReaderType *reader, const uint8_t *data, uint32_t length)
{
    Core_ErrorType result = CORE_E_OK;

    if (reader == NULL)
    {
        result = CORE_E_INVALID_ARG;
    }
    else
    {
        reader->data = data;
        reader->length = length;
        reader->position = 0U;
    }

    return result;
}

Core_ErrorType SomeIp_ReadUint8(SomeIp_ReaderType *reader, uint8_t *value)
{
    uint64_t raw = 0U;
    Core_ErrorType result = SomeIp_readUint(reader, &raw, 1U);

    if (result == CORE_E_OK)
    {
        *value = (uint8_t)raw;
    }

    return result;
}

Core_ErrorType SomeIp_ReadUint16(SomeIp_ReaderType *reader, uint16_t *value)
{
    uint64_t raw = 0U;
    Core_ErrorType result = SomeIp_readUint(reader, &raw, SOMEIP_SIZE_16);

    if (result == CORE_E_OK)
    {
        *value = (uint16_t)raw;
    }

    return result;
}

Core_ErrorType SomeIp_ReadUint32(SomeIp_ReaderType *reader, uint32_t *value)
{
    uint64_t raw = 0U;
    Core_ErrorType result = SomeIp_readUint(reader, &raw, SOMEIP_SIZE_32);

    if (result == CORE_E_OK)
    {
        *value = (uint32_t)raw;
    }

    return result;
}

Core_ErrorType SomeIp_ReadUint64(SomeIp_ReaderType *reader, uint64_t *value)
{
    return SomeIp_readUint(reader, value, SOMEIP_SIZE_64);
}

Core_ErrorType SomeIp_ReadInt8(SomeIp_ReaderType *reader, int8_t *value)
{
    uint64_t raw = 0U;
    Core_ErrorType result = SomeIp_readUint(reader, &raw, 1U);

    if (result == CORE_E_OK)
    {
        *value = (int8_t)(uint8_t)raw;
    }

    return result;
}

Core_ErrorType SomeIp_ReadInt16(SomeIp_ReaderType *reader, int16_t *value)
{
    uint64_t raw = 0U;
    Core_ErrorType result = SomeIp_readUint(reader, &raw, SOMEIP_SIZE_16);

    if (result == CORE_E_OK)
    {
        *value = (int16_t)(uint16_t)raw;
    }

    return result;
}

Core_ErrorType SomeIp_ReadInt32(SomeIp_ReaderType *reader, int32_t *value)
{
    uint64_t raw = 0U;
    Core_ErrorType result = SomeIp_readUint(reader, &raw, SOMEIP_SIZE_32);

    if (result == CORE_E_OK)
    {
        *value = (int32_t)(uint32_t)raw;
    }

    return result;
}

Core_ErrorType SomeIp_ReadInt64(SomeIp_ReaderType *reader, int64_t *value)
{
    return SomeIp_readUint(reader, (uint64_t *)value, SOMEIP_SIZE_64);
}

Core_ErrorType SomeIp_ReadFloat(SomeIp_ReaderType *reader, float *value)
{
    uint32_t bits = 0U;
    uint64_t raw = 0U;
    Core_ErrorType result = SomeIp_readUint(reader, &raw, SOMEIP_SIZE_32);

    if (result == CORE_E_OK)
    {
        bits = (uint32_t)raw;
        (void)memcpy(value, &bits, sizeof(bits));
    }

    return result;
}

Core_ErrorType SomeIp_ReadDouble(SomeIp_ReaderType *reader, double *value)
{
    uint64_t bits = 0U;
    Core_ErrorType result = SomeIp_readUint(reader, &bits, SOMEIP_SIZE_64);

    if (result == CORE_E_OK)
    {
        (void)memcpy(value, &bits, sizeof(bits));
    }

    return result;
}

Core_ErrorType SomeIp_ReadString(SomeIp_ReaderType *reader, char *text, uint32_t capacity, uint16_t *length)
{
    uint16_t stringLength = 0U;
    Core_ErrorType result = SomeIp_ReadUint16(reader, &stringLength);

    if ((result == CORE_E_OK) && ((uint32_t)stringLength >= capacity))
    {
        result = CORE_E_OUT_OF_RANGE;
    }
    else if (result == CORE_E_OK)
    {
        result = SomeIp_readBytes(reader, (uint8_t *)text, (uint32_t)stringLength);
        if (result == CORE_E_OK)
        {
            text[stringLength] = '\0';
            *length = stringLength;
        }
    }

    return result;
}

Core_ErrorType SomeIp_ReadRaw(SomeIp_ReaderType *reader, uint8_t *data, uint32_t capacity, uint32_t *length)
{
    uint32_t fieldLength = 0U;
    Core_ErrorType result = SomeIp_ReadUint32(reader, &fieldLength);

    if ((result == CORE_E_OK) && (fieldLength > capacity))
    {
        result = CORE_E_OUT_OF_RANGE;
    }
    else if (result == CORE_E_OK)
    {
        result = SomeIp_readBytes(reader, data, fieldLength);
        if (result == CORE_E_OK)
        {
            *length = fieldLength;
        }
    }

    return result;
}

Core_ErrorType SomeIp_SerializeHeader(const SomeIp_HeaderType *header, uint8_t *buffer, uint32_t capacity)
{
    Core_ErrorType result = CORE_E_OK;

    if ((header == NULL) || (buffer == NULL))
    {
        result = CORE_E_INVALID_ARG;
    }
    else if (capacity < SOMEIP_HEADER_SIZE)
    {
        result = CORE_E_OUT_OF_RANGE;
    }
    else
    {
        SomeIp_putBigEndian(&buffer[0], header->messageId, SOMEIP_SIZE_32);
        SomeIp_putBigEndian(&buffer[4], header->length, SOMEIP_SIZE_32);
        SomeIp_putBigEndian(&buffer[8], header->requestId, SOMEIP_SIZE_32);
        buffer[12] = header->protocolVersion;
        buffer[13] = header->interfaceVersion;
        buffer[14] = header->messageType;
        buffer[15] = header->returnCode;
    }

    return result;
}

Core_ErrorType SomeIp_DeserializeHeader(const uint8_t *buffer, uint32_t length, SomeIp_HeaderType *header)
{
    Core_ErrorType result = CORE_E_OK;

    if ((buffer == NULL) || (header == NULL))
    {
        result = CORE_E_INVALID_ARG;
    }
    else if (length < SOMEIP_HEADER_SIZE)
    {
        result = CORE_E_NOT_OK;
    }
    else
    {
        header->messageId = (uint32_t)SomeIp_getBigEndian(&buffer[0], SOMEIP_SIZE_32);
        header->length = (uint32_t)SomeIp_getBigEndian(&buffer[4], SOMEIP_SIZE_32);
        header->requestId = (uint32_t)SomeIp_getBigEndian(&buffer[8], SOMEIP_SIZE_32);
        header->protocolVersion = buffer[12];
        header->interfaceVersion = buffer[13];
        header->messageType = buffer[14];
        header->returnCode = buffer[15];
    }

    return result;
}

Core_ErrorType SomeIp_SerializeMessage(const SomeIp_HeaderType *header, const uint8_t *payload, uint32_t payloadLength,
                                       uint8_t *buffer, uint32_t capacity, uint32_t *written)
{
    Core_ErrorType result = CORE_E_OK;
    SomeIp_HeaderType full;

    if ((header == NULL) || (buffer == NULL) || (written == NULL))
    {
        result = CORE_E_INVALID_ARG;
    }
    else if ((capacity < SOMEIP_HEADER_SIZE) || (payloadLength > (capacity - SOMEIP_HEADER_SIZE)))
    {
        result = CORE_E_OUT_OF_RANGE;
    }
    else if ((payloadLength != 0U) && (payload == NULL))
    {
        result = CORE_E_INVALID_ARG;
    }
    else
    {
        full = *header;
        full.length = SOMEIP_HEADER_REST + payloadLength;
        result = SomeIp_SerializeHeader(&full, buffer, capacity);
        if (result == CORE_E_OK)
        {
            if (payloadLength != 0U)
            {
                (void)memcpy(&buffer[SOMEIP_HEADER_SIZE], payload, (size_t)payloadLength);
            }
            *written = SOMEIP_HEADER_SIZE + payloadLength;
        }
    }

    return result;
}

Core_ErrorType SomeIp_DeserializeMessage(const uint8_t *buffer, uint32_t length, SomeIp_HeaderType *header,
                                         const uint8_t **payload, uint32_t *payloadLength)
{
    Core_ErrorType result = SomeIp_DeserializeHeader(buffer, length, header);

    if ((payload == NULL) || (payloadLength == NULL))
    {
        result = CORE_E_INVALID_ARG;
    }
    else if (result == CORE_E_OK)
    {
        if (header->protocolVersion != SOMEIP_PROTOCOL_VERSION)
        {
            result = CORE_E_STATE_VIOLATION;
        }
        else if (header->length < SOMEIP_HEADER_REST)
        {
            result = CORE_E_STATE_VIOLATION;
        }
        else
        {
            uint32_t expected = SOMEIP_HEADER_SIZE + (header->length - SOMEIP_HEADER_REST);
            if (expected > length)
            {
                /* The message claims more bytes than are available: incomplete. */
                result = CORE_E_NOT_OK;
            }
            else
            {
                *payloadLength = header->length - SOMEIP_HEADER_REST;
                *payload = (*payloadLength == 0U) ? NULL : &buffer[SOMEIP_HEADER_SIZE];
            }
        }
    }

    return result;
}
