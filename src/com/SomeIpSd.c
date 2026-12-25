/**
 * @file SomeIpSd.c
 * @module SomeIpSd
 * @brief SOME/IP service discovery: announce, find, subscribe.
 * @description
 *   Messages are built with the SomeIp writer: header placeholder, flags,
 *   entries, options; the length field and the option references are
 *   patched before the message is handed to the transport. Received
 *   messages are parsed the same way; the number of entries follows from
 *   the options array length. Every phase is driven by tick timers.
 * @srs SRS_SomeIpSd_00002, SRS_SomeIpSd_00003, SRS_SomeIpSd_00004,
 *      SRS_SomeIpSd_00005, SRS_SomeIpSd_00006, SRS_SomeIpSd_00007,
 *      SRS_SomeIpSd_00008, SRS_SomeIpSd_00009, SRS_SomeIpSd_00010,
 *      SRS_SomeIpSd_00011
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */
#include <string.h>

#include "Sm.h"
#include "SomeIp.h"
#include "SomeIpSd.h"

/* ----------------------------------------------------------------------- */
/* Lookup                                                                  */
/* ----------------------------------------------------------------------- */

/**
 * @brief Finds a provided service by its number.
 * @param sd Agent to search.
 * @param service Service number.
 * @return The service, or NULL.
 */
static SomeIpSd_ProvidedServiceType * Sd_findProvided(SomeIpSdType * sd, uint16_t service)
{
    SomeIpSd_ProvidedServiceType * found = NULL;

    for (uint32_t index = 0U; index < SOMEIPSD_PROVIDED_MAX; index++)
    {
        if ((sd->provided[index].used != 0U) && (sd->provided[index].service == service))
        {
            found = &sd->provided[index];
            break;
        }
    }

    return found;
}

/**
 * @brief Finds a used service by its number.
 * @param sd Agent to search.
 * @param service Service number.
 * @return The service, or NULL.
 */
static SomeIpSd_RequiredServiceType * Sd_findRequired(SomeIpSdType * sd, uint16_t service)
{
    SomeIpSd_RequiredServiceType * found = NULL;

    for (uint32_t index = 0U; index < SOMEIPSD_REQUIRED_MAX; index++)
    {
        if ((sd->required[index].used != 0U) && (sd->required[index].service == service))
        {
            found = &sd->required[index];
            break;
        }
    }

    return found;
}

/**
 * @brief Finds an event group of a provided service.
 * @param provided Service to search.
 * @param eventgroup Event group number.
 * @return The group, or NULL.
 */
static SomeIpSd_ProvidedEventgroupType * Sd_findProvidedGroup(SomeIpSd_ProvidedServiceType * provided,
                                                              uint16_t eventgroup)
{
    SomeIpSd_ProvidedEventgroupType * found = NULL;

    for (uint32_t index = 0U; index < SOMEIPSD_PROVIDED_EVENTGROUP_MAX; index++)
    {
        if ((provided->eventgroups[index].used != 0U) && (provided->eventgroups[index].id == eventgroup))
        {
            found = &provided->eventgroups[index];
            break;
        }
    }

    return found;
}

/**
 * @brief Finds an event group of a used service.
 * @param required Service to search.
 * @param eventgroup Event group number.
 * @return The group, or NULL.
 */
static SomeIpSd_RequiredEventgroupType * Sd_findRequiredGroup(SomeIpSd_RequiredServiceType * required,
                                                              uint16_t eventgroup)
{
    SomeIpSd_RequiredEventgroupType * found = NULL;

    for (uint32_t index = 0U; index < SOMEIPSD_REQUIRED_EVENTGROUP_MAX; index++)
    {
        if ((required->eventgroups[index].used != 0U) && (required->eventgroups[index].id == eventgroup))
        {
            found = &required->eventgroups[index];
            break;
        }
    }

    return found;
}

/**
 * @brief Finds a known client of a provided service by its address.
 * @param provided Service with the client table.
 * @param address[4] Address written into the subscribe options.
 * @return The client, or NULL.
 */
static SomeIpSd_KnownClientType * Sd_findClient(SomeIpSd_ProvidedServiceType * provided, const uint8_t address[4])
{
    SomeIpSd_KnownClientType * found = NULL;

    for (uint32_t index = 0U; index < SOMEIPSD_KNOWN_CLIENT_MAX; index++)
    {
        if ((provided->clients[index].used != 0U) && (memcmp(provided->clients[index].address, address, 4U) == 0))
        {
            found = &provided->clients[index];
            break;
        }
    }

    return found;
}

/**
 * @brief Finds a granted subscription of a provided service.
 * @param provided Service with the subscription table.
 * @param clientId Client of the subscription.
 * @param eventgroup Event group of the subscription.
 * @return The subscription, or NULL.
 */
static SomeIpSd_ServerSubscriptionType * Sd_findSubscription(SomeIpSd_ProvidedServiceType * provided,
                                                              uint16_t clientId, uint16_t eventgroup)
{
    SomeIpSd_ServerSubscriptionType * found = NULL;

    for (uint32_t index = 0U; index < SOMEIPSD_SERVER_SUBSCRIPTION_MAX; index++)
    {
        if ((provided->subscriptions[index].used != 0U) && (provided->subscriptions[index].clientId == clientId)
            && (provided->subscriptions[index].eventgroup == eventgroup))
        {
            found = &provided->subscriptions[index];
            break;
        }
    }

    return found;
}

/**
 * @brief Removes a client from the skeleton when its last subscription ended.
 * @param provided Service with the subscriptions.
 * @param clientId Client to check.
 */
static void Sd_releaseClient(SomeIpSd_ProvidedServiceType * provided, uint16_t clientId)
{
    uint8_t stillSubscribed = 0U;

    for (uint32_t index = 0U; index < SOMEIPSD_SERVER_SUBSCRIPTION_MAX; index++)
    {
        if ((provided->subscriptions[index].used != 0U) && (provided->subscriptions[index].clientId == clientId))
        {
            stillSubscribed = 1U;
        }
    }

    if (stillSubscribed == 0U)
    {
        (void)Sm_SkeletonRemoveClient(provided->skeleton, clientId);
    }
}

/* ----------------------------------------------------------------------- */
/* Message builder                                                         */
/* ----------------------------------------------------------------------- */

/** Builder of one discovery message. */
typedef struct
{
    SomeIp_WriterType writer; /* Writer over the message buffer. */
    uint32_t entryPosition[SOMEIPSD_ENTRY_MAX]; /* Position of every entry, for the option reference. */
    uint32_t entryCount; /* Entries written so far. */
    uint32_t optionsStart; /* Position of the options array length field, 0 when none. */
} Sd_BuilderType;

/**
 * @brief Starts a message: header placeholder and flags.
 * @param builder Builder to initialize.
 * @param buffer Message buffer.
 * @param size Size of the buffer.
 * @param flags Flags byte.
 * @return CORE_E_OK, or CORE_E_OUT_OF_RANGE when the buffer is too small.
 */
