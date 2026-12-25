/**
 * @file SomeIp.h
 * @module SomeIp
 * @brief SOME/IP message header and payload serialization.
 * @description
 *   The header functions convert between SomeIp_HeaderType and the 16
 *   big-endian bytes on the wire. The writer and the reader move the
 *   payload values of a service method: fixed-size scalars, length-prefixed
 *   strings and byte fields. Everything works on caller-provided buffers;
 *   nothing is allocated and every access is bounds-checked.
 *
 *   Structured members (arrays, structs, optional members) are composed by
 *   the generated proxy and skeleton code from these primitives; the stack
 *   does not interpret a type description at run time.
 * @srs SRS_SomeIp_00001
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */
#ifndef SOMEIP_H
#define SOMEIP_H

#include "Core_Error.h"
#include "SomeIp_Types.h"

/**
 * @brief Returns the service id of a message id.
 * @param[in] messageId Message id.
 * @return Upper 16 bits of messageId.
 * @reentrant Reentrant
 * @isr Callable from interrupt context
 * @serviceId 0x01
 * @srs SRS_SomeIp_00001
 */
uint32_t SomeIp_GetServiceId(uint32_t messageId);

/**
 * @brief Returns the method or event id of a message id.
 * @param[in] messageId Message id.
 * @return Lower 16 bits of messageId.
 * @reentrant Reentrant
 * @isr Callable from interrupt context
 * @serviceId 0x02
 * @srs SRS_SomeIp_00001
 */
uint32_t SomeIp_GetMethodId(uint32_t messageId);

/**
 * @brief Builds a message id from a service id and a method or event id.
 * @param[in] serviceId Service id, 0 to 0xFFFF.
 * @param[in] methodId Method or event id, 0 to 0xFFFF; bit 15 set for events.
 * @return The message id.
 * @reentrant Reentrant
 * @isr Callable from interrupt context
 * @serviceId 0x03
 * @srs SRS_SomeIp_00001
 */
uint32_t SomeIp_BuildMessageId(uint32_t serviceId, uint32_t methodId);

/**
 * @brief Tells whether a message type is a reply (response or error).
 * @param[in] messageType Message type.
 * @return 1 for SOMEIP_MESSAGE_RESPONSE or SOMEIP_MESSAGE_ERROR, 0 otherwise.
 * @reentrant Reentrant
 * @isr Callable from interrupt context
 * @serviceId 0x04
 * @srs SRS_SomeIp_00001
 */
uint8_t SomeIp_IsReply(uint8_t messageType);

/**
 * @brief Starts a writer over a buffer.
 * @param[out] writer Writer to initialize. Must not be NULL.
 * @param[in] buffer Buffer owned by the caller. May be NULL when capacity is 0.
 * @param[in] capacity Size of the buffer in bytes.
 * @return CORE_E_OK, or CORE_E_INVALID_ARG for a NULL writer.
 * @post The writer is empty and ready for the first value.
 * @reentrant Reentrant per writer
 * @isr Callable from interrupt context
 * @serviceId 0x05
 * @srs SRS_SomeIp_00002
 */
Core_ErrorType SomeIp_WriterStart(SomeIp_WriterType *writer, uint8_t *buffer, uint32_t capacity);

/**
 * @brief Writes an unsigned 8-bit value.
 * @param[in,out] writer Writer. Must not be NULL.
 * @param[in] value Value.
 * @return CORE_E_OK, CORE_E_INVALID_ARG for a NULL writer, CORE_E_OUT_OF_RANGE
 *         when the buffer is full.
 * @reentrant Not reentrant (advances one writer)
 * @isr Callable from interrupt context
 * @serviceId 0x06
 * @srs SRS_SomeIp_00002
 */
Core_ErrorType SomeIp_WriteUint8(SomeIp_WriterType *writer, uint8_t value);

