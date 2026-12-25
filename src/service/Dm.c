/**
 * @file Dm.c
 * @module Dm
 * @brief Diagnostics on the SoC: UDS server over DoIP, forwarding to the MCU.
 * @description
 *   Every request refreshes the activity time and runs through the same
 *   steps: the service is identified, the session and the security access
 *   are checked, the data identifier or routine is served by its callback
 *   or forwarded to the MCU, and the response is built. A rejection builds
 *   the negative response 0x7F with the code of ISO 14229. The DoIP
 *   helper checks the header of a diagnostic message and wraps the answer.
 * @srs SRS_Dm_00001, SRS_Dm_00002, SRS_Dm_00003, SRS_Dm_00004
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */
#include <string.h>

#include "Dm.h"
#include "Osal.h"

/** Service identifiers. */
#define DM_SID_SESSION 0x10U
#define DM_SID_RESET 0x11U
#define DM_SID_CLEAR_DTCS 0x14U
#define DM_SID_READ_DTCS 0x19U
#define DM_SID_READ_DID 0x22U
#define DM_SID_SECURITY 0x27U
#define DM_SID_WRITE_DID 0x2EU
#define DM_SID_ROUTINE 0x31U
#define DM_SID_TESTER_PRESENT 0x3EU
#define DM_SID_NEGATIVE 0x7FU

/** Positive response identifiers (service plus 0x40). */
#define DM_PR_OFFSET 0x40U

/** P2 server timing in the session response: 50 ms and 5000 ms. */
#define DM_P2_SERVER 0x0032U
#define DM_P2_STAR 0x1388U

/**
 * @brief Reads the monotonic clock in milliseconds.
 * @param nowMs Receives the time. Must not be NULL.
 * @return CORE_E_OK or the error of Osal.
 */
static Core_ErrorType Dm_now(uint64_t * nowMs)
{
    return Osal_ClockGetMs(nowMs);
}

/**
 * @brief Returns the session bit of the current session.
 * @param dm Instance. Must not be NULL.
 * @return The bit.
 */
static uint8_t Dm_sessionBit(const Dm_Type * dm)
{
    uint8_t bit = DM_SESSION_DEFAULT_BIT;

    if (dm->session == DM_SESSION_PROGRAMMING)
    {
        bit = DM_SESSION_PROGRAMMING_BIT;
    }
    else if (dm->session == DM_SESSION_EXTENDED)
    {
        bit = DM_SESSION_EXTENDED_BIT;
    }

    return bit;
}

/**
 * @brief Builds a negative response.
 * @param sid Service of the request.
 * @param nrc Negative response code.
 * @param response Receives the response. Must not be NULL.
 * @param capacity Bytes available.
 * @param[out] length Bytes written.
 * @return CORE_E_OK or CORE_E_RESOURCE_UNAVAILABLE.
 */
static Core_ErrorType Dm_negative(uint8_t sid, uint8_t nrc, uint8_t * response, uint32_t capacity, uint32_t * length)
{
    Core_ErrorType result = CORE_E_OK;

    *length = 0U;

    if (capacity < 3U)
    {
        result = CORE_E_RESOURCE_UNAVAILABLE;
    }
    else
    {
        response[0] = DM_SID_NEGATIVE;
        response[1] = sid;
        response[2] = nrc;
        *length = 3U;
    }

    return result;
}

/**
 * @brief Returns the entry of a data identifier.
 * @param dm Instance. Must not be NULL.
 * @param did Identifier.
 * @return The entry or NULL.
 */
static const Dm_DidConfigType * Dm_findDid(const Dm_Type * dm, uint16_t did)
{
    const Dm_DidConfigType * entry = NULL;
    uint32_t index;

    for (index = 0U; index < dm->config.didCount; index++)
    {
        if (dm->config.dids[index].did == did)
        {
            entry = &dm->config.dids[index];
        }
    }

    return entry;
}

/**
 * @brief Returns the entry of a routine.
 * @param dm Instance. Must not be NULL.
 * @param routineId Identifier.
 * @return The entry or NULL.
 */
static const Dm_RoutineConfigType * Dm_findRoutine(const Dm_Type * dm, uint16_t routineId)
{
    const Dm_RoutineConfigType * entry = NULL;
    uint32_t index;

    for (index = 0U; index < dm->config.routineCount; index++)
    {
        if (dm->config.routines[index].routineId == routineId)
        {
            entry = &dm->config.routines[index];
        }
    }

    return entry;
}

/**
 * @brief Checks whether an entry is allowed in the current session.
 * @param dm Instance. Must not be NULL.
 * @param sessions Session bits of the entry; zero for all.
 * @return Nonzero when allowed.
 */
