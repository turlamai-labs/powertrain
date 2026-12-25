/**
 * @file Dm_Types.h
 * @module Dm
 * @brief Types of the diagnostics on the SoC (UDS over DoIP).
 * @description
 *   Dm answers UDS requests that arrive over DoIP (or any other transport
 *   the project uses). Data identifiers and routines are served by the
 *   callbacks of the configuration or forwarded to the MCU through the
 *   client of the chassis Dcm. Sessions, security access, the S3 timeout
 *   and negative responses follow ISO 14229.
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */
#ifndef DM_TYPES_H
#define DM_TYPES_H

#include "Core_Error.h"
#include <stddef.h>
#include <stdint.h>

#include "Dm_Cfg.h"

/** Session of the server, ISO 14229 diagnostic session identifiers. */
typedef enum
{
    DM_SESSION_DEFAULT = 0x01,
    DM_SESSION_EXTENDED = 0x03,
    DM_SESSION_PROGRAMMING = 0x02
} Dm_SessionType;

/** Security state of the server. */
typedef enum
{
    DM_SECURITY_LOCKED = 0,
    DM_SECURITY_UNLOCKED = 1
} Dm_SecurityStateType;

/** Port of a data identifier or a routine: served here or on the MCU. */
typedef enum
{
    DM_TARGET_LOCAL = 0, /* Served by the callbacks. */
    DM_TARGET_CHASSIS = 1 /* Forwarded to the chassis Dcm through the port. */
} Dm_TargetType;

/** Sessions in which a service is allowed; bit per session. */
#define DM_SESSION_DEFAULT_BIT 0x01U
#define DM_SESSION_PROGRAMMING_BIT 0x02U
#define DM_SESSION_EXTENDED_BIT 0x04U
#define DM_SESSION_ALL 0x07U

/**
 * @brief Reads a data identifier.
 * @param did Identifier.
 * @param data Receives the value.
 * @param capacity Bytes available.
 * @param[out] length Bytes written.
 * @param context Context given in the configuration.
 * @return CORE_E_OK, CORE_E_NOT_SUPPORTED, CORE_E_NOT_FOUND.
 */
typedef Core_ErrorType (*Dm_ReadDidType)(uint16_t did, uint8_t * data, uint32_t capacity, uint32_t * length,
                                         void * context);

/**
 * @brief Writes a data identifier.
 * @param did Identifier.
 * @param data Value.
 * @param length Bytes.
 * @param context Context given in the configuration.
 * @return CORE_E_OK, CORE_E_NOT_SUPPORTED, CORE_E_INVALID_ARG for a bad value.
 */
typedef Core_ErrorType (*Dm_WriteDidType)(uint16_t did, const uint8_t * data, uint32_t length, void * context);

/** One data identifier. */
typedef struct
{
    uint16_t did;
    uint8_t target; /* One of Dm_TargetType. */
    uint8_t sessions; /* Session bits in which it is readable; zero for all. */
    uint8_t writeSessions; /* Session bits in which it is writable; zero for not writable. */
    uint8_t writeSecurity; /* Nonzero when writing needs security access. */
    Dm_ReadDidType read; /* Required for DM_TARGET_LOCAL. */
    Dm_WriteDidType write; /* Required for DM_TARGET_LOCAL with writeSessions. */
} Dm_DidConfigType;

/**
 * @brief Controls a routine.
 * @param routineId Identifier.
 * @param control 0x01 start, 0x02 stop, 0x03 ask for the result.
 * @param data Control record.
 * @param length Bytes of the control record.
 * @param result Receives the routine status (bit 0 finished, bit 1 result).
 * @param context Context given in the configuration.
 * @return CORE_E_OK, CORE_E_NOT_SUPPORTED, CORE_E_INVALID_ARG, CORE_E_STATE_VIOLATION.
 */
typedef Core_ErrorType (*Dm_RoutineType)(uint16_t routineId, uint8_t control, const uint8_t * data, uint32_t length,
                                         uint8_t * result, void * context);

/** One routine. */
typedef struct
{
    uint16_t routineId;
    uint8_t target; /* One of Dm_TargetType. */
    uint8_t sessions; /* Session bits in which it is allowed; zero for all. */
    uint8_t security; /* Nonzero when it needs security access. */
    Dm_RoutineType control; /* Required for DM_TARGET_LOCAL. */
} Dm_RoutineConfigType;

/**
 * @brief Produces a seed for a security level.
 * @param level Level requested (odd sub-function).
 * @param seed Receives the seed.
 * @param capacity Bytes available.
 * @param[out] length Bytes written.
 * @param context Context given in the configuration.
 * @return CORE_E_OK, CORE_E_NOT_SUPPORTED for an unknown level.
 */
