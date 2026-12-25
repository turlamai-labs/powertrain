/**
 * @file Bridge.c
 * @module Bridge
 * @brief Link to the MCU of the same ECU: a framed byte transport with an Sm binding.
 * @description
 *   A frame is an envelope of 20 bytes, the payload and a CRC32: the
 *   start of frame (B5 5A C3 3C), the version, the flags, the channel, the
 *   payload length, the sequence number, the time stamp in nanoseconds,
 *   the payload with its optional E2E trailer and the IEEE 802.3 CRC32
 *   over everything between the version and the end of the payload. The
 *   receiver keeps the bytes in a ring and parses from its head: a frame
 *   that fails the checks costs one byte, so the parser resumes right
 *   after the start of the bad frame and a valid frame that follows is
 *   still found. The binding of the link is the send callback of Sm: a
 *   proxy registered on it sends through Bridge_send, which reads the
 *   service id from the message and frames it. Nothing is allocated at
 *   run time.
 * @srs SRS_Bridge_00004
 * @srs SRS_Bridge_00006
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */

#include <stddef.h>

#include "Bridge.h"
#include "Crc.h"
#include "SomeIp.h"

/** Position of the payload in a frame. */
#define BRIDGE_PAYLOAD_OFFSET      (BRIDGE_HEADER_SIZE)
/** Offset of the CRC32 input: the version byte. */
#define BRIDGE_CRC_INPUT_OFFSET    (4U)
/** Start value of the IEEE 802.3 CRC32 in Crc. */
#define BRIDGE_CRC_START          (0xFFFFFFFFU)

/**
 * @brief Read a 16-bit value in big endian order.
 * @param[in] source Buffer of two bytes. Must not be NULL.
 * @return The value.
 */
static uint16_t Bridge_readBe16(const uint8_t * source)
{
    return (uint16_t)(((uint16_t)source[0] << 8) | (uint16_t)source[1]);
}

/**
 * @brief Write a 16-bit value in big endian order.
 * @param[out] target Buffer of two bytes. Must not be NULL.
 * @param[in] value The value.
 */
static void Bridge_writeBe16(uint8_t * target, uint16_t value)
{
    target[0] = (uint8_t)(value >> 8);
    target[1] = (uint8_t)value;
}

/**
 * @brief Write a 64-bit value in big endian order.
 * @param[out] target Buffer of eight bytes. Must not be NULL.
 * @param[in] value The value.
 */
static void Bridge_writeBe64(uint8_t * target, uint64_t value)
{
    uint8_t index;

    for (index = 0U; index < 8U; index++)
    {
        target[7U - index] = (uint8_t)(value & 0xFFUL);
        value = value >> 8;
    }
}

/**
 * @brief Write the CRC32 of a frame at its end.
 * @param[in,out] frame The complete frame. Must not be NULL.
 * @param[in] total Number of bytes in the frame.
 */
static void Bridge_seal(uint8_t * frame, uint16_t total)
{
    const uint32_t crc = Crc_CalculateCRC32(&frame[BRIDGE_CRC_INPUT_OFFSET],
                                            (uint32_t)(total - BRIDGE_CRC_SIZE - BRIDGE_CRC_INPUT_OFFSET),
                                            BRIDGE_CRC_START, 1U);

    frame[total - 4U] = (uint8_t)(crc >> 24);
    frame[total - 3U] = (uint8_t)(crc >> 16);
    frame[total - 2U] = (uint8_t)(crc >> 8);
    frame[total - 1U] = (uint8_t)crc;
}

/**
 * @brief Copy bytes from one buffer to another.
 * @param[out] target Where the bytes go. Must not be NULL.
 * @param[in] source Where the bytes come from. Must not be NULL.
 * @param[in] count Number of bytes to copy.
 */
static void Bridge_copyBytes(uint8_t * target, const uint8_t * source, uint16_t count)
{
    uint16_t index;

    for (index = 0U; index < count; index++)
    {
        target[index] = source[index];
    }
}

/**
 * @brief Find the route of a channel.
 * @param[in] config Configuration holding the table. Must not be NULL.
 * @param[in] channel Channel of a frame.
 * @return The route, NULL when the channel is not routed.
 */
static const Bridge_RouteType * Bridge_findRoute(const Bridge_ConfigType * config, uint16_t channel)
{
    uint16_t index;
    const Bridge_RouteType * route = NULL;

    for (index = 0U; (index < config->RouteCount) && (route == NULL); index++)
    {
        if (config->Routes[index].Channel == channel)
        {
            route = &config->Routes[index];
        }
    }
    return route;
}

