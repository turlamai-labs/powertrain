/**
 * @file E2E.c
 * @module E2E
 * @brief End-to-end protection of safety-related data (AUTOSAR E2E profiles 1, 2, 4 and 5).
 * @description
 *   Every profile computes its CRC over the identifier and the data with
 *   the AUTOSAR parameters of the Crc module, then evaluates the counter
 *   against the state: a step of zero repeats the last message, a step
 *   within the configured maximum is fresh (profile 1 reports lost
 *   messages in between), a step beyond it is a synchronization error
 *   unless the maximum spans the whole counter range.
 * @srs SRS_E2E_00001, SRS_E2E_00002, SRS_E2E_00003, SRS_E2E_00004, SRS_E2E_00005
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */
#include "Crc.h"
#include "E2E.h"

/** Length of the profile 4 header in bytes. */
#define E2E_P04_HEADER 8U

/** Largest counter of profile 1 plus one. */
#define E2E_P01_COUNTER_MOD 15U

/** Largest counter of profile 2 plus one. */
#define E2E_P02_COUNTER_MOD 16U

/**
 * @brief Returns the counter step between two values of a counter range.
 * @param received Counter of the message.
 * @param last Counter of the state.
 * @param range Number of counter values.
 * @return The step, 0..range-1.
 */
static uint32_t E2E_step(uint32_t received, uint32_t last, uint32_t range)
{
    return (received + range - last) % range;
}

/**
 * @brief Evaluates a counter step for profiles without the lost-message status.
 * @param state Counter of the state; follows the message when it is fresh.
 * @param received Counter of the message.
 * @param step Counter step.
 * @param maxDelta Largest accepted step.
 * @param range Number of counter values.
 * @param[out] status Result.
 */
static void E2E_evaluate(uint8_t * state, uint8_t received, uint32_t step, uint32_t maxDelta, uint32_t range,
                        E2E_CheckStatusType * status)
{
    if (step == 0U)
    {
        *status = E2E_E_REPEATED;
    }
    else if (step > maxDelta)
    {
        /* A maximum that spans the whole range never loses synchronization. */
        *status = (maxDelta >= (range - 1U)) ? E2E_E_OK : E2E_E_SYNCERR;
    }
    else
    {
        *status = E2E_E_OK;
    }

    if (*status == E2E_E_OK)
    {
        *state = received;
    }
}

/**
 * @brief Evaluates a counter step for profile 1.
 * @param state Counter state. Must not be NULL.
 * @param received Counter of the message.
 * @param maxDelta Largest accepted step.
 * @param[out] status Result.
 */
static void E2E_evaluateP01(E2E_P01StateType * state, uint8_t received, uint8_t maxDelta, E2E_CheckStatusType * status)
{
    const uint32_t step = E2E_step(received, state->counter, E2E_P01_COUNTER_MOD);

    if (step == 0U)
    {
        *status = E2E_E_REPEATED;
    }
    else if (step > (uint32_t)maxDelta)
    {
        *status = ((uint32_t)maxDelta >= (E2E_P01_COUNTER_MOD - 1U)) ? E2E_E_OK : E2E_E_SYNCERR;
    }
    else
    {
        *status = (step == 1U) ? E2E_E_OK : E2E_E_OKSOMELOST;
    }

    if ((*status == E2E_E_OK) || (*status == E2E_E_OKSOMELOST))
    {
        state->counter = received;
    }
}

/**
 * @brief Computes the CRC-8 of profile 1 over the identifier and the data.
 * @param config Configuration. Must not be NULL.
 * @param data Serialized message with the counter already in place. Must not be NULL.
 * @param counter Counter of the message.
 * @return The CRC.
 */
static uint8_t E2E_crcP01(const E2E_P01ConfigType * config, const uint8_t * data, uint8_t counter)
{
    uint8_t idBytes[2];
    uint32_t idCount = 0U;
    uint8_t crc;
    uint16_t index;

    if (config->dataIdMode == (uint8_t)E2E_P01_DATAID_BOTH)
    {
        idBytes[0] = (uint8_t)(config->dataId & 0xFFU);
        idBytes[1] = (uint8_t)(config->dataId >> 8);
        idCount = 2U;
    }
    else if (config->dataIdMode == (uint8_t)E2E_P01_DATAID_LOW)
    {
        idBytes[0] = (uint8_t)(config->dataId & 0xFFU);
        idCount = 1U;
    }
    else if (config->dataIdMode == (uint8_t)E2E_P01_DATAID_ALT)
    {
        /* Even counter: low byte; odd counter: high byte. */
        idBytes[0] = ((counter & 1U) == 0U) ? (uint8_t)(config->dataId & 0xFFU) : (uint8_t)(config->dataId >> 8);
        idCount = 1U;
    }
    else
    {
        /* NIBBLE: the low byte starts the CRC; the high nibble travels in the data. */
        idBytes[0] = (uint8_t)(config->dataId & 0xFFU);
        idCount = 1U;
    }

    /* Profile 1 uses the SAE J1850 register without final XOR: the XOR of the
     * Crc routine is added back after the last byte. */
    crc = Crc_CalculateCRC8(idBytes, idCount, 0xFFU, 1U);

    for (index = 0U; index < config->dataLength; index++)
    {
        if (index != config->crcOffset)
        {
            crc = Crc_CalculateCRC8(&data[index], 1U, crc, 0U);
        }
    }

    return (uint8_t)(crc ^ 0xFFU);
}

