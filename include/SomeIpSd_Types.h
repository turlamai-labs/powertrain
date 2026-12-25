/**
 * @file SomeIpSd_Types.h
 * @module SomeIpSd
 * @brief Types of the SOME/IP service discovery.
 * @description
 *   Entries, options, the provided and the used services with their phase
 *   and subscription state. Every table is sized by SomeIpSd_Cfg.h; nothing
 *   is allocated at run time.
 * @srs SRS_SomeIpSd_00001
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */
#ifndef SOMEIPSD_TYPES_H
#define SOMEIPSD_TYPES_H

#include "Core_Error.h"
#include "Sm_Types.h"
#include "SomeIpSd_Cfg.h"
#include "SomeIp_Types.h"

/** Service number of every discovery message. */
#define SOMEIPSD_SERVICE_ID 0xFFFFU

/** Method number of every discovery message. */
#define SOMEIPSD_METHOD_ID 0x8100U

/** Flags field of a discovery message: 1 byte flags, 3 bytes reserved. */
#define SOMEIPSD_FLAGS_SIZE 4U

/** Size of one entry. */
#define SOMEIPSD_ENTRY_SIZE 16U

/** Size of the options array length field. */
#define SOMEIPSD_OPTIONS_LENGTH_SIZE 4U

/** Payload of the IPv4 options: reserved, address, reserved, protocol, port. */
#define SOMEIPSD_IPV4_OPTION_PAYLOAD 9U

/** Transport protocol of every option: UDP. */
#define SOMEIPSD_PROTOCOL_UDP 0x11U

/** Flag of a discovery message sent after a restart. */
#define SOMEIPSD_FLAG_REBOOT 0x80U

/** Kinds of entries. */
typedef enum
{
    SOMEIPSD_ENTRY_FIND_SERVICE = 0x00,
    SOMEIPSD_ENTRY_OFFER_SERVICE = 0x01,
    SOMEIPSD_ENTRY_SUBSCRIBE = 0x06,
    SOMEIPSD_ENTRY_SUBSCRIBE_ACK = 0x07
} SomeIpSd_EntryKindType;

/** Kinds of options. */
typedef enum
{
    SOMEIPSD_OPTION_IPV4_ENDPOINT = 0x04,
    SOMEIPSD_OPTION_IPV4_MULTICAST = 0x14,
    SOMEIPSD_OPTION_IPV4_SD_ENDPOINT = 0x24
} SomeIpSd_OptionKindType;

/** One entry of a discovery message. */
typedef struct
{
    uint8_t kind; /* SomeIpSd_EntryKindType */
    uint16_t service; /* Service number, 0xFFFF in a search means any. */
    uint16_t instance; /* Instance number, 0xFFFF in a search means any. */
    uint8_t majorVersion; /* Major service version, 0 in a search means any. */
    uint32_t ttl; /* Seconds; 0 ends an offer or a subscription. */
    uint16_t eventgroup; /* Event group of a subscribe or its acknowledgement. */
    const uint8_t * option; /* First referenced option, NULL when none. */
    uint32_t optionLength; /* Length of the option payload in bytes. */
    uint8_t optionKind; /* SomeIpSd_OptionKindType of the option. */
} SomeIpSd_EntryType;

/** Phases a provided or a used service goes through. */
typedef enum
{
    SOMEIPSD_PHASE_DOWN = 0, /* Not announced, not searched. */
    SOMEIPSD_PHASE_INITIAL_WAIT = 1, /* Waiting a random delay before the first message. */
    SOMEIPSD_PHASE_REPETITION = 2, /* Announcing or searching with growing intervals. */
    SOMEIPSD_PHASE_MAIN = 3, /* Cyclic announcements or searches. */
    SOMEIPSD_PHASE_NOT_AVAILABLE = 4 /* Used service: waiting for an offer. */
} SomeIpSd_PhaseType;

/** State of a subscription to an event group of a used service. */
typedef enum
{
    SOMEIPSD_SUBSCRIPTION_IDLE = 0, /* Not subscribed. */
    SOMEIPSD_SUBSCRIPTION_PENDING = 1, /* Subscribe sent, waiting for the acknowledgement. */
    SOMEIPSD_SUBSCRIPTION_ACTIVE = 2 /* Acknowledged; notifications flow. */
} SomeIpSd_SubscriptionStateType;

/** A client the server knows: its address and its client identifier. */
typedef struct
{
    uint8_t used; /* 1 when the slot is in use. */
    uint8_t address[4]; /* IPv4 address the client puts into its options. */
    uint16_t clientId; /* Client identifier of the service runtime. */
} SomeIpSd_KnownClientType;

