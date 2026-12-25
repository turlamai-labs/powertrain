/**
 * @file Sm_Types.h
 * @module Sm
 * @brief Types of the SOME/IP service runtime.
 * @description
 *   Objects the proxy, the skeleton and the binding share. The buffers are
 *   sized by Sm_Cfg.h; nothing is allocated at run time.
 * @srs SRS_Sm_00001
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */
#ifndef SM_TYPES_H
#define SM_TYPES_H

#include <stdint.h>

#include "Sm_Cfg.h"
#include "Core_Error.h"
#include "SomeIp_Types.h"

/** Largest serialized message the stack builds: header plus payload. */
#define SM_MESSAGE_MAX_SIZE (SOMEIP_HEADER_SIZE + SM_MESSAGE_PAYLOAD_MAX)

#ifndef SM_SECURITY_EXTRA
/** Bytes a protection may append to one message. */
#define SM_SECURITY_EXTRA 32U
#endif

/** Identifies one instance of a service: service number and instance. */
typedef struct
{
    uint16_t service; /* Service identifier. */
    uint16_t instance; /* Instance identifier. */
} Sm_ServiceIdType;

/** Life cycle of a proxy as seen by the application. */
typedef enum
{
    SM_PROXY_INITIAL = 0, /* Created, the service is not available. */
    SM_PROXY_AVAILABLE = 1, /* The service is available, methods can be called. */
    SM_PROXY_SUBSCRIBED = 2 /* At least one event is subscribed. */
} Sm_ProxyStateType;

/** Life cycle of a subscription to one event. */
typedef enum
{
    SM_SUBSCRIPTION_IDLE = 0, /* Not subscribed. */
    SM_SUBSCRIPTION_PENDING = 1, /* The subscribe was sent, no acknowledgement yet. */
    SM_SUBSCRIPTION_ACTIVE = 2, /* Notifications are delivered. */
    SM_SUBSCRIPTION_STOPPED = 3 /* The server ended the subscription. */
} Sm_SubscriptionStateType;

/** States of one pending method call of a proxy. */
typedef enum
{
    SM_CALL_FREE = 0, /* Slot unused. */
    SM_CALL_PENDING = 1, /* Request sent, waiting for the response. */
    SM_CALL_REPLIED = 2, /* Response stored, not yet fetched. */
    SM_CALL_TIMED_OUT = 3, /* No response before the timeout. */
    SM_CALL_FAILED = 4 /* An error response was stored. */
} Sm_CallStateType;

/** One pending method call and the storage for its response. */
typedef struct
{
    uint8_t state; /* Sm_CallStateType */
    uint32_t requestId; /* Request identifier sent with the request. */
    uint32_t timeoutTicks; /* Ticks left; 0 waits forever. */
    uint32_t timeoutReload; /* Ticks set at the call, for the report. */
    uint8_t replyCode; /* SomeIp_ReturnCodeType of the response. */
    uint32_t replyLength; /* Length of reply in bytes. */
    uint8_t reply[SM_PROXY_REPLY_SIZE]; /* Payload of the response. */
} Sm_CallType;

/** Subscription to one event of a proxy. */
typedef struct
{
    uint16_t eventId; /* Method/event number of the event. */
    uint8_t state; /* Sm_SubscriptionStateType */
    uint8_t pending; /* 1 when a notification was not fetched yet. */
    uint32_t length; /* Length of the stored notification. */
    uint8_t data[SM_PROXY_EVENT_SIZE]; /* Last notification. */
} Sm_SubscriptionType;

/** Skeleton object, filled by Sm_SkeletonCreate. */
typedef struct Sm_SkeletonType Sm_SkeletonType;

/** Proxy object, filled by Sm_ProxyCreate. */
typedef struct Sm_ProxyType Sm_ProxyType;

/** Adds protection to an outgoing message; appends the authenticator. */
typedef Core_ErrorType (*Sm_SecurityProtectType)(void * context, const uint8_t * message, uint32_t length,
                                               uint8_t * output, uint32_t outputSize, uint32_t * outputLength);

