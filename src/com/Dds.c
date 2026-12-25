/**
 * @file Dds.c
 * @module Dds
 * @brief DDS binding of Sm: RTPS 2.3 over UDP with static discovery.
 * @description
 *   A datagram is the RTPS header (the four letters, the version, the
 *   vendor identifier and the GUID prefix of the sender) followed by
 *   submessages, each with a one byte kind, a one byte flags field (this
 *   binding writes and reads big endian only) and a two byte length. A
 *   DATA submessage names the reader and the writer by entity identifier,
 *   carries the sequence number of the sample and the serialized Sm
 *   message as payload. A reliable writer numbers its samples from one,
 *   keeps the last DDS_HISTORY_MAX of them, sends a HEARTBEAT every
 *   heartbeatTicks and answers an ACKNACK by resending the samples the
 *   bitmap names. A reliable reader expects the samples of each remote
 *   writer in order: a sample with the expected number is delivered, a
 *   duplicate is counted, a sample ahead of a gap is dropped and the gap
 *   is requested with an ACKNACK. HEARTBEAT and GAP move the expected
 *   number. Nothing is allocated at run time.
 * @srs SRS_Dds_00004
 * @srs SRS_Dds_00005
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 * @param[in] source Bytes to read.
 */

#include <stddef.h>
#include <string.h>

#include "Dds.h"

/**
 * @brief Read a 16-bit value in big endian order.
 * @param[in] source Bytes to read.
 */
static uint16_t Dds_readBe16(const uint8_t * source)
{
    return (uint16_t)(((uint16_t)source[0] << 8) | (uint16_t)source[1]);
}

/**
 * @brief Read a 32-bit value in big endian order.
 * @param[in] source Bytes to read.
 */
static uint32_t Dds_readBe32(const uint8_t * source)
{
    return ((uint32_t)source[0] << 24) | ((uint32_t)source[1] << 16) | ((uint32_t)source[2] << 8) |
           (uint32_t)source[3];
}

/**
 * @brief Write a 16-bit value in big endian order.
 * @param[in] target Bytes to write.
 * @param[in] value Value to write.
 */
static void Dds_writeBe16(uint8_t * target, uint16_t value)
{
    target[0] = (uint8_t)(value >> 8);
    target[1] = (uint8_t)value;
}

/**
 * @brief Write a 32-bit value in big endian order.
 * @param[in] target Bytes to write.
 * @param[in] value Value to write.
 */
static void Dds_writeBe32(uint8_t * target, uint32_t value)
{
    target[0] = (uint8_t)(value >> 24);
    target[1] = (uint8_t)(value >> 16);
    target[2] = (uint8_t)(value >> 8);
    target[3] = (uint8_t)value;
}

/**
 * @brief Write a sequence number as eight bytes (the high half is zero).
 * @param[in] target Bytes to write.
 * @param[out] sequence Sequence number read.
 */
static void Dds_writeSequence(uint8_t * target, Dds_SequenceType sequence)
{
    (void)memset(target, 0, 4U);
    Dds_writeBe32(&target[4], sequence);
}

/**
 * @brief Read a sequence number from eight bytes (the high half must be zero).
 * @return 1 when the high half is zero, 0 otherwise.
 * @param[in] source Bytes to read.
 * @param[out] sequence Sequence number read.
 */
static uint8_t Dds_readSequence(const uint8_t * source, Dds_SequenceType * sequence)
{
    uint8_t result = 1U;
    uint8_t index;

    for (index = 0U; index < 4U; index++)
    {
        if (source[index] != 0U)
        {
            result = 0U;
        }
    }
    *sequence = Dds_readBe32(&source[4]);
    return result;
}

/**
 * @brief Compare two GUID prefixes.
 * @return 1 when equal.
 * @param[in] a First value.
 * @param[in] b Second value.
 */
static uint8_t Dds_samePrefix(const Dds_GuidPrefixType * a, const Dds_GuidPrefixType * b)
{
    return (memcmp(a->bytes, b->bytes, sizeof(a->bytes)) == 0) ? 1U : 0U;
}

/**
 * @brief Compare two entity identifiers.
 * @return 1 when equal.
 * @param[in] a First value.
 * @param[in] b Second value.
 */
static uint8_t Dds_sameEntity(const Dds_EntityIdType * a, const Dds_EntityIdType * b)
{
    return ((a->kind == b->kind) && (a->key[0] == b->key[0]) && (a->key[1] == b->key[1]) &&
            (a->key[2] == b->key[2])) ? 1U : 0U;
}