/**
 * @brief Checks the configuration of profile 1.
 * @param config Configuration. Must not be NULL.
 * @return CORE_E_OK or the error of the check.
 */
static Core_ErrorType E2E_checkP01(const E2E_P01ConfigType * config)
{
    Core_ErrorType result = CORE_E_OK;

    if ((config->dataIdMode > (uint8_t)E2E_P01_DATAID_NIBBLE) || (config->maxDeltaCounter > 14U)
        || (config->dataLength == 0U))
    {
        result = CORE_E_INVALID_ARG;
    }
    else if ((config->crcOffset >= config->dataLength) || (config->counterOffset >= config->dataLength)
             || (config->crcOffset == config->counterOffset))
    {
        result = CORE_E_OUT_OF_RANGE;
    }

    return result;
}

Core_ErrorType E2E_P01Protect(E2E_P01StateType * state, const E2E_P01ConfigType * config, uint8_t * data)
{
    Core_ErrorType result;

    if ((state == NULL) || (config == NULL) || (data == NULL))
    {
        result = CORE_E_INVALID_ARG;
    }
    else
    {
        result = E2E_checkP01(config);

        if (result == CORE_E_OK)
        {
            const uint8_t counter = state->counter;

            if (config->dataIdMode == (uint8_t)E2E_P01_DATAID_NIBBLE)
            {
                /* The low nibble of the high byte is transmitted in the high nibble. */
                data[config->counterOffset] =
                    (uint8_t)(counter | (uint8_t)(((config->dataId >> 8) & 0x0FU) << 4));
            }
            else
            {
                data[config->counterOffset] = (uint8_t)((data[config->counterOffset] & 0xF0U) | counter);
            }

            data[config->crcOffset] = E2E_crcP01(config, data, counter);
            state->counter = (uint8_t)((counter + 1U) % E2E_P01_COUNTER_MOD);
        }
    }

    return result;
}

Core_ErrorType E2E_P01Check(E2E_P01StateType * state, const E2E_P01ConfigType * config, const uint8_t * data,
                            E2E_CheckStatusType * status)
{
    Core_ErrorType result;

    if ((state == NULL) || (config == NULL) || (data == NULL) || (status == NULL))
    {
        result = CORE_E_INVALID_ARG;
    }
    else
    {
        result = E2E_checkP01(config);

        if (result == CORE_E_OK)
        {
            const uint8_t counter = (uint8_t)(data[config->counterOffset] & 0x0FU);

            if (data[config->crcOffset] == E2E_crcP01(config, data, counter))
            {
                E2E_evaluateP01(state, counter, config->maxDeltaCounter, status);
            }
            else
            {
                *status = E2E_E_WRONGCRC;
            }
        }
    }

    return result;
}

/**
 * @brief Computes the CRC-8 of profile 2 over the selected identifier and the data.
 * @param config Configuration. Must not be NULL.
 * @param data Serialized message. Must not be NULL.
 * @param counter Counter of the message.
 * @return The CRC.
 */
static uint8_t E2E_crcP02(const E2E_P02ConfigType * config, const uint8_t * data, uint8_t counter)
{
    uint8_t crc = Crc_CalculateCRC8H2F(&config->dataIdList[counter], 1U, 0xFFU, 1U);
    uint16_t index;

    for (index = 0U; index < config->dataLength; index++)
    {
        if (index != config->crcOffset)
        {
            crc = Crc_CalculateCRC8H2F(&data[index], 1U, crc, 0U);
        }
    }

    return crc;
}

/**
 * @brief Checks the configuration of profile 2.
 * @param config Configuration. Must not be NULL.
 * @return CORE_E_OK or the error of the check.
 */