/** Verifies an incoming message and strips the authenticator. */
typedef Core_ErrorType (*Sm_SecurityVerifyType)(void * context, const uint8_t * message, uint32_t length,
                                              uint8_t * output, uint32_t outputSize, uint32_t * outputLength);

/** Decides whether the process of a binding may pass a message. */
typedef Core_ErrorType (*Sm_AccessCheckType)(void * context, uint16_t process, uint16_t service, uint16_t method,
                                           uint8_t permission);

/** Permissions a binding asks its access hook. */
#define SM_PERMISSION_INVOKE 0x01U /* Request or reply of a method. */
#define SM_PERMISSION_NOTIFY 0x02U /* Event notification. */

struct Sm_BindingType;

/** Hands a message that no endpoint of a binding handled to another binding (service gateway). */
typedef Core_ErrorType (*Sm_UnroutedType)(void * context, struct Sm_BindingType * binding, const uint8_t * message,
                                         uint32_t length);

/** Binding: one transport and the endpoints registered on it. */
typedef struct Sm_BindingType
{
    /* Optional protection of every message; NULL sends plain messages. */
    Sm_SecurityProtectType protect; /* Outgoing: append the authenticator. */
    Sm_SecurityVerifyType verify; /* Incoming: check and strip it. */
    void * securityContext; /* Handed to both. */
    Sm_AccessCheckType access; /* Optional; NULL lets every message pass. */
    void * accessContext; /* Handed to access. */
    uint16_t process; /* Process owning this binding. */
    /* Sends one serialized message. Provided by the transport. */
    Core_ErrorType (*send)(void * context, const uint8_t * message, uint32_t length);
    void * context; /* Transport context handed to send. */
    Sm_ProxyType * proxies[SM_BINDING_PROXY_MAX]; /* Registered proxies. */
    uint32_t proxyCount; /* Number of registered proxies. */
    Sm_SkeletonType * skeletons[SM_BINDING_SKELETON_MAX]; /* Registered skeletons. */
    uint32_t skeletonCount; /* Number of registered skeletons. */
    Sm_UnroutedType unrouted; /* Optional; called with a message nobody handled. */
    void * unroutedContext; /* Handed to unrouted. */
} Sm_BindingType;

/** One queued request of a skeleton. */
typedef struct
{
    uint8_t used; /* 1 when the slot holds a request. */
    SomeIp_HeaderType header; /* Header of the request. */
    uint32_t length; /* Payload length. */
    uint8_t payload[SM_SKELETON_REQUEST_SIZE]; /* Payload of the request. */
} Sm_RequestType;

struct Sm_SkeletonType
{
    Sm_ServiceIdType service; /* Service offered. */
    uint8_t interfaceVersion; /* Interface version written into responses. */
    Sm_BindingType * binding; /* Binding the skeleton is registered on. */
    uint8_t offered; /* 1 while offered. */
    uint16_t clients[SM_SKELETON_CLIENT_MAX]; /* Clients allowed to receive events. */
    uint32_t clientCount; /* Number of clients. */
    Sm_RequestType requests[SM_SKELETON_QUEUE_MAX]; /* Ring of requests. */
    uint32_t requestHead; /* Index of the oldest request. */
    uint32_t requestCount; /* Requests waiting. */
    uint32_t dropped; /* Requests lost because the ring was full. */
};

struct Sm_ProxyType
{
    Sm_ServiceIdType service; /* Service used. */
    uint8_t interfaceVersion; /* Interface version written into requests. */
    Sm_BindingType * binding; /* Binding the proxy is registered on. */
    uint16_t clientId; /* Client identifier, high half of the request id. */
    uint16_t session; /* Session counter, low half of the request id. */
    uint8_t state; /* Sm_ProxyStateType */
    Sm_CallType calls[SM_PROXY_CALL_MAX]; /* Pending method calls. */
    Sm_SubscriptionType subscriptions[SM_PROXY_SUBSCRIPTION_MAX]; /* Events. */
};

#endif /* SM_TYPES_H */