/**
 * @brief Find the remote writer of a reader by GUID.
 * @return The index of the remote, or the remote count when unknown.
 * @param[in] config Configuration.
 * @param[in] guid GUID to look for.
 */
static uint16_t Dds_findRemote(const Dds_ReaderConfigType * config, const Dds_GuidType * guid)
{
    uint16_t index;
    uint16_t result = config->remoteCount;

    for (index = 0U; index < config->remoteCount; index++)
    {
        if (Dds_samePrefix(&config->remotes[index].guid.prefix, &guid->prefix) &&
            Dds_sameEntity(&config->remotes[index].guid.entity, &guid->entity))
        {
            result = index;
        }
    }
    return result;
}

/**
 * @brief Find the reader of this participant named by an entity identifier.
 * @return The index of the reader, or the reader count when unknown.
 * @param[in] config Configuration.
 * @param[in] entity Entity identifier.
 */
static uint16_t Dds_findReader(const Dds_ConfigType * config, const Dds_EntityIdType * entity)
{
    uint16_t index;
    uint16_t result = config->readerCount;

    for (index = 0U; index < config->readerCount; index++)
    {
        if (Dds_sameEntity(&config->readers[index].entity, entity))
        {
            result = index;
        }
    }
    return result;
}

/**
 * @brief Find the writer of this participant named by an entity identifier.
 * @return The index of the writer, or the writer count when unknown.
 * @param[in] config Configuration.
 * @param[in] entity Entity identifier.
 */
static uint16_t Dds_findWriter(const Dds_ConfigType * config, const Dds_EntityIdType * entity)
{
    uint16_t index;
    uint16_t result = config->writerCount;

    for (index = 0U; index < config->writerCount; index++)
    {
        if (Dds_sameEntity(&config->writers[index].entity, entity))
        {
            result = index;
        }
    }
    return result;
}

/**
 * @brief Write the RTPS header at the start of the datagram.
 * @param[in] dds Participant whose prefix is written.
 * @return Number of bytes written.
 */
static uint32_t Dds_writeHeader(Dds_Type * dds)
{
    dds->datagram[0] = 'R';
    dds->datagram[1] = 'T';
    dds->datagram[2] = 'P';
    dds->datagram[3] = 'S';
    dds->datagram[4] = 2U; /* protocol version major */
    dds->datagram[5] = 3U; /* protocol version minor */
    dds->datagram[6] = 0x01U; /* vendor id: this stack */
    dds->datagram[7] = 0x00U;
    (void)memcpy(&dds->datagram[8], dds->config->prefix.bytes, 12U);
    return DDS_HEADER_SIZE;
}

/**
 * @brief Start a submessage in the datagram.
 * @param[in,out] dds Participant whose datagram is written.
 * @param[in] position Offset where the submessage starts.
 * @param[in] kind Submessage kind.
 * @param[in] length Number of body bytes.
 * @return Offset of the body.
 */
static uint32_t Dds_startSubmessage(Dds_Type * dds, uint32_t position, uint8_t kind, uint16_t length)
{
    dds->datagram[position] = kind;
    dds->datagram[position + 1U] = DDS_FLAG_BIG_ENDIAN;
    Dds_writeBe16(&dds->datagram[position + 2U], length);
    return position + DDS_SUBHEADER_SIZE;
}

/**
 * @brief Build and send a DATA submessage for one sample to one locator.
 * @return The result of the transport.
 * @param[in] dds Participant.
 * @param[in] remote Index of the remote endpoint.
 * @param[in] writer Index of the writer.
 * @param[in] readerEntity Entity identifier of the reader.
 * @param[out] sequence Sequence number read.
 * @param[in] data Sample bytes.
 * @param[in] length Number of bytes.
 */