/**
 * @brief Whether the four bytes at a ring position are the start of frame.
 * @param[in] bridge End of the link. Must not be NULL.
 * @param[in] position Index in the receive ring, may wrap.
 * @return 1 for the start of frame.
 */
static uint8_t Bridge_atStartOfFrame(const Bridge_Type * bridge, uint16_t position)
{
    const uint16_t one = (uint16_t)((position + 1U) % BRIDGE_RX_BUFFER_SIZE);
    const uint16_t two = (uint16_t)((position + 2U) % BRIDGE_RX_BUFFER_SIZE);
    const uint16_t three = (uint16_t)((position + 3U) % BRIDGE_RX_BUFFER_SIZE);
    uint8_t result = 0U;

    if ((bridge->RxBuffer[position] == BRIDGE_SOF_0) && (bridge->RxBuffer[one] == BRIDGE_SOF_1) &&
        (bridge->RxBuffer[two] == BRIDGE_SOF_2) && (bridge->RxBuffer[three] == BRIDGE_SOF_3))
    {
        result = 1U;
    }
    return result;
}

/**
 * @brief Drop bytes from the head of the receive ring.
 * @param[in,out] bridge End of the link. Must not be NULL.
 * @param[in] count Number of bytes to drop, at most the bytes held.
 */
static void Bridge_drop(Bridge_Type * bridge, uint16_t count)
{
    bridge->RxHead = (uint16_t)((bridge->RxHead + count) % BRIDGE_RX_BUFFER_SIZE);
    bridge->RxCount = (uint16_t)(bridge->RxCount - count);
}

/**
 * @brief Copy bytes from the head of the ring into one linear buffer.
 * @param[in] bridge End of the link. Must not be NULL.
 * @param[out] target Where the bytes go, must hold count bytes. Must not be NULL.
 * @param[in] count Number of bytes to copy, at most the bytes held.
 */
static void Bridge_copyHead(const Bridge_Type * bridge, uint8_t * target, uint16_t count)
{
    uint16_t index;

    for (index = 0U; index < count; index++)
    {
        const uint16_t position = (uint16_t)((bridge->RxHead + index) % BRIDGE_RX_BUFFER_SIZE);
        target[index] = bridge->RxBuffer[position];
    }
}

/**
 * @brief Hand one verified frame to the binding its channel belongs to.
 * @param[in,out] bridge End of the link. Must not be NULL.
 * @param[in] flags Flag bits of the frame.
 * @param[in] channel Channel of the frame.
 * @param[in] payloadLength Payload bytes in the frame.
 * @return CORE_E_OK when a binding took the frame, the result of the binding otherwise.
 * @details A channel the MCU offers goes to the binding of the link, a
 *          channel this SoC offers to the local binding. The protection
 *          hook strips the trailer before the dispatch.
 */
static Core_ErrorType Bridge_dispatch(Bridge_Type * bridge, uint8_t flags, uint16_t channel, uint16_t payloadLength)
{
    const Bridge_RouteType * route = Bridge_findRoute(bridge->Config, channel);
    uint16_t length = payloadLength;
    Core_ErrorType result = CORE_E_OK;

    if ((flags & BRIDGE_FLAG_E2E) != 0U)
    {
        if ((bridge->Check == NULL) ||
            (bridge->Check(bridge->ProtectionContext, &bridge->Frame[BRIDGE_PAYLOAD_OFFSET], payloadLength, &length) == 0U))
        {
            bridge->Statistics.FramesUnprotected++;
            length = 0U;
        }
    }
    if ((length > 0U) && (route != NULL))
    {
        result = Sm_BindingReceive((route->Remote != 0U) ? &bridge->Binding : bridge->Config->Local,
                                   &bridge->Frame[BRIDGE_PAYLOAD_OFFSET], (uint32_t)length);
        if (result == CORE_E_OK)
        {
            bridge->Statistics.FramesReceived++;
        }
    }
    return result;
}

/**
 * @brief Parse the receive ring from its head until no complete frame is left.
 * @param[in,out] bridge End of the link. Must not be NULL.
 */