static uint8_t Dm_sessionAllowed(const Dm_Type * dm, uint8_t sessions)
{
    return ((sessions == 0U) || ((sessions & Dm_sessionBit(dm)) != 0U)) ? 1U : 0U;
}

/**
 * @brief Serves the diagnostic session control (0x10).
 * @param dm Instance. Must not be NULL.
 * @param request Request bytes. Must not be NULL.
 * @param requestLength Bytes.
 * @param response Receives the response. Must not be NULL.
 * @param capacity Bytes available.
 * @param[out] length Bytes written.
 * @return CORE_E_OK or CORE_E_RESOURCE_UNAVAILABLE.
 */
static Core_ErrorType Dm_session(Dm_Type * dm, const uint8_t * request, uint32_t requestLength, uint8_t * response,
                                 uint32_t capacity, uint32_t * length)
{
    Core_ErrorType result = CORE_E_OK;
    uint8_t nrc = 0U;
    Dm_SessionType session = DM_SESSION_DEFAULT;

    if (requestLength != 2U)
    {
        nrc = DM_NRC_INCORRECT_MESSAGE_LENGTH;
    }
    else if (request[1] == 0x01U)
    {
        session = DM_SESSION_DEFAULT;
    }
    else if (request[1] == 0x03U)
    {
        session = DM_SESSION_EXTENDED;
    }
    else if (request[1] == 0x02U)
    {
        /* The programming session needs security access first. */
        if (dm->security != DM_SECURITY_UNLOCKED)
        {
            nrc = DM_NRC_SECURITY_ACCESS_DENIED;
        }
        else
        {
            session = DM_SESSION_PROGRAMMING;
        }
    }
    else
    {
        nrc = DM_NRC_SUB_FUNCTION_NOT_SUPPORTED;
    }

    if (nrc != 0U)
    {
        result = Dm_negative(DM_SID_SESSION, nrc, response, capacity, length);
    }
    else if (capacity < 6U)
    {
        result = CORE_E_RESOURCE_UNAVAILABLE;
    }
    else
    {
        if (session == DM_SESSION_DEFAULT)
        {
            /* Returning to the default session locks the server. */
            dm->security = DM_SECURITY_LOCKED;
            dm->pendingSeed = 0U;
        }

        dm->session = session;
        response[0] = DM_SID_SESSION + DM_PR_OFFSET;
        response[1] = (uint8_t)session;
        response[2] = (uint8_t)(DM_P2_SERVER >> 8);
        response[3] = (uint8_t)DM_P2_SERVER;
        response[4] = (uint8_t)(DM_P2_STAR >> 8);
        response[5] = (uint8_t)DM_P2_STAR;
        *length = 6U;
    }

    return result;
}

/**
 * @brief Serves the ECU reset (0x11) through the port.
 * @param dm Instance. Must not be NULL.
 * @param request Request bytes. Must not be NULL.
 * @param requestLength Bytes.
 * @param response Receives the response. Must not be NULL.
 * @param capacity Bytes available.
 * @param[out] length Bytes written.
 * @return CORE_E_OK or CORE_E_RESOURCE_UNAVAILABLE.
 */
static Core_ErrorType Dm_reset(Dm_Type * dm, const uint8_t * request, uint32_t requestLength, uint8_t * response,
                               uint32_t capacity, uint32_t * length)
{
    Core_ErrorType result = CORE_E_OK;

    if ((dm->port.reset == NULL) || (requestLength != 2U) || (request[1] == 0U) || (request[1] > 0x03U))
    {
        result = Dm_negative(DM_SID_RESET, DM_NRC_SERVICE_NOT_SUPPORTED, response, capacity, length);
    }
    else
    {
        const Core_ErrorType reset = dm->port.reset(request[1], dm->port.context);

        if (reset == CORE_E_OK)
        {
            if (capacity < 2U)
            {
                result = CORE_E_RESOURCE_UNAVAILABLE;
            }
            else
            {
                response[0] = DM_SID_RESET + DM_PR_OFFSET;
                response[1] = request[1];
                *length = 2U;
            }
        }
        else
        {
            result = Dm_negative(DM_SID_RESET, DM_NRC_CONDITIONS_NOT_CORRECT, response, capacity, length);
        }
    }

    return result;
}

/**
 * @brief Serves the clear diagnostic information (0x14) through the port.
 * @param dm Instance. Must not be NULL.
 * @param request Request bytes. Must not be NULL.
 * @param requestLength Bytes.
 * @param response Receives the response. Must not be NULL.
 * @param capacity Bytes available.
 * @param[out] length Bytes written.
 * @return CORE_E_OK or CORE_E_RESOURCE_UNAVAILABLE.
 */