static Core_ErrorType Dds_sendData(Dds_Type * dds, const Dds_RemoteType * remote, uint16_t writer,
                                   const Dds_EntityIdType * readerEntity, Dds_SequenceType sequence,
                                   const uint8_t * data, uint16_t length)
{
    const uint32_t header = Dds_writeHeader(dds);
    const uint32_t body = Dds_startSubmessage(dds, header, DDS_DATA,
                                              (uint16_t)(DDS_DATA_INLINE_SIZE + length));

    Dds_writeBe16(&dds->datagram[body], 0U); /* extra flags */
    Dds_writeBe16(&dds->datagram[body + 2U], DDS_DATA_INLINE_SIZE); /* octets to inline QoS */
    (void)memcpy(&dds->datagram[body + 4U], readerEntity->key, 3U);
    dds->datagram[body + 7U] = readerEntity->kind;
    (void)memcpy(&dds->datagram[body + 8U], dds->config->writers[writer].entity.key, 3U);
    dds->datagram[body + 11U] = dds->config->writers[writer].entity.kind;
    Dds_writeSequence(&dds->datagram[body + 12U], sequence);
    (void)memcpy(&dds->datagram[body + DDS_DATA_INLINE_SIZE], data, length);
    return dds->config->send(dds->config->context, &remote->locator, dds->datagram,
                             header + DDS_SUBHEADER_SIZE + DDS_DATA_INLINE_SIZE + length);
}

/**
 * @brief Build and send a HEARTBEAT submessage of a writer to one locator.
 * @param[in] dds Participant.
 * @param[in] remote Index of the remote endpoint.
 * @param[in] writer Index of the writer.
 * @param[out] first First sequence number.
 * @param[out] last Last sequence number.
 */
static Core_ErrorType Dds_sendHeartbeat(Dds_Type * dds, const Dds_RemoteType * remote, uint16_t writer,
                                        Dds_SequenceType first, Dds_SequenceType last)
{
    const Dds_WriterConfigType * config = &dds->config->writers[writer];
    const uint32_t header = Dds_writeHeader(dds);
    const uint32_t body = Dds_startSubmessage(dds, header, DDS_HEARTBEAT, DDS_HEARTBEAT_SIZE);

    (void)memcpy(&dds->datagram[body], remote->guid.entity.key, 3U);
    dds->datagram[body + 3U] = remote->guid.entity.kind;
    (void)memcpy(&dds->datagram[body + 4U], config->entity.key, 3U);
    dds->datagram[body + 7U] = config->entity.kind;
    Dds_writeSequence(&dds->datagram[body + 8U], first);
    Dds_writeSequence(&dds->datagram[body + 16U], last);
    Dds_writeBe32(&dds->datagram[body + 24U], dds->writers[writer].stats.heartbeats + 1U);
    dds->writers[writer].stats.heartbeats++;
    return dds->config->send(dds->config->context, &remote->locator, dds->datagram,
                             header + DDS_SUBHEADER_SIZE + DDS_HEARTBEAT_SIZE);
}

/**
 * @brief Build and send an ACKNACK submessage of a reader to one remote writer.
 * @param[in] first First sequence number the reader still wants.
 * @param[in] count Number of consecutive sequence numbers wanted, 1 to DDS_BITMAP_BITS.
 * @param[in] dds Participant.
 * @param[in] reader Index of the reader.
 * @param[in] remoteIndex Index of the remote endpoint.
 */
static Core_ErrorType Dds_sendAcknack(Dds_Type * dds, uint16_t reader, uint16_t remoteIndex,
                                      Dds_SequenceType first, uint32_t count)
{
    const Dds_RemoteType * remote = &dds->config->readers[reader].remotes[remoteIndex];
    const uint32_t header = Dds_writeHeader(dds);
    const uint32_t body = Dds_startSubmessage(dds, header, DDS_ACKNACK, DDS_ACKNACK_SIZE);
    uint32_t bits = 0UL;
    uint32_t index;

    for (index = 0U; index < count; index++)
    {
        bits |= (1UL << index);
    }
    (void)memcpy(&dds->datagram[body], dds->config->readers[reader].entity.key, 3U);
    dds->datagram[body + 3U] = dds->config->readers[reader].entity.kind;
    (void)memcpy(&dds->datagram[body + 4U], remote->guid.entity.key, 3U);
    dds->datagram[body + 7U] = remote->guid.entity.kind;
    Dds_writeSequence(&dds->datagram[body + 8U], first);
    Dds_writeBe32(&dds->datagram[body + 16U], DDS_BITMAP_BITS);
    Dds_writeBe32(&dds->datagram[body + 20U], bits);
    Dds_writeBe32(&dds->datagram[body + 24U], 1UL); /* count: the reply is expected */
    return dds->config->send(dds->config->context, &remote->locator, dds->datagram,
                             header + DDS_SUBHEADER_SIZE + DDS_ACKNACK_SIZE);
}

/**
 * @brief Whether a writer keeps a history (reliable, or transient local).
 * @param[in] config Configuration.
 */
