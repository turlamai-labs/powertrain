/**
 * @file Bridge_Types.h
 * @module Bridge
 * @brief Types of the link to the MCU of the same ECU.
 * @description
 *   The link carries whole SOME/IP messages (and raw data blocks) between
 *   the SoC and the MCU of one ECU inside a framed envelope. The envelope,
 *   the route record and the transport callbacks are the same in chassis
 *   (MCU end); the constants below must stay identical to
 *   chassis/include/Bridge_Types.h. The SoC end adds one Sm binding on the
 *   link: the proxies of the services the MCU offers register on it.
 * @srs SRS_Bridge_00001
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */

#ifndef BRIDGE_TYPES_H
#define BRIDGE_TYPES_H

#include "Core_Error.h"
#include "Sm.h"
#include "Bridge_Cfg.h"

#define BRIDGE_TYPES_H_MAJOR_VERSION     (0U)
#define BRIDGE_TYPES_H_MINOR_VERSION     (1U)
#define BRIDGE_TYPES_H_PATCH_VERSION     (0U)

/** Start of frame: 0xB5 0x5A 0xC3 0x3C, the same bytes in every frame. */
#define BRIDGE_SOF_0                     (0xB5U)
#define BRIDGE_SOF_1                     (0x5AU)
#define BRIDGE_SOF_2                     (0xC3U)
#define BRIDGE_SOF_3                     (0x3CU)

/** Envelope version written by this module. */
#define BRIDGE_VERSION                  (0x01U)

/** Flag bits of the envelope: the payload ends with an E2E trailer, the
 *  payload is a raw data block and not a SOME/IP message. */
#define BRIDGE_FLAG_E2E                 (0x01U)
#define BRIDGE_FLAG_RAW                 (0x02U)
#define BRIDGE_FLAG_KNOWN               (BRIDGE_FLAG_E2E | BRIDGE_FLAG_RAW)

/** Size of the envelope header: start of frame, version, flags, channel,
 *  length, sequence and time stamp. */
#define BRIDGE_HEADER_SIZE              (20U)
/** Size of the CRC32 at the end of a frame. */
#define BRIDGE_CRC_SIZE                 (4U)
/** Longest complete frame: header, payload and CRC. */
#define BRIDGE_FRAME_MAX                (BRIDGE_HEADER_SIZE + BRIDGE_PAYLOAD_MAX + BRIDGE_CRC_SIZE)
/** Room of the receive ring: one longest frame and a spare frame head. */
#define BRIDGE_RX_BUFFER_SIZE           (BRIDGE_FRAME_MAX + BRIDGE_HEADER_SIZE)

/**
 * @brief One route of the static routing table.
 */
typedef struct
{
    /** Channel of the route: the service id of a SOME/IP message or the
     *  channel number of a raw data block. */
    uint16_t Channel;
    /** 1 when the MCU offers the channel (this end acts as a proxy), 0
     *  when this end offers it (the MCU may call it). */
    uint8_t Remote;
} Bridge_RouteType;

/**
 * @brief Writes one frame to the byte transport.
 * @param[in] context Context of the configuration. May be NULL.
 * @param[in] data Bytes of the frame. Must not be NULL.
 * @param[in] length Number of bytes, at least BRIDGE_HEADER_SIZE.
 * @return CORE_E_OK when the transport took the frame, CORE_E_COMMUNICATION_ERROR otherwise.
 */
typedef Core_ErrorType (* Bridge_WriteType)(void * context, const uint8_t * data, uint16_t length);

/**
 * @brief Reads bytes the transport received. Called by Bridge_MainFunction
 *  until it returns zero; a polled transport provides it, an interrupt
 *  driven transport hands its bytes to Bridge_Receive instead.
 * @param[in] context Context of the configuration. May be NULL.
 * @param[out] buffer Where the bytes go. Must not be NULL.
 * @param[in] capacity Size of buffer in bytes.
 * @return Number of bytes written, zero when nothing is pending.
 */
typedef uint16_t (* Bridge_ReadType)(void * context, uint8_t * buffer, uint16_t capacity);

/**
 * @brief Reads the synchronized time for the time stamp of a frame.
 * @param[in] context Context of the configuration. May be NULL.
 * @return Nanoseconds of the synchronized time; zero without a time base.
 */
