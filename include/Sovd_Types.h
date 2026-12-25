/**
 * @file Sovd_Types.h
 * @module Sovd
 * @brief Types of the vehicle diagnostics service.
 * @description
 *   SOVD (ISO 17978) exposes the vehicle as resources under /vehicle:
 *   the vehicle itself, its applications, and per application the faults,
 *   data, configuration, logs, updates and the diagnostics entry. The
 *   service only routes and encodes; the content comes from the project
 *   through callbacks that map to Dm, Sm, Log, Ucm and Persistency.
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */
#ifndef SOVD_TYPES_H
#define SOVD_TYPES_H

#include <stdint.h>

#include "Core_Error.h"
#include "Sovd_Cfg.h"

/** Access mode of the service. */
typedef enum
{
    SOVD_MODE_READ_ONLY = 0, /* Only GET is served; writes answer 403. */
    SOVD_MODE_READ_WRITE = 1 /* Writes are served. */
} Sovd_ModeType;

/** HTTP method of a request. */
typedef enum
{
    SOVD_METHOD_UNKNOWN = 0,
    SOVD_METHOD_GET = 1,
    SOVD_METHOD_PUT = 2,
    SOVD_METHOD_POST = 3,
    SOVD_METHOD_DELETE = 4
} Sovd_MethodType;

/** WebSocket opcodes used by the service. */
#define SOVD_WS_CONTINUATION 0x0U
#define SOVD_WS_TEXT 0x1U
#define SOVD_WS_BINARY 0x2U
#define SOVD_WS_CLOSE 0x8U
#define SOVD_WS_PING 0x9U
#define SOVD_WS_PONG 0xAU

/** HTTP status codes used by the service. */
#define SOVD_STATUS_OK 200U
#define SOVD_STATUS_CREATED 201U
#define SOVD_STATUS_NO_CONTENT 204U
#define SOVD_STATUS_BAD_REQUEST 400U
#define SOVD_STATUS_FORBIDDEN 403U
#define SOVD_STATUS_NOT_FOUND 404U
#define SOVD_STATUS_METHOD_NOT_ALLOWED 405U
#define SOVD_STATUS_CONFLICT 409U
#define SOVD_STATUS_NOT_IMPLEMENTED 501U
#define SOVD_STATUS_INTERNAL_ERROR 500U

/** Value types of a data item. */
typedef enum
{
    SOVD_DATA_STRING = 0,
    SOVD_DATA_INT32 = 1,
    SOVD_DATA_UINT32 = 2,
    SOVD_DATA_BOOL = 3,
    SOVD_DATA_DOUBLE = 4
} Sovd_DataTypeType;

/** Value of a data item; the type says which member is valid. */
typedef struct
{
    Sovd_DataTypeType type; /* One of Sovd_DataTypeType. */
    union
    {
        char text[SOVD_TEXT_MAX]; /* SOVD_DATA_STRING, zero terminated. */
        int32_t signedInt; /* SOVD_DATA_INT32. */
        uint32_t unsignedInt; /* SOVD_DATA_UINT32. */
        uint8_t boolean; /* SOVD_DATA_BOOL. */
        double real; /* SOVD_DATA_DOUBLE. */
    } value;
} Sovd_DataValue;

/** One application with the data items it exposes. */
typedef struct
{
    char name[SOVD_NAME_MAX]; /* Application identifier in the path. */
    char version[SOVD_NAME_MAX]; /* Software version reported by the resource. */
    const char * dataNames[SOVD_DATA_MAX]; /* Names of the data items; NULL ends the list. */
    uint32_t dataCount; /* Number of data names. */
} Sovd_AppConfigType;

/** Configuration of the service. */
typedef struct
{
    const Sovd_AppConfigType * apps; /* Applications; may be NULL. */
    uint32_t appCount; /* At most SOVD_APP_MAX. */
    char vehicleId[SOVD_NAME_MAX]; /* Vehicle identifier reported by /vehicle. */
    char model[SOVD_NAME_MAX]; /* Model name reported by /vehicle. */
} Sovd_ConfigType;

/**
 * @brief Reads a data item of an application.
 * @param app Application name. Never NULL.
 * @param name Data item name. Never NULL.
 * @param value Receives the value with its type. Never NULL.
 * @param context Context given in the port.
 * @return CORE_E_OK, CORE_E_NOT_FOUND, CORE_E_NOT_SUPPORTED, CORE_E_STATE_VIOLATION.
 */
typedef Core_ErrorType (*Sovd_ReadDataType)(const char * app, const char * name, Sovd_DataValue * value,
                                            void * context);

/**
 * @brief Writes a data item of an application.
 * @param app Application name. Never NULL.
 * @param name Data item name. Never NULL.
 * @param value Value to write. Never NULL.
 * @param context Context given in the port.
 * @return CORE_E_OK, CORE_E_NOT_FOUND, CORE_E_NOT_SUPPORTED, CORE_E_INVALID_ARG for a bad value.
 */
typedef Core_ErrorType (*Sovd_WriteDataType)(const char * app, const char * name, const Sovd_DataValue * value,
                                             void * context);