static uint8_t Dds_keepsHistory(const Dds_WriterConfigType * config)
{
    return ((config->reliability == DDS_RELIABLE) || (config->durability == DDS_TRANSIENT_LOCAL)) ? 1U : 0U;
}

/**
 * @brief Store a sample in the history of a writer (ring of DDS_HISTORY_MAX).
 * @param[in] writer Index of the writer.
 * @param[out] sequence Sequence number read.
 * @param[in] data Sample bytes.
 * @param[in] length Number of bytes.
 */
static void Dds_remember(Dds_WriterType * writer, Dds_SequenceType sequence, const uint8_t * data, uint16_t length)
{
    const uint16_t slot = (uint16_t)(sequence % DDS_HISTORY_MAX);

    writer->history[slot].used = 1U;
    writer->history[slot].sequence = sequence;
    writer->history[slot].length = length;
    (void)memcpy(writer->history[slot].data, data, length);
}

/**
 * @brief Oldest and newest sequence numbers a history holds.
 * @param[out] first First sequence number, zero when the history is empty.
 * @param[out] last Last sequence number, zero when the history is empty.
 * @param[in] writer Index of the writer.
 */
static void Dds_historyRange(const Dds_WriterType * writer, Dds_SequenceType * first, Dds_SequenceType * last)
{
    uint16_t slot;

    *first = 0UL;
    *last = 0UL;
    for (slot = 0U; slot < DDS_HISTORY_MAX; slot++)
    {
        if (writer->history[slot].used != 0U)
        {
            if ((*first == 0UL) || (writer->history[slot].sequence < *first))
            {
                *first = writer->history[slot].sequence;
            }
            if (writer->history[slot].sequence > *last)
            {
                *last = writer->history[slot].sequence;
            }
        }
    }
}

/**
 * @brief Deliver a sample to the listener of a reader.
 * @param[in] dds Participant.
 * @param[in] reader Index of the reader.
 * @param[in] remoteIndex Index of the remote endpoint.
 * @param[in] data Sample bytes.
 * @param[in] length Number of bytes.
 */
static void Dds_deliver(Dds_Type * dds, uint16_t reader, uint16_t remoteIndex, const uint8_t * data, uint32_t length)
{
    const Dds_ReaderConfigType * config = &dds->config->readers[reader];

    dds->readers[reader].stats.delivered++;
    config->listener(config->context, remoteIndex, data, length);
}

/**
 * @brief Process a DATA submessage.
 * @return CORE_E_OK when the submessage was handled, CORE_E_OUT_OF_RANGE when it did not parse.
 * @param[in] dds Participant.
 * @param[in] prefix GUID prefix of the sender.
 * @param[in] body Submessage body.
 * @param[in] length Number of bytes.
 */
static Core_ErrorType Dds_onData(Dds_Type * dds, const Dds_GuidPrefixType * prefix, const uint8_t * body, uint32_t length)
{
    Core_ErrorType result;
    Dds_GuidType guid;
    Dds_SequenceType sequence;
    uint16_t reader;
    uint16_t remote;

    if ((length < DDS_DATA_INLINE_SIZE) || (Dds_readBe16(&body[2]) != DDS_DATA_INLINE_SIZE) ||
        (Dds_readSequence(&body[12], &sequence) == 0U))
    {
        dds->rejected++;
        result = CORE_E_OUT_OF_RANGE;
    }
    else
    {
        /* The reader id names the local reader; the writer id names the remote. */
        guid.prefix = *prefix;
        (void)memcpy(guid.entity.key, &body[4], 3U);
        guid.entity.kind = body[7];
        reader = Dds_findReader(dds->config, &guid.entity);
        (void)memcpy(guid.entity.key, &body[8], 3U);
        guid.entity.kind = body[11];
        remote = (uint16_t)dds->config->readerCount;
        if (reader < dds->config->readerCount)
        {
            remote = Dds_findRemote(&dds->config->readers[reader], &guid);
        }
        if ((reader >= dds->config->readerCount) || (remote >= dds->config->readers[reader].remoteCount))
        {
            dds->rejected++;
            result = CORE_E_OUT_OF_RANGE;
        }
        else
        {
            Dds_RemoteStateType * state = &dds->readers[reader].remotes[remote];
            const uint32_t payloadLength = length - DDS_DATA_INLINE_SIZE;

            state->seen = 1U;
            state->silentTicks = 0UL;
            dds->readers[reader].stats.received++;
            if (dds->config->readers[reader].reliability == DDS_BEST_EFFORT)
            {
                Dds_deliver(dds, reader, remote, &body[DDS_DATA_INLINE_SIZE], payloadLength);
            }
            else if (sequence < state->expected)
            {
                dds->readers[reader].stats.duplicates++;
            }
            else if (sequence == state->expected)
            {
                Dds_deliver(dds, reader, remote, &body[DDS_DATA_INLINE_SIZE], payloadLength);
                state->expected++;
            }
            else
            {
                /* A gap: ask for everything up to this sample; the sample
                 * itself comes again with the retransmission. */
                dds->readers[reader].stats.gaps++;
                (void)Dds_sendAcknack(dds, reader, remote, state->expected, sequence - state->expected + 1UL);
            }
            result = CORE_E_OK;
        }
    }
    return result;
}

