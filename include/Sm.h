/**
 * @file Sm.h
 * @module Sm
 * @brief SOME/IP service runtime: proxies, skeletons and one binding.
 * @description
 *   A binding ties the stack to one transport through a single send
 *   callback; every message that arrives on that transport is handed to
 *   Sm_BindingReceive, which routes it to the proxies and skeletons
 *   registered on the binding. A proxy sends method calls and receives
 *   responses and notifications. A skeleton receives requests and sends
 *   responses and notifications. Service discovery, timeouts on the wire
 *   and serialization of the payload are outside this module: SomeIpSd
 *   calls Sm_ProxySetAvailable and Sm_SkeletonAddClient, SomeIp writes
 *   the payload. Nothing is allocated at run time.
 * @srs SRS_Sm_00001
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */
#ifndef SM_H
#define SM_H

#include "Core_Error.h"
#include "Sm_Types.h"
#include "SomeIp_Types.h"

/* ----------------------------------------------------------------------- */
/* Binding                                                                 */
/* ----------------------------------------------------------------------- */

/**
 * @brief Initializes a binding on a transport.
 * @param[out] binding Binding object owned by the caller. Must not be NULL.
 * @param[in] send Callback that transmits one serialized message. Must not
 *            be NULL.
 * @param[in] context Transport context handed back to send. May be NULL.
 * @return CORE_E_OK, or CORE_E_INVALID_ARG for a NULL pointer.
 * @post No endpoint is registered.
 * @reentrant Not reentrant (one binding)
 * @isr Not callable from interrupt context
 * @serviceId 0x01
 * @srs SRS_Sm_00002
 */
Core_ErrorType Sm_BindingInit(Sm_BindingType * binding,
                              Core_ErrorType (* send)(void * context, const uint8_t * message, uint32_t length),
                              void * context);

/**
 * @brief Hands one received message to the endpoints of a binding.
 * @param[in] binding Binding that received the message. Must not be NULL.
 * @param[in] data Serialized SOME/IP message. Must not be NULL.
 * @param[in] length Length of data in bytes.
 * @return CORE_E_OK when the message was delivered, CORE_E_NOT_FOUND when
 *         no endpoint accepted it, CORE_E_INVALID_ARG for a NULL pointer,
 *         CORE_E_STATE_VIOLATION for a malformed message, CORE_E_BUSY when
 *         the skeleton's queue is full.
 * @details A request goes to the skeleton of the service. A response or an
 *          error goes to the proxy waiting for its request id. A
 *          notification goes to every proxy subscribed to the event.
 * @reentrant Not reentrant (one binding)
 * @isr Callable from interrupt context only when the transport is
 * @serviceId 0x02
 * @srs SRS_Sm_00003
 */
Core_ErrorType Sm_BindingReceive(Sm_BindingType * binding, const uint8_t * data, uint32_t length);

/**
 * @brief Registers a proxy on a binding.
 * @param[in] binding Binding to register on. Must not be NULL.
 * @param[in] proxy Proxy created with Sm_ProxyCreate. Must not be NULL.
 * @return CORE_E_OK, CORE_E_RESOURCE_UNAVAILABLE when the binding is full,
 *         CORE_E_INVALID_ARG for a NULL pointer.
 * @serviceId 0x03
 * @srs SRS_Sm_00002
 */
Core_ErrorType Sm_BindingRegisterProxy(Sm_BindingType * binding, Sm_ProxyType * proxy);

/**
 * @brief Removes a proxy from its binding.
 * @param[in] binding Binding the proxy is registered on. Must not be NULL.
 * @param[in] proxy Proxy to remove. Must not be NULL.
 * @return CORE_E_OK, CORE_E_NOT_FOUND when it is not registered,
 *         CORE_E_INVALID_ARG for a NULL pointer.
 * @serviceId 0x04
 * @srs SRS_Sm_00002
 */
Core_ErrorType Sm_BindingUnregisterProxy(Sm_BindingType * binding, Sm_ProxyType * proxy);