static Core_ErrorType Dm_clearDtcs(Dm_Type * dm, const uint8_t * request, uint32_t requestLength, uint8_t * response,
                                   uint32_t capacity, uint32_t * length)
{
    Core_ErrorType result = CORE_E_OK;

    if ((dm->port.clearDtcs == NULL) || (requestLength == 0U))
    {
        result = Dm_negative(DM_SID_CLEAR_DTCS, DM_NRC_SERVICE_NOT_SUPPORTED, response, capacity, length);
    }
    else if ((requestLength != 1U) && (requestLength != 4U))
    {
        result = Dm_negative(DM_SID_CLEAR_DTCS, DM_NRC_INCORRECT_MESSAGE_LENGTH, response, capacity, length);
    }
    else
    {
        uint32_t group = 0xFFFFFFUL;
        uint8_t mask = 0xFFU;

        if (requestLength == 4U)
        {
            group = ((uint32_t)request[1] << 16) | ((uint32_t)request[2] << 8) | request[3];
        }

        if (capacity < 1U)
        {
            result = CORE_E_RESOURCE_UNAVAILABLE;
        }
        else if (dm->port.clearDtcs(group, mask, dm->port.context) != CORE_E_OK)
        {
            result = Dm_negative(DM_SID_CLEAR_DTCS, DM_NRC_CONDITIONS_NOT_CORRECT, response, capacity, length);
        }
        else
        {
            response[0] = DM_SID_CLEAR_DTCS + DM_PR_OFFSET;
            *length = 1U;
        }
    }

    return result;
}

/**
 * @brief Serves the read DTC information (0x19, report by status mask) through the port.
 * @param dm Instance. Must not be NULL.
 * @param request Request bytes. Must not be NULL.
 * @param requestLength Bytes.
 * @param response Receives the response. Must not be NULL.
 * @param capacity Bytes available.
 * @param[out] length Bytes written.
 * @return CORE_E_OK or CORE_E_RESOURCE_UNAVAILABLE.
 */
static Core_ErrorType Dm_readDtcs(Dm_Type * dm, const uint8_t * request, uint32_t requestLength, uint8_t * response,
                                  uint32_t capacity, uint32_t * length)
{
    Core_ErrorType result = CORE_E_OK;

    if ((dm->port.readDtcs == NULL) || (requestLength != 3U))
    {
        result = Dm_negative(DM_SID_READ_DTCS, DM_NRC_SERVICE_NOT_SUPPORTED, response, capacity, length);
    }
    else if (request[1] != 0x02U)
    {
        result = Dm_negative(DM_SID_READ_DTCS, DM_NRC_SUB_FUNCTION_NOT_SUPPORTED, response, capacity, length);
    }
    else if (capacity < 3U)
    {
        result = CORE_E_RESOURCE_UNAVAILABLE;
    }
    else
    {
        uint32_t count = 0U;
        const Core_ErrorType read = dm->port.readDtcs(request[2], &response[3], capacity - 3U, &count, dm->port.context);

        if (read != CORE_E_OK)
        {
            result = Dm_negative(DM_SID_READ_DTCS, DM_NRC_CONDITIONS_NOT_CORRECT, response, capacity, length);
        }
        else
        {
            response[0] = DM_SID_READ_DTCS + DM_PR_OFFSET;
            response[1] = 0x02U;
            response[2] = 0xFFU; /* Availability mask: every status bit is reported. */
            *length = 3U + count;
        }
    }

    return result;
}

/**
 * @brief Serves the security access (0x27) through the port.
 * @param dm Instance. Must not be NULL.
 * @param request Request bytes. Must not be NULL.
 * @param requestLength Bytes.
 * @param response Receives the response. Must not be NULL.
 * @param capacity Bytes available.
 * @param[out] length Bytes written.
 * @return CORE_E_OK or CORE_E_RESOURCE_UNAVAILABLE.
 */