/**
 * @brief Process a HEARTBEAT submessage.
 * @param[in] dds Participant.
 * @param[in] prefix GUID prefix of the sender.
 * @param[in] body Submessage body.
 * @param[in] length Number of bytes.
 */
static void Dds_onHeartbeat(Dds_Type * dds, const Dds_GuidPrefixType * prefix, const uint8_t * body, uint32_t length)
{
    Dds_GuidType guid;
    Dds_SequenceType first;
    Dds_SequenceType last;
    uint16_t reader;
    uint16_t remote = 0U;

    if ((length >= DDS_HEARTBEAT_SIZE) && (Dds_readSequence(&body[8], &first) != 0U) &&
        (Dds_readSequence(&body[16], &last) != 0U))
    {
        guid.prefix = *prefix;
        (void)memcpy(guid.entity.key, &body[4], 3U);
        guid.entity.kind = body[7];
        for (reader = 0U; reader < dds->config->readerCount; reader++)
        {
            remote = Dds_findRemote(&dds->config->readers[reader], &guid);
            if ((remote < dds->config->readers[reader].remoteCount) &&
                (dds->config->readers[reader].reliability == DDS_RELIABLE))
            {
                Dds_RemoteStateType * state = &dds->readers[reader].remotes[remote];

                state->seen = 1U;
                state->silentTicks = 0UL;
                if (state->expected < first)
                {
                    state->expected = first; /* older samples are gone */
                }
                if (state->expected <= last)
                {
                    dds->readers[reader].stats.gaps++;
                    (void)Dds_sendAcknack(dds, reader, remote, state->expected, last - state->expected + 1UL);
                }
            }
        }
    }
    else
    {
        dds->rejected++;
    }
}

/**
 * @brief Process a GAP submessage.
 * @param[in] dds Participant.
 * @param[in] prefix GUID prefix of the sender.
 * @param[in] body Submessage body.
 * @param[in] length Number of bytes.
 */
static void Dds_onGap(Dds_Type * dds, const Dds_GuidPrefixType * prefix, const uint8_t * body, uint32_t length)
{
    Dds_GuidType guid;
    Dds_SequenceType start;
    uint16_t reader;
    uint16_t remote = 0U;

    if ((length >= DDS_GAP_SIZE) && (Dds_readSequence(&body[8], &start) != 0U))
    {
        guid.prefix = *prefix;
        (void)memcpy(guid.entity.key, &body[4], 3U);
        guid.entity.kind = body[7];
        for (reader = 0U; reader < dds->config->readerCount; reader++)
        {
            remote = Dds_findRemote(&dds->config->readers[reader], &guid);
            if ((remote < dds->config->readers[reader].remoteCount) &&
                (start > dds->readers[reader].remotes[remote].expected))
            {
                dds->readers[reader].remotes[remote].expected = start;
            }
        }
    }
    else
    {
        dds->rejected++;
    }
}

/**
 * @brief Process an ACKNACK submessage: retransmit what the bitmap names.
 * @param[in] dds Participant.
 * @param[in] from Locator of the sender.
 * @param[in] body Submessage body.
 * @param[in] length Number of bytes.
 */