/**
 * @brief Registers a skeleton on a binding.
 * @param[in] binding Binding to register on. Must not be NULL.
 * @param[in] skeleton Skeleton created with Sm_SkeletonCreate. Must not be
 *            NULL.
 * @return CORE_E_OK, CORE_E_RESOURCE_UNAVAILABLE when the binding is full,
 *         CORE_E_INVALID_ARG for a NULL pointer.
 * @serviceId 0x05
 * @srs SRS_Sm_00002
 */
Core_ErrorType Sm_BindingRegisterSkeleton(Sm_BindingType * binding, Sm_SkeletonType * skeleton);

/**
 * @brief Removes a skeleton from its binding.
 * @param[in] binding Binding the skeleton is registered on. Must not be NULL.
 * @param[in] skeleton Skeleton to remove. Must not be NULL.
 * @return CORE_E_OK, CORE_E_NOT_FOUND when it is not registered,
 *         CORE_E_INVALID_ARG for a NULL pointer.
 * @serviceId 0x06
 * @srs SRS_Sm_00002
 */
Core_ErrorType Sm_BindingUnregisterSkeleton(Sm_BindingType * binding, Sm_SkeletonType * skeleton);

/* ----------------------------------------------------------------------- */
/* Proxy                                                                   */
/* ----------------------------------------------------------------------- */

/**
 * @brief Creates a proxy for one service instance.
 * @param[out] proxy Proxy object owned by the caller. Must not be NULL.
 * @param[in] service Service and instance to use.
 * @param[in] clientId Client identifier written into every request id.
 * @param[in] interfaceVersion Interface version written into every request.
 * @return CORE_E_OK, or CORE_E_INVALID_ARG for a NULL pointer.
 * @post The proxy is in SM_PROXY_INITIAL and not registered anywhere.
 * @serviceId 0x10
 * @srs SRS_Sm_00004
 */
Core_ErrorType Sm_ProxyCreate(Sm_ProxyType * proxy, Sm_ServiceIdType service, uint16_t clientId,
                              uint8_t interfaceVersion);

/**
 * @brief Marks a proxy as available or unavailable.
 * @param[in] proxy Proxy to change. Must not be NULL.
 * @param[in] available 1 when the service was found, 0 when it disappeared.
 * @return CORE_E_OK, or CORE_E_INVALID_ARG for a NULL pointer.
 * @details Called by service discovery. A proxy that lost the service
 *          cannot send requests and all pending calls time out at once.
 * @serviceId 0x11
 * @srs SRS_Sm_00004
 */
Core_ErrorType Sm_ProxySetAvailable(Sm_ProxyType * proxy, uint8_t available);

/**
 * @brief Sends a method request.
 * @param[in] proxy Proxy to send from. Must not be NULL, available and
 *            registered on a binding.
 * @param[in] methodId Method number of the service.
 * @param[in] payload Payload of the request. May be NULL when length is 0.
 * @param[in] length Payload length in bytes.
 * @param[in] timeoutTicks Ticks to wait for the response; 0 waits forever.
 * @param[out] requestId Identifier of the call, used to fetch the response.
 *            Must not be NULL.
 * @return CORE_E_OK, CORE_E_NOT_ALLOWED when the proxy is not available,
 *         CORE_E_RESOURCE_UNAVAILABLE when every call slot is in use,
 *         CORE_E_COMMUNICATION_ERROR when the transport refused the
 *         message, CORE_E_INVALID_ARG otherwise.
 * @serviceId 0x12
 * @srs SRS_Sm_00005
 */
Core_ErrorType Sm_ProxyRequest(Sm_ProxyType * proxy, uint16_t methodId, const uint8_t * payload,
                                uint32_t length, uint32_t timeoutTicks, uint32_t * requestId);