/**
 * @brief Writes an unsigned 16-bit value in big-endian order.
 * @param[in,out] writer Writer. Must not be NULL.
 * @param[in] value Value.
 * @return CORE_E_OK, CORE_E_INVALID_ARG, CORE_E_OUT_OF_RANGE when full.
 * @reentrant Not reentrant (advances one writer)
 * @isr Callable from interrupt context
 * @serviceId 0x07
 * @srs SRS_SomeIp_00002
 */
Core_ErrorType SomeIp_WriteUint16(SomeIp_WriterType *writer, uint16_t value);

/**
 * @brief Writes an unsigned 32-bit value in big-endian order.
 * @param[in,out] writer Writer. Must not be NULL.
 * @param[in] value Value.
 * @return CORE_E_OK, CORE_E_INVALID_ARG, CORE_E_OUT_OF_RANGE when full.
 * @reentrant Not reentrant (advances one writer)
 * @isr Callable from interrupt context
 * @serviceId 0x08
 * @srs SRS_SomeIp_00002
 */
Core_ErrorType SomeIp_WriteUint32(SomeIp_WriterType *writer, uint32_t value);

/**
 * @brief Writes an unsigned 64-bit value in big-endian order.
 * @param[in,out] writer Writer. Must not be NULL.
 * @param[in] value Value.
 * @return CORE_E_OK, CORE_E_INVALID_ARG, CORE_E_OUT_OF_RANGE when full.
 * @reentrant Not reentrant (advances one writer)
 * @isr Callable from interrupt context
 * @serviceId 0x09
 * @srs SRS_SomeIp_00002
 */
Core_ErrorType SomeIp_WriteUint64(SomeIp_WriterType *writer, uint64_t value);

/**
 * @brief Writes a signed 8-bit value in two's complement.
 * @param[in,out] writer Writer. Must not be NULL.
 * @param[in] value Value.
 * @return CORE_E_OK, CORE_E_INVALID_ARG, CORE_E_OUT_OF_RANGE when full.
 * @reentrant Not reentrant (advances one writer)
 * @isr Callable from interrupt context
 * @serviceId 0x10
 * @srs SRS_SomeIp_00002
 */
Core_ErrorType SomeIp_WriteInt8(SomeIp_WriterType *writer, int8_t value);

/**
 * @brief Writes a signed 16-bit value in two's complement, big endian.
 * @param[in,out] writer Writer. Must not be NULL.
 * @param[in] value Value.
 * @return CORE_E_OK, CORE_E_INVALID_ARG, CORE_E_OUT_OF_RANGE when full.
 * @reentrant Not reentrant (advances one writer)
 * @isr Callable from interrupt context
 * @serviceId 0x11
 * @srs SRS_SomeIp_00002
 */
Core_ErrorType SomeIp_WriteInt16(SomeIp_WriterType *writer, int16_t value);

/**
 * @brief Writes a signed 32-bit value in two's complement, big endian.
 * @param[in,out] writer Writer. Must not be NULL.
 * @param[in] value Value.
 * @return CORE_E_OK, CORE_E_INVALID_ARG, CORE_E_OUT_OF_RANGE when full.
 * @reentrant Not reentrant (advances one writer)
 * @isr Callable from interrupt context
 * @serviceId 0x12
 * @srs SRS_SomeIp_00002
 */
Core_ErrorType SomeIp_WriteInt32(SomeIp_WriterType *writer, int32_t value);

/**
 * @brief Writes a signed 64-bit value in two's complement, big endian.
 * @param[in,out] writer Writer. Must not be NULL.
 * @param[in] value Value.
 * @return CORE_E_OK, CORE_E_INVALID_ARG, CORE_E_OUT_OF_RANGE when full.
 * @reentrant Not reentrant (advances one writer)
 * @isr Callable from interrupt context
 * @serviceId 0x13
 * @srs SRS_SomeIp_00002
 */
Core_ErrorType SomeIp_WriteInt64(SomeIp_WriterType *writer, int64_t value);