static void Dds_onAcknack(Dds_Type * dds, const Dds_LocatorType * from, const uint8_t * body, uint32_t length)
{
    Dds_EntityIdType writerEntity;
    Dds_EntityIdType readerEntity;
    Dds_SequenceType base;
    uint32_t bits;
    uint32_t index;
    uint16_t writer;

    if (length >= DDS_ACKNACK_SIZE)
    {
        (void)memcpy(readerEntity.key, &body[0], 3U);
        readerEntity.kind = body[3];
        (void)memcpy(writerEntity.key, &body[4], 3U);
        writerEntity.kind = body[7];
        writer = Dds_findWriter(dds->config, &writerEntity);
        if ((writer < dds->config->writerCount) && (Dds_readSequence(&body[8], &base) != 0U))
        {
            bits = Dds_readBe32(&body[20]);
            for (index = 0U; (index < DDS_BITMAP_BITS) && (index < 32U); index++)
            {
                if ((bits & (1UL << index)) != 0UL)
                {
                    const Dds_SequenceType sequence = base + index;
                    const uint16_t slot = (uint16_t)(sequence % DDS_HISTORY_MAX);

                    if ((dds->writers[writer].history[slot].used != 0U) &&
                        (dds->writers[writer].history[slot].sequence == sequence))
                    {
                        Dds_RemoteType remote;

                        remote.guid.prefix = dds->config->prefix;
                        remote.locator = *from;
                        if (Dds_sendData(dds, &remote, writer, &readerEntity, sequence,
                                         dds->writers[writer].history[slot].data,
                                         dds->writers[writer].history[slot].length) == CORE_E_OK)
                        {
                            dds->writers[writer].stats.retransmissions++;
                        }
                    }
                }
            }
        }
        else
        {
            dds->rejected++;
        }
    }
    else
    {
        dds->rejected++;
    }
}

/**
 * @brief Send callback of an Sm binding: writes through the bound writer.
 * @param[in] context Context of the transport or the binding.
 * @param[in] message Serialized Sm message.
 * @param[in] length Number of bytes.
 */
static Core_ErrorType Dds_bindingSend(void * context, const uint8_t * message, uint32_t length)
{
    const Dds_BindingLinkType * link = (const Dds_BindingLinkType *)context;

    return Dds_Write(link->dds, link->writer, message, length);
}

/**
 * @brief Check that the configuration holds.
 * @return CORE_E_OK when every writer and reader is well formed.
 * @param[in] config Configuration.
 */
static Core_ErrorType Dds_checkConfig(const Dds_ConfigType * config)
{
    Core_ErrorType result = CORE_E_OK;
    uint16_t index;

    for (index = 0U; (index < config->writerCount) && (result == CORE_E_OK); index++)
    {
        const Dds_WriterConfigType * writer = &config->writers[index];

        if ((writer->entity.kind != 0x03U) || (writer->remoteCount > DDS_PEER_MAX) ||
            ((writer->remoteCount > 0U) && (writer->remotes == NULL)))
        {
            result = CORE_E_INVALID_ARG;
        }
    }
    for (index = 0U; (index < config->readerCount) && (result == CORE_E_OK); index++)
    {
        const Dds_ReaderConfigType * reader = &config->readers[index];

        if ((reader->entity.kind != 0x04U) || (reader->remoteCount == 0U) || (reader->remoteCount > DDS_PEER_MAX) ||
            (reader->remotes == NULL) || (reader->listener == NULL))
        {
            result = CORE_E_INVALID_ARG;
        }
    }
    return result;
}

/* ----------------------------------------------------------------------- */
/* Public services                                                         */
/* ----------------------------------------------------------------------- */

Core_ErrorType Dds_Init(Dds_Type * dds, const Dds_ConfigType * config)
{
    Core_ErrorType result;

    if ((dds == NULL) || (config == NULL))
    {
        result = CORE_E_INVALID_ARG;
    }
    else if ((config->send == NULL) || (config->writerCount > DDS_WRITER_MAX) ||
             (config->readerCount > DDS_READER_MAX) ||
             (((config->writerCount != 0U) || (config->readerCount != 0U)) && (config->heartbeatTicks == 0U)) ||
             (((config->writerCount != 0U) && (config->writers == NULL))) ||
             ((config->readerCount != 0U) && (config->readers == NULL)))
    {
        result = CORE_E_INVALID_ARG;
    }
    else
    {
        result = Dds_checkConfig(config);
    }
    if (result == CORE_E_OK)
    {
        uint16_t index;

        (void)memset(dds->writers, 0, sizeof(dds->writers));
        (void)memset(dds->readers, 0, sizeof(dds->readers));
        for (index = 0U; index < DDS_READER_MAX; index++)
        {
            uint16_t remote;

            if (index < config->readerCount)
            {
                for (remote = 0U; remote < DDS_PEER_MAX; remote++)
                {
                    dds->readers[index].remotes[remote].expected = DDS_FIRST_SEQUENCE;
                }
            }
        }
        dds->rejected = 0UL;
        dds->config = config;
    }
    return result;
}