/**
 * @brief Sends a method request that does not expect a response.
 * @param[in] proxy Proxy to send from. Must not be NULL, available and
 *            registered on a binding.
 * @param[in] methodId Method number of the service.
 * @param[in] payload Payload of the request. May be NULL when length is 0.
 * @param[in] length Payload length in bytes.
 * @return CORE_E_OK, CORE_E_NOT_ALLOWED when the proxy is not available,
 *         CORE_E_COMMUNICATION_ERROR when the transport refused the
 *         message, CORE_E_INVALID_ARG otherwise.
 * @serviceId 0x13
 * @srs SRS_Sm_00005
 */
Core_ErrorType Sm_ProxySendNoReturn(Sm_ProxyType * proxy, uint16_t methodId, const uint8_t * payload,
                                    uint32_t length);

/**
 * @brief Fetches the response of a method call.
 * @param[in] proxy Proxy that sent the request. Must not be NULL.
 * @param[in] requestId Identifier returned by Sm_ProxyRequest.
 * @param[out] returnCode Return code of the response. May be NULL.
 * @param[out] payload Buffer for the response payload. May be NULL when
 *            length is 0.
 * @param[in] size Size of payload in bytes.
 * @param[out] length Length of the response payload. Must not be NULL.
 * @return CORE_E_OK and the slot is freed, CORE_E_BUSY while the response
 *         is pending, CORE_E_TIMEOUT when no response arrived in time,
 *         CORE_E_NOT_OK when an error response arrived (the payload is
 *         copied and the slot is freed), CORE_E_NOT_FOUND for an unknown
 *         request id, CORE_E_OUT_OF_RANGE when the buffer is too small
 *         (the slot stays occupied), CORE_E_INVALID_ARG otherwise.
 * @serviceId 0x14
 * @srs SRS_Sm_00005
 */
Core_ErrorType Sm_ProxyGetReply(Sm_ProxyType * proxy, uint32_t requestId, uint8_t * returnCode,
                                uint8_t * payload, uint32_t size, uint32_t * length);

/**
 * @brief Cancels a method call and frees its slot.
 * @param[in] proxy Proxy that sent the request. Must not be NULL.
 * @param[in] requestId Identifier returned by Sm_ProxyRequest.
 * @return CORE_E_OK, CORE_E_NOT_FOUND for an unknown request id,
 *         CORE_E_INVALID_ARG for a NULL pointer.
 * @serviceId 0x15
 * @srs SRS_Sm_00005
 */
Core_ErrorType Sm_ProxyCancel(Sm_ProxyType * proxy, uint32_t requestId);

/**
 * @brief Counts the ticks of the pending method calls.
 * @param[in] proxy Proxy to tick. Must not be NULL.
 * @return CORE_E_OK, or CORE_E_INVALID_ARG for a NULL pointer.
 * @details Every pending call with a non-zero timeout gets one tick
 *          closer to CORE_E_TIMEOUT. Call once per system tick.
 * @reentrant Not reentrant (one proxy)
 * @isr Not callable from interrupt context
 * @serviceId 0x16
 * @srs SRS_Sm_00005
 */
Core_ErrorType Sm_ProxyMainFunction(Sm_ProxyType * proxy);

/**
 * @brief Starts a subscription to one event.
 * @param[in] proxy Proxy to subscribe. Must not be NULL and available.
 * @param[in] eventId Event number of the service.
 * @return CORE_E_OK, CORE_E_RESOURCE_UNAVAILABLE when every subscription
 *         slot is in use, CORE_E_NOT_ALLOWED when the proxy is not
 *         available, CORE_E_INVALID_ARG otherwise.
 * @post The subscription is SM_SUBSCRIPTION_PENDING. Service discovery
 *       sends the Subscribe message and calls Sm_ProxySetSubscribed on the
 *       acknowledgement; notifications are stored from then on.
 * @serviceId 0x17
 * @srs SRS_Sm_00006
 */
Core_ErrorType Sm_ProxySubscribe(Sm_ProxyType * proxy, uint16_t eventId);