static Core_ErrorType Sd_builderStart(Sd_BuilderType * builder, uint8_t * buffer, uint32_t size, uint8_t flags)
{
    Core_ErrorType result = SomeIp_WriterStart(&builder->writer, buffer, size);

    builder->entryCount = 0U;
    builder->optionsStart = 0U;
    for (uint32_t index = 0U; index < SOMEIPSD_ENTRY_MAX; index++)
    {
        builder->entryPosition[index] = 0U;
    }
    for (uint32_t index = 0U; (index < SOMEIP_HEADER_SIZE) && (result == CORE_E_OK); index++)
    {
        result = SomeIp_WriteUint8(&builder->writer, 0U); /* Header placeholder. */
    }
    if (result == CORE_E_OK)
    {
        result = SomeIp_WriteUint8(&builder->writer, flags);
    }
    for (uint32_t index = 0U; (index < 3U) && (result == CORE_E_OK); index++)
    {
        result = SomeIp_WriteUint8(&builder->writer, 0U); /* Reserved. */
    }

    return result;
}

/**
 * @brief Appends an entry without an option reference.
 * @param builder Builder to write to.
 * @param kind Kind of the entry.
 * @param service Service number.
 * @param instance Instance number.
 * @param majorVersion Major version.
 * @param ttl Time to live in seconds.
 * @param eventgroup Event group, written into the reserved bytes of a subscribe.
 * @return CORE_E_OK, CORE_E_RESOURCE_UNAVAILABLE when the entry table is full,
 *         CORE_E_OUT_OF_RANGE when the buffer is full.
 */
static Core_ErrorType Sd_builderEntry(Sd_BuilderType * builder, uint8_t kind, uint16_t service, uint16_t instance,
                                      uint8_t majorVersion, uint32_t ttl, uint16_t eventgroup)
{
    Core_ErrorType result = CORE_E_RESOURCE_UNAVAILABLE;
    SomeIp_WriterType * writer = &builder->writer;

    if (builder->entryCount < SOMEIPSD_ENTRY_MAX)
    {
        result = SomeIp_WriteUint8(writer, kind);
        if (result == CORE_E_OK)
        {
            result = SomeIp_WriteUint8(writer, 0U); /* Option count, patched later. */
        }
        if (result == CORE_E_OK)
        {
            result = SomeIp_WriteUint8(writer, 0U); /* Option index, patched later. */
        }
        if (result == CORE_E_OK)
        {
            result = SomeIp_WriteUint16(writer, service);
        }
        if (result == CORE_E_OK)
        {
            result = SomeIp_WriteUint16(writer, instance);
        }
        if (result == CORE_E_OK)
        {
            result = SomeIp_WriteUint8(writer, majorVersion);
        }
        if (result == CORE_E_OK)
        {
            result = SomeIp_WriteUint8(writer, (uint8_t)((ttl >> 16) & 0xFFU));
        }
        if (result == CORE_E_OK)
        {
            result = SomeIp_WriteUint8(writer, (uint8_t)((ttl >> 8) & 0xFFU));
        }
        if (result == CORE_E_OK)
        {
            result = SomeIp_WriteUint8(writer, (uint8_t)(ttl & 0xFFU));
        }
        /* Reserved: 40 bits; the event group of a subscribe sits in the first 16. */
        for (uint32_t index = 0U; (index < 5U) && (result == CORE_E_OK); index++)
        {
            uint8_t value = 0U;

            if (index == 0U)
            {
                value = (uint8_t)(eventgroup >> 8);
            }
            else if (index == 1U)
            {
                value = (uint8_t)(eventgroup & 0xFFU);
            }
            result = SomeIp_WriteUint8(writer, value);
        }

        if (result == CORE_E_OK)
        {
            builder->entryPosition[builder->entryCount] = writer->position - SOMEIPSD_ENTRY_SIZE;
            builder->entryCount++;
        }
    }

    return result;
}

/**
 * @brief Appends an IPv4 option, or reuses an identical one already written.
 * @param builder Builder to write to.
 * @param kind Kind of the option.
 * @param address[4] IPv4 address.
 * @param port Port.
 * @param index Resulting index in the options array.
 * @return CORE_E_OK, CORE_E_OUT_OF_RANGE when the buffer is full.
 */
static Core_ErrorType Sd_builderOption(Sd_BuilderType * builder, uint8_t kind, const uint8_t address[4],
                                       uint16_t port, uint8_t * index)
{
    const uint32_t optionSize = 4U + SOMEIPSD_IPV4_OPTION_PAYLOAD;
    uint8_t * buffer = builder->writer.buffer;
    uint32_t position;
    Core_ErrorType result = CORE_E_OK;

    if (builder->optionsStart == 0U)
    {
        builder->optionsStart = builder->writer.position;
        /* Placeholder for the options array length. */
        for (uint32_t byte = 0U; byte < SOMEIPSD_OPTIONS_LENGTH_SIZE; byte++)
        {
            result = SomeIp_WriteUint8(&builder->writer, 0U);
        }
    }

    position = builder->optionsStart + SOMEIPSD_OPTIONS_LENGTH_SIZE;
    *index = 0U;
    while ((position + optionSize) <= builder->writer.position)
    {
        if ((buffer[position + 3U] == kind) && (memcmp(&buffer[position + 5U], address, 4U) == 0))
        {
            return CORE_E_OK; /* Same option already present. */
        }
        position += optionSize;
        (*index)++;
    }

    if (result == CORE_E_OK)
    {
        result = SomeIp_WriteUint16(&builder->writer, SOMEIPSD_IPV4_OPTION_PAYLOAD);
    }
    if (result == CORE_E_OK)
    {
        result = SomeIp_WriteUint8(&builder->writer, 0U); /* Reserved. */
    }
    if (result == CORE_E_OK)
    {
        result = SomeIp_WriteUint8(&builder->writer, kind);
    }
    if (result == CORE_E_OK)
    {
        result = SomeIp_WriteUint8(&builder->writer, 0U); /* Reserved. */
    }
    for (uint32_t byte = 0U; (byte < 4U) && (result == CORE_E_OK); byte++)
    {
        result = SomeIp_WriteUint8(&builder->writer, address[byte]);
    }
    if (result == CORE_E_OK)
    {
        result = SomeIp_WriteUint8(&builder->writer, 0U); /* Reserved. */
    }
    if (result == CORE_E_OK)
    {
        result = SomeIp_WriteUint8(&builder->writer, SOMEIPSD_PROTOCOL_UDP);
    }
    if (result == CORE_E_OK)
    {
        result = SomeIp_WriteUint16(&builder->writer, port);
    }

    return result;
}

/**
 * @brief References an option from the last entry written.
 * @param builder Builder with the entry and the option.
 * @param index Index of the option in the options array.
 */
static void Sd_builderReference(Sd_BuilderType * builder, uint8_t index)
{
    uint8_t * entry = &builder->writer.buffer[builder->entryPosition[builder->entryCount - 1U]];

    entry[1] = 1U; /* One option. */
    entry[2] = index;
}

/**
 * @brief Patches the options array length and the header, then sends the message.
 * @param builder Builder to finish.
 * @param sd Agent whose transport sends the message.
 * @return CORE_E_OK, CORE_E_COMMUNICATION_ERROR when the transport refused
 *         the message.
 */