/**
 * @brief Writes an IEEE 754 single value in big-endian byte order.
 * @param[in,out] writer Writer. Must not be NULL.
 * @param[in] value Value.
 * @return CORE_E_OK, CORE_E_INVALID_ARG, CORE_E_OUT_OF_RANGE when full.
 * @reentrant Not reentrant (advances one writer)
 * @isr Callable from interrupt context
 * @serviceId 0x14
 * @srs SRS_SomeIp_00002
 */
Core_ErrorType SomeIp_WriteFloat(SomeIp_WriterType *writer, float value);

/**
 * @brief Writes an IEEE 754 double value in big-endian byte order.
 * @param[in,out] writer Writer. Must not be NULL.
 * @param[in] value Value.
 * @return CORE_E_OK, CORE_E_INVALID_ARG, CORE_E_OUT_OF_RANGE when full.
 * @reentrant Not reentrant (advances one writer)
 * @isr Callable from interrupt context
 * @serviceId 0x15
 * @srs SRS_SomeIp_00002
 */
Core_ErrorType SomeIp_WriteDouble(SomeIp_WriterType *writer, double value);

/**
 * @brief Writes a string: a 16-bit byte count followed by the bytes (no terminator).
 * @param[in,out] writer Writer. Must not be NULL.
 * @param[in] text String bytes. May be NULL when length is 0.
 * @param[in] length Number of bytes, 0 to 0xFFFF.
 * @return CORE_E_OK, CORE_E_INVALID_ARG for a NULL writer or a too long
 *         string, CORE_E_OUT_OF_RANGE when full.
 * @reentrant Not reentrant (advances one writer)
 * @isr Callable from interrupt context
 * @serviceId 0x16
 * @srs SRS_SomeIp_00002
 */
Core_ErrorType SomeIp_WriteString(SomeIp_WriterType *writer, const char *text, uint16_t length);

/**
 * @brief Writes a byte field: a 32-bit byte count followed by the bytes.
 * @param[in,out] writer Writer. Must not be NULL.
 * @param[in] data Bytes. May be NULL when length is 0.
 * @param[in] length Number of bytes.
 * @return CORE_E_OK, CORE_E_INVALID_ARG, CORE_E_OUT_OF_RANGE when full.
 * @reentrant Not reentrant (advances one writer)
 * @isr Callable from interrupt context
 * @serviceId 0x17
 * @srs SRS_SomeIp_00002
 */
Core_ErrorType SomeIp_WriteRaw(SomeIp_WriterType *writer, const uint8_t *data, uint32_t length);

/**
 * @brief Writes a vector of unsigned 8-bit values: a 32-bit count then the values.
 * @param[in,out] writer Writer. Must not be NULL.
 * @param[in] values Values. May be NULL when count is 0.
 * @param[in] count Number of values.
 * @return CORE_E_OK, CORE_E_INVALID_ARG, CORE_E_OUT_OF_RANGE when full.
 * @reentrant Not reentrant (advances one writer)
 * @isr Callable from interrupt context
 * @serviceId 0x18
 * @srs SRS_SomeIp_00002
 */
Core_ErrorType SomeIp_WriteUint8Vector(SomeIp_WriterType *writer, const uint8_t *values, uint32_t count);

/**
 * @brief Writes a vector of unsigned 32-bit values: a 32-bit count then the values.
 * @param[in,out] writer Writer. Must not be NULL.
 * @param[in] values Values. May be NULL when count is 0.
 * @param[in] count Number of values.
 * @return CORE_E_OK, CORE_E_INVALID_ARG, CORE_E_OUT_OF_RANGE when full.
 * @reentrant Not reentrant (advances one writer)
 * @isr Callable from interrupt context
 * @serviceId 0x19
 * @srs SRS_SomeIp_00002
 */
Core_ErrorType SomeIp_WriteUint32Vector(SomeIp_WriterType *writer, const uint32_t *values, uint32_t count);

