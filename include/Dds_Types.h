/**
 * @file Dds_Types.h
 * @module Dds
 * @brief Types of the DDS binding: RTPS over UDP with static discovery.
 * @description
 *   The binding carries the serialized messages of Sm (the same bytes the
 *   SOME/IP binding carries) as opaque samples of DDS topics. The wire
 *   format is RTPS 2.3 over the UDP PSM: a header with the GUID prefix of
 *   the sending participant and a sequence of submessages (DATA,
 *   HEARTBEAT, ACKNACK, GAP). Discovery is static: the configuration names
 *   the remote readers of every writer and the remote writers of every
 *   reader with their GUID and locator; no SPDP or SEDP runs. The QoS
 *   subset is reliability (best effort or reliable with heartbeats,
 *   acknowledgements and retransmission from a history) and durability
 *   (volatile or transient local, the history a late reader may request).
 *   Nothing is allocated at run time.
 * @srs SRS_Dds_00001
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */

#ifndef DDS_TYPES_H
#define DDS_TYPES_H

#include "Core_Error.h"
#include "Dds_Cfg.h"

/** Size of the RTPS header: "RTPS", version, vendor id and GUID prefix. */
#define DDS_HEADER_SIZE           (20U)
/** Size of a submessage header. */
#define DDS_SUBHEADER_SIZE        (4U)
/** Bytes of a DATA submessage before the payload. */
#define DDS_DATA_INLINE_SIZE      (20U)
/** Size of a HEARTBEAT submessage body. */
#define DDS_HEARTBEAT_SIZE        (28U)
/** Size of an ACKNACK submessage body with a 32 bit bitmap. */
#define DDS_ACKNACK_SIZE          (28U)
/** Size of a GAP submessage body with a 32 bit bitmap. */
#define DDS_GAP_SIZE              (32U)
/** Bytes of the sequence-number bitmap. */
#define DDS_BITMAP_BYTES          ((DDS_BITMAP_BITS + 7U) / 8U)
/** First sequence number of a writer. */
#define DDS_FIRST_SEQUENCE        (1U)

/** Submessage kinds of RTPS this binding writes and reads. */
#define DDS_DATA                  (0x15U)
#define DDS_HEARTBEAT             (0x07U)
#define DDS_ACKNACK               (0x06U)
#define DDS_GAP                   (0x08U)

/** Flags of a submessage written by this binding: big endian. */
#define DDS_FLAG_BIG_ENDIAN       (0x02U)
/** Flag bit that marks a little endian submessage. */
#define DDS_FLAG_LITTLE_ENDIAN    (0x01U)

#define DDS_TYPES_H_MAJOR_VERSION     (0U)
#define DDS_TYPES_H_MINOR_VERSION     (1U)
#define DDS_TYPES_H_PATCH_VERSION     (0U)

/** GUID prefix of a participant: the first twelve bytes of every GUID. */
typedef struct
{
    uint8_t bytes[12]; /* Any value; unique per participant of the domain. */
} Dds_GuidPrefixType;

/** Entity identifier: the last four bytes of a GUID (key and kind). */
typedef struct
{
    uint8_t key[3]; /* Entity key within the participant. */
    uint8_t kind; /* 0x01 participant, 0x03 writer without key, 0x04 reader without key. */
} Dds_EntityIdType;

/** GUID of one endpoint: prefix and entity identifier. */
typedef struct
{
    Dds_GuidPrefixType prefix; /* Participant the endpoint belongs to. */
    Dds_EntityIdType entity; /* Entity within the participant. */
} Dds_GuidType;

/** Locator of a UDP transport: IPv4 address in network order and port. */
typedef struct
{
    uint32_t address; /* IPv4 address in network byte order. */
    uint16_t port; /* UDP port in host byte order. */
} Dds_LocatorType;

/** Sequence number of a sample: 64 bits, the low half is enough for this binding. */
typedef uint32_t Dds_SequenceType;

/** Reliability kinds of the QoS subset. */
typedef enum
{
    DDS_BEST_EFFORT = 0, /* The writer sends once; the reader delivers what arrives. */
    DDS_RELIABLE = 1 /* The writer keeps a history, sends heartbeats and retransmits. */
} Dds_ReliabilityType;