static Core_ErrorType Dm_security(Dm_Type * dm, const uint8_t * request, uint32_t requestLength, uint8_t * response,
                                 uint32_t capacity, uint32_t * length)
{
    Core_ErrorType result = CORE_E_OK;
    uint8_t nrc = 0U;

    if (requestLength < 2U)
    {
        nrc = DM_NRC_INCORRECT_MESSAGE_LENGTH;
    }
    else if (dm->lockedOut != 0U)
    {
        nrc = DM_NRC_EXCEED_NUMBER_OF_ATTEMPTS;
    }
    else if ((request[1] & 0x01U) != 0U)
    {
        /* Seed request. */
        if (requestLength != 2U)
        {
            nrc = DM_NRC_INCORRECT_MESSAGE_LENGTH;
        }
        else if (dm->security == DM_SECURITY_UNLOCKED)
        {
            /* Already unlocked: the zero seed tells the tester. */
            if (capacity < 4U)
            {
                result = CORE_E_RESOURCE_UNAVAILABLE;
            }
            else
            {
                response[0] = DM_SID_SECURITY + DM_PR_OFFSET;
                response[1] = request[1];
                response[2] = 0U;
                response[3] = 0U;
                *length = 4U;
            }
        }
        else
        {
            uint32_t seedLength = 0U;
            Core_ErrorType seed = CORE_E_RESOURCE_UNAVAILABLE;

            if (capacity >= 4U)
            {
                seed = dm->port.seed(request[1], &response[2], capacity - 2U, &seedLength, dm->port.context);
            }

            if (seed == CORE_E_RESOURCE_UNAVAILABLE)
            {
                result = CORE_E_RESOURCE_UNAVAILABLE;
            }
            else if (seed == CORE_E_NOT_SUPPORTED)
            {
                nrc = DM_NRC_SUB_FUNCTION_NOT_SUPPORTED;
            }
            else if (seed != CORE_E_OK)
            {
                nrc = DM_NRC_CONDITIONS_NOT_CORRECT;
            }
            else
            {
                response[0] = DM_SID_SECURITY + DM_PR_OFFSET;
                response[1] = request[1];
                *length = 2U + seedLength;
                dm->securityLevel = request[1];
                dm->pendingSeed = 1U;
            }
        }
    }
    else
    {
        /* Key. */
        if (dm->pendingSeed == 0U)
        {
            nrc = DM_NRC_REQUEST_SEQUENCE_ERROR;
        }
        else if (request[1] != (uint8_t)(dm->securityLevel + 1U))
        {
            nrc = DM_NRC_REQUEST_SEQUENCE_ERROR;
        }
        else if (dm->port.key(request[1], &request[2], requestLength - 2U, dm->port.context) == CORE_E_OK)
        {
            if (capacity < 2U)
            {
                result = CORE_E_RESOURCE_UNAVAILABLE;
            }
            else
            {
                response[0] = DM_SID_SECURITY + DM_PR_OFFSET;
                response[1] = request[1];
                *length = 2U;
                dm->security = DM_SECURITY_UNLOCKED;
                dm->pendingSeed = 0U;
                dm->failedAttempts = 0U;
            }
        }
        else
        {
            dm->pendingSeed = 0U;
            dm->failedAttempts++;

            if ((dm->config.securityAttempts != 0U) && (dm->failedAttempts >= dm->config.securityAttempts))
            {
                dm->lockedOut = 1U;
                nrc = DM_NRC_EXCEED_NUMBER_OF_ATTEMPTS;
            }
            else
            {
                nrc = DM_NRC_INVALID_KEY;
            }
        }
    }

    if (nrc != 0U)
    {
        result = Dm_negative(DM_SID_SECURITY, nrc, response, capacity, length);
    }

    return result;
}

/**
 * @brief Serves the read data by identifier (0x22).
 * @param dm Instance. Must not be NULL.
 * @param request Request bytes. Must not be NULL.
 * @param requestLength Bytes.
 * @param response Receives the response. Must not be NULL.
 * @param capacity Bytes available.
 * @param[out] length Bytes written.
 * @return CORE_E_OK or CORE_E_RESOURCE_UNAVAILABLE.
 */