Core_ErrorType Dds_DeInit(Dds_Type * dds)
{
    Core_ErrorType result;

    if (dds == NULL)
    {
        result = CORE_E_INVALID_ARG;
    }
    else
    {
        dds->config = NULL;
        result = CORE_E_OK;
    }
    return result;
}

Core_ErrorType Dds_Write(Dds_Type * dds, uint16_t writer, const uint8_t * data, uint32_t length)
{
    Core_ErrorType result;

    if (dds == NULL)
    {
        result = CORE_E_INVALID_ARG;
    }
    else if (dds->config == NULL)
    {
        result = CORE_E_NOT_INITIALIZED;
    }
    else if (data == NULL)
    {
        result = CORE_E_INVALID_ARG;
    }
    else if (writer >= dds->config->writerCount)
    {
        result = CORE_E_NOT_FOUND;
    }
    else if ((length == 0UL) || (length > DDS_PAYLOAD_MAX))
    {
        result = CORE_E_OUT_OF_RANGE;
    }
    else
    {
        const Dds_WriterConfigType * config = &dds->config->writers[writer];
        const Dds_SequenceType sequence = dds->writers[writer].sequence + DDS_FIRST_SEQUENCE;
        uint16_t remote;

        result = CORE_E_OK;
        for (remote = 0U; (remote < config->remoteCount) && (result == CORE_E_OK); remote++)
        {
            result = Dds_sendData(dds, &config->remotes[remote], writer, &config->remotes[remote].guid.entity,
                                  sequence, data, (uint16_t)length);
        }
        if (result == CORE_E_OK)
        {
            dds->writers[writer].sequence = sequence;
            dds->writers[writer].stats.samples++;
            if (Dds_keepsHistory(config) != 0U)
            {
                Dds_remember(&dds->writers[writer], sequence, data, (uint16_t)length);
            }
        }
    }
    return result;
}

Core_ErrorType Dds_Receive(Dds_Type * dds, const Dds_LocatorType * from, const uint8_t * data, uint32_t length)
{
    Core_ErrorType result;

    if ((dds == NULL) || (from == NULL) || (data == NULL))
    {
        result = CORE_E_INVALID_ARG;
    }
    else if (dds->config == NULL)
    {
        result = CORE_E_NOT_INITIALIZED;
    }
    else if (length > DDS_DATAGRAM_MAX)
    {
        result = CORE_E_OUT_OF_RANGE;
    }
    else if (length >= DDS_HEADER_SIZE)
    {
        Dds_GuidPrefixType prefix;
        uint32_t position = DDS_HEADER_SIZE;

        if ((memcmp(data, "RTPS", 4U) != 0) || (data[4] != 2U))
        {
            dds->rejected++;
            result = CORE_E_OUT_OF_RANGE;
        }
        else
        {
            (void)memcpy(prefix.bytes, &data[8], 12U);
            result = CORE_E_OK;
            while (position + DDS_SUBHEADER_SIZE <= length)
            {
                const uint8_t kind = data[position];
                const uint16_t bodyLength = Dds_readBe16(&data[position + 2U]);
                const uint32_t body = position + DDS_SUBHEADER_SIZE;

                if (((data[position + 1U] & DDS_FLAG_LITTLE_ENDIAN) != 0U) || (body + bodyLength > length))
                {
                    dds->rejected++;
                    break;
                }
                switch (kind)
                {
                    case DDS_DATA:
                        (void)Dds_onData(dds, &prefix, &data[body], bodyLength);
                        break;
                    case DDS_HEARTBEAT:
                        Dds_onHeartbeat(dds, &prefix, &data[body], bodyLength);
                        break;
                    case DDS_GAP:
                        Dds_onGap(dds, &prefix, &data[body], bodyLength);
                        break;
                    case DDS_ACKNACK:
                        Dds_onAcknack(dds, from, &data[body], bodyLength);
                        break;
                    default:
                        /* INFO_TS, INFO_DST and the like are not needed here. */
                        break;
                }
                position = body + bodyLength;
            }
        }
    }
    else
    {
        dds->rejected++;
        result = CORE_E_OUT_OF_RANGE;
    }
    return result;
}