/** Durability kinds of the QoS subset. */
typedef enum
{
    DDS_VOLATILE = 0, /* A reader receives samples sent after it was known to the writer. */
    DDS_TRANSIENT_LOCAL = 1 /* A reader may request samples from the history of the writer. */
} Dds_DurabilityType;

/** Kinds of events reported to the listener of a reader. */
typedef enum
{
    DDS_DATA_AVAILABLE = 0, /* A sample arrived and was delivered. */
    DDS_DEADLINE_MISSED = 1 /* No sample and no heartbeat within the deadline of the reader. */
} Dds_StatusCodeType;

/**
 * @brief Receives one sample of a reader.
 * @param[in] context Context of the reader from the configuration. May be NULL.
 * @param[in] writer Index of the remote writer the sample came from.
 * @param[in] data Serialized Sm message. Not NULL.
 * @param[in] length Number of bytes.
 */
typedef void (* Dds_ListenerType)(void * context, uint16_t writer, const uint8_t * data, uint32_t length);

/**
 * @brief Reports a status change of a reader.
 * @param[in] context Context of the reader from the configuration. May be NULL.
 * @param[in] status Kind of the event.
 */
typedef void (* Dds_StatusType)(void * context, Dds_StatusCodeType status);

/** One remote endpoint: GUID and where to send to it. */
typedef struct
{
    Dds_GuidType guid; /* GUID of the remote reader or writer. */
    Dds_LocatorType locator; /* UDP locator of its participant. */
} Dds_RemoteType;

/** Configuration of one writer. */
typedef struct
{
    Dds_EntityIdType entity; /* Entity identifier of this writer; kind must be 0x03. */
    Dds_ReliabilityType reliability; /* Reliable writers send heartbeats and keep a history. */
    Dds_DurabilityType durability; /* Transient local keeps the history for late readers. */
    uint16_t remoteCount; /* Number of remote readers, at most DDS_PEER_MAX. */
    const Dds_RemoteType * remotes; /* Remote readers. May be NULL when remoteCount is zero. */
} Dds_WriterConfigType;

/** Configuration of one reader. */
typedef struct
{
    Dds_EntityIdType entity; /* Entity identifier of this reader; kind must be 0x04. */
    Dds_ReliabilityType reliability; /* Reliable readers acknowledge and report gaps. */
    uint16_t remoteCount; /* Number of remote writers, at most DDS_PEER_MAX. */
    const Dds_RemoteType * remotes; /* Remote writers. Must not be NULL. */
    uint32_t deadlineTicks; /* Ticks of Dds_MainFunction without a sample or heartbeat before a missed deadline; zero disables the check. */
    Dds_ListenerType listener; /* Receives the samples. Must not be NULL. */
    Dds_StatusType status; /* Receives status events. May be NULL. */
    void * context; /* Handed to listener and status. May be NULL. */
} Dds_ReaderConfigType;

/**
 * @brief Sends one datagram to a locator.
 * @param[in] context Context of the configuration. May be NULL.
 * @param[in] locator Destination.
 * @param[in] data Bytes of the datagram. Not NULL.
 * @param[in] length Number of bytes.
 * @return CORE_E_OK when the transport took the datagram.
 */
typedef Core_ErrorType (* Dds_SendType)(void * context, const Dds_LocatorType * locator, const uint8_t * data, uint32_t length);

/**
 * @brief Reads one pending datagram.
 * @param[in] context Context of the configuration. May be NULL.
 * @param[out] locator Sender of the datagram. Not NULL.
 * @param[out] buffer Where the bytes go. Not NULL.
 * @param[in] capacity Size of buffer.
 * @return Number of bytes written, zero when nothing is pending.
 */
typedef uint32_t (* Dds_ReceiveType)(void * context, Dds_LocatorType * locator, uint8_t * buffer, uint32_t capacity);

/**
 * @brief Configuration of the participant, generated by machining.
 */