static Core_ErrorType Dm_readDid(Dm_Type * dm, const uint8_t * request, uint32_t requestLength, uint8_t * response,
                                 uint32_t capacity, uint32_t * length)
{
    Core_ErrorType result = CORE_E_OK;
    uint8_t nrc = 0U;
    uint32_t written = 1U;
    uint32_t position = 1U;

    if ((requestLength < 3U) || ((requestLength % 2U) != 1U))
    {
        nrc = DM_NRC_INCORRECT_MESSAGE_LENGTH;
    }

    while ((nrc == 0U) && ((position + 1U) < requestLength))
    {
        const uint16_t did = (uint16_t)(((uint16_t)request[position] << 8) | request[position + 1U]);
        const Dm_DidConfigType * entry = Dm_findDid(dm, did);

        position += 2U;

        if (entry == NULL)
        {
            nrc = DM_NRC_REQUEST_OUT_OF_RANGE;
        }
        else if (Dm_sessionAllowed(dm, entry->sessions) == 0U)
        {
            nrc = DM_NRC_SERVICE_NOT_SUPPORTED_IN_ACTIVE_SESSION;
        }
        else if (entry->target == (uint8_t)DM_TARGET_CHASSIS)
        {
            /* Forward the single request to the Dcm of the MCU. */
            uint8_t forward[4U];
            uint32_t forwardLength = 0U;

            forward[0] = DM_SID_READ_DID;
            forward[1] = request[position - 2U];
            forward[2] = request[position - 1U];

            if ((dm->port.forward == NULL)
                || (dm->port.forward(forward, 3U, &response[written], capacity - written, &forwardLength,
                                     dm->port.context) != CORE_E_OK))
            {
                nrc = DM_NRC_CONDITIONS_NOT_CORRECT;
            }
            else if (forwardLength < 3U)
            {
                nrc = DM_NRC_REQUEST_OUT_OF_RANGE;
            }
            else
            {
                /* The answer of the MCU starts with its own service identifier; keep DID and data. */
                (void)memmove(&response[written], &response[written + 1U], forwardLength - 1U);
                written += forwardLength - 1U;
            }
        }
        else
        {
            uint32_t dataLength = 0U;

            if (capacity < (written + 2U))
            {
                result = CORE_E_RESOURCE_UNAVAILABLE;
                break;
            }

            if ((entry->read == NULL) || (entry->read(did, &response[written + 2U], capacity - written - 2U,
                                                      &dataLength, dm->port.context) != CORE_E_OK))
            {
                nrc = DM_NRC_REQUEST_OUT_OF_RANGE;
            }
            else
            {
                response[written] = request[position - 2U];
                response[written + 1U] = request[position - 1U];
                written += 2U + dataLength;
            }
        }
    }

    if (nrc != 0U)
    {
        result = Dm_negative(DM_SID_READ_DID, nrc, response, capacity, length);
    }
    else if (written == 1U)
    {
        result = CORE_E_RESOURCE_UNAVAILABLE;
    }
    else
    {
        response[0] = DM_SID_READ_DID + DM_PR_OFFSET;
        *length = written;
    }

    return result;
}

/**
 * @brief Serves the write data by identifier (0x2E).
 * @param dm Instance. Must not be NULL.
 * @param request Request bytes. Must not be NULL.
 * @param requestLength Bytes.
 * @param response Receives the response. Must not be NULL.
 * @param capacity Bytes available.
 * @param[out] length Bytes written.
 * @return CORE_E_OK or CORE_E_RESOURCE_UNAVAILABLE.
 */
static Core_ErrorType Dm_writeDid(Dm_Type * dm, const uint8_t * request, uint32_t requestLength, uint8_t * response,
                                  uint32_t capacity, uint32_t * length)
{
    Core_ErrorType result = CORE_E_OK;
    uint8_t nrc = 0U;
    const Dm_DidConfigType * entry = NULL;
    uint16_t did = 0U;

    if (requestLength < 4U)
    {
        nrc = DM_NRC_INCORRECT_MESSAGE_LENGTH;
    }
    else
    {
        did = (uint16_t)(((uint16_t)request[1] << 8) | request[2]);
        entry = Dm_findDid(dm, did);

        if (entry == NULL)
        {
            nrc = DM_NRC_REQUEST_OUT_OF_RANGE;
        }
        else if (entry->writeSessions == 0U)
        {
            nrc = DM_NRC_REQUEST_OUT_OF_RANGE;
        }
        else if (Dm_sessionAllowed(dm, entry->writeSessions) == 0U)
        {
            nrc = DM_NRC_SERVICE_NOT_SUPPORTED_IN_ACTIVE_SESSION;
        }
        else if ((entry->writeSecurity != 0U) && (dm->security != DM_SECURITY_UNLOCKED))
        {
            nrc = DM_NRC_SECURITY_ACCESS_DENIED;
        }
    }

    if ((nrc == 0U) && (entry != NULL) && (entry->target == (uint8_t)DM_TARGET_CHASSIS))
    {
        uint32_t forwardLength = 0U;

        if ((dm->port.forward == NULL)
            || (dm->port.forward(request, requestLength, response, capacity, &forwardLength, dm->port.context)
                != CORE_E_OK))
        {
            nrc = DM_NRC_CONDITIONS_NOT_CORRECT;
        }
        else
        {
            *length = forwardLength;
        }
    }
    else if ((nrc == 0U) && (entry != NULL))
    {
        const Core_ErrorType written = entry->write(did, &request[3U], requestLength - 3U, dm->port.context);

        if (written == CORE_E_OK)
        {
            if (capacity < 3U)
            {
                result = CORE_E_RESOURCE_UNAVAILABLE;
            }
            else
            {
                response[0] = DM_SID_WRITE_DID + DM_PR_OFFSET;
                response[1] = request[1];
                response[2] = request[2];
                *length = 3U;
            }
        }
        else if (written == CORE_E_STATE_VIOLATION)
        {
            nrc = DM_NRC_CONDITIONS_NOT_CORRECT;
        }
        else
        {
            nrc = DM_NRC_REQUEST_OUT_OF_RANGE;
        }
    }

    if (nrc != 0U)
    {
        result = Dm_negative(DM_SID_WRITE_DID, nrc, response, capacity, length);
    }

    return result;
}