static Core_ErrorType Sd_builderFinish(Sd_BuilderType * builder, SomeIpSdType * sd)
{
    SomeIp_WriterType * writer = &builder->writer;
    SomeIp_HeaderType header;
    uint32_t optionsLength = 0U;

    if ((builder->optionsStart == 0U) && (builder->entryCount != 0U))
    {
        builder->optionsStart = writer->position;
        /* The array length is part of the message even without an option. */
        for (uint32_t byte = 0U; byte < SOMEIPSD_OPTIONS_LENGTH_SIZE; byte++)
        {
            (void)SomeIp_WriteUint8(writer, 0U);
        }
    }
    if (builder->optionsStart != 0U)
    {
        optionsLength = writer->position - builder->optionsStart - SOMEIPSD_OPTIONS_LENGTH_SIZE;
        for (uint32_t byte = 0U; byte < 4U; byte++)
        {
            writer->buffer[builder->optionsStart + byte] = (uint8_t)((optionsLength >> (24U - (8U * byte))) & 0xFFU);
        }
    }

    header.messageId = ((uint32_t)SOMEIPSD_SERVICE_ID << 16) | SOMEIPSD_METHOD_ID;
    header.requestId = 0U;
    header.protocolVersion = SOMEIP_PROTOCOL_VERSION;
    header.interfaceVersion = 1U;
    header.messageType = (uint8_t)SOMEIP_MESSAGE_REQUEST;
    header.returnCode = (uint8_t)SOMEIP_RETURN_E_OK;
    header.length = writer->position - 8U;
    (void)SomeIp_SerializeHeader(&header, writer->buffer, SOMEIP_HEADER_SIZE);

    return (sd->send(sd->context, writer->buffer, writer->position) == CORE_E_OK) ? CORE_E_OK
                                                                                   : CORE_E_COMMUNICATION_ERROR;
}

/* ----------------------------------------------------------------------- */
/* Messages                                                                 */
/* ----------------------------------------------------------------------- */

/**
 * @brief Sends an offer of one provided service with its endpoint.
 * @param sd Agent that provides the service.
 * @param provided Service to announce.
 * @param ttl Time to live to announce; 0 ends the offer.
 * @return CORE_E_OK, CORE_E_COMMUNICATION_ERROR or CORE_E_OUT_OF_RANGE.
 */
static Core_ErrorType Sd_sendOffer(SomeIpSdType * sd, SomeIpSd_ProvidedServiceType * provided, uint32_t ttl)
{
    Sd_BuilderType builder;
    uint8_t message[SOMEIPSD_MESSAGE_MAX_SIZE];
    uint8_t index = 0U;
    Core_ErrorType result = Sd_builderStart(&builder, message, sizeof(message), sd->rebootFlag);

    if (result == CORE_E_OK)
    {
        result = Sd_builderEntry(&builder, (uint8_t)SOMEIPSD_ENTRY_OFFER_SERVICE, provided->service,
                                 provided->instance, provided->majorVersion, ttl, 0U);
    }
    if (result == CORE_E_OK)
    {
        result = Sd_builderOption(&builder, (uint8_t)SOMEIPSD_OPTION_IPV4_ENDPOINT, sd->address, sd->servicePort,
                                  &index);
    }
    if (result == CORE_E_OK)
    {
        Sd_builderReference(&builder, index);
        result = Sd_builderFinish(&builder, sd);
    }

    return result;
}

/**
 * @brief Sends an acknowledgement of a subscription.
 * @param sd Agent that grants the subscription.
 * @param provided Service the event group belongs to.
 * @param group Event group; NULL refuses the subscription.
 * @param eventgroup Event group number written into the entry.
 * @param ttl Time to live to confirm; 0 ends the subscription.
 * @return CORE_E_OK, CORE_E_COMMUNICATION_ERROR or CORE_E_OUT_OF_RANGE.
 */
static Core_ErrorType Sd_sendAck(SomeIpSdType * sd, SomeIpSd_ProvidedServiceType * provided,
                                 SomeIpSd_ProvidedEventgroupType * group, uint16_t eventgroup, uint32_t ttl)
{
    Sd_BuilderType builder;
    uint8_t message[SOMEIPSD_MESSAGE_MAX_SIZE];
    uint8_t index = 0U;
    Core_ErrorType result = Sd_builderStart(&builder, message, sizeof(message), sd->rebootFlag);

    if (result == CORE_E_OK)
    {
        result = Sd_builderEntry(&builder, (uint8_t)SOMEIPSD_ENTRY_SUBSCRIBE_ACK, provided->service,
                                 provided->instance, provided->majorVersion, ttl, eventgroup);
    }
    if ((result == CORE_E_OK) && (group != NULL) && (group->hasMulticast != 0U) && (ttl != 0U))
    {
        result = Sd_builderOption(&builder, (uint8_t)SOMEIPSD_OPTION_IPV4_MULTICAST, group->multicast, group->port,
                                  &index);
        if (result == CORE_E_OK)
        {
            Sd_builderReference(&builder, index);
        }
    }
    if (result == CORE_E_OK)
    {
        result = Sd_builderFinish(&builder, sd);
    }

    return result;
}

/**
 * @brief Sends a search for one used service.
 * @param sd Agent that uses the service.
 * @param required Service to search.
 * @return CORE_E_OK, CORE_E_COMMUNICATION_ERROR or CORE_E_OUT_OF_RANGE.
 */
static Core_ErrorType Sd_sendFind(SomeIpSdType * sd, SomeIpSd_RequiredServiceType * required)
{
    Sd_BuilderType builder;
    uint8_t message[SOMEIPSD_MESSAGE_MAX_SIZE];
    Core_ErrorType result = Sd_builderStart(&builder, message, sizeof(message), sd->rebootFlag);

    if (result == CORE_E_OK)
    {
        result = Sd_builderEntry(&builder, (uint8_t)SOMEIPSD_ENTRY_FIND_SERVICE, required->service, required->instance,
                                 required->majorVersion, SOMEIPSD_FIND_TTL_SECONDS, 0U);
    }
    if (result == CORE_E_OK)
    {
        result = Sd_builderFinish(&builder, sd);
    }

    return result;
}

/**
 * @brief Sends a subscribe (or its end) for one event group of a used service.
 * @param sd Agent that uses the service.
 * @param required Service the group belongs to.
 * @param group Event group to subscribe.
 * @param ttl Time to live of the subscription; 0 ends it.
 * @return CORE_E_OK, CORE_E_COMMUNICATION_ERROR or CORE_E_OUT_OF_RANGE.
 */