static void Bridge_parse(Bridge_Type * bridge)
{
    uint8_t again = 1U;

    while (again != 0U)
    {
        uint16_t total;
        uint16_t length;
        uint8_t flags;

        again = 0U;
        /* Leading bytes that are not a start of frame are noise: drop them. */
        while ((bridge->RxCount >= 4U) && (Bridge_atStartOfFrame(bridge, bridge->RxHead) == 0U))
        {
            Bridge_drop(bridge, 1U);
        }
        if (bridge->RxCount < BRIDGE_HEADER_SIZE)
        {
            break;
        }
        Bridge_copyHead(bridge, bridge->Frame, BRIDGE_HEADER_SIZE);
        length = Bridge_readBe16(&bridge->Frame[8]);
        flags = bridge->Frame[5];
        total = (uint16_t)(BRIDGE_HEADER_SIZE + length + BRIDGE_CRC_SIZE);
        if ((bridge->Frame[4] != BRIDGE_VERSION) ||
            ((flags & (uint8_t)(~BRIDGE_FLAG_KNOWN)) != 0U) ||
            (length == 0U) || (length > BRIDGE_PAYLOAD_MAX))
        {
            bridge->Statistics.FramesCorrupted++;
            Bridge_drop(bridge, 1U);
            again = 1U;
            continue;
        }
        if (bridge->RxCount < total)
        {
            break;
        }
        Bridge_copyHead(bridge, bridge->Frame, total);
        {
            const uint32_t crc = Crc_CalculateCRC32(&bridge->Frame[BRIDGE_CRC_INPUT_OFFSET],
                                                   (uint32_t)(total - BRIDGE_CRC_SIZE - BRIDGE_CRC_INPUT_OFFSET),
                                                   BRIDGE_CRC_START, 1U);
            const uint32_t expected = ((uint32_t)bridge->Frame[total - 4U] << 24) |
                                      ((uint32_t)bridge->Frame[total - 3U] << 16) |
                                      ((uint32_t)bridge->Frame[total - 2U] << 8) |
                                      (uint32_t)bridge->Frame[total - 1U];

            if (crc != expected)
            {
                bridge->Statistics.FramesCorrupted++;
                Bridge_drop(bridge, 1U);
                again = 1U;
                continue;
            }
        }
        {
            const uint16_t sequence = Bridge_readBe16(&bridge->Frame[10]);
            const uint16_t channel = Bridge_readBe16(&bridge->Frame[6]);

            if ((bridge->RxSequenceValid != 0U) && (sequence != bridge->RxSequence))
            {
                bridge->Statistics.FramesOutOfSequence++;
            }
            bridge->RxSequence = (uint16_t)(sequence + 1U);
            bridge->RxSequenceValid = 1U;
            if (Bridge_findRoute(bridge->Config, channel) == NULL)
            {
                bridge->Statistics.FramesRejected++;
            }
            else
            {
                (void)Bridge_dispatch(bridge, flags, channel, length);
            }
        }
        Bridge_drop(bridge, total);
        again = 1U;
    }
}

/**
 * @brief Send callback of the binding of the link: frames one message.
 * @param[in] context The Bridge_Type of the binding. Must not be NULL.
 * @param[in] message Serialized SOME/IP message. Must not be NULL.
 * @param[in] length Number of bytes.
 * @return CORE_E_OK, CORE_E_NOT_FOUND when the service is not routed to the MCU.
 * @details The channel is the service id of the message (the high sixteen
 *          bits of the message id, big endian in the first two bytes).
 */
static Core_ErrorType Bridge_send(void * context, const uint8_t * message, uint32_t length)
{
    Bridge_Type * bridge = (Bridge_Type *)context;
    uint16_t channel = 0U;
    Core_ErrorType result;

    if (length < 2U)
    {
        result = CORE_E_STATE_VIOLATION;
    }
    else
    {
        channel = Bridge_readBe16(message);
        if ((Bridge_findRoute(bridge->Config, channel) == NULL) || (length > BRIDGE_PAYLOAD_MAX))
        {
            bridge->Statistics.FramesRejected++;
            result = CORE_E_NOT_FOUND;
        }
        else
        {
            result = Bridge_Send(bridge, channel, message, length, 0U);
        }
    }
    return result;
}

/**
 * @brief Frame one payload and write it.
 * @param[in,out] bridge End of the link. Must not be NULL.
 * @param[in] channel Channel of the payload, routed.
 * @param[in] data Payload bytes. Must not be NULL.
 * @param[in] length Number of payload bytes, 1 to BRIDGE_PAYLOAD_MAX.
 * @param[in] raw 1 for a raw data block, 0 for a SOME/IP message.
 * @return The result of Bridge_Send.
 * @details This is the body of Bridge_Send once the arguments hold.
 */