/**
 * @brief Serves the routine control (0x31).
 * @param dm Instance. Must not be NULL.
 * @param request Request bytes. Must not be NULL.
 * @param requestLength Bytes.
 * @param response Receives the response. Must not be NULL.
 * @param capacity Bytes available.
 * @param[out] length Bytes written.
 * @return CORE_E_OK or CORE_E_RESOURCE_UNAVAILABLE.
 */
static Core_ErrorType Dm_routine(Dm_Type * dm, const uint8_t * request, uint32_t requestLength, uint8_t * response,
                                 uint32_t capacity, uint32_t * length)
{
    Core_ErrorType result = CORE_E_OK;
    uint8_t nrc = 0U;
    const Dm_RoutineConfigType * entry = NULL;
    uint16_t routineId = 0U;

    if (requestLength < 4U)
    {
        nrc = DM_NRC_INCORRECT_MESSAGE_LENGTH;
    }
    else if ((request[1] == 0U) || (request[1] > 0x03U))
    {
        nrc = DM_NRC_SUB_FUNCTION_NOT_SUPPORTED;
    }
    else
    {
        routineId = (uint16_t)(((uint16_t)request[2] << 8) | request[3U]);
        entry = Dm_findRoutine(dm, routineId);

        if (entry == NULL)
        {
            nrc = DM_NRC_REQUEST_OUT_OF_RANGE;
        }
        else if (Dm_sessionAllowed(dm, entry->sessions) == 0U)
        {
            nrc = DM_NRC_SERVICE_NOT_SUPPORTED_IN_ACTIVE_SESSION;
        }
        else if ((entry->security != 0U) && (dm->security != DM_SECURITY_UNLOCKED))
        {
            nrc = DM_NRC_SECURITY_ACCESS_DENIED;
        }
    }

    if ((nrc == 0U) && (entry != NULL) && (entry->target == (uint8_t)DM_TARGET_CHASSIS))
    {
        uint32_t forwardLength = 0U;

        if ((dm->port.forward == NULL)
            || (dm->port.forward(request, requestLength, response, capacity, &forwardLength, dm->port.context)
                != CORE_E_OK))
        {
            nrc = DM_NRC_CONDITIONS_NOT_CORRECT;
        }
        else
        {
            *length = forwardLength;
        }
    }
    else if ((nrc == 0U) && (entry != NULL))
    {
        uint8_t routineStatus = 0U;
        const Core_ErrorType controlled =
            entry->control(routineId, request[1], &request[4U], requestLength - 4U, &routineStatus, dm->port.context);

        if (controlled == CORE_E_OK)
        {
            if (capacity < 4U)
            {
                result = CORE_E_RESOURCE_UNAVAILABLE;
            }
            else
            {
                response[0] = DM_SID_ROUTINE + DM_PR_OFFSET;
                response[1] = request[1];
                response[2] = request[2];
                response[3] = request[3];
                *length = 4U;

                if (request[1] == 0x03U)
                {
                    response[4] = routineStatus;
                    *length = 5U;
                }
            }
        }
        else if (controlled == CORE_E_STATE_VIOLATION)
        {
            nrc = DM_NRC_CONDITIONS_NOT_CORRECT;
        }
        else if (controlled == CORE_E_NOT_SUPPORTED)
        {
            nrc = DM_NRC_SUB_FUNCTION_NOT_SUPPORTED;
        }
        else
        {
            nrc = DM_NRC_REQUEST_OUT_OF_RANGE;
        }
    }

    if (nrc != 0U)
    {
        result = Dm_negative(DM_SID_ROUTINE, nrc, response, capacity, length);
    }

    return result;
}