static Core_ErrorType Sd_sendSubscribe(SomeIpSdType * sd, SomeIpSd_RequiredServiceType * required,
                                       SomeIpSd_RequiredEventgroupType * group, uint32_t ttl)
{
    Sd_BuilderType builder;
    uint8_t message[SOMEIPSD_MESSAGE_MAX_SIZE];
    uint8_t index = 0U;
    Core_ErrorType result = Sd_builderStart(&builder, message, sizeof(message), sd->rebootFlag);

    if (result == CORE_E_OK)
    {
        result = Sd_builderEntry(&builder, (uint8_t)SOMEIPSD_ENTRY_SUBSCRIBE, required->service,
                                 required->offeredInstance, required->offeredVersion, ttl, group->id);
    }
    if (result == CORE_E_OK)
    {
        result = Sd_builderOption(&builder, (uint8_t)SOMEIPSD_OPTION_IPV4_ENDPOINT, sd->address, sd->servicePort,
                                  &index);
    }
    if (result == CORE_E_OK)
    {
        Sd_builderReference(&builder, index);
        result = Sd_builderFinish(&builder, sd);
    }

    return result;
}

/* ----------------------------------------------------------------------- */
/* Parser                                                                  */
/* ----------------------------------------------------------------------- */

/** One parsed option. */
typedef struct
{
    uint8_t kind; /* SomeIpSd_OptionKindType */
    const uint8_t * payload; /* 9 bytes: reserved, address, reserved, protocol, port. */
    uint32_t length; /* Payload length. */
} Sd_ParsedOptionType;

/** One parsed message. */
typedef struct
{
    uint8_t reboot; /* Reboot flag. */
    SomeIpSd_EntryType entries[SOMEIPSD_ENTRY_MAX]; /* Entries in order. */
    uint32_t entryCount; /* Number of entries. */
    Sd_ParsedOptionType options[SOMEIPSD_OPTION_MAX]; /* Options in order. */
    uint32_t optionCount; /* Number of options. */
} Sd_ParsedType;

/**
 * @brief Reads a 32-bit big-endian value.
 * @param data Buffer.
 * @return The value.
 */
static uint32_t Sd_readUint32(const uint8_t * data)
{
    return ((uint32_t)data[0] << 24) | ((uint32_t)data[1] << 16) | ((uint32_t)data[2] << 8) | (uint32_t)data[3];
}

/**
 * @brief Parses a discovery message.
 * @param payload Payload after the SOME/IP header.
 * @param length Payload length.
 * @param parsed Result.
 * @return CORE_E_OK, CORE_E_STATE_VIOLATION for a malformed message,
 *         CORE_E_OUT_OF_RANGE for more entries or options than configured.
 */
static Core_ErrorType Sd_parse(const uint8_t * payload, uint32_t length, Sd_ParsedType * parsed)
{
    Core_ErrorType result = CORE_E_STATE_VIOLATION;
    uint32_t entryCount = SOMEIPSD_ENTRY_MAX + 1U;
    uint8_t entryOptionIndex[SOMEIPSD_ENTRY_MAX];
    uint8_t entryHasOption[SOMEIPSD_ENTRY_MAX];

    (void)memset(parsed, 0, sizeof(*parsed));
    (void)memset(entryOptionIndex, 0, sizeof(entryOptionIndex));
    (void)memset(entryHasOption, 0, sizeof(entryHasOption));

    if (length >= (SOMEIPSD_FLAGS_SIZE + SOMEIPSD_OPTIONS_LENGTH_SIZE))
    {
        parsed->reboot = (uint8_t)((payload[0] & SOMEIPSD_FLAG_REBOOT) != 0U);

        /* The number of entries is the one whose options length closes the message. */
        for (uint32_t count = 0U; count <= SOMEIPSD_ENTRY_MAX; count++)
        {
            const uint32_t optionsLengthPosition = SOMEIPSD_FLAGS_SIZE + (count * SOMEIPSD_ENTRY_SIZE);

            if ((optionsLengthPosition + SOMEIPSD_OPTIONS_LENGTH_SIZE) > length)
            {
                break;
            }
            if ((optionsLengthPosition + SOMEIPSD_OPTIONS_LENGTH_SIZE + Sd_readUint32(&payload[optionsLengthPosition]))
                == length)
            {
                entryCount = count;
                break;
            }
        }

        if (entryCount <= SOMEIPSD_ENTRY_MAX)
        {
            result = CORE_E_OK;
            for (uint32_t index = 0U; (index < entryCount) && (result == CORE_E_OK); index++)
            {
                const uint8_t * entry = &payload[SOMEIPSD_FLAGS_SIZE + (index * SOMEIPSD_ENTRY_SIZE)];
                SomeIpSd_EntryType * destination = &parsed->entries[index];

                destination->kind = entry[0];
                /* Index 1 counts the options of the entry, index 2 is the first one. */
                entryOptionIndex[index] = entry[2];
                entryHasOption[index] = (uint8_t)(entry[1] != 0U);
                destination->service = (uint16_t)(((uint16_t)entry[3] << 8) | entry[4]);
                destination->instance = (uint16_t)(((uint16_t)entry[5] << 8) | entry[6]);
                destination->majorVersion = entry[7];
                destination->ttl = ((uint32_t)entry[8] << 16) | ((uint32_t)entry[9] << 8) | entry[10];
                destination->eventgroup = (uint16_t)(((uint16_t)entry[11] << 8) | entry[12]);
                parsed->entryCount++;
            }

            /* Options array. */
            uint32_t position = SOMEIPSD_FLAGS_SIZE + (entryCount * SOMEIPSD_ENTRY_SIZE) + SOMEIPSD_OPTIONS_LENGTH_SIZE;

            while ((position < length) && (result == CORE_E_OK))
            {
                const uint16_t optionLength = (uint16_t)(((uint16_t)payload[position] << 8) | payload[position + 1U]);

                if ((optionLength < 1U) || ((position + 4U + optionLength) > length)
                    || (parsed->optionCount >= SOMEIPSD_OPTION_MAX))
                {
                    result = CORE_E_STATE_VIOLATION;
                }
                else
                {
                    parsed->options[parsed->optionCount].kind = payload[position + 3U];
                    parsed->options[parsed->optionCount].payload = &payload[position + 4U];
                    parsed->options[parsed->optionCount].length = optionLength;
                    parsed->optionCount++;
                    position += 4U + optionLength;
                }
            }

            for (uint32_t index = 0U; (index < parsed->entryCount) && (result == CORE_E_OK); index++)
            {
                if ((entryHasOption[index] != 0U) && (entryOptionIndex[index] < parsed->optionCount))
                {
                    const Sd_ParsedOptionType * option = &parsed->options[entryOptionIndex[index]];

                    parsed->entries[index].option = option->payload;
                    parsed->entries[index].optionLength = option->length;
                    parsed->entries[index].optionKind = option->kind;
                }
            }
        }
    }

    return result;
}

/**
 * @brief Reads the address and port of a parsed IPv4 option.
 * @param option Payload of the option.
 * @param length Payload length.
 * @param address[4] Result: 4 bytes.
 * @param port Result: port.
 * @return CORE_E_OK, CORE_E_STATE_VIOLATION for a malformed option.
 */