/**
 * @brief Sets the state of a subscription after service discovery's view.
 * @param[in] proxy Proxy with the subscription. Must not be NULL.
 * @param[in] eventId Event number of the subscription.
 * @param[in] state SM_SUBSCRIPTION_ACTIVE or SM_SUBSCRIPTION_STOPPED.
 * @return CORE_E_OK, CORE_E_NOT_FOUND for an unknown event,
 *         CORE_E_INVALID_ARG otherwise.
 * @serviceId 0x18
 * @srs SRS_Sm_00006
 */
Core_ErrorType Sm_ProxySetSubscribed(Sm_ProxyType * proxy, uint16_t eventId, uint8_t state);

/**
 * @brief Ends a subscription and drops a stored notification.
 * @param[in] proxy Proxy with the subscription. Must not be NULL.
 * @param[in] eventId Event number of the subscription.
 * @return CORE_E_OK, CORE_E_NOT_FOUND for an unknown event,
 *         CORE_E_INVALID_ARG otherwise.
 * @post The subscription is SM_SUBSCRIPTION_IDLE.
 * @serviceId 0x19
 * @srs SRS_Sm_00006
 */
Core_ErrorType Sm_ProxyUnsubscribe(Sm_ProxyType * proxy, uint16_t eventId);

/**
 * @brief Fetches the last notification of one event.
 * @param[in] proxy Proxy with the subscription. Must not be NULL.
 * @param[in] eventId Event number of the subscription.
 * @param[out] payload Buffer for the notification payload. May be NULL when
 *            size is 0.
 * @param[in] size Size of payload in bytes.
 * @param[out] length Length of the notification. Must not be NULL.
 * @return CORE_E_OK and the notification is consumed, CORE_E_BUSY when no
 *         notification is waiting, CORE_E_NOT_FOUND for an unknown event,
 *         CORE_E_OUT_OF_RANGE when the buffer is too small (the
 *         notification stays), CORE_E_INVALID_ARG otherwise.
 * @serviceId 0x1a
 * @srs SRS_Sm_00006
 */
Core_ErrorType Sm_ProxyGetEvent(Sm_ProxyType * proxy, uint16_t eventId, uint8_t * payload, uint32_t size,
                                uint32_t * length);

/* ----------------------------------------------------------------------- */
/* Skeleton                                                                */
/* ----------------------------------------------------------------------- */

/**
 * @brief Creates a skeleton for one service instance.
 * @param[out] skeleton Skeleton object owned by the caller. Must not be NULL.
 * @param[in] service Service and instance to offer.
 * @param[in] interfaceVersion Interface version written into every response.
 * @return CORE_E_OK, or CORE_E_INVALID_ARG for a NULL pointer.
 * @post The skeleton is not offered and has no client.
 * @serviceId 0x20
 * @srs SRS_Sm_00007
 */
Core_ErrorType Sm_SkeletonCreate(Sm_SkeletonType * skeleton, Sm_ServiceIdType service,
                                 uint8_t interfaceVersion);

/**
 * @brief Offers or stops offering the service.
 * @param[in] skeleton Skeleton to change. Must not be NULL.
 * @param[in] offered 1 to offer, 0 to stop offering.
 * @return CORE_E_OK, or CORE_E_INVALID_ARG for a NULL pointer.
 * @details Called by service discovery together with the OfferService
 *          message. A request for a service that is not offered is
 *          answered with E_UNKNOWN_SERVICE. Stopping the offer drops the
 *          queued requests and the client list.
 * @serviceId 0x21
 * @srs SRS_Sm_00007
 */
Core_ErrorType Sm_SkeletonSetOffered(Sm_SkeletonType * skeleton, uint8_t offered);

/**
 * @brief Fetches the oldest queued request.
 * @param[in] skeleton Skeleton with the request. Must not be NULL.
 * @param[out] header Header of the request. Must not be NULL; the request
 *            id is needed to answer.
 * @param[out] payload Buffer for the request payload. May be NULL when
 *            size is 0.
 * @param[in] size Size of payload in bytes.
 * @param[out] length Length of the request payload. Must not be NULL.
 * @return CORE_E_OK and the request is dequeued, CORE_E_BUSY when no
 *         request is waiting, CORE_E_INVALID_ARG otherwise.
 * @serviceId 0x22
 * @srs SRS_Sm_00008
 */