static Core_ErrorType Bridge_frame(Bridge_Type * bridge, uint16_t channel, const uint8_t * data,
                                   uint32_t length, uint8_t raw)
{
    uint16_t payloadLength = (uint16_t)length;
    uint16_t total;
    uint8_t flags = (raw != 0U) ? BRIDGE_FLAG_RAW : 0U;
    Core_ErrorType result = CORE_E_OK;

    if (bridge->Protect != NULL)
    {
        const uint32_t trailerLength = bridge->Protect(bridge->ProtectionContext, data, (uint16_t)length,
                                                       &bridge->TxBuffer[BRIDGE_PAYLOAD_OFFSET + length],
                                                       (uint32_t)(BRIDGE_PAYLOAD_MAX - length));

        if (trailerLength == 0UL)
        {
            bridge->Statistics.FramesUnprotected++;
            result = CORE_E_STATE_VIOLATION;
        }
        else
        {
            payloadLength = (uint16_t)(length + (uint16_t)trailerLength);
            flags = (uint8_t)(flags | BRIDGE_FLAG_E2E);
        }
    }
    if (result == CORE_E_OK)
    {
        bridge->TxBuffer[0] = BRIDGE_SOF_0;
        bridge->TxBuffer[1] = BRIDGE_SOF_1;
        bridge->TxBuffer[2] = BRIDGE_SOF_2;
        bridge->TxBuffer[3] = BRIDGE_SOF_3;
        bridge->TxBuffer[4] = BRIDGE_VERSION;
        bridge->TxBuffer[5] = flags;
        Bridge_writeBe16(&bridge->TxBuffer[6], channel);
        Bridge_writeBe16(&bridge->TxBuffer[8], payloadLength);
        Bridge_writeBe16(&bridge->TxBuffer[10], bridge->TxSequence);
        bridge->TxSequence = (uint16_t)(bridge->TxSequence + 1U);
        Bridge_writeBe64(&bridge->TxBuffer[12],
                         (bridge->Config->Time == NULL) ? 0UL : bridge->Config->Time(bridge->Config->Context));
        Bridge_copyBytes(&bridge->TxBuffer[BRIDGE_PAYLOAD_OFFSET], data, (uint16_t)length);
        total = (uint16_t)(BRIDGE_PAYLOAD_OFFSET + payloadLength + BRIDGE_CRC_SIZE);
        Bridge_seal(bridge->TxBuffer, total);
        if (bridge->Config->Write(bridge->Config->Context, bridge->TxBuffer, total) != CORE_E_OK)
        {
            result = CORE_E_COMMUNICATION_ERROR;
        }
        else
        {
            bridge->Statistics.FramesSent++;
        }
    }
    return result;
}

/* ----------------------------------------------------------------------- */
/* Public services                                                         */
/* ----------------------------------------------------------------------- */

Core_ErrorType Bridge_Init(Bridge_Type * bridge, const Bridge_ConfigType * config)
{
    Core_ErrorType result;

    if ((bridge == NULL) || (config == NULL))
    {
        result = CORE_E_INVALID_ARG;
    }
    else if ((config->Write == NULL) || (config->Local == NULL) ||
             ((config->RouteCount > 0U) && (config->Routes == NULL)) ||
             ((config->RouteCount == 0U) && (config->Routes != NULL)))
    {
        result = CORE_E_INVALID_ARG;
    }
    else
    {
        result = Sm_BindingInit(&bridge->Binding, Bridge_send, bridge);
    }
    if (result == CORE_E_OK)
    {
        bridge->Config = config;
        bridge->Protect = NULL;
        bridge->Check = NULL;
        bridge->ProtectionContext = NULL;
        bridge->TxSequence = 0U;
        bridge->RxSequence = 0U;
        bridge->RxSequenceValid = 0U;
        bridge->Statistics.FramesSent = 0UL;
        bridge->Statistics.FramesReceived = 0UL;
        bridge->Statistics.FramesCorrupted = 0UL;
        bridge->Statistics.FramesOutOfSequence = 0UL;
        bridge->Statistics.BytesOverflown = 0UL;
        bridge->Statistics.FramesRejected = 0UL;
        bridge->Statistics.FramesUnprotected = 0UL;
        bridge->RxHead = 0U;
        bridge->RxCount = 0U;
    }
    return result;
}

Core_ErrorType Bridge_DeInit(Bridge_Type * bridge)
{
    Core_ErrorType result;

    if (bridge == NULL)
    {
        result = CORE_E_INVALID_ARG;
    }
    else
    {
        bridge->Config = NULL;
        bridge->RxHead = 0U;
        bridge->RxCount = 0U;
        result = CORE_E_OK;
    }
    return result;
}