static Core_ErrorType Sd_readIpv4Option(const uint8_t * option, uint32_t length, uint8_t address[4], uint16_t * port)
{
    Core_ErrorType result = CORE_E_STATE_VIOLATION;

    if ((option != NULL) && (length == SOMEIPSD_IPV4_OPTION_PAYLOAD))
    {
        (void)memcpy(address, &option[1], 4U);
        *port = (uint16_t)(((uint16_t)option[7] << 8) | option[8]);
        result = CORE_E_OK;
    }

    return result;
}

/* ----------------------------------------------------------------------- */
/* Server role                                                              */
/* ----------------------------------------------------------------------- */

/**
 * @brief Answers a search with an offer of every matching service.
 * @param sd Agent that received the search.
 * @param entry Search entry.
 * @return CORE_E_OK when at least one offer was sent, CORE_E_COMMUNICATION_ERROR.
 */
static Core_ErrorType Sd_handleFind(SomeIpSdType * sd, const SomeIpSd_EntryType * entry)
{
    Core_ErrorType result = CORE_E_OK;

    for (uint32_t index = 0U; index < SOMEIPSD_PROVIDED_MAX; index++)
    {
        SomeIpSd_ProvidedServiceType * provided = &sd->provided[index];
        const uint8_t serviceMatches = (uint8_t)((entry->service == 0xFFFFU) || (entry->service == provided->service));
        const uint8_t instanceMatches = (uint8_t)((entry->instance == 0xFFFFU)
                                                  || (entry->instance == provided->instance));
        const uint8_t versionMatches = (uint8_t)((entry->majorVersion == 0U)
                                                 || (entry->majorVersion == provided->majorVersion));

        if ((provided->used != 0U) && (provided->phase != SOMEIPSD_PHASE_DOWN) && (serviceMatches != 0U)
            && (instanceMatches != 0U) && (versionMatches != 0U))
        {
            if (Sd_sendOffer(sd, provided, provided->ttl) != CORE_E_OK)
            {
                result = CORE_E_COMMUNICATION_ERROR;
            }
        }
    }

    return result;
}

/**
 * @brief Handles a subscribe (or its end) of a client.
 * @param sd Agent that received the subscribe.
 * @param entry Subscribe entry.
 * @return CORE_E_OK, CORE_E_COMMUNICATION_ERROR when the answer was not sent.
 */
static Core_ErrorType Sd_handleSubscribe(SomeIpSdType * sd, const SomeIpSd_EntryType * entry)
{
    SomeIpSd_ProvidedServiceType * provided = Sd_findProvided(sd, entry->service);
    Core_ErrorType result = CORE_E_OK;
    uint8_t address[4];
    uint16_t port = 0U;

    if (provided == NULL)
    {
        /* Nothing to answer: the service is not provided here. */
        result = CORE_E_OK;
    }
    else if (entry->ttl == 0U)
    {
        /* End of subscription: every subscription of this event group ends. */
        for (uint32_t index = 0U; index < SOMEIPSD_SERVER_SUBSCRIPTION_MAX; index++)
        {
            SomeIpSd_ServerSubscriptionType * subscription = &provided->subscriptions[index];

            if ((subscription->used != 0U) && (subscription->eventgroup == entry->eventgroup))
            {
                uint16_t clientId = subscription->clientId;

                subscription->used = 0U;
                Sd_releaseClient(provided, clientId);
            }
        }
        result = Sd_sendAck(sd, provided, NULL, entry->eventgroup, 0U);
    }
    else if ((entry->option != NULL)
             && (Sd_readIpv4Option(entry->option, entry->optionLength, address, &port) == CORE_E_OK))
    {
        SomeIpSd_ProvidedEventgroupType * group = Sd_findProvidedGroup(provided, entry->eventgroup);
        SomeIpSd_KnownClientType * client = Sd_findClient(provided, address);

        if ((group != NULL) && (client != NULL))
        {
            SomeIpSd_ServerSubscriptionType * subscription = Sd_findSubscription(provided, client->clientId,
                                                                               entry->eventgroup);

            if (subscription == NULL)
            {
                for (uint32_t index = 0U; index < SOMEIPSD_SERVER_SUBSCRIPTION_MAX; index++)
                {
                    if (provided->subscriptions[index].used == 0U)
                    {
                        subscription = &provided->subscriptions[index];
                        break;
                    }
                }
            }
            if (subscription != NULL)
            {
                subscription->used = 1U;
                subscription->clientId = client->clientId;
                subscription->eventgroup = entry->eventgroup;
                subscription->ttlTicks = (entry->ttl * 1000U) / SOMEIPSD_TICK_MS;
                (void)Sm_SkeletonAddClient(provided->skeleton, client->clientId);
                result = Sd_sendAck(sd, provided, group, group->id, entry->ttl);
            }
            else
            {
                result = Sd_sendAck(sd, provided, NULL, entry->eventgroup, 0U); /* Table full. */
            }
        }
        else
        {
            result = Sd_sendAck(sd, provided, NULL, entry->eventgroup, 0U); /* Unknown group or client. */
        }
    }
    else
    {
        result = Sd_sendAck(sd, provided, NULL, entry->eventgroup, 0U); /* Malformed subscribe. */
    }

    return result;
}

/* ----------------------------------------------------------------------- */
/* Client role                                                              */
/* ----------------------------------------------------------------------- */

/**
 * @brief Handles an offer: makes the proxy available and starts subscriptions.
 * @param sd Agent that received the offer.
 * @param entry Offer entry.
 * @return CORE_E_OK, CORE_E_NOT_FOUND when no used service matches.
 */
static Core_ErrorType Sd_handleOffer(SomeIpSdType * sd, const SomeIpSd_EntryType * entry)
{
    SomeIpSd_RequiredServiceType * required = Sd_findRequired(sd, entry->service);
    Core_ErrorType result = CORE_E_NOT_FOUND;

    if (required != NULL)
    {
        const uint8_t instanceMatches = (uint8_t)((required->instance == 0xFFFFU)
                                                  || (required->instance == entry->instance));
        const uint8_t versionMatches = (uint8_t)((required->majorVersion == 0U)
                                                 || (required->majorVersion == entry->majorVersion));

        if ((instanceMatches != 0U) && (versionMatches != 0U) && (required->phase != SOMEIPSD_PHASE_DOWN))
        {
            if (entry->ttl == 0U)
            {
                /* Offer ended: the service is gone. */
                (void)Sm_ProxySetAvailable(required->proxy, 0U);
                required->ttlTicks = 0U;
                for (uint32_t index = 0U; index < SOMEIPSD_REQUIRED_EVENTGROUP_MAX; index++)
                {
                    if (required->eventgroups[index].used != 0U)
                    {
                        required->eventgroups[index].state = (uint8_t)SOMEIPSD_SUBSCRIPTION_IDLE;
                    }
                }
            }
            else
            {
                required->ttlTicks = (entry->ttl * 1000U) / SOMEIPSD_TICK_MS;
                required->offeredInstance = entry->instance;
                required->offeredVersion = entry->majorVersion;
                if (required->proxy->state == (uint8_t)SM_PROXY_INITIAL)
                {
                    (void)Sm_ProxySetAvailable(required->proxy, 1U);
                }
                /* Every offer refreshes the subscriptions of the service. */
                for (uint32_t index = 0U; index < SOMEIPSD_REQUIRED_EVENTGROUP_MAX; index++)
                {
                    SomeIpSd_RequiredEventgroupType * group = &required->eventgroups[index];

                    if (group->used != 0U)
                    {
                        for (uint32_t event = 0U; event < group->eventCount; event++)
                        {
                            (void)Sm_ProxySubscribe(required->proxy, (uint16_t)group->events[event]);
                        }
                        if ((Sd_sendSubscribe(sd, required, group, entry->ttl) == CORE_E_OK)
                            && (group->state == (uint8_t)SOMEIPSD_SUBSCRIPTION_IDLE))
                        {
                            group->state = (uint8_t)SOMEIPSD_SUBSCRIPTION_PENDING;
                        }
                    }
                }
            }
            result = CORE_E_OK;
        }
    }

    return result;
}