Core_ErrorType Sm_SkeletonGetRequest(Sm_SkeletonType * skeleton, SomeIp_HeaderType * header, uint8_t * payload,
                                     uint32_t size, uint32_t * length);

/**
 * @brief Sends the response to a request.
 * @param[in] skeleton Skeleton that received the request. Must not be NULL
 *            and registered on a binding.
 * @param[in] requestHeader Header of the request as fetched with
 *            Sm_SkeletonGetRequest. Must not be NULL.
 * @param[in] returnCode Return code of the service method.
 * @param[in] payload Payload of the response. May be NULL when length is 0.
 * @param[in] length Payload length in bytes.
 * @return CORE_E_OK, CORE_E_COMMUNICATION_ERROR when the transport
 *         refused the message, CORE_E_INVALID_ARG otherwise.
 * @details A request without return (fire and forget) is not answered;
 *          the message is discarded and CORE_E_OK is returned.
 * @serviceId 0x23
 * @srs SRS_Sm_00008
 */
Core_ErrorType Sm_SkeletonSendResponse(Sm_SkeletonType * skeleton, const SomeIp_HeaderType * requestHeader,
                                       SomeIp_ReturnCode returnCode, const uint8_t * payload, uint32_t length);

/**
 * @brief Allows a client to receive notifications.
 * @param[in] skeleton Skeleton that will send. Must not be NULL.
 * @param[in] clientId Client identifier from the Subscribe request.
 * @return CORE_E_OK, CORE_E_RESOURCE_UNAVAILABLE when the client list is
 *         full, CORE_E_INVALID_ARG otherwise. A client already in the
 *         list is left unchanged and CORE_E_OK is returned.
 * @details Called by service discovery when it acknowledges a Subscribe.
 * @serviceId 0x24
 * @srs SRS_Sm_00009
 */
Core_ErrorType Sm_SkeletonAddClient(Sm_SkeletonType * skeleton, uint16_t clientId);

/**
 * @brief Removes a client; it receives no further notifications.
 * @param[in] skeleton Skeleton that sent to the client. Must not be NULL.
 * @param[in] clientId Client identifier from the StopSubscribe request.
 * @return CORE_E_OK, CORE_E_NOT_FOUND for an unknown client,
 *         CORE_E_INVALID_ARG otherwise.
 * @serviceId 0x25
 * @srs SRS_Sm_00009
 */
Core_ErrorType Sm_SkeletonRemoveClient(Sm_SkeletonType * skeleton, uint16_t clientId);

/**
 * @brief Sends a notification to every client.
 * @param[in] skeleton Skeleton to send from. Must not be NULL and
 *            registered on a binding.
 * @param[in] eventId Event number of the service.
 * @param[in] payload Payload of the notification. May be NULL when length
 *            is 0.
 * @param[in] length Payload length in bytes.
 * @return CORE_E_OK when every message was sent, CORE_E_COMMUNICATION_ERROR
 *         when the transport refused one, CORE_E_INVALID_ARG otherwise.
 * @serviceId 0x26
 * @srs SRS_Sm_00009
 */
Core_ErrorType Sm_SkeletonNotify(Sm_SkeletonType * skeleton, uint16_t eventId, const uint8_t * payload,
                                 uint32_t length);

/**
 * @brief Reads the number of requests lost because the queue was full.
 * @param[in] skeleton Skeleton to inspect. Must not be NULL.
 * @return The number of dropped requests since creation.
 * @serviceId 0x27
 * @srs SRS_Sm_00008
 */
uint32_t Sm_SkeletonGetDroppedCount(const Sm_SkeletonType * skeleton);