/**
 * @brief Lists faults: three bytes DTC and one status byte per record.
 * @param app Application name; NULL for the whole vehicle.
 * @param records Receives the records. Never NULL.
 * @param capacity Bytes available.
 * @param[out] length Bytes written. Never NULL.
 * @param context Context given in the port.
 * @return CORE_E_OK, CORE_E_NOT_SUPPORTED, CORE_E_RESOURCE_UNAVAILABLE when truncated.
 */
typedef Core_ErrorType (*Sovd_ListFaultsType)(const char * app, uint8_t * records, uint32_t capacity,
                                              uint32_t * length, void * context);

/**
 * @brief Clears faults.
 * @param app Application name; NULL for the whole vehicle.
 * @param context Context given in the port.
 * @return CORE_E_OK, CORE_E_NOT_SUPPORTED, CORE_E_STATE_VIOLATION.
 */
typedef Core_ErrorType (*Sovd_ClearFaultsType)(const char * app, void * context);

/**
 * @brief Reads the recent log lines of an application as JSON array text.
 * @param app Application name; NULL for the whole vehicle.
 * @param json Receives the array text, zero terminated. Never NULL.
 * @param capacity Bytes available including the terminator.
 * @param context Context given in the port.
 * @return CORE_E_OK, CORE_E_RESOURCE_UNAVAILABLE when truncated.
 */
typedef Core_ErrorType (*Sovd_ReadLogType)(const char * app, char * json, uint32_t capacity, void * context);

/**
 * @brief Gets or sets the configuration of an application as JSON object text.
 * @param app Application name. Never NULL.
 * @param write Nonzero to set, zero to get.
 * @param jsonBody Body of a write; NULL on a read.
 * @param json Receives the configuration on a read. May be NULL on a write.
 * @param capacity Bytes available including the terminator.
 * @param context Context given in the port.
 * @return CORE_E_OK, CORE_E_NOT_SUPPORTED, CORE_E_INVALID_ARG for a bad body.
 */
typedef Core_ErrorType (*Sovd_ConfigurationType)(const char * app, uint8_t write, const char * jsonBody, char * json,
                                                  uint32_t capacity, void * context);

/**
 * @brief Reports the update state of an application as JSON object text.
 * @param app Application name. Never NULL.
 * @param json Receives the state, zero terminated. Never NULL.
 * @param capacity Bytes available including the terminator.
 * @param context Context given in the port.
 * @return CORE_E_OK, CORE_E_NOT_SUPPORTED, CORE_E_RESOURCE_UNAVAILABLE when truncated.
 */
typedef Core_ErrorType (*Sovd_UpdateStatusType)(const char * app, char * json, uint32_t capacity, void * context);

/**
 * @brief Runs a UDS request on the application through Dm.
 * @param app Application name. Never NULL.
 * @param request UDS request bytes. Never NULL.
 * @param requestLength Bytes.
 * @param response Receives the UDS response. Never NULL.
 * @param capacity Bytes available.
 * @param[out] responseLength Bytes written. Never NULL.
 * @param context Context given in the port.
 * @return CORE_E_OK (a negative UDS answer is still CORE_E_OK), CORE_E_NOT_SUPPORTED, CORE_E_TIMEOUT.
 */
typedef Core_ErrorType (*Sovd_DiagnosticsType)(const char * app, const uint8_t * request, uint32_t requestLength,
                                               uint8_t * response, uint32_t capacity, uint32_t * responseLength,
                                               void * context);

/** Port of the service: everything that belongs to the project. */
typedef struct
{
    Sovd_ReadDataType readData; /* May be NULL: data reads answer 501. */
    Sovd_WriteDataType writeData; /* May be NULL: data writes answer 501. */
    Sovd_ListFaultsType listFaults; /* May be NULL: faults answer 501. */
    Sovd_ClearFaultsType clearFaults; /* May be NULL: clearing answers 501. */
    Sovd_ReadLogType readLog; /* May be NULL: logs answer 501. */
    Sovd_ConfigurationType configuration; /* May be NULL: configuration answers 501. */
    Sovd_UpdateStatusType updateStatus; /* May be NULL: updates answer 501. */
    Sovd_DiagnosticsType diagnostics; /* May be NULL: diagnostics answer 501. */
    void * context; /* Handed to every callback. */
} Sovd_PortType;

/** Statistics of the service. */
typedef struct
{
    uint32_t requests; /* Requests handled. */
    uint32_t errors; /* Requests answered with 4xx or 5xx. */
    uint32_t forbidden; /* Writes refused in read-only mode. */
} Sovd_StatsType;

/** The service: configuration, port, mode and counters. */
typedef struct
{
    Sovd_ConfigType config; /* Copy of the configuration. */
    Sovd_PortType port; /* Copy of the port. */
    Sovd_ModeType mode; /* Current access mode. */
    Sovd_StatsType stats; /* Counters. */
    uint8_t initialized; /* Nonzero after a successful init. */
} Sovd_Type;

#endif /* SOVD_TYPES_H */