/**
 * @brief Handles an acknowledgement of a subscription.
 * @param sd Agent that received the acknowledgement.
 * @param entry Acknowledgement entry.
 * @return CORE_E_OK, CORE_E_NOT_FOUND when no subscription waits for it.
 */
static Core_ErrorType Sd_handleAck(SomeIpSdType * sd, const SomeIpSd_EntryType * entry)
{
    SomeIpSd_RequiredServiceType * required = Sd_findRequired(sd, entry->service);
    Core_ErrorType result = CORE_E_NOT_FOUND;

    if (required != NULL)
    {
        SomeIpSd_RequiredEventgroupType * group = Sd_findRequiredGroup(required, entry->eventgroup);

        if (group != NULL)
        {
            uint8_t state = (uint8_t)((entry->ttl != 0U) ? SM_SUBSCRIPTION_ACTIVE : SM_SUBSCRIPTION_STOPPED);

            group->state = (uint8_t)((entry->ttl != 0U) ? SOMEIPSD_SUBSCRIPTION_ACTIVE : SOMEIPSD_SUBSCRIPTION_IDLE);
            for (uint32_t event = 0U; event < group->eventCount; event++)
            {
                (void)Sm_ProxySetSubscribed(required->proxy, (uint16_t)group->events[event], state);
            }
            if ((entry->option != NULL) && (sd->multicastHandler != NULL))
            {
                uint8_t address[4];
                uint16_t port = 0U;

                if (Sd_readIpv4Option(entry->option, entry->optionLength, address, &port) == CORE_E_OK)
                {
                    sd->multicastHandler(sd->multicastContext, entry->service, entry->eventgroup, address, port);
                }
            }
            result = CORE_E_OK;
        }
    }

    return result;
}

/* ----------------------------------------------------------------------- */
/* Phases                                                                   */
/* ----------------------------------------------------------------------- */

/**
 * @brief Draws a random delay in the configured range.
 * @param sd Agent with the generator.
 * @return Ticks.
 */
static uint32_t Sd_randomDelay(SomeIpSdType * sd)
{
    const uint32_t range = (SOMEIPSD_INITIAL_DELAY_MAX_TICKS - SOMEIPSD_INITIAL_DELAY_MIN_TICKS) + 1U;

    sd->randomState = (sd->randomState * 1103515245U) + 12345U;
    return SOMEIPSD_INITIAL_DELAY_MIN_TICKS + (sd->randomState % range);
}

/**
 * @brief Starts the phases of a service: random delay, then repetition.
 * @param sd Agent with the generator.
 * @param phase Phase to set.
 * @param timer Timer to set.
 * @param interval Interval to set.
 */
static void Sd_startPhase(SomeIpSdType * sd, SomeIpSd_PhaseType * phase, uint32_t * timer, uint32_t * interval)
{
    *phase = SOMEIPSD_PHASE_INITIAL_WAIT;
    *timer = Sd_randomDelay(sd);
    *interval = SOMEIPSD_REPETITION_BASE_TICKS;
}

/* ----------------------------------------------------------------------- */
/* Public interface: configuration                                         */
/* ----------------------------------------------------------------------- */

Core_ErrorType SomeIpSd_Init(SomeIpSdType * sd,
                             Core_ErrorType (* send)(void * context, const uint8_t * message, uint32_t length),
                             void * context, uint32_t seed)
{
    Core_ErrorType result = CORE_E_OK;

    if ((sd == NULL) || (send == NULL))
    {
        result = CORE_E_INVALID_ARG;
    }
    else
    {
        (void)memset(sd, 0, sizeof(*sd));
        sd->send = send;
        sd->context = context;
        sd->randomState = seed;
        sd->rebootFlag = SOMEIPSD_FLAG_REBOOT;
    }

    return result;
}

Core_ErrorType SomeIpSd_SetOwnEndpoint(SomeIpSdType * sd, const uint8_t address[4], uint16_t sdPort,
                                       uint16_t servicePort)
{
    Core_ErrorType result = CORE_E_OK;

    if ((sd == NULL) || (address == NULL))
    {
        result = CORE_E_INVALID_ARG;
    }
    else
    {
        (void)memcpy(sd->address, address, 4U);
        sd->sdPort = sdPort;
        sd->servicePort = servicePort;
    }

    return result;
}

Core_ErrorType SomeIpSd_SetMulticastHandler(SomeIpSdType * sd, SomeIpSd_MulticastHandlerType handler, void * context)
{
    Core_ErrorType result = CORE_E_OK;

    if (sd == NULL)
    {
        result = CORE_E_INVALID_ARG;
    }
    else
    {
        sd->multicastHandler = handler;
        sd->multicastContext = context;
    }

    return result;
}

Core_ErrorType SomeIpSd_AddProvidedService(SomeIpSdType * sd, uint16_t service, uint16_t instance,
                                           uint8_t majorVersion, uint32_t ttlSeconds, Sm_SkeletonType * skeleton)
{
    Core_ErrorType result = CORE_E_INVALID_ARG;

    if ((sd != NULL) && (skeleton != NULL))
    {
        result = CORE_E_RESOURCE_UNAVAILABLE;
        for (uint32_t index = 0U; index < SOMEIPSD_PROVIDED_MAX; index++)
        {
            if (sd->provided[index].used == 0U)
            {
                sd->provided[index].used = 1U;
                sd->provided[index].service = service;
                sd->provided[index].instance = instance;
                sd->provided[index].majorVersion = majorVersion;
                sd->provided[index].ttl = ttlSeconds;
                sd->provided[index].skeleton = skeleton;
                result = CORE_E_OK;
                break;
            }
        }
    }

    return result;
}