typedef Core_ErrorType (*Dm_SeedType)(uint8_t level, uint8_t * seed, uint32_t capacity, uint32_t * length,
                                      void * context);

/**
 * @brief Checks a key for a security level.
 * @param level Level (even sub-function).
 * @param key Key sent by the tester.
 * @param length Bytes of the key.
 * @param context Context given in the configuration.
 * @return CORE_E_OK when the key is right, CORE_E_NOT_OK for a wrong key,
 *         CORE_E_NOT_SUPPORTED for an unknown level.
 */
typedef Core_ErrorType (*Dm_KeyType)(uint8_t level, const uint8_t * key, uint32_t length, void * context);

/**
 * @brief Reports the DTCs whose status matches a mask.
 * @param statusMask Mask of the status byte.
 * @param buffer Receives the records: three bytes DTC, one byte status.
 * @param capacity Bytes available.
 * @param[out] length Bytes written.
 * @param context Context given in the configuration.
 * @return CORE_E_OK or CORE_E_NOT_SUPPORTED.
 */
typedef Core_ErrorType (*Dm_ReadDtcsType)(uint8_t statusMask, uint8_t * buffer, uint32_t capacity, uint32_t * length,
                                           void * context);

/**
 * @brief Clears the DTCs of a group with a status mask.
 * @param group Three-byte group (0xFFFFFF for all).
 * @param statusMask Mask of the status byte.
 * @param context Context given in the configuration.
 * @return CORE_E_OK or CORE_E_NOT_SUPPORTED.
 */
typedef Core_ErrorType (*Dm_ClearDtcsType)(uint32_t group, uint8_t statusMask, void * context);

/**
 * @brief Forwards a request to the MCU through the chassis Dcm client.
 * @param request UDS request bytes (service identifier first).
 * @param requestLength Bytes.
 * @param response Receives the UDS response.
 * @param capacity Bytes available.
 * @param[out] responseLength Bytes written.
 * @param context Context given in the configuration.
 * @return CORE_E_OK, CORE_E_COMMUNICATION_ERROR when the MCU did not answer,
 *         CORE_E_NOT_SUPPORTED when no path to the MCU exists.
 */
typedef Core_ErrorType (*Dm_ForwardType)(const uint8_t * request, uint32_t requestLength, uint8_t * response,
                                         uint32_t capacity, uint32_t * responseLength, void * context);

/**
 * @brief Resets the SoC application (ECU reset 0x11).
 * @param resetType Sub-function.
 * @param context Context given in the configuration.
 * @return CORE_E_OK when the reset is scheduled, CORE_E_NOT_SUPPORTED.
 */
typedef Core_ErrorType (*Dm_ResetType)(uint8_t resetType, void * context);

/** Port of the server: everything that belongs to the project. */
typedef struct
{
    Dm_SeedType seed; /* Required. */
    Dm_KeyType key; /* Required. */
    Dm_ReadDtcsType readDtcs; /* May be NULL: 0x19 reports nothing. */
    Dm_ClearDtcsType clearDtcs; /* May be NULL: 0x14 is not supported. */
    Dm_ForwardType forward; /* Required for DM_TARGET_CHASSIS entries. */
    Dm_ResetType reset; /* May be NULL: 0x11 is not supported. */
    void * context; /* Handed to every callback. */
} Dm_PortType;

/** Configuration of the server. */
typedef struct
{
    const Dm_DidConfigType * dids; /* May be NULL. */
    uint32_t didCount; /* At most DM_DID_MAX. */
    const Dm_RoutineConfigType * routines; /* May be NULL. */
    uint32_t routineCount; /* At most DM_ROUTINE_MAX. */
    uint32_t s3TimeoutMs; /* Extended and programming sessions end after this time without a request. */
    uint8_t securityAttempts; /* Wrong keys before the server refuses (NRC 0x36); 0 for unlimited. */
    uint16_t sourceAddress; /* DoIP logical address of this SoC. */
    uint8_t protocolVersion; /* DoIP protocol version of the headers it accepts. */
} Dm_ConfigType;

/** Server instance; the project allocates it statically. */
typedef struct
{
    Dm_ConfigType config;
    Dm_PortType port;
    Dm_SessionType session;
    Dm_SecurityStateType security;
    uint8_t securityLevel; /* Level of the last seed. */
    uint8_t pendingSeed; /* Nonzero between the seed and the key. */
    uint8_t failedAttempts; /* Wrong keys since the last success. */
    uint8_t lockedOut; /* Nonzero after too many wrong keys until a power cycle. */
    uint64_t lastActivityMs; /* Time of the last request or MainFunction. */
    uint32_t requestCount; /* Requests served. */
    uint32_t nrcCount; /* Negative responses sent. */
} Dm_Type;

#endif /* DM_TYPES_H */
