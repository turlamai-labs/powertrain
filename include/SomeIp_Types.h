/**
 * @file SomeIp_Types.h
 * @module SomeIp
 * @brief Types of the SOME/IP message handling.
 * @description
 *   A SOME/IP message is a 16-byte header followed by a payload. The header
 *   fields are stored big endian. The identifiers follow the specification:
 *   the message id is a service id in the upper 16 bits and a method or
 *   event id in the lower 16 bits (bit 15 of the lower half tells method
 *   from event); the request id is a client id in the upper 16 bits and a
 *   session id in the lower 16 bits.
 * @srs SRS_SomeIp_00001
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */
#ifndef SOMEIP_TYPES_H
#define SOMEIP_TYPES_H

#include <stdint.h>

#include "Core_Error.h"

/** Size of the SOME/IP header in bytes. */
#define SOMEIP_HEADER_SIZE 16U

/** Protocol version of every message this stack writes. */
#define SOMEIP_PROTOCOL_VERSION 1U

/** Message type, with the most significant bit set on replies. */
typedef enum
{
    SOMEIP_MESSAGE_REQUEST = 0x00, /* Expects a response. */
    SOMEIP_MESSAGE_REQUEST_NO_RETURN = 0x01, /* Fire and forget. */
    SOMEIP_MESSAGE_NOTIFICATION = 0x02, /* Event message. */
    SOMEIP_MESSAGE_RESPONSE = 0x80, /* Reply to a request. */
    SOMEIP_MESSAGE_ERROR = 0x81 /* Reply reporting a failure. */
} SomeIp_MessageType;

/** Return code carried by a response or an error. */
typedef enum
{
    SOMEIP_RETURN_E_OK = 0,
    SOMEIP_RETURN_E_NOT_OK = 1,
    SOMEIP_RETURN_E_UNKNOWN_SERVICE = 2,
    SOMEIP_RETURN_E_UNKNOWN_METHOD = 3,
    SOMEIP_RETURN_E_NOT_READY = 4,
    SOMEIP_RETURN_E_NOT_REACHABLE = 5,
    SOMEIP_RETURN_E_TIMEOUT = 6,
    SOMEIP_RETURN_E_WRONG_PROTOCOL_VERSION = 7,
    SOMEIP_RETURN_E_WRONG_INTERFACE_VERSION = 8,
    SOMEIP_RETURN_E_MALFORMED_MESSAGE = 9,
    SOMEIP_RETURN_E_WRONG_MESSAGE_TYPE = 10
} SomeIp_ReturnCode;

/** The 16-byte header. */
typedef struct
{
    uint32_t messageId; /* Service id (upper 16 bits) and method or event id. */
    uint32_t length; /* Bytes after this field: 8 for the rest of the header plus the payload. */
    uint32_t requestId; /* Client id (upper 16 bits) and session id. */
    uint8_t protocolVersion; /* 1. */
    uint8_t interfaceVersion; /* Service interface version, from the service definition. */
    uint8_t messageType; /* SomeIp_MessageType. */
    uint8_t returnCode; /* SomeIp_ReturnCode. */
} SomeIp_HeaderType;

/** Writer over a fixed buffer; the position is the next byte to write. */
typedef struct
{
    uint8_t *buffer;
    uint32_t capacity;
    uint32_t position;
} SomeIp_WriterType;

/** Reader over a received buffer; the position is the next byte to read. */
typedef struct
{
    const uint8_t *data;
    uint32_t length;
    uint32_t position;
} SomeIp_ReaderType;

#endif /* SOMEIP_TYPES_H */