Core_ErrorType SomeIpSd_AddProvidedEventgroup(SomeIpSdType * sd, uint16_t service, uint16_t eventgroup,
                                              const uint8_t multicast[4], uint16_t port)
{
    Core_ErrorType result = CORE_E_INVALID_ARG;
    SomeIpSd_ProvidedServiceType * provided;

    if (sd != NULL)
    {
        provided = Sd_findProvided(sd, service);
        if (provided == NULL)
        {
            result = CORE_E_NOT_FOUND;
        }
        else
        {
            result = CORE_E_RESOURCE_UNAVAILABLE;
            for (uint32_t index = 0U; index < SOMEIPSD_PROVIDED_EVENTGROUP_MAX; index++)
            {
                if (provided->eventgroups[index].used == 0U)
                {
                    provided->eventgroups[index].used = 1U;
                    provided->eventgroups[index].id = eventgroup;
                    provided->eventgroups[index].hasMulticast = (multicast != NULL) ? 1U : 0U;
                    if (multicast != NULL)
                    {
                        (void)memcpy(provided->eventgroups[index].multicast, multicast, 4U);
                        provided->eventgroups[index].port = port;
                    }
                    result = CORE_E_OK;
                    break;
                }
            }
        }
    }

    return result;
}

Core_ErrorType SomeIpSd_AddKnownClient(SomeIpSdType * sd, uint16_t service, const uint8_t address[4], uint16_t clientId)
{
    Core_ErrorType result = CORE_E_INVALID_ARG;
    SomeIpSd_ProvidedServiceType * provided;

    if ((sd != NULL) && (address != NULL))
    {
        provided = Sd_findProvided(sd, service);
        if (provided == NULL)
        {
            result = CORE_E_NOT_FOUND;
        }
        else
        {
            result = CORE_E_RESOURCE_UNAVAILABLE;
            for (uint32_t index = 0U; index < SOMEIPSD_KNOWN_CLIENT_MAX; index++)
            {
                if (provided->clients[index].used == 0U)
                {
                    provided->clients[index].used = 1U;
                    (void)memcpy(provided->clients[index].address, address, 4U);
                    provided->clients[index].clientId = clientId;
                    result = CORE_E_OK;
                    break;
                }
            }
        }
    }

    return result;
}

Core_ErrorType SomeIpSd_StartProviding(SomeIpSdType * sd, uint16_t service)
{
    Core_ErrorType result = CORE_E_INVALID_ARG;
    SomeIpSd_ProvidedServiceType * provided;

    if (sd != NULL)
    {
        provided = Sd_findProvided(sd, service);
        if (provided == NULL)
        {
            result = CORE_E_NOT_FOUND;
        }
        else
        {
            (void)Sm_SkeletonSetOffered(provided->skeleton, 1U);
            Sd_startPhase(sd, &provided->phase, &provided->timer, &provided->interval);
            result = CORE_E_OK;
        }
    }

    return result;
}

Core_ErrorType SomeIpSd_StopProviding(SomeIpSdType * sd, uint16_t service)
{
    Core_ErrorType result = CORE_E_INVALID_ARG;
    SomeIpSd_ProvidedServiceType * provided;

    if (sd != NULL)
    {
        provided = Sd_findProvided(sd, service);
        if (provided == NULL)
        {
            result = CORE_E_NOT_FOUND;
        }
        else if (provided->phase == SOMEIPSD_PHASE_DOWN)
        {
            result = CORE_E_OK; /* Already down. */
        }
        else
        {
            result = Sd_sendOffer(sd, provided, 0U);
            if (result == CORE_E_OK)
            {
                provided->phase = SOMEIPSD_PHASE_DOWN;
                (void)memset(provided->subscriptions, 0, sizeof(provided->subscriptions));
                (void)Sm_SkeletonSetOffered(provided->skeleton, 0U);
            }
        }
    }

    return result;
}

Core_ErrorType SomeIpSd_AddRequiredService(SomeIpSdType * sd, uint16_t service, uint16_t instance,
                                           uint8_t majorVersion, Sm_ProxyType * proxy)
{
    Core_ErrorType result = CORE_E_INVALID_ARG;

    if ((sd != NULL) && (proxy != NULL))
    {
        result = CORE_E_RESOURCE_UNAVAILABLE;
        for (uint32_t index = 0U; index < SOMEIPSD_REQUIRED_MAX; index++)
        {
            if (sd->required[index].used == 0U)
            {
                sd->required[index].used = 1U;
                sd->required[index].service = service;
                sd->required[index].instance = instance;
                sd->required[index].majorVersion = majorVersion;
                sd->required[index].proxy = proxy;
                result = CORE_E_OK;
                break;
            }
        }
    }

    return result;
}

Core_ErrorType SomeIpSd_AddRequiredEventgroup(SomeIpSdType * sd, uint16_t service, uint16_t eventgroup,
                                              const uint32_t * events, uint32_t eventCount)
{
    Core_ErrorType result = CORE_E_INVALID_ARG;
    SomeIpSd_RequiredServiceType * required;

    if (sd != NULL)
    {
        required = Sd_findRequired(sd, service);
        if (required == NULL)
        {
            result = CORE_E_NOT_FOUND;
        }
        else if ((events == NULL) && (eventCount != 0U))
        {
            result = CORE_E_INVALID_ARG;
        }
        else if (eventCount > SOMEIPSD_EVENTS_PER_GROUP_MAX)
        {
            result = CORE_E_RESOURCE_UNAVAILABLE;
        }
        else
        {
            result = CORE_E_RESOURCE_UNAVAILABLE;
            for (uint32_t index = 0U; index < SOMEIPSD_REQUIRED_EVENTGROUP_MAX; index++)
            {
                if (required->eventgroups[index].used == 0U)
                {
                    required->eventgroups[index].used = 1U;
                    required->eventgroups[index].id = eventgroup;
                    required->eventgroups[index].state = (uint8_t)SOMEIPSD_SUBSCRIPTION_IDLE;
                    required->eventgroups[index].eventCount = eventCount;
                    for (uint32_t event = 0U; event < eventCount; event++)
                    {
                        required->eventgroups[index].events[event] = events[event];
                    }
                    result = CORE_E_OK;
                    break;
                }
            }
        }
    }

    return result;
}

Core_ErrorType SomeIpSd_StartRequiring(SomeIpSdType * sd, uint16_t service)
{
    Core_ErrorType result = CORE_E_INVALID_ARG;
    SomeIpSd_RequiredServiceType * required;

    if (sd != NULL)
    {
        required = Sd_findRequired(sd, service);
        if (required == NULL)
        {
            result = CORE_E_NOT_FOUND;
        }
        else
        {
            Sd_startPhase(sd, &required->phase, &required->timer, &required->interval);
            result = CORE_E_OK;
        }
    }

    return result;
}

Core_ErrorType SomeIpSd_StopRequiring(SomeIpSdType * sd, uint16_t service)
{
    Core_ErrorType result = CORE_E_INVALID_ARG;
    SomeIpSd_RequiredServiceType * required;

    if (sd != NULL)
    {
        required = Sd_findRequired(sd, service);
        if (required == NULL)
        {
            result = CORE_E_NOT_FOUND;
        }
        else if (required->phase == SOMEIPSD_PHASE_DOWN)
        {
            result = CORE_E_OK; /* Already down. */
        }
        else
        {
            result = CORE_E_OK;
            for (uint32_t index = 0U; index < SOMEIPSD_REQUIRED_EVENTGROUP_MAX; index++)
            {
                SomeIpSd_RequiredEventgroupType * group = &required->eventgroups[index];

                if (group->state != (uint8_t)SOMEIPSD_SUBSCRIPTION_IDLE)
                {
                    if (Sd_sendSubscribe(sd, required, group, 0U) != CORE_E_OK)
                    {
                        result = CORE_E_COMMUNICATION_ERROR;
                    }
                    group->state = (uint8_t)SOMEIPSD_SUBSCRIPTION_IDLE;
                }
            }
            (void)Sm_ProxySetAvailable(required->proxy, 0U);
            required->phase = SOMEIPSD_PHASE_DOWN;
            required->ttlTicks = 0U;
        }
    }

    return result;
}