/** An event group of a provided service. */
typedef struct
{
    uint8_t used; /* 1 when the slot is in use. */
    uint16_t id; /* Event group number. */
    uint8_t hasMulticast; /* 1 when the group is sent to a multicast address. */
    uint8_t multicast[4]; /* Multicast address handed to the subscribers. */
    uint16_t port; /* Port of the multicast address. */
} SomeIpSd_ProvidedEventgroupType;

/** A subscription the server granted. */
typedef struct
{
    uint8_t used; /* 1 when the slot is in use. */
    uint16_t clientId; /* Client that subscribed. */
    uint16_t eventgroup; /* Event group it subscribed to. */
    uint32_t ttlTicks; /* Ticks left; 0 ends the subscription. */
} SomeIpSd_ServerSubscriptionType;

/** A service this ECU provides. */
typedef struct
{
    uint8_t used; /* 1 when the slot is in use. */
    uint16_t service; /* Service number. */
    uint16_t instance; /* Instance number. */
    uint8_t majorVersion; /* Major service version. */
    uint32_t ttl; /* Seconds announced in every offer. */
    Sm_SkeletonType * skeleton; /* Service runtime object; receives the subscribers. */
    SomeIpSd_PhaseType phase; /* Current phase. */
    uint32_t timer; /* Ticks left in the current phase. */
    uint32_t interval; /* Current interval of the repetition phase. */
    SomeIpSd_ProvidedEventgroupType eventgroups[SOMEIPSD_PROVIDED_EVENTGROUP_MAX]; /* Event groups. */
    SomeIpSd_KnownClientType clients[SOMEIPSD_KNOWN_CLIENT_MAX]; /* Clients allowed to subscribe. */
    SomeIpSd_ServerSubscriptionType subscriptions[SOMEIPSD_SERVER_SUBSCRIPTION_MAX]; /* Granted subscriptions. */
} SomeIpSd_ProvidedServiceType;

/** An event group of a used service. */
typedef struct
{
    uint8_t used; /* 1 when the slot is in use. */
    uint16_t id; /* Event group number. */
    uint8_t state; /* SomeIpSd_SubscriptionStateType */
    uint32_t events[SOMEIPSD_EVENTS_PER_GROUP_MAX]; /* Events of the group, set active on the proxy. */
    uint32_t eventCount; /* Number of events. */
} SomeIpSd_RequiredEventgroupType;

/** A service this ECU uses. */
typedef struct
{
    uint8_t used; /* 1 when the slot is in use. */
    uint16_t service; /* Service number. */
    uint16_t instance; /* Instance number, 0xFFFF for any. */
    uint8_t majorVersion; /* Major version, 0 for any. */
    uint16_t offeredInstance; /* Instance number of the last accepted offer. */
    uint8_t offeredVersion; /* Major version of the last accepted offer. */
    Sm_ProxyType * proxy; /* Service runtime object made available on an offer. */
    SomeIpSd_PhaseType phase; /* Current phase. */
    uint32_t timer; /* Ticks left in the current phase. */
    uint32_t interval; /* Current interval of the repetition phase. */
    uint32_t ttlTicks; /* Ticks left before the offer expires. */
    SomeIpSd_RequiredEventgroupType eventgroups[SOMEIPSD_REQUIRED_EVENTGROUP_MAX]; /* Event groups to subscribe. */
} SomeIpSd_RequiredServiceType;

/**
 * @brief Receives the multicast address of an event group.
 * @param context Context given to SomeIpSd_SetMulticastHandler.
 * @param service Service the event group belongs to.
 * @param eventgroup Event group number.
 * @param address IPv4 multicast address.
 * @param port UDP port.
 */
typedef void (* SomeIpSd_MulticastHandlerType)(void * context, uint16_t service, uint16_t eventgroup,
                                               const uint8_t address[4], uint16_t port);

/** The discovery agent of one ECU: server and client role on one socket. */
typedef struct
{
    Core_ErrorType (*send)(void * context, const uint8_t * message, uint32_t length); /* Transport. */
    void * context; /* Transport context. */
    uint8_t address[4]; /* Own IPv4 address, written into the options. */
    uint16_t sdPort; /* Own discovery port, written into the SD endpoint option. */
    uint16_t servicePort; /* Own service port, written into the endpoint option. */
    uint32_t randomState; /* State of the delay generator. */
    uint8_t rebootFlag; /* Set in own messages until a message of another agent arrived. */
    SomeIpSd_MulticastHandlerType multicastHandler; /* Called with the address of a granted group. */
    void * multicastContext; /* Context of multicastHandler. */
    SomeIpSd_ProvidedServiceType provided[SOMEIPSD_PROVIDED_MAX]; /* Services provided. */
    SomeIpSd_RequiredServiceType required[SOMEIPSD_REQUIRED_MAX]; /* Services used. */
} SomeIpSdType;

#endif /* SOMEIPSD_TYPES_H */