static Core_ErrorType E2E_checkP02(const E2E_P02ConfigType * config)
{
    Core_ErrorType result = CORE_E_OK;

    if ((config->maxDeltaCounter > 15U) || (config->dataLength == 0U))
    {
        result = CORE_E_INVALID_ARG;
    }
    else if ((config->crcOffset >= config->dataLength) || (config->counterOffset >= config->dataLength)
             || (config->crcOffset == config->counterOffset))
    {
        result = CORE_E_OUT_OF_RANGE;
    }

    return result;
}

Core_ErrorType E2E_P02Protect(E2E_P02StateType * state, const E2E_P02ConfigType * config, uint8_t * data)
{
    Core_ErrorType result;

    if ((state == NULL) || (config == NULL) || (data == NULL))
    {
        result = CORE_E_INVALID_ARG;
    }
    else
    {
        result = E2E_checkP02(config);

        if (result == CORE_E_OK)
        {
            data[config->counterOffset] = state->counter;
            data[config->crcOffset] = E2E_crcP02(config, data, state->counter);
            state->counter = (uint8_t)((state->counter + 1U) % E2E_P02_COUNTER_MOD);
        }
    }

    return result;
}

Core_ErrorType E2E_P02Check(E2E_P02StateType * state, const E2E_P02ConfigType * config, const uint8_t * data,
                            E2E_CheckStatusType * status)
{
    Core_ErrorType result;

    if ((state == NULL) || (config == NULL) || (data == NULL) || (status == NULL))
    {
        result = CORE_E_INVALID_ARG;
    }
    else
    {
        result = E2E_checkP02(config);

        if (result == CORE_E_OK)
        {
            const uint8_t counter = data[config->counterOffset];

            if (data[config->crcOffset] == E2E_crcP02(config, data, counter))
            {
                E2E_evaluate(&state->counter, counter, E2E_step(counter, state->counter, E2E_P02_COUNTER_MOD),
                             config->maxDeltaCounter, E2E_P02_COUNTER_MOD, status);
            }
            else
            {
                *status = E2E_E_WRONGCRC;
            }
        }
    }

    return result;
}

/**
 * @brief Computes the CRC-32 of profile 4 over the length, the identifier and the data.
 * @param data Serialized message with the header fields but the CRC in place. Must not be NULL.
 * @param length Total length in bytes.
 * @param dataId Identifier, four bytes big endian.
 * @return The CRC.
 */
static uint32_t E2E_crcP04(const uint8_t * data, uint16_t length, uint32_t dataId)
{
    uint8_t idBytes[4];
    uint32_t crc;

    idBytes[0] = (uint8_t)(dataId >> 24);
    idBytes[1] = (uint8_t)(dataId >> 16);
    idBytes[2] = (uint8_t)(dataId >> 8);
    idBytes[3] = (uint8_t)dataId;

    /* Length (without the counter), identifier, then the data after the header. */
    crc = Crc_CalculateCRC32P4(data, 2U, 0xFFFFFFFFUL, 1U);
    crc = Crc_CalculateCRC32P4(idBytes, 4U, crc, 0U);
    crc = Crc_CalculateCRC32P4(&data[E2E_P04_HEADER], (uint32_t)length - E2E_P04_HEADER, crc, 0U);

    return crc;
}

Core_ErrorType E2E_P04Protect(E2E_P04StateType * state, const E2E_P04ConfigType * config, uint8_t * data)
{
    Core_ErrorType result;

    result = CORE_E_OK;

    if ((state == NULL) || (config == NULL) || (data == NULL))
    {
        result = CORE_E_INVALID_ARG;
    }
    else if ((config->dataLength <= E2E_P04_HEADER) || (config->dataLength > E2E_P04_DATA_MAX))
    {
        result = CORE_E_INVALID_ARG;
    }
    else
    {
        uint32_t crc;

        data[0] = (uint8_t)(config->dataLength >> 8);
        data[1] = (uint8_t)config->dataLength;
        data[2] = (uint8_t)(state->counter >> 8);
        data[3] = (uint8_t)state->counter;

        crc = E2E_crcP04(data, config->dataLength, config->dataId);
        data[4] = (uint8_t)(crc >> 24);
        data[5] = (uint8_t)(crc >> 16);
        data[6] = (uint8_t)(crc >> 8);
        data[7] = (uint8_t)crc;

        state->counter++;
    }

    return result;
}