Core_ErrorType Dm_Init(Dm_Type * dm, const Dm_ConfigType * config, const Dm_PortType * port)
{
    Core_ErrorType result = CORE_E_OK;

    if ((dm == NULL) || (config == NULL) || (port == NULL))
    {
        result = CORE_E_INVALID_ARG;
    }
    else if ((port->seed == NULL) || (port->key == NULL))
    {
        result = CORE_E_INVALID_ARG;
    }
    else if ((config->didCount > DM_DID_MAX) || (config->routineCount > DM_ROUTINE_MAX)
             || ((config->didCount > 0U) && (config->dids == NULL))
             || ((config->routineCount > 0U) && (config->routines == NULL)))
    {
        result = CORE_E_OUT_OF_RANGE;
    }
    else
    {
        uint64_t nowMs = 0U;
        uint32_t index;
        uint32_t other;

        (void)memset(dm, 0, sizeof(*dm));
        dm->config = *config;
        dm->port = *port;
        dm->session = DM_SESSION_DEFAULT;

        for (index = 0U; (result == CORE_E_OK) && (index < config->didCount); index++)
        {
            if ((config->dids[index].target == (uint8_t)DM_TARGET_CHASSIS) && (port->forward == NULL))
            {
                result = CORE_E_INVALID_ARG;
            }

            for (other = 0U; other < index; other++)
            {
                if (config->dids[other].did == config->dids[index].did)
                {
                    result = CORE_E_RESOURCE_UNAVAILABLE;
                }
            }
        }

        for (index = 0U; (result == CORE_E_OK) && (index < config->routineCount); index++)
        {
            if ((config->routines[index].target == (uint8_t)DM_TARGET_CHASSIS) && (port->forward == NULL))
            {
                result = CORE_E_INVALID_ARG;
            }

            for (other = 0U; other < index; other++)
            {
                if (config->routines[other].routineId == config->routines[index].routineId)
                {
                    result = CORE_E_RESOURCE_UNAVAILABLE;
                }
            }
        }

        if (result == CORE_E_OK)
        {
            result = Dm_now(&nowMs);
            dm->lastActivityMs = nowMs;
        }
    }

    return result;
}

Core_ErrorType Dm_HandleRequest(Dm_Type * dm, const uint8_t * request, uint32_t requestLength, uint8_t * response,
                                 uint32_t capacity, uint32_t * responseLength)
{
    Core_ErrorType result = CORE_E_OK;

    if ((dm == NULL) || (request == NULL) || (response == NULL) || (responseLength == NULL) || (requestLength == 0U))
    {
        result = CORE_E_INVALID_ARG;
    }
    else
    {
        uint64_t nowMs = 0U;
        result = Dm_now(&nowMs);

        if (result == CORE_E_OK)
        {
            const uint8_t sid = request[0];
            uint32_t length = 0U;

            dm->lastActivityMs = nowMs;
            *responseLength = 0U;

            if (sid == DM_SID_TESTER_PRESENT)
            {
                /* Zero sub-function with suppression: nothing to answer. */
                if ((requestLength != 2U) || (request[1] > 0x80U))
                {
                    result = Dm_negative(sid, DM_NRC_SUB_FUNCTION_NOT_SUPPORTED, response, capacity, &length);
                }
                else if (request[1] == 0x80U)
                {
                    length = 0U;
                }
                else if (capacity < 2U)
                {
                    result = CORE_E_RESOURCE_UNAVAILABLE;
                }
                else
                {
                    response[0] = DM_SID_TESTER_PRESENT + DM_PR_OFFSET;
                    response[1] = 0U;
                    length = 2U;
                }
            }
            else if (sid == DM_SID_SESSION)
            {
                result = Dm_session(dm, request, requestLength, response, capacity, &length);
            }
            else if (sid == DM_SID_RESET)
            {
                result = Dm_reset(dm, request, requestLength, response, capacity, &length);
            }
            else if (sid == DM_SID_CLEAR_DTCS)
            {
                result = Dm_clearDtcs(dm, request, requestLength, response, capacity, &length);
            }
            else if (sid == DM_SID_READ_DTCS)
            {
                result = Dm_readDtcs(dm, request, requestLength, response, capacity, &length);
            }
            else if (sid == DM_SID_SECURITY)
            {
                result = Dm_security(dm, request, requestLength, response, capacity, &length);
            }
            else if (sid == DM_SID_READ_DID)
            {
                result = Dm_readDid(dm, request, requestLength, response, capacity, &length);
            }
            else if (sid == DM_SID_WRITE_DID)
            {
                result = Dm_writeDid(dm, request, requestLength, response, capacity, &length);
            }
            else if (sid == DM_SID_ROUTINE)
            {
                result = Dm_routine(dm, request, requestLength, response, capacity, &length);
            }
            else
            {
                result = Dm_negative(sid, DM_NRC_SERVICE_NOT_SUPPORTED, response, capacity, &length);
            }

            if (result == CORE_E_OK)
            {
                *responseLength = length;
                dm->requestCount++;

                if ((length >= 3U) && (response[0] == DM_SID_NEGATIVE))
                {
                    dm->nrcCount++;
                }
            }
        }
    }

    return result;
}