/**
 * @brief Starts a reader over a received payload.
 * @param[out] reader Reader to initialize. Must not be NULL.
 * @param[in] data Payload bytes. May be NULL when length is 0.
 * @param[in] length Number of bytes.
 * @return CORE_E_OK, or CORE_E_INVALID_ARG for a NULL reader.
 * @reentrant Reentrant per reader
 * @isr Callable from interrupt context
 * @serviceId 0x20
 * @srs SRS_SomeIp_00003
 */
Core_ErrorType SomeIp_ReaderStart(SomeIp_ReaderType *reader, const uint8_t *data, uint32_t length);

/**
 * @brief Reads an unsigned 8-bit value.
 * @param[in,out] reader Reader. Must not be NULL.
 * @param[out] value Value read. Must not be NULL.
 * @return CORE_E_OK, CORE_E_INVALID_ARG for a NULL pointer, CORE_E_NOT_OK
 *         when the payload ended (malformed message).
 * @reentrant Not reentrant (advances one reader)
 * @isr Callable from interrupt context
 * @serviceId 0x21
 * @srs SRS_SomeIp_00003
 */
Core_ErrorType SomeIp_ReadUint8(SomeIp_ReaderType *reader, uint8_t *value);

/**
 * @brief Reads an unsigned 16-bit value, big endian.
 * @param[in,out] reader Reader. Must not be NULL.
 * @param[out] value Value read. Must not be NULL.
 * @return CORE_E_OK, CORE_E_INVALID_ARG, CORE_E_NOT_OK when the payload ended.
 * @reentrant Not reentrant (advances one reader)
 * @isr Callable from interrupt context
 * @serviceId 0x22
 * @srs SRS_SomeIp_00003
 */
Core_ErrorType SomeIp_ReadUint16(SomeIp_ReaderType *reader, uint16_t *value);

/**
 * @brief Reads an unsigned 32-bit value, big endian.
 * @param[in,out] reader Reader. Must not be NULL.
 * @param[out] value Value read. Must not be NULL.
 * @return CORE_E_OK, CORE_E_INVALID_ARG, CORE_E_NOT_OK when the payload ended.
 * @reentrant Not reentrant (advances one reader)
 * @isr Callable from interrupt context
 * @serviceId 0x23
 * @srs SRS_SomeIp_00003
 */
Core_ErrorType SomeIp_ReadUint32(SomeIp_ReaderType *reader, uint32_t *value);

/**
 * @brief Reads an unsigned 64-bit value, big endian.
 * @param[in,out] reader Reader. Must not be NULL.
 * @param[out] value Value read. Must not be NULL.
 * @return CORE_E_OK, CORE_E_INVALID_ARG, CORE_E_NOT_OK when the payload ended.
 * @reentrant Not reentrant (advances one reader)
 * @isr Callable from interrupt context
 * @serviceId 0x24
 * @srs SRS_SomeIp_00003
 */
Core_ErrorType SomeIp_ReadUint64(SomeIp_ReaderType *reader, uint64_t *value);

/**
 * @brief Reads a signed 8-bit value.
 * @param[in,out] reader Reader. Must not be NULL.
 * @param[out] value Value read. Must not be NULL.
 * @return CORE_E_OK, CORE_E_INVALID_ARG, CORE_E_NOT_OK when the payload ended.
 * @reentrant Not reentrant (advances one reader)
 * @isr Callable from interrupt context
 * @serviceId 0x25
 * @srs SRS_SomeIp_00003
 */
Core_ErrorType SomeIp_ReadInt8(SomeIp_ReaderType *reader, int8_t *value);

/**
 * @brief Reads a signed 16-bit value, two's complement, big endian.
 * @param[in,out] reader Reader. Must not be NULL.
 * @param[out] value Value read. Must not be NULL.
 * @return CORE_E_OK, CORE_E_INVALID_ARG, CORE_E_NOT_OK when the payload ended.
 * @reentrant Not reentrant (advances one reader)
 * @isr Callable from interrupt context
 * @serviceId 0x26
 * @srs SRS_SomeIp_00003
 */