typedef uint64_t (* Bridge_TimeType)(void * context);

/**
 * @brief Appends an E2E trailer to a payload.
 * @param[in] context Context of the protection hooks. May be NULL.
 * @param[in] data Payload to protect. Must not be NULL.
 * @param[in] length Number of payload bytes.
 * @param[out] trailer Where the trailer goes. Must not be NULL.
 * @param[in] capacity Size of trailer in bytes.
 * @return Number of trailer bytes written, zero when the protection failed.
 */
typedef uint32_t (* Bridge_ProtectType)(void * context, const uint8_t * data, uint16_t length,
                                        uint8_t * trailer, uint32_t capacity);

/**
 * @brief Checks the E2E trailer of a received payload.
 * @param[in] context Context of the protection hooks. May be NULL.
 * @param[in] data Payload followed by the trailer. Must not be NULL.
 * @param[in] length Number of bytes including the trailer.
 * @param[out] dataLength Number of payload bytes without the trailer. Must not be NULL.
 * @return 1 when the trailer verifies, 0 otherwise.
 */
typedef uint8_t (* Bridge_CheckType)(void * context, const uint8_t * data, uint16_t length, uint16_t * dataLength);

/**
 * @brief Configuration of the link, generated by machining.
 */
typedef struct
{
    /** Number of routes in Routes. */
    uint16_t RouteCount;
    /** Static routing table. Must not be NULL when RouteCount is not zero. */
    const Bridge_RouteType * Routes;
    /** Writes a frame to the transport. Must not be NULL. */
    Bridge_WriteType Write;
    /** Reads bytes of a polled transport. May be NULL. */
    Bridge_ReadType Read;
    /** Reads the synchronized time. May be NULL; the time stamp is zero then. */
    Bridge_TimeType Time;
    /** The binding to the services this SoC offers: a request from the MCU
     *  for a local service is handed to it. Must not be NULL. */
    Sm_BindingType * Local;
    /** Context handed to the transport callbacks. May be NULL. */
    void * Context;
} Bridge_ConfigType;

/**
 * @brief Counters of one end of the link.
 */
typedef struct
{
    /** Frames handed to the transport. */
    uint32_t FramesSent;
    /** Frames delivered to a binding or to the local transport. */
    uint32_t FramesReceived;
    /** Frames with a wrong CRC32 or a malformed header. */
    uint32_t FramesCorrupted;
    /** Frames whose sequence number did not follow the last one. */
    uint32_t FramesOutOfSequence;
    /** Bytes dropped because the receive buffer was full. */
    uint32_t BytesOverflown;
    /** Frames of a channel that is not in the routing table. */
    uint32_t FramesRejected;
    /** Frames the protection hook refused. */
    uint32_t FramesUnprotected;
} Bridge_StatisticsType;

/**
 * @brief One end of the link, owned by the caller.
 */
typedef struct
{
    /** Configuration of the last Bridge_Init, NULL before it. */
    const Bridge_ConfigType * Config;
    /** The binding of the link: proxies of the MCU's services register on it. */
    Sm_BindingType Binding;
    /** Protection hooks, NULL without protection. */
    Bridge_ProtectType Protect;
    Bridge_CheckType Check;
    void * ProtectionContext;
    /** Sequence number of the next frame this end sends. */
    uint16_t TxSequence;
    /** Sequence number the receiver expects next; Valid says whether one was seen. */
    uint16_t RxSequence;
    uint8_t RxSequenceValid;
    /** Counters. */
    Bridge_StatisticsType Statistics;
    /** Receive ring and its head. */
    uint8_t RxBuffer[BRIDGE_RX_BUFFER_SIZE];
    uint16_t RxHead;
    uint16_t RxCount;
    /** One complete frame under examination. */
    uint8_t Frame[BRIDGE_FRAME_MAX];
    /** Transmit buffer: one frame header aligned at byte zero. */
    uint8_t TxBuffer[BRIDGE_FRAME_MAX];
    /** Bytes the read callback of a polled transport returned. */
    uint8_t PollBuffer[BRIDGE_RX_BUFFER_SIZE];
} Bridge_Type;

#endif /* BRIDGE_TYPES_H */