Core_ErrorType E2E_P04Check(E2E_P04StateType * state, const E2E_P04ConfigType * config, const uint8_t * data,
                             E2E_CheckStatusType * status)
{
    Core_ErrorType result;

    if ((state == NULL) || (config == NULL) || (data == NULL) || (status == NULL))
    {
        result = CORE_E_INVALID_ARG;
    }
    else
    {
        const uint16_t length = (uint16_t)(((uint16_t)data[0] << 8) | data[1]);
        const uint32_t crc = ((uint32_t)data[4] << 24) | ((uint32_t)data[5] << 16) | ((uint32_t)data[6] << 8)
                             | (uint32_t)data[7];
        uint32_t step;

        *status = E2E_E_WRONGCRC;

        if ((length == config->dataLength) && (crc == E2E_crcP04(data, length, config->dataId)))
        {
            const uint16_t counter = (uint16_t)(((uint16_t)data[2] << 8) | data[3]);

            step = E2E_step(counter, state->counter, 0x10000U);

            if (step == 0U)
            {
                *status = E2E_E_REPEATED;
            }
            else if (step > (uint32_t)config->maxDeltaCounter)
            {
                *status = E2E_E_SYNCERR;
            }
            else
            {
                *status = E2E_E_OK;
                state->counter = counter;
            }
        }

        result = CORE_E_OK;
    }

    return result;
}

/**
 * @brief Computes the CRC-16 of profile 5 over the identifier and the data.
 * @param config Configuration. Must not be NULL.
 * @param data Serialized message. Must not be NULL.
 * @return The CRC.
 */
static uint16_t E2E_crcP05(const E2E_P05ConfigType * config, const uint8_t * data)
{
    uint8_t idBytes[2];
    uint16_t crc;
    uint16_t index;

    idBytes[0] = (uint8_t)(config->dataId & 0xFFU);
    idBytes[1] = (uint8_t)(config->dataId >> 8);
    crc = Crc_CalculateCRC16(idBytes, 2U, 0xFFFFU, 1U);

    for (index = 0U; index < config->dataLength; index++)
    {
        if ((index != config->crcOffset) && (index != (uint16_t)(config->crcOffset + 1U))
            && (index != config->counterOffset))
        {
            crc = Crc_CalculateCRC16(&data[index], 1U, crc, 0U);
        }
    }

    return crc;
}

/**
 * @brief Checks the configuration of profile 5.
 * @param config Configuration. Must not be NULL.
 * @return CORE_E_OK or the error of the check.
 */
static Core_ErrorType E2E_checkP05(const E2E_P05ConfigType * config)
{
    Core_ErrorType result = CORE_E_OK;

    if (config->dataLength < 3U)
    {
        result = CORE_E_INVALID_ARG;
    }
    else if (((uint32_t)config->crcOffset + 1U) >= config->dataLength)
    {
        result = CORE_E_OUT_OF_RANGE;
    }
    else if ((config->counterOffset >= config->dataLength) || (config->counterOffset == config->crcOffset)
             || (config->counterOffset == (uint16_t)(config->crcOffset + 1U)))
    {
        result = CORE_E_OUT_OF_RANGE;
    }

    return result;
}

Core_ErrorType E2E_P05Protect(E2E_P05StateType * state, const E2E_P05ConfigType * config, uint8_t * data)
{
    Core_ErrorType result;

    if ((state == NULL) || (config == NULL) || (data == NULL))
    {
        result = CORE_E_INVALID_ARG;
    }
    else
    {
        result = E2E_checkP05(config);

        if (result == CORE_E_OK)
        {
            const uint16_t crc = E2E_crcP05(config, data);

            data[config->counterOffset] = state->counter;
            data[config->crcOffset] = (uint8_t)(crc >> 8);
            data[config->crcOffset + 1U] = (uint8_t)crc;
            state->counter++;
        }
    }

    return result;
}

Core_ErrorType E2E_P05Check(E2E_P05StateType * state, const E2E_P05ConfigType * config, const uint8_t * data,
                             E2E_CheckStatusType * status)
{
    Core_ErrorType result;

    if ((state == NULL) || (config == NULL) || (data == NULL) || (status == NULL))
    {
        result = CORE_E_INVALID_ARG;
    }
    else
    {
        result = E2E_checkP05(config);

        if (result == CORE_E_OK)
        {
            const uint16_t crc = (uint16_t)(((uint16_t)data[config->crcOffset] << 8) | data[config->crcOffset + 1U]);
            const uint8_t counter = data[config->counterOffset];

            if (crc == E2E_crcP05(config, data))
            {
                E2E_evaluate(&state->counter, counter, E2E_step(counter, state->counter, 0x100U), config->maxDeltaCounter,
                             0x100U, status);
            }
            else
            {
                *status = E2E_E_WRONGCRC;
            }
        }
    }

    return result;
}