Core_ErrorType SomeIp_ReadInt16(SomeIp_ReaderType *reader, int16_t *value);

/**
 * @brief Reads a signed 32-bit value, two's complement, big endian.
 * @param[in,out] reader Reader. Must not be NULL.
 * @param[out] value Value read. Must not be NULL.
 * @return CORE_E_OK, CORE_E_INVALID_ARG, CORE_E_NOT_OK when the payload ended.
 * @reentrant Not reentrant (advances one reader)
 * @isr Callable from interrupt context
 * @serviceId 0x27
 * @srs SRS_SomeIp_00003
 */
Core_ErrorType SomeIp_ReadInt32(SomeIp_ReaderType *reader, int32_t *value);

/**
 * @brief Reads a signed 64-bit value, two's complement, big endian.
 * @param[in,out] reader Reader. Must not be NULL.
 * @param[out] value Value read. Must not be NULL.
 * @return CORE_E_OK, CORE_E_INVALID_ARG, CORE_E_NOT_OK when the payload ended.
 * @reentrant Not reentrant (advances one reader)
 * @isr Callable from interrupt context
 * @serviceId 0x28
 * @srs SRS_SomeIp_00003
 */
Core_ErrorType SomeIp_ReadInt64(SomeIp_ReaderType *reader, int64_t *value);

/**
 * @brief Reads an IEEE 754 single value.
 * @param[in,out] reader Reader. Must not be NULL.
 * @param[out] value Value read. Must not be NULL.
 * @return CORE_E_OK, CORE_E_INVALID_ARG, CORE_E_NOT_OK when the payload ended.
 * @reentrant Not reentrant (advances one reader)
 * @isr Callable from interrupt context
 * @serviceId 0x29
 * @srs SRS_SomeIp_00003
 */
Core_ErrorType SomeIp_ReadFloat(SomeIp_ReaderType *reader, float *value);

/**
 * @brief Reads an IEEE 754 double value.
 * @param[in,out] reader Reader. Must not be NULL.
 * @param[out] value Value read. Must not be NULL.
 * @return CORE_E_OK, CORE_E_INVALID_ARG, CORE_E_NOT_OK when the payload ended.
 * @reentrant Not reentrant (advances one reader)
 * @isr Callable from interrupt context
 * @serviceId 0x30
 * @srs SRS_SomeIp_00003
 */
Core_ErrorType SomeIp_ReadDouble(SomeIp_ReaderType *reader, double *value);

/**
 * @brief Reads a string into the caller's buffer and appends a terminator.
 * @param[in,out] reader Reader. Must not be NULL.
 * @param[out] text Buffer for the bytes. Must not be NULL.
 * @param[in] capacity Size of text; the string and its terminator must fit.
 * @param[out] length Number of bytes of the string, without the terminator.
 *            Must not be NULL.
 * @return CORE_E_OK, CORE_E_INVALID_ARG, CORE_E_NOT_OK when the payload
 *         ended, CORE_E_OUT_OF_RANGE when the string does not fit text.
 * @post text holds the string and a terminating character.
 * @reentrant Not reentrant (advances one reader)
 * @isr Callable from interrupt context
 * @serviceId 0x31
 * @srs SRS_SomeIp_00003
 */
Core_ErrorType SomeIp_ReadString(SomeIp_ReaderType *reader, char *text, uint32_t capacity, uint16_t *length);

/**
 * @brief Reads a byte field into the caller's buffer.
 * @param[in,out] reader Reader. Must not be NULL.
 * @param[out] data Buffer for the bytes. Must not be NULL.
 * @param[in] capacity Size of data; the field must fit.
 * @param[out] length Number of bytes read. Must not be NULL.
 * @return CORE_E_OK, CORE_E_INVALID_ARG, CORE_E_NOT_OK when the payload
 *         ended, CORE_E_OUT_OF_RANGE when the field does not fit data.
 * @reentrant Not reentrant (advances one reader)
 * @isr Callable from interrupt context
 * @serviceId 0x32
 * @srs SRS_SomeIp_00003
 */