/* ----------------------------------------------------------------------- */
/* Public interface: runtime                                               */
/* ----------------------------------------------------------------------- */

Core_ErrorType SomeIpSd_Receive(SomeIpSdType * sd, const uint8_t * data, uint32_t length)
{
    Core_ErrorType result;
    SomeIp_HeaderType header;
    const uint8_t * payload = NULL;
    uint32_t payloadLength = 0U;
    Sd_ParsedType parsed;

    if ((sd == NULL) || (data == NULL))
    {
        result = CORE_E_INVALID_ARG;
    }
    else
    {
        result = SomeIp_DeserializeMessage(data, length, &header, &payload, &payloadLength);
        if ((result == CORE_E_OK)
            && ((header.messageId != (((uint32_t)SOMEIPSD_SERVICE_ID << 16) | SOMEIPSD_METHOD_ID))
                || (header.messageType != (uint8_t)SOMEIP_MESSAGE_REQUEST)
                || (header.protocolVersion != SOMEIP_PROTOCOL_VERSION)
                || (header.returnCode != (uint8_t)SOMEIP_RETURN_E_OK)))
        {
            result = CORE_E_STATE_VIOLATION;
        }
        if (result == CORE_E_OK)
        {
            result = Sd_parse(payload, payloadLength, &parsed);
        }
        if (result == CORE_E_OK)
        {
            sd->rebootFlag = 0U;
        }
        for (uint32_t index = 0U; (index < parsed.entryCount) && (result == CORE_E_OK); index++)
        {
            switch (parsed.entries[index].kind)
            {
                case SOMEIPSD_ENTRY_FIND_SERVICE:
                    result = Sd_handleFind(sd, &parsed.entries[index]);
                    break;
                case SOMEIPSD_ENTRY_OFFER_SERVICE:
                    (void)Sd_handleOffer(sd, &parsed.entries[index]);
                    break;
                case SOMEIPSD_ENTRY_SUBSCRIBE:
                    result = Sd_handleSubscribe(sd, &parsed.entries[index]);
                    break;
                case SOMEIPSD_ENTRY_SUBSCRIBE_ACK:
                    (void)Sd_handleAck(sd, &parsed.entries[index]);
                    break;
                default:
                    result = CORE_E_STATE_VIOLATION;
                    break;
            }
        }
    }

    return result;
}

Core_ErrorType SomeIpSd_MainFunction(SomeIpSdType * sd)
{
    Core_ErrorType result = CORE_E_OK;

    if (sd == NULL)
    {
        result = CORE_E_INVALID_ARG;
    }
    else
    {
        for (uint32_t index = 0U; (index < SOMEIPSD_PROVIDED_MAX) && (result == CORE_E_OK); index++)
        {
            SomeIpSd_ProvidedServiceType * provided = &sd->provided[index];

            if ((provided->used != 0U) && (provided->phase != SOMEIPSD_PHASE_DOWN))
            {
                if (provided->timer > 0U)
                {
                    provided->timer--;
                }
                if (provided->timer == 0U)
                {
                    result = Sd_sendOffer(sd, provided, provided->ttl);
                    if (provided->phase == SOMEIPSD_PHASE_INITIAL_WAIT)
                    {
                        provided->phase = SOMEIPSD_PHASE_REPETITION;
                        provided->timer = provided->interval;
                    }
                    else if (provided->phase == SOMEIPSD_PHASE_REPETITION)
                    {
                        provided->interval *= 2U;
                        if (provided->interval >= SOMEIPSD_REPETITION_MAX_TICKS)
                        {
                            provided->phase = SOMEIPSD_PHASE_MAIN;
                            provided->timer = SOMEIPSD_CYCLIC_TICKS;
                        }
                        else
                        {
                            provided->timer = provided->interval;
                        }
                    }
                    else
                    {
                        provided->timer = SOMEIPSD_CYCLIC_TICKS;
                    }
                }
            }

            /* Granted subscriptions expire without a refresh. */
            for (uint32_t sub = 0U; sub < SOMEIPSD_SERVER_SUBSCRIPTION_MAX; sub++)
            {
                SomeIpSd_ServerSubscriptionType * subscription = &provided->subscriptions[sub];

                if ((subscription->used != 0U) && (subscription->ttlTicks > 0U))
                {
                    subscription->ttlTicks--;
                    if (subscription->ttlTicks == 0U)
                    {
                        subscription->used = 0U;
                        Sd_releaseClient(provided, subscription->clientId);
                    }
                }
            }
        }

        for (uint32_t index = 0U; (index < SOMEIPSD_REQUIRED_MAX) && (result == CORE_E_OK); index++)
        {
            SomeIpSd_RequiredServiceType * required = &sd->required[index];

            if (required->used == 0U)
            {
                continue;
            }

            /* The offer ran out: the service is gone. */
            if ((required->ttlTicks > 0U) && (required->phase != SOMEIPSD_PHASE_DOWN))
            {
                required->ttlTicks--;
                if (required->ttlTicks == 0U)
                {
                    (void)Sm_ProxySetAvailable(required->proxy, 0U);
                    for (uint32_t group = 0U; group < SOMEIPSD_REQUIRED_EVENTGROUP_MAX; group++)
                    {
                        if (required->eventgroups[group].used != 0U)
                        {
                            required->eventgroups[group].state = (uint8_t)SOMEIPSD_SUBSCRIPTION_IDLE;
                        }
                    }
                }
            }

            if (required->phase != SOMEIPSD_PHASE_DOWN)
            {
                if (required->timer > 0U)
                {
                    required->timer--;
                }
                if (required->timer == 0U)
                {
                    /* The phase advances on every due tick; the search itself is sent only while
                     * the service is not available. */
                    if (required->ttlTicks == 0U)
                    {
                        result = Sd_sendFind(sd, required);
                    }
                    if (required->phase == SOMEIPSD_PHASE_INITIAL_WAIT)
                    {
                        required->phase = SOMEIPSD_PHASE_REPETITION;
                        required->timer = required->interval;
                    }
                    else if (required->phase == SOMEIPSD_PHASE_REPETITION)
                    {
                        required->interval *= 2U;
                        if (required->interval >= SOMEIPSD_REPETITION_MAX_TICKS)
                        {
                            required->phase = SOMEIPSD_PHASE_MAIN;
                            required->timer = SOMEIPSD_CYCLIC_TICKS;
                        }
                        else
                        {
                            required->timer = required->interval;
                        }
                    }
                    else
                    {
                        required->timer = SOMEIPSD_CYCLIC_TICKS;
                    }
                }
            }
        }
    }

    return result;
}