Core_ErrorType Dds_MainFunction(Dds_Type * dds)
{
    Core_ErrorType result;

    if (dds == NULL)
    {
        result = CORE_E_INVALID_ARG;
    }
    else if (dds->config == NULL)
    {
        result = CORE_E_NOT_INITIALIZED;
    }
    else
    {
        uint16_t index;

        result = CORE_E_OK;
        if (dds->config->receive != NULL)
        {
            Dds_LocatorType from;
            uint32_t count = dds->config->receive(dds->config->context, &from, dds->rxDatagram, DDS_DATAGRAM_MAX);

            while (count > 0UL)
            {
                (void)Dds_Receive(dds, &from, dds->rxDatagram, count);
                count = dds->config->receive(dds->config->context, &from, dds->rxDatagram, DDS_DATAGRAM_MAX);
            }
        }
        for (index = 0U; index < dds->config->writerCount; index++)
        {
            Dds_WriterType * writer = &dds->writers[index];

            if (dds->config->writers[index].reliability == DDS_RELIABLE)
            {
                writer->heartbeatTicks++;
                if (writer->heartbeatTicks >= dds->config->heartbeatTicks)
                {
                    Dds_SequenceType first;
                    Dds_SequenceType last;
                    uint16_t remote;

                    writer->heartbeatTicks = 0UL;
                    Dds_historyRange(writer, &first, &last);
                    if (last > 0UL)
                    {
                        for (remote = 0U; remote < dds->config->writers[index].remoteCount; remote++)
                        {
                            (void)Dds_sendHeartbeat(dds, &dds->config->writers[index].remotes[remote], index, first, last);
                        }
                    }
                }
            }
        }
        for (index = 0U; index < dds->config->readerCount; index++)
        {
            const Dds_ReaderConfigType * reader = &dds->config->readers[index];
            uint16_t remote;

            if (reader->deadlineTicks > 0UL)
            {
                for (remote = 0U; remote < reader->remoteCount; remote++)
                {
                    Dds_RemoteStateType * state = &dds->readers[index].remotes[remote];

                    if (state->seen != 0U)
                    {
                        state->silentTicks++;
                        if (state->silentTicks >= reader->deadlineTicks)
                        {
                            state->silentTicks = 0UL;
                            dds->readers[index].stats.deadlinesMissed++;
                            if (reader->status != NULL)
                            {
                                reader->status(reader->context, DDS_DEADLINE_MISSED);
                            }
                        }
                    }
                }
            }
        }
    }
    return result;
}

Core_ErrorType Dds_GetWriterStats(Dds_Type * dds, uint16_t writer, Dds_WriterStatsType * stats)
{
    Core_ErrorType result;

    if ((dds == NULL) || (stats == NULL))
    {
        result = CORE_E_INVALID_ARG;
    }
    else if (dds->config == NULL)
    {
        result = CORE_E_NOT_INITIALIZED;
    }
    else if (writer >= dds->config->writerCount)
    {
        result = CORE_E_NOT_FOUND;
    }
    else
    {
        *stats = dds->writers[writer].stats;
        result = CORE_E_OK;
    }
    return result;
}

Core_ErrorType Dds_GetReaderStats(Dds_Type * dds, uint16_t reader, Dds_ReaderStatsType * stats)
{
    Core_ErrorType result;

    if ((dds == NULL) || (stats == NULL))
    {
        result = CORE_E_INVALID_ARG;
    }
    else if (dds->config == NULL)
    {
        result = CORE_E_NOT_INITIALIZED;
    }
    else if (reader >= dds->config->readerCount)
    {
        result = CORE_E_NOT_FOUND;
    }
    else
    {
        *stats = dds->readers[reader].stats;
        result = CORE_E_OK;
    }
    return result;
}

Core_ErrorType Dds_BindingInit(Sm_BindingType * binding, Dds_Type * dds, uint16_t writer)
{
    Core_ErrorType result;

    if ((binding == NULL) || (dds == NULL))
    {
        result = CORE_E_INVALID_ARG;
    }
    else if (dds->config == NULL)
    {
        result = CORE_E_NOT_INITIALIZED;
    }
    else if (writer >= dds->config->writerCount)
    {
        result = CORE_E_NOT_FOUND;
    }
    else
    {
        dds->links[writer].dds = dds;
        dds->links[writer].writer = writer;
        result = Sm_BindingInit(binding, Dds_bindingSend, &dds->links[writer]);
    }
    return result;
}

void Dds_ForwardToBinding(void * context, uint16_t writer, const uint8_t * data, uint32_t length)
{
    (void)writer;
    (void)Sm_BindingReceive((Sm_BindingType *)context, data, length);
}