/**
 * @brief Installs an access hook on a binding.
 * @description Every message the binding sends or receives is handed to
 *              the hook with the process of the binding, the service and
 *              method or event id and the permission it needs. A denied
 *              message is dropped: not sent, not delivered, and the call
 *              that carried it returns CORE_E_NOT_ALLOWED. Iam provides the
 *              hook; NULL removes it.
 * @param binding Binding to guard. Must not be NULL.
 * @param access Hook of the access control. May be NULL.
 * @param context Handed to access. May be NULL.
 * @return CORE_E_OK, CORE_E_INVALID_ARG.
 * @serviceId 0x29
 * @reentrant FALSE
 * @isr FALSE
 * @srs SRS_Sm_00011
 */
Core_ErrorType Sm_BindingSetAccess(Sm_BindingType * binding, Sm_AccessCheckType access, void * context);

/**
 * @brief Sets the process that owns a binding.
 * @description The access hook receives this id for every message of the
 *              binding. The default is 0.
 * @param binding Binding. Must not be NULL.
 * @param process Process id.
 * @return CORE_E_OK, CORE_E_INVALID_ARG.
 * @serviceId 0x2a
 * @reentrant FALSE
 * @isr FALSE
 * @srs SRS_Sm_00011
 */
Core_ErrorType Sm_BindingSetProcess(Sm_BindingType * binding, uint16_t process);

/**
 * @brief Installs message protection on a binding.
 * @description Both hooks receive securityContext. A NULL pair removes the
 *              protection. A protected binding protects every message it
 *              sends and verifies every message before dispatching it; a
 *              message failing the check is dropped and the verify result is
 *              returned by Sm_BindingReceive.
 * @param binding Binding to protect. Must not be NULL.
 * @param protect Appends the authenticator to an outgoing message. May be NULL.
 * @param verify Checks and strips the authenticator of an incoming message. May be NULL.
 * @param securityContext Handed to both hooks. May be NULL.
 * @return CORE_E_OK, CORE_E_INVALID_ARG when binding is NULL or only one
 *         hook is given.
 * @serviceId 0x28
 * @reentrant FALSE
 * @isr FALSE
 * @srs SRS_Sm_00010
 */
Core_ErrorType Sm_BindingSetSecurity(Sm_BindingType * binding, Sm_SecurityProtectType protect,
                                     Sm_SecurityVerifyType verify, void * securityContext);

/**
 * @brief Installs the hook that receives the messages no endpoint of a binding handled.
 * @description The service gateway (Gw) installs it on a binding whose
 *              messages may belong to a service of another binding. The hook
 *              receives the plain message (after the protection check) and
 *              its result is the result of Sm_BindingReceive.
 * @param binding Binding. Must not be NULL.
 * @param unrouted Hook; NULL drops unhandled messages again.
 * @param context Handed to the hook. May be NULL.
 * @return CORE_E_OK, CORE_E_INVALID_ARG.
 * @serviceId 0x2b
 * @reentrant FALSE
 * @isr FALSE
 * @srs SRS_Sm_00012
 */
Core_ErrorType Sm_BindingSetUnrouted(Sm_BindingType * binding, Sm_UnroutedType unrouted, void * context);

/**
 * @brief Sends a whole serialized message through a binding as it is.
 * @description The access hook and the protection of the target binding apply
 *              as for every message the binding sends; the payload is not
 *              interpreted.
 * @param binding Binding to send on. Must not be NULL.
 * @param message Whole serialized message. Must not be NULL.
 * @param length Bytes.
 * @return CORE_E_OK, CORE_E_INVALID_ARG, CORE_E_STATE_VIOLATION for a malformed
 *         message, CORE_E_NOT_ALLOWED, CORE_E_COMMUNICATION_ERROR.
 * @serviceId 0x2c
 * @reentrant FALSE
 * @isr FALSE
 * @srs SRS_Sm_00012
 */
Core_ErrorType Sm_BindingForward(Sm_BindingType * binding, const uint8_t * message, uint32_t length);

#endif /* SM_H */