typedef struct
{
    Dds_GuidPrefixType prefix; /* GUID prefix of this participant. */
    Dds_LocatorType locator; /* UDP locator of this participant. */
    const Dds_WriterConfigType * writers; /* Writers of the participant. Must not be NULL when writerCount is not zero. */
    uint16_t writerCount; /* Number of writers, at most DDS_WRITER_MAX. */
    const Dds_ReaderConfigType * readers; /* Readers of the participant. Must not be NULL when readerCount is not zero. */
    uint16_t readerCount; /* Number of readers, at most DDS_READER_MAX. */
    uint32_t heartbeatTicks; /* Ticks of Dds_MainFunction between two heartbeats of reliable writers; at least one. */
    Dds_SendType send; /* Sends a datagram. Must not be NULL. */
    Dds_ReceiveType receive; /* Reads pending datagrams. May be NULL when the transport calls Dds_Receive. */
    void * context; /* Handed to send and receive. May be NULL. */
} Dds_ConfigType;

/** One sample of the history of a writer. */
typedef struct
{
    uint8_t used; /* 1 when the slot holds a sample. */
    Dds_SequenceType sequence; /* Sequence number of the sample. */
    uint16_t length; /* Number of payload bytes. */
    uint8_t data[DDS_PAYLOAD_MAX]; /* Serialized Sm message. */
} Dds_SampleType;

/** Counters of one writer. */
typedef struct
{
    uint32_t samples; /* Samples written. */
    uint32_t retransmissions; /* Samples sent again after an acknowledgement. */
    uint32_t heartbeats; /* Heartbeat submessages sent. */
} Dds_WriterStatsType;

/** Counters of one reader. */
typedef struct
{
    uint32_t received; /* Data submessages accepted. */
    uint32_t delivered; /* Samples handed to the listener. */
    uint32_t duplicates; /* Samples with a sequence number already delivered. */
    uint32_t gaps; /* Sequence gaps detected and reported. */
    uint32_t deadlinesMissed; /* Deadlines missed. */
} Dds_ReaderStatsType;

/** State of one remote writer as seen by a reader. */
typedef struct
{
    Dds_SequenceType expected; /* Sequence number the reader expects next. */
    uint8_t seen; /* 1 once a sample or heartbeat arrived. */
    uint32_t silentTicks; /* Ticks since the last sample or heartbeat. */
} Dds_RemoteStateType;

/** State of one writer. */
typedef struct
{
    Dds_SequenceType sequence; /* Sequence number of the next sample. */
    uint32_t heartbeatTicks; /* Ticks since the last heartbeat. */
    Dds_SampleType history[DDS_HISTORY_MAX]; /* Last samples for retransmission. */
    Dds_WriterStatsType stats; /* Counters. */
} Dds_WriterType;

/** State of one reader. */
typedef struct
{
    Dds_RemoteStateType remotes[DDS_PEER_MAX]; /* One entry per remote writer. */
    Dds_ReaderStatsType stats; /* Counters. */
} Dds_ReaderType;

/** The participant; defined below, named here for the binding link. */
/** Link between an Sm binding and a writer: the context of the binding. */
typedef struct
{
    struct Dds_Type * dds; /* Participant that sends. */
    uint16_t writer; /* Writer the messages go through. */
} Dds_BindingLinkType;

/** The participant, owned by the caller. */
typedef struct Dds_Type
{
    const Dds_ConfigType * config; /* Configuration of the last Dds_Init, NULL before it. */
    Dds_BindingLinkType links[DDS_WRITER_MAX]; /* One link per writer, for the Sm bindings. */
    Dds_WriterType writers[DDS_WRITER_MAX]; /* Writers of the participant. */
    Dds_ReaderType readers[DDS_READER_MAX]; /* Readers of the participant. */
    uint8_t datagram[DDS_DATAGRAM_MAX]; /* One datagram under construction. */
    uint8_t rxDatagram[DDS_DATAGRAM_MAX]; /* One datagram read by the poll of the transport. */
    uint32_t rejected; /* Datagrams or submessages that did not parse. */
} Dds_Type;

#endif /* DDS_TYPES_H */