Core_ErrorType SomeIp_ReadRaw(SomeIp_ReaderType *reader, uint8_t *data, uint32_t capacity, uint32_t *length);

/**
 * @brief Serializes a header into 16 bytes.
 * @param[in] header Header. Must not be NULL.
 * @param[out] buffer Buffer of at least SOMEIP_HEADER_SIZE bytes. Must not be NULL.
 * @param[in] capacity Size of the buffer.
 * @return CORE_E_OK, CORE_E_INVALID_ARG, CORE_E_OUT_OF_RANGE when the
 *         buffer is too small.
 * @reentrant Reentrant
 * @isr Callable from interrupt context
 * @serviceId 0x33
 * @srs SRS_SomeIp_00004
 */
Core_ErrorType SomeIp_SerializeHeader(const SomeIp_HeaderType *header, uint8_t *buffer, uint32_t capacity);

/**
 * @brief Parses a header from the first 16 bytes of a message.
 * @param[in] buffer Received bytes. Must not be NULL.
 * @param[in] length Number of bytes available; at least SOMEIP_HEADER_SIZE.
 * @param[out] header Header parsed. Must not be NULL.
 * @return CORE_E_OK, CORE_E_INVALID_ARG, CORE_E_NOT_OK when fewer than 16
 *         bytes are available.
 * @reentrant Reentrant
 * @isr Callable from interrupt context
 * @serviceId 0x34
 * @srs SRS_SomeIp_00004
 */
Core_ErrorType SomeIp_DeserializeHeader(const uint8_t *buffer, uint32_t length, SomeIp_HeaderType *header);

/**
 * @brief Serializes a header and a payload into one message.
 * @description
 *   The length field is set to 8 plus the payload length, so the caller
 *   passes a header whose length field is ignored.
 * @param[in] header Header without a valid length field. Must not be NULL.
 * @param[in] payload Payload bytes. May be NULL when payloadLength is 0.
 * @param[in] payloadLength Number of payload bytes.
 * @param[out] buffer Buffer for the message. Must not be NULL.
 * @param[in] capacity Size of the buffer.
 * @param[out] written Number of bytes written. Must not be NULL.
 * @return CORE_E_OK, CORE_E_INVALID_ARG, CORE_E_OUT_OF_RANGE when the
 *         buffer is too small.
 * @reentrant Reentrant
 * @isr Callable from interrupt context
 * @serviceId 0x35
 * @srs SRS_SomeIp_00004
 */
Core_ErrorType SomeIp_SerializeMessage(const SomeIp_HeaderType *header, const uint8_t *payload, uint32_t payloadLength,
                                       uint8_t *buffer, uint32_t capacity, uint32_t *written);

/**
 * @brief Parses a message into its header and a payload view.
 * @description
 *   Checks the protocol version and that the length field matches the
 *   bytes present; a message that claims more bytes than available is
 *   incomplete and reported with CORE_E_NOT_OK, never read past the end.
 * @param[in] buffer Received bytes. Must not be NULL.
 * @param[in] length Number of bytes available.
 * @param[out] header Header parsed. Must not be NULL.
 * @param[out] payload Pointer to the first payload byte, NULL when empty. Must not be NULL.
 * @param[out] payloadLength Number of payload bytes. Must not be NULL.
 * @return CORE_E_OK, CORE_E_INVALID_ARG, CORE_E_NOT_OK when the message is
 *         too short or incomplete, CORE_E_STATE_VIOLATION when the protocol
 *         version is not 1 or the length field is below 8.
 * @reentrant Reentrant
 * @isr Callable from interrupt context
 * @serviceId 0x36
 * @srs SRS_SomeIp_00004, SRS_SomeIp_00005
 */
Core_ErrorType SomeIp_DeserializeMessage(const uint8_t *buffer, uint32_t length, SomeIp_HeaderType *header,
                                         const uint8_t **payload, uint32_t *payloadLength);

#endif /* SOMEIP_H */