Core_ErrorType Bridge_Send(Bridge_Type * bridge, uint16_t channel, const uint8_t * data, uint32_t length, uint8_t raw)
{
    Core_ErrorType result;

    if (bridge == NULL)
    {
        result = CORE_E_INVALID_ARG;
    }
    else if (bridge->Config == NULL)
    {
        result = CORE_E_NOT_INITIALIZED;
    }
    else if (data == NULL)
    {
        result = CORE_E_INVALID_ARG;
    }
    else if ((length == 0UL) || (length > BRIDGE_PAYLOAD_MAX))
    {
        result = CORE_E_OUT_OF_RANGE;
    }
    else if (Bridge_findRoute(bridge->Config, channel) == NULL)
    {
        bridge->Statistics.FramesRejected++;
        result = CORE_E_NOT_FOUND;
    }
    else
    {
        result = Bridge_frame(bridge, channel, data, length, raw);
    }
    return result;
}

Core_ErrorType Bridge_Receive(Bridge_Type * bridge, const uint8_t * data, uint32_t length)
{
    Core_ErrorType result = CORE_E_OK;
    uint32_t index;

    if (bridge == NULL)
    {
        result = CORE_E_INVALID_ARG;
    }
    else if (bridge->Config == NULL)
    {
        result = CORE_E_NOT_INITIALIZED;
    }
    else if (data == NULL)
    {
        result = CORE_E_INVALID_ARG;
    }
    else
    {
        if ((uint16_t)length > (uint16_t)(BRIDGE_RX_BUFFER_SIZE - bridge->RxCount))
        {
            /* The ring is full: what it holds is incomplete, start over. */
            bridge->Statistics.BytesOverflown += (uint32_t)bridge->RxCount + (uint32_t)length;
            bridge->RxHead = 0U;
            bridge->RxCount = 0U;
            result = CORE_E_RESOURCE_UNAVAILABLE;
        }
        else
        {
            for (index = 0UL; index < length; index++)
            {
                const uint16_t position = (uint16_t)(((uint32_t)bridge->RxHead + (uint32_t)bridge->RxCount + (uint32_t)index) % BRIDGE_RX_BUFFER_SIZE);
                bridge->RxBuffer[position] = data[index];
            }
            bridge->RxCount = (uint16_t)(bridge->RxCount + (uint16_t)length);
        }
        Bridge_parse(bridge);
    }
    return result;
}

Core_ErrorType Bridge_MainFunction(Bridge_Type * bridge)
{
    Core_ErrorType result;

    if (bridge == NULL)
    {
        result = CORE_E_INVALID_ARG;
    }
    else if (bridge->Config == NULL)
    {
        result = CORE_E_NOT_INITIALIZED;
    }
    else
    {
        result = CORE_E_OK;
        if (bridge->Config->Read != NULL)
        {
            uint16_t count = bridge->Config->Read(bridge->Config->Context, bridge->PollBuffer, (uint16_t)sizeof(bridge->PollBuffer));

            while (count > 0U)
            {
                (void)Bridge_Receive(bridge, bridge->PollBuffer, (uint32_t)count);
                count = bridge->Config->Read(bridge->Config->Context, bridge->PollBuffer, (uint16_t)sizeof(bridge->PollBuffer));
            }
        }
    }
    return result;
}

Core_ErrorType Bridge_SetProtection(Bridge_Type * bridge, Bridge_ProtectType protect, Bridge_CheckType check, void * context)
{
    Core_ErrorType result;

    if (bridge == NULL)
    {
        result = CORE_E_INVALID_ARG;
    }
    else if (bridge->Config == NULL)
    {
        result = CORE_E_NOT_INITIALIZED;
    }
    else if (((protect == NULL) && (check != NULL)) || ((protect != NULL) && (check == NULL)))
    {
        result = CORE_E_INVALID_ARG;
    }
    else
    {
        bridge->Protect = protect;
        bridge->Check = check;
        bridge->ProtectionContext = context;
        result = CORE_E_OK;
    }
    return result;
}

Core_ErrorType Bridge_GetStatistics(Bridge_Type * bridge, Bridge_StatisticsType * statistics)
{
    Core_ErrorType result;

    if ((bridge == NULL) || (statistics == NULL))
    {
        result = CORE_E_INVALID_ARG;
    }
    else if (bridge->Config == NULL)
    {
        result = CORE_E_NOT_INITIALIZED;
    }
    else
    {
        *statistics = bridge->Statistics;
        result = CORE_E_OK;
    }
    return result;
}