Core_ErrorType Dm_DoipReceive(Dm_Type * dm, const uint8_t * pdu, uint32_t pduLength, uint8_t * response,
                              uint32_t capacity, uint32_t * responseLength)
{
    Core_ErrorType result = CORE_E_OK;

    if ((dm == NULL) || (pdu == NULL) || (response == NULL) || (responseLength == NULL))
    {
        result = CORE_E_INVALID_ARG;
    }
    else if (pduLength < (DM_DOIP_HEADER + 4U))
    {
        result = CORE_E_INVALID_ARG;
    }
    else
    {
        const uint16_t payloadType = (uint16_t)(((uint16_t)pdu[2] << 8) | pdu[3]);
        const uint32_t payloadLength = ((uint32_t)pdu[4] << 24) | ((uint32_t)pdu[5] << 16) | ((uint32_t)pdu[6] << 8)
                                       | pdu[7];
        const uint16_t source = (uint16_t)(((uint16_t)pdu[8] << 8) | pdu[9]);
        const uint16_t target = (uint16_t)(((uint16_t)pdu[10] << 8) | pdu[11]);

        if (pdu[0] != dm->config.protocolVersion)
        {
            result = CORE_E_NOT_ALLOWED;
        }
        else if (payloadType != (uint16_t)DM_DOIP_DIAGNOSTIC_MESSAGE)
        {
            result = CORE_E_NOT_SUPPORTED;
        }
        else if ((payloadLength != (pduLength - DM_DOIP_HEADER)) || (payloadLength < 4U))
        {
            result = CORE_E_INVALID_ARG;
        }
        else if (target != dm->config.sourceAddress)
        {
            result = CORE_E_NOT_ALLOWED;
        }
        else if (capacity < (DM_DOIP_HEADER + 4U))
        {
            result = CORE_E_RESOURCE_UNAVAILABLE;
        }
        else
        {
            uint32_t udsLength = 0U;
            result = Dm_HandleRequest(dm, &pdu[DM_DOIP_HEADER + 4U], payloadLength - 4U, &response[DM_DOIP_HEADER + 4U],
                                      capacity - DM_DOIP_HEADER - 4U, &udsLength);

            if (udsLength == 0U)
            {
                *responseLength = 0U;
            }
            else
            {
                response[0] = dm->config.protocolVersion;
                response[1] = (uint8_t)(0xFFU - dm->config.protocolVersion);
                response[2] = (uint8_t)(DM_DOIP_DIAGNOSTIC_ACK >> 8);
                response[3] = (uint8_t)DM_DOIP_DIAGNOSTIC_ACK;
                response[4] = (uint8_t)((udsLength + 4U) >> 24);
                response[5] = (uint8_t)((udsLength + 4U) >> 16);
                response[6] = (uint8_t)((udsLength + 4U) >> 8);
                response[7] = (uint8_t)(udsLength + 4U);
                response[8] = (uint8_t)(dm->config.sourceAddress >> 8);
                response[9] = (uint8_t)dm->config.sourceAddress;
                response[10] = (uint8_t)(source >> 8);
                response[11] = (uint8_t)source;
                *responseLength = DM_DOIP_HEADER + 4U + udsLength;
            }
        }
    }

    return result;
}

Core_ErrorType Dm_MainFunction(Dm_Type * dm)
{
    Core_ErrorType result = CORE_E_OK;

    if (dm == NULL)
    {
        result = CORE_E_INVALID_ARG;
    }
    else if (dm->session != DM_SESSION_DEFAULT)
    {
        uint64_t nowMs = 0U;
        result = Dm_now(&nowMs);

        if ((result == CORE_E_OK) && ((nowMs - dm->lastActivityMs) > dm->config.s3TimeoutMs))
        {
            dm->session = DM_SESSION_DEFAULT;
            dm->security = DM_SECURITY_LOCKED;
            dm->pendingSeed = 0U;
        }
    }

    return result;
}

Core_ErrorType Dm_GetStatus(const Dm_Type * dm, Dm_SessionType * session, Dm_SecurityStateType * security,
                            uint32_t * requests, uint32_t * nrcs)
{
    Core_ErrorType result = CORE_E_OK;

    if (dm == NULL)
    {
        result = CORE_E_INVALID_ARG;
    }
    else
    {
        if (session != NULL)
        {
            *session = dm->session;
        }

        if (security != NULL)
        {
            *security = dm->security;
        }

        if (requests != NULL)
        {
            *requests = dm->requestCount;
        }

        if (nrcs != NULL)
        {
            *nrcs = dm->nrcCount;
        }
    }

    return result;
}
