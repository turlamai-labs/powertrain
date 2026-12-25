/**
 * @file Sm.c
 * @module Sm
 * @brief SOME/IP service runtime: proxies, skeletons and one binding.
 * @description
 *   One binding owns the routing table: the proxies and skeletons
 *   registered on it. Received messages are parsed once and handed to the
 *   endpoint that matches the service; responses are matched by request
 *   id, notifications by the subscription state. Messages are serialized
 *   with SomeIp into a stack buffer and passed to the transport callback.
 * @srs SRS_Sm_00002, SRS_Sm_00003, SRS_Sm_00004, SRS_Sm_00005,
 *      SRS_Sm_00006, SRS_Sm_00007, SRS_Sm_00008, SRS_Sm_00009, SRS_Sm_00010, SRS_Sm_00011, SRS_Sm_00012
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */
#include <string.h>

#include "Log.h"
#include "Sm.h"
#include "SomeIp.h"

/**
 * @brief Builds the message identifier of a method of a service.
 * @param service Service identifier.
 * @param methodId Method or event number.
 * @return The message identifier.
 */
static uint32_t Sm_buildMessageId(const Sm_ServiceIdType * service, uint16_t methodId)
{
    return SomeIp_BuildMessageId(service->service, methodId);
}

/**
 * @brief Asks the access hook of a binding whether a message may pass.
 * @param binding Binding. Must not be NULL.
 * @param header Header of the message.
 * @return CORE_E_OK, CORE_E_NOT_ALLOWED when the hook denies.
 */
static Core_ErrorType Sm_checkAccess(const Sm_BindingType * binding, const SomeIp_HeaderType * header)
{
    Core_ErrorType result = CORE_E_OK;

    if (binding->access != NULL)
    {
        const uint8_t permission = (header->messageType == SOMEIP_MESSAGE_NOTIFICATION) ? SM_PERMISSION_NOTIFY
                                                                                        : SM_PERMISSION_INVOKE;

        result = (binding->access(binding->accessContext, binding->process, (uint16_t)(header->messageId >> 16),
                                  (uint16_t)header->messageId, permission) == CORE_E_OK)
                     ? CORE_E_OK
                     : CORE_E_NOT_ALLOWED;
    }

    return result;
}

/**
 * @brief Sends a serialized message through a binding as it is.
 * @param binding Binding to send on.
 * @param header Header of the message; used for the access check.
 * @param message Whole serialized message.
 * @param written Bytes of the message.
 * @return CORE_E_OK, CORE_E_COMMUNICATION_ERROR when the transport refused
 *         the message, CORE_E_NOT_ALLOWED when the access hook denies it.
 */
static Core_ErrorType Sm_sendRaw(Sm_BindingType * binding, const SomeIp_HeaderType * header, const uint8_t * message,
                                uint32_t written)
{
    uint8_t secured[SM_MESSAGE_MAX_SIZE + SM_SECURITY_EXTRA];
    const uint8_t * outgoing = message;
    uint32_t outgoingLength = 0U;
    Core_ErrorType result;

    if (Sm_checkAccess(binding, header) != CORE_E_OK)
    {
        /* The process of the binding may not send this message. */
        result = CORE_E_NOT_ALLOWED;
    }
    else if (binding->protect != NULL)
    {
        /* The protection appends its authenticator to the whole message. */
        outgoing = secured;
        result = binding->protect(binding->securityContext, message, written, secured, sizeof(secured),
                                  &outgoingLength);
        if (result == CORE_E_OK)
        {
            result = (binding->send(binding->context, outgoing, outgoingLength) == CORE_E_OK) ? CORE_E_OK
                                                                                               : CORE_E_COMMUNICATION_ERROR;
        }
    }
    else if (binding->send(binding->context, message, written) != CORE_E_OK)
    {
        result = CORE_E_COMMUNICATION_ERROR;
    }
    else
    {
        result = CORE_E_OK;
    }

    return result;
}

/**
 * @brief Serializes a message and hands it to the transport.
 * @param binding Binding to send on.
 * @param header Header to write; the length field is filled in.
 * @param payload Payload, may be NULL when length is 0.
 * @param length Payload length.
 * @return CORE_E_OK, CORE_E_COMMUNICATION_ERROR when the transport refused
 *         the message or it does not fit the stack buffer, CORE_E_NOT_ALLOWED
 *         when the access hook denies the message.
 */
static Core_ErrorType Sm_send(Sm_BindingType * binding, SomeIp_HeaderType * header, const uint8_t * payload,
                              uint32_t length)
{
    uint8_t message[SM_MESSAGE_MAX_SIZE];
    uint32_t written = 0U;
    Core_ErrorType result = SomeIp_SerializeMessage(header, payload, length, message, sizeof(message), &written);

    if (result != CORE_E_OK)
    {
        result = CORE_E_COMMUNICATION_ERROR;
    }
    else
    {
        result = Sm_sendRaw(binding, header, message, written);
    }

    return result;
}

/**
 * @brief Sends an error response for a request the stack will not serve.
 * @param binding Binding the request arrived on.
 * @param request Header of the request.
 * @param returnCode Reason of the rejection.
 */
static void Sm_sendError(Sm_BindingType * binding, const SomeIp_HeaderType * request, SomeIp_ReturnCode returnCode)
{
    SomeIp_HeaderType header;

    header.messageId = request->messageId | 0x8000U;
    header.requestId = request->requestId;
    header.protocolVersion = SOMEIP_PROTOCOL_VERSION;
    header.interfaceVersion = request->interfaceVersion;
    header.messageType = (uint8_t)SOMEIP_MESSAGE_ERROR;
    header.returnCode = (uint8_t)returnCode;
    header.length = 0U;
    (void)Sm_send(binding, &header, NULL, 0U);
}

/* ----------------------------------------------------------------------- */
/* Binding                                                                 */
/* ----------------------------------------------------------------------- */

Core_ErrorType Sm_BindingInit(Sm_BindingType * binding,
                              Core_ErrorType (* send)(void * context, const uint8_t * message, uint32_t length),
                              void * context)
{
    Core_ErrorType result = CORE_E_OK;

    if ((binding == NULL) || (send == NULL))
    {
        result = CORE_E_INVALID_ARG;
    }
    else
    {
        (void)memset(binding, 0, sizeof(*binding));
        binding->send = send;
        binding->context = context;
    }

    return result;
}

Core_ErrorType Sm_BindingRegisterProxy(Sm_BindingType * binding, Sm_ProxyType * proxy)
{
    Core_ErrorType result = CORE_E_INVALID_ARG;

    if ((binding != NULL) && (proxy != NULL))
    {
        if (proxy->binding == binding)
        {
            result = CORE_E_OK; /* Already registered. */
        }
        else if (binding->proxyCount >= SM_BINDING_PROXY_MAX)
        {
            result = CORE_E_RESOURCE_UNAVAILABLE;
        }
        else
        {
            binding->proxies[binding->proxyCount] = proxy;
            binding->proxyCount++;
            proxy->binding = binding;
            result = CORE_E_OK;
        }
    }

    return result;
}

Core_ErrorType Sm_BindingUnregisterProxy(Sm_BindingType * binding, Sm_ProxyType * proxy)
{
    Core_ErrorType result = CORE_E_INVALID_ARG;

    if ((binding != NULL) && (proxy != NULL))
    {
        result = CORE_E_NOT_FOUND;
        for (uint32_t index = 0U; index < binding->proxyCount; index++)
        {
            if (binding->proxies[index] == proxy)
            {
                for (uint32_t move = index; (move + 1U) < binding->proxyCount; move++)
                {
                    binding->proxies[move] = binding->proxies[move + 1U];
                }
                binding->proxyCount--;
                binding->proxies[binding->proxyCount] = NULL;
                proxy->binding = NULL;
                result = CORE_E_OK;
                break;
            }
        }
    }

    return result;
}

Core_ErrorType Sm_BindingRegisterSkeleton(Sm_BindingType * binding, Sm_SkeletonType * skeleton)
{
    Core_ErrorType result = CORE_E_INVALID_ARG;

    if ((binding != NULL) && (skeleton != NULL))
    {
        if (skeleton->binding == binding)
        {
            result = CORE_E_OK; /* Already registered. */
        }
        else if (binding->skeletonCount >= SM_BINDING_SKELETON_MAX)
        {
            result = CORE_E_RESOURCE_UNAVAILABLE;
        }
        else
        {
            binding->skeletons[binding->skeletonCount] = skeleton;
            binding->skeletonCount++;
            skeleton->binding = binding;
            result = CORE_E_OK;
        }
    }

    return result;
}

Core_ErrorType Sm_BindingUnregisterSkeleton(Sm_BindingType * binding, Sm_SkeletonType * skeleton)
{
    Core_ErrorType result = CORE_E_INVALID_ARG;

    if ((binding != NULL) && (skeleton != NULL))
    {
        result = CORE_E_NOT_FOUND;
        for (uint32_t index = 0U; index < binding->skeletonCount; index++)
        {
            if (binding->skeletons[index] == skeleton)
            {
                for (uint32_t move = index; (move + 1U) < binding->skeletonCount; move++)
                {
                    binding->skeletons[move] = binding->skeletons[move + 1U];
                }
                binding->skeletonCount--;
                binding->skeletons[binding->skeletonCount] = NULL;
                skeleton->binding = NULL;
                result = CORE_E_OK;
                break;
            }
        }
    }

    return result;
}

/**
 * @brief Queues a request on a skeleton and rejects what cannot be served.
 * @param binding Binding the request arrived on.
 * @param header Header of the request.
 * @param payload Payload of the request.
 * @param length Payload length.
 * @return CORE_E_OK, CORE_E_BUSY when the queue is full.
 */
static Core_ErrorType Sm_deliverRequest(Sm_BindingType * binding, const SomeIp_HeaderType * header,
                                        const uint8_t * payload, uint32_t length)
{
    Core_ErrorType result = CORE_E_NOT_FOUND;
    const uint16_t serviceId = (uint16_t)SomeIp_GetServiceId(header->messageId);
    const uint8_t expectsReply = (uint8_t)(header->messageType == (uint8_t)SOMEIP_MESSAGE_REQUEST);

    for (uint32_t index = 0U; index < binding->skeletonCount; index++)
    {
        Sm_SkeletonType * skeleton = binding->skeletons[index];

        if (skeleton->service.service != serviceId)
        {
            continue;
        }

        if (skeleton->offered == 0U)
        {
            if (expectsReply != 0U)
            {
                Sm_sendError(binding, header, SOMEIP_RETURN_E_UNKNOWN_SERVICE);
            }
        }
        else if (skeleton->interfaceVersion != header->interfaceVersion)
        {
            if (expectsReply != 0U)
            {
                Sm_sendError(binding, header, SOMEIP_RETURN_E_WRONG_INTERFACE_VERSION);
            }
        }
        else
        {
            result = CORE_E_BUSY;
            if (skeleton->requestCount < SM_SKELETON_QUEUE_MAX)
            {
                uint32_t slot = (skeleton->requestHead + skeleton->requestCount) % SM_SKELETON_QUEUE_MAX;
                uint32_t copyLength = (length <= SM_SKELETON_REQUEST_SIZE) ? length : SM_SKELETON_REQUEST_SIZE;

                skeleton->requests[slot].used = 1U;
                skeleton->requests[slot].header = *header;
                (void)memcpy(skeleton->requests[slot].payload, payload, copyLength);
                skeleton->requests[slot].length = copyLength;
                skeleton->requestCount++;
                result = CORE_E_OK;
            }
            else
            {
                skeleton->dropped++;
            }

            if ((result != CORE_E_OK) && (expectsReply != 0U))
            {
                Sm_sendError(binding, header, SOMEIP_RETURN_E_NOT_OK);
            }
        }

        return result;
    }

    /* No skeleton here: the gateway may route the message; only an unhandled
     * request is answered with an error (see Sm_BindingReceive). */
    if ((expectsReply != 0U) && (binding->unrouted == NULL))
    {
        Sm_sendError(binding, header, SOMEIP_RETURN_E_UNKNOWN_SERVICE);
    }

    return result;
}

/**
 * @brief Stores a response on the proxy waiting for it.
 * @param binding Binding the response arrived on.
 * @param header Header of the response.
 * @param payload Payload of the response.
 * @param length Payload length.
 * @return CORE_E_OK, CORE_E_NOT_FOUND when no proxy waits for the id.
 */
static Core_ErrorType Sm_deliverResponse(Sm_BindingType * binding, const SomeIp_HeaderType * header,
                                         const uint8_t * payload, uint32_t length)
{
    Core_ErrorType result = CORE_E_NOT_FOUND;

    for (uint32_t index = 0U; (index < binding->proxyCount) && (result != CORE_E_OK); index++)
    {
        Sm_ProxyType * proxy = binding->proxies[index];

        for (uint32_t call = 0U; call < SM_PROXY_CALL_MAX; call++)
        {
            Sm_CallType * pending = &proxy->calls[call];

            if ((pending->state == (uint8_t)SM_CALL_PENDING) && (pending->requestId == header->requestId))
            {
                uint32_t copyLength = (length <= SM_PROXY_REPLY_SIZE) ? length : SM_PROXY_REPLY_SIZE;

                (void)memcpy(pending->reply, payload, copyLength);
                pending->replyLength = copyLength;
                pending->replyCode = header->returnCode;
                pending->state = (uint8_t)((header->messageType == (uint8_t)SOMEIP_MESSAGE_RESPONSE)
                                               ? SM_CALL_REPLIED
                                               : SM_CALL_FAILED);
                result = CORE_E_OK;
                break;
            }
        }
    }

    return result;
}

/**
 * @brief Stores a notification on every proxy subscribed to the event.
 * @param binding Binding the notification arrived on.
 * @param header Header of the notification.
 * @param payload Payload of the notification.
 * @param length Payload length.
 * @return CORE_E_OK when at least one proxy stored it, CORE_E_NOT_FOUND otherwise.
 */
static Core_ErrorType Sm_deliverNotification(Sm_BindingType * binding, const SomeIp_HeaderType * header,
                                              const uint8_t * payload, uint32_t length)
{
    Core_ErrorType result = CORE_E_NOT_FOUND;
    const uint16_t serviceId = (uint16_t)SomeIp_GetServiceId(header->messageId);
    const uint16_t eventId = (uint16_t)SomeIp_GetMethodId(header->messageId);

    for (uint32_t index = 0U; index < binding->proxyCount; index++)
    {
        Sm_ProxyType * proxy = binding->proxies[index];

        if (proxy->service.service != serviceId)
        {
            continue;
        }

        for (uint32_t sub = 0U; sub < SM_PROXY_SUBSCRIPTION_MAX; sub++)
        {
            Sm_SubscriptionType * subscription = &proxy->subscriptions[sub];

            if ((subscription->state == (uint8_t)SM_SUBSCRIPTION_ACTIVE) && (subscription->eventId == eventId))
            {
                uint32_t copyLength = (length <= SM_PROXY_EVENT_SIZE) ? length : SM_PROXY_EVENT_SIZE;

                (void)memcpy(subscription->data, payload, copyLength);
                subscription->length = copyLength;
                subscription->pending = 1U;
                result = CORE_E_OK;
            }
        }
    }

    return result;
}

/**
 * @brief Dispatches one message that already passed the protection check.
 * @param binding Binding that received the message. Must not be NULL.
 * @param data Whole serialized message. Must not be NULL.
 * @param length Bytes.
 * @return CORE_E_OK, CORE_E_STATE_VIOLATION for a malformed message,
 *         CORE_E_NOT_FOUND when nobody handles it.
 */
static Core_ErrorType Sm_BindingReceivePlain(Sm_BindingType * binding, const uint8_t * data, uint32_t length)
{
    Core_ErrorType result;
    SomeIp_HeaderType header;
    const uint8_t * payload = NULL;
    uint32_t payloadLength = 0U;

    result = SomeIp_DeserializeMessage(data, length, &header, &payload, &payloadLength);
    if (result != CORE_E_OK)
    {
        result = CORE_E_STATE_VIOLATION;
    }
    else if (Sm_checkAccess(binding, &header) != CORE_E_OK)
    {
        /* The process of the binding may not receive this message. */
        result = CORE_E_NOT_ALLOWED;
    }
    else
    {
        switch (header.messageType)
        {
            case SOMEIP_MESSAGE_REQUEST:
            case SOMEIP_MESSAGE_REQUEST_NO_RETURN:
                result = Sm_deliverRequest(binding, &header, payload, payloadLength);
                break;
            case SOMEIP_MESSAGE_RESPONSE:
            case SOMEIP_MESSAGE_ERROR:
                result = Sm_deliverResponse(binding, &header, payload, payloadLength);
                break;
            case SOMEIP_MESSAGE_NOTIFICATION:
                result = Sm_deliverNotification(binding, &header, payload, payloadLength);
                break;
            default:
                result = CORE_E_STATE_VIOLATION;
                break;
        }
    }

    return result;
}

Core_ErrorType Sm_BindingReceive(Sm_BindingType * binding, const uint8_t * data, uint32_t length)
{
    Core_ErrorType result;
    const uint8_t * plain = NULL;
    uint32_t plainLength = 0U;

    if ((binding == NULL) || (data == NULL))
    {
        result = CORE_E_INVALID_ARG;
    }
    else if (binding->verify != NULL)
    {
        /* A protected binding hands back only messages that passed the check. */
        uint8_t inner[SM_MESSAGE_MAX_SIZE];
        uint32_t innerLength = 0U;

        result = binding->verify(binding->securityContext, data, length, inner, sizeof(inner), &innerLength);
        if (result == CORE_E_OK)
        {
            result = Sm_BindingReceivePlain(binding, inner, innerLength);
            plain = inner;
            plainLength = innerLength;
        }
    }
    else
    {
        plain = data;
        plainLength = length;
        result = Sm_BindingReceivePlain(binding, data, length);
    }
    if ((result == CORE_E_NOT_FOUND) && (binding->unrouted != NULL))
    {
        SomeIp_HeaderType header;
        const uint8_t * payload = NULL;
        uint32_t payloadLength = 0U;

        /* Nobody on this binding handles the message: the gateway may route it. */
        result = binding->unrouted(binding->unroutedContext, binding, plain, plainLength);
        if ((result == CORE_E_NOT_FOUND) && (SomeIp_DeserializeMessage(plain, plainLength, &header, &payload,
                                                              &payloadLength) == CORE_E_OK)
            && (header.messageType == (uint8_t)SOMEIP_MESSAGE_REQUEST))
        {
            /* No route either: the sender gets its error. */
            Sm_sendError(binding, &header, SOMEIP_RETURN_E_UNKNOWN_SERVICE);
        }
    }

    return result;
}

/* ----------------------------------------------------------------------- */
/* Proxy                                                                   */
/* ----------------------------------------------------------------------- */

Core_ErrorType Sm_ProxyCreate(Sm_ProxyType * proxy, Sm_ServiceIdType service, uint16_t clientId,
                              uint8_t interfaceVersion)
{
    Core_ErrorType result = CORE_E_OK;

    if (proxy == NULL)
    {
        result = CORE_E_INVALID_ARG;
    }
    else
    {
        (void)memset(proxy, 0, sizeof(*proxy));
        proxy->service = service;
        proxy->clientId = clientId;
        proxy->interfaceVersion = interfaceVersion;
        proxy->state = (uint8_t)SM_PROXY_INITIAL;
    }

    return result;
}

Core_ErrorType Sm_ProxySetAvailable(Sm_ProxyType * proxy, uint8_t available)
{
    Core_ErrorType result = CORE_E_OK;

    if (proxy == NULL)
    {
        result = CORE_E_INVALID_ARG;
    }
    else if (available != 0U)
    {
        proxy->state = (uint8_t)SM_PROXY_AVAILABLE;
    }
    else
    {
        proxy->state = (uint8_t)SM_PROXY_INITIAL;
        /* Every call ends at once; subscriptions wait for a new find. */
        for (uint32_t call = 0U; call < SM_PROXY_CALL_MAX; call++)
        {
            if (proxy->calls[call].state == (uint8_t)SM_CALL_PENDING)
            {
                proxy->calls[call].state = (uint8_t)SM_CALL_TIMED_OUT;
            }
        }

        for (uint32_t sub = 0U; sub < SM_PROXY_SUBSCRIPTION_MAX; sub++)
        {
            if (proxy->subscriptions[sub].state != (uint8_t)SM_SUBSCRIPTION_IDLE)
            {
                proxy->subscriptions[sub].state = (uint8_t)SM_SUBSCRIPTION_STOPPED;
            }
        }
    }

    return result;
}

/**
 * @brief Builds the header of an outgoing message of a proxy.
 * @param proxy Proxy that sends.
 * @param methodId Method or event number.
 * @param messageType Type of the message.
 * @return The header with a fresh request id.
 */
static SomeIp_HeaderType Sm_buildProxyHeader(Sm_ProxyType * proxy, uint16_t methodId, uint8_t messageType)
{
    SomeIp_HeaderType header;

    proxy->session++;
    if (proxy->session == 0U)
    {
        proxy->session = 1U; /* Session 0 is reserved. */
    }

    header.messageId = Sm_buildMessageId(&proxy->service, methodId);
    header.requestId = ((uint32_t)proxy->clientId << 16) | (uint32_t)proxy->session;
    header.protocolVersion = SOMEIP_PROTOCOL_VERSION;
    header.interfaceVersion = proxy->interfaceVersion;
    header.messageType = messageType;
    header.returnCode = (uint8_t)SOMEIP_RETURN_E_OK;
    header.length = 0U;

    return header;
}

/**
 * @brief Checks that a proxy can send.
 * @param proxy Proxy to check.
 * @return CORE_E_OK, CORE_E_INVALID_ARG, CORE_E_NOT_ALLOWED or
 *         CORE_E_STATE_VIOLATION when it is not registered on a binding.
 */
static Core_ErrorType Sm_checkProxyReady(const Sm_ProxyType * proxy)
{
    Core_ErrorType result = CORE_E_OK;

    if (proxy == NULL)
    {
        result = CORE_E_INVALID_ARG;
    }
    else if (proxy->state == (uint8_t)SM_PROXY_INITIAL)
    {
        result = CORE_E_NOT_ALLOWED;
    }
    else if (proxy->binding == NULL)
    {
        result = CORE_E_STATE_VIOLATION;
    }
    else
    {
        result = CORE_E_OK;
    }

    return result;
}

Core_ErrorType Sm_ProxyRequest(Sm_ProxyType * proxy, uint16_t methodId, const uint8_t * payload,
                                uint32_t length, uint32_t timeoutTicks, uint32_t * requestId)
{
    Core_ErrorType result = Sm_checkProxyReady(proxy);

    if ((result == CORE_E_OK) && (requestId == NULL))
    {
        result = CORE_E_INVALID_ARG;
    }
    else if ((result == CORE_E_OK) && (payload == NULL) && (length != 0U))
    {
        result = CORE_E_INVALID_ARG;
    }
    else if (result == CORE_E_OK)
    {
        result = CORE_E_RESOURCE_UNAVAILABLE;
        for (uint32_t call = 0U; call < SM_PROXY_CALL_MAX; call++)
        {
            if (proxy->calls[call].state == (uint8_t)SM_CALL_FREE)
            {
                SomeIp_HeaderType header = Sm_buildProxyHeader(proxy, methodId, (uint8_t)SOMEIP_MESSAGE_REQUEST);

                result = Sm_send(proxy->binding, &header, payload, length);
                if (result == CORE_E_OK)
                {
                    proxy->calls[call].state = (uint8_t)SM_CALL_PENDING;
                    proxy->calls[call].requestId = header.requestId;
                    proxy->calls[call].timeoutTicks = timeoutTicks;
                    proxy->calls[call].timeoutReload = timeoutTicks;
                    proxy->calls[call].replyLength = 0U;
                    proxy->calls[call].replyCode = (uint8_t)SOMEIP_RETURN_E_OK;
                    *requestId = header.requestId;
                }
                break;
            }
        }
    }

    return result;
}

Core_ErrorType Sm_ProxySendNoReturn(Sm_ProxyType * proxy, uint16_t methodId, const uint8_t * payload,
                                    uint32_t length)
{
    Core_ErrorType result = Sm_checkProxyReady(proxy);

    if ((result == CORE_E_OK) && (payload == NULL) && (length != 0U))
    {
        result = CORE_E_INVALID_ARG;
    }
    else if (result == CORE_E_OK)
    {
        SomeIp_HeaderType header = Sm_buildProxyHeader(proxy, methodId, (uint8_t)SOMEIP_MESSAGE_REQUEST_NO_RETURN);

        result = Sm_send(proxy->binding, &header, payload, length);
    }

    return result;
}

/**
 * @brief Finds the call slot of a request id.
 * @param proxy Proxy that sent the request.
 * @param requestId Identifier of the call.
 * @return The slot, or NULL.
 */
static Sm_CallType * Sm_findCall(Sm_ProxyType * proxy, uint32_t requestId)
{
    Sm_CallType * found = NULL;

    for (uint32_t call = 0U; call < SM_PROXY_CALL_MAX; call++)
    {
        if ((proxy->calls[call].state != (uint8_t)SM_CALL_FREE) && (proxy->calls[call].requestId == requestId))
        {
            found = &proxy->calls[call];
            break;
        }
    }

    return found;
}

Core_ErrorType Sm_ProxyGetReply(Sm_ProxyType * proxy, uint32_t requestId, uint8_t * returnCode,
                                uint8_t * payload, uint32_t size, uint32_t * length)
{
    Core_ErrorType result = CORE_E_INVALID_ARG;
    Sm_CallType * call;

    if ((proxy != NULL) && (length != NULL))
    {
        call = Sm_findCall(proxy, requestId);
        if (call == NULL)
        {
            result = CORE_E_NOT_FOUND;
        }
        else if (call->state == (uint8_t)SM_CALL_PENDING)
        {
            result = CORE_E_BUSY;
        }
        else if (call->state == (uint8_t)SM_CALL_TIMED_OUT)
        {
            call->state = (uint8_t)SM_CALL_FREE;
            result = CORE_E_TIMEOUT;
        }
        else if ((call->replyLength > size) || (payload == NULL))
        {
            result = CORE_E_OUT_OF_RANGE; /* The slot stays until it fits. */
        }
        else
        {
            (void)memcpy(payload, call->reply, call->replyLength);
            *length = call->replyLength;
            if (returnCode != NULL)
            {
                *returnCode = call->replyCode;
            }
            result = (call->state == (uint8_t)SM_CALL_REPLIED) ? CORE_E_OK : CORE_E_NOT_OK;
            call->state = (uint8_t)SM_CALL_FREE;
        }
    }

    return result;
}

Core_ErrorType Sm_ProxyCancel(Sm_ProxyType * proxy, uint32_t requestId)
{
    Core_ErrorType result = CORE_E_INVALID_ARG;
    Sm_CallType * call;

    if (proxy != NULL)
    {
        call = Sm_findCall(proxy, requestId);
        if (call == NULL)
        {
            result = CORE_E_NOT_FOUND;
        }
        else
        {
            call->state = (uint8_t)SM_CALL_FREE;
            result = CORE_E_OK;
        }
    }

    return result;
}

Core_ErrorType Sm_ProxyMainFunction(Sm_ProxyType * proxy)
{
    Core_ErrorType result = CORE_E_OK;

    if (proxy == NULL)
    {
        result = CORE_E_INVALID_ARG;
    }
    else
    {
        for (uint32_t call = 0U; call < SM_PROXY_CALL_MAX; call++)
        {
            if ((proxy->calls[call].state == (uint8_t)SM_CALL_PENDING) && (proxy->calls[call].timeoutTicks != 0U))
            {
                proxy->calls[call].timeoutTicks--;
                if (proxy->calls[call].timeoutTicks == 0U)
                {
                    proxy->calls[call].state = (uint8_t)SM_CALL_TIMED_OUT;
                }
            }
        }
    }

    return result;
}

/**
 * @brief Finds the subscription slot of an event.
 * @param proxy Proxy with the subscription.
 * @param eventId Event number.
 * @return The slot, or NULL.
 */
static Sm_SubscriptionType * Sm_findSubscription(Sm_ProxyType * proxy, uint16_t eventId)
{
    Sm_SubscriptionType * found = NULL;

    for (uint32_t sub = 0U; sub < SM_PROXY_SUBSCRIPTION_MAX; sub++)
    {
        if ((proxy->subscriptions[sub].state != (uint8_t)SM_SUBSCRIPTION_IDLE)
            && (proxy->subscriptions[sub].eventId == eventId))
        {
            found = &proxy->subscriptions[sub];
            break;
        }
    }

    return found;
}

Core_ErrorType Sm_ProxySubscribe(Sm_ProxyType * proxy, uint16_t eventId)
{
    Core_ErrorType result = CORE_E_INVALID_ARG;
    Sm_SubscriptionType * subscription;

    if (proxy != NULL)
    {
        if (proxy->state == (uint8_t)SM_PROXY_INITIAL)
        {
            result = CORE_E_NOT_ALLOWED;
        }
        else
        {
            subscription = Sm_findSubscription(proxy, eventId);
            if (subscription != NULL)
            {
                result = CORE_E_OK; /* Already subscribed; state unchanged. */
            }
            else
            {
                result = CORE_E_RESOURCE_UNAVAILABLE;
                for (uint32_t sub = 0U; sub < SM_PROXY_SUBSCRIPTION_MAX; sub++)
                {
                    if (proxy->subscriptions[sub].state == (uint8_t)SM_SUBSCRIPTION_IDLE)
                    {
                        proxy->subscriptions[sub].eventId = eventId;
                        proxy->subscriptions[sub].state = (uint8_t)SM_SUBSCRIPTION_PENDING;
                        proxy->subscriptions[sub].pending = 0U;
                        proxy->subscriptions[sub].length = 0U;
                        result = CORE_E_OK;
                        break;
                    }
                }
            }

            if (result == CORE_E_OK)
            {
                proxy->state = (uint8_t)SM_PROXY_SUBSCRIBED;
            }
        }
    }

    return result;
}

Core_ErrorType Sm_ProxySetSubscribed(Sm_ProxyType * proxy, uint16_t eventId, uint8_t state)
{
    Core_ErrorType result = CORE_E_INVALID_ARG;
    Sm_SubscriptionType * subscription;

    if (proxy != NULL)
    {
        subscription = Sm_findSubscription(proxy, eventId);
        if (subscription == NULL)
        {
            result = CORE_E_NOT_FOUND;
        }
        else if ((state != (uint8_t)SM_SUBSCRIPTION_ACTIVE) && (state != (uint8_t)SM_SUBSCRIPTION_STOPPED))
        {
            result = CORE_E_OUT_OF_RANGE;
        }
        else
        {
            subscription->state = state;
            result = CORE_E_OK;
        }
    }

    return result;
}

Core_ErrorType Sm_ProxyUnsubscribe(Sm_ProxyType * proxy, uint16_t eventId)
{
    Core_ErrorType result = CORE_E_INVALID_ARG;
    Sm_SubscriptionType * subscription;

    if (proxy != NULL)
    {
        subscription = Sm_findSubscription(proxy, eventId);
        if (subscription == NULL)
        {
            result = CORE_E_NOT_FOUND;
        }
        else
        {
            subscription->state = (uint8_t)SM_SUBSCRIPTION_IDLE;
            subscription->pending = 0U;
            subscription->length = 0U;
            result = CORE_E_OK;
        }
    }

    return result;
}

Core_ErrorType Sm_ProxyGetEvent(Sm_ProxyType * proxy, uint16_t eventId, uint8_t * payload, uint32_t size,
                                uint32_t * length)
{
    Core_ErrorType result = CORE_E_INVALID_ARG;
    Sm_SubscriptionType * subscription;

    if ((proxy != NULL) && (length != NULL))
    {
        subscription = Sm_findSubscription(proxy, eventId);
        if (subscription == NULL)
        {
            result = CORE_E_NOT_FOUND;
        }
        else if (subscription->pending == 0U)
        {
            result = CORE_E_BUSY;
        }
        else if (subscription->length > size)
        {
            result = CORE_E_OUT_OF_RANGE; /* The notification stays until it fits. */
        }
        else
        {
            if ((payload != NULL) && (subscription->length != 0U))
            {
                (void)memcpy(payload, subscription->data, subscription->length);
            }
            *length = subscription->length;
            subscription->pending = 0U;
            result = CORE_E_OK;
        }
    }

    return result;
}

/* ----------------------------------------------------------------------- */
/* Skeleton                                                                */
/* ----------------------------------------------------------------------- */

Core_ErrorType Sm_SkeletonCreate(Sm_SkeletonType * skeleton, Sm_ServiceIdType service,
                                 uint8_t interfaceVersion)
{
    Core_ErrorType result = CORE_E_OK;

    if (skeleton == NULL)
    {
        result = CORE_E_INVALID_ARG;
    }
    else
    {
        (void)memset(skeleton, 0, sizeof(*skeleton));
        skeleton->service = service;
        skeleton->interfaceVersion = interfaceVersion;
    }

    return result;
}

Core_ErrorType Sm_SkeletonSetOffered(Sm_SkeletonType * skeleton, uint8_t offered)
{
    Core_ErrorType result = CORE_E_OK;

    if (skeleton == NULL)
    {
        result = CORE_E_INVALID_ARG;
    }
    else if (offered != 0U)
    {
        skeleton->offered = 1U;
    }
    else
    {
        skeleton->offered = 0U;
        skeleton->requestHead = 0U;
        skeleton->requestCount = 0U;
        (void)memset(skeleton->requests, 0, sizeof(skeleton->requests));
        (void)memset(skeleton->clients, 0, sizeof(skeleton->clients));
        skeleton->clientCount = 0U;
    }

    return result;
}

Core_ErrorType Sm_SkeletonGetRequest(Sm_SkeletonType * skeleton, SomeIp_HeaderType * header, uint8_t * payload,
                                     uint32_t size, uint32_t * length)
{
    Core_ErrorType result = CORE_E_INVALID_ARG;
    Sm_RequestType * request;

    if ((skeleton != NULL) && (header != NULL) && (length != NULL))
    {
        if (skeleton->requestCount == 0U)
        {
            result = CORE_E_BUSY;
        }
        else
        {
            request = &skeleton->requests[skeleton->requestHead];
            if (request->length > size)
            {
                result = CORE_E_OUT_OF_RANGE; /* The request stays until it fits. */
            }
            else
            {
                *header = request->header;
                if ((payload != NULL) && (request->length != 0U))
                {
                    (void)memcpy(payload, request->payload, request->length);
                }
                *length = request->length;
                request->used = 0U;
                skeleton->requestHead = (skeleton->requestHead + 1U) % SM_SKELETON_QUEUE_MAX;
                skeleton->requestCount--;
                result = CORE_E_OK;
            }
        }
    }

    return result;
}

Core_ErrorType Sm_SkeletonSendResponse(Sm_SkeletonType * skeleton, const SomeIp_HeaderType * requestHeader,
                                       SomeIp_ReturnCode returnCode, const uint8_t * payload, uint32_t length)
{
    Core_ErrorType result = CORE_E_INVALID_ARG;

    if ((skeleton != NULL) && (requestHeader != NULL))
    {
        if ((payload == NULL) && (length != 0U))
        {
            result = CORE_E_INVALID_ARG;
        }
        else if (requestHeader->messageType == (uint8_t)SOMEIP_MESSAGE_REQUEST_NO_RETURN)
        {
            result = CORE_E_OK; /* Fire and forget: nothing to answer. */
        }
        else if ((skeleton->binding == NULL) || (skeleton->offered == 0U))
        {
            result = CORE_E_NOT_ALLOWED;
        }
        else
        {
            SomeIp_HeaderType header;

            header.messageId = requestHeader->messageId | 0x8000U;
            header.requestId = requestHeader->requestId;
            header.protocolVersion = SOMEIP_PROTOCOL_VERSION;
            header.interfaceVersion = skeleton->interfaceVersion;
            header.messageType = (uint8_t)((returnCode == SOMEIP_RETURN_E_OK) ? SOMEIP_MESSAGE_RESPONSE
                                                                               : SOMEIP_MESSAGE_ERROR);
            header.returnCode = (uint8_t)returnCode;
            header.length = 0U;
            result = Sm_send(skeleton->binding, &header, payload, length);
        }
    }

    return result;
}

Core_ErrorType Sm_SkeletonAddClient(Sm_SkeletonType * skeleton, uint16_t clientId)
{
    Core_ErrorType result = CORE_E_INVALID_ARG;

    if (skeleton != NULL)
    {
        result = CORE_E_RESOURCE_UNAVAILABLE;
        for (uint32_t index = 0U; index < skeleton->clientCount; index++)
        {
            if (skeleton->clients[index] == clientId)
            {
                result = CORE_E_OK; /* Already a client. */
                break;
            }
        }

        if ((result != CORE_E_OK) && (skeleton->clientCount < SM_SKELETON_CLIENT_MAX))
        {
            skeleton->clients[skeleton->clientCount] = clientId;
            skeleton->clientCount++;
            result = CORE_E_OK;
        }
    }

    return result;
}

Core_ErrorType Sm_SkeletonRemoveClient(Sm_SkeletonType * skeleton, uint16_t clientId)
{
    Core_ErrorType result = CORE_E_INVALID_ARG;

    if (skeleton != NULL)
    {
        result = CORE_E_NOT_FOUND;
        for (uint32_t index = 0U; index < skeleton->clientCount; index++)
        {
            if (skeleton->clients[index] == clientId)
            {
                for (uint32_t move = index; (move + 1U) < skeleton->clientCount; move++)
                {
                    skeleton->clients[move] = skeleton->clients[move + 1U];
                }
                skeleton->clientCount--;
                skeleton->clients[skeleton->clientCount] = 0U;
                result = CORE_E_OK;
                break;
            }
        }
    }

    return result;
}

Core_ErrorType Sm_SkeletonNotify(Sm_SkeletonType * skeleton, uint16_t eventId, const uint8_t * payload,
                                 uint32_t length)
{
    Core_ErrorType result = CORE_E_INVALID_ARG;

    if ((skeleton != NULL) && !((payload == NULL) && (length != 0U)))
    {
        if ((skeleton->binding == NULL) || (skeleton->offered == 0U))
        {
            result = CORE_E_NOT_ALLOWED;
        }
        else
        {
            result = CORE_E_OK;
            for (uint32_t index = 0U; index < skeleton->clientCount; index++)
            {
                SomeIp_HeaderType header;

                header.messageId = Sm_buildMessageId(&skeleton->service, eventId);
                header.requestId = (uint32_t)skeleton->clients[index] << 16;
                header.protocolVersion = SOMEIP_PROTOCOL_VERSION;
                header.interfaceVersion = skeleton->interfaceVersion;
                header.messageType = (uint8_t)SOMEIP_MESSAGE_NOTIFICATION;
                header.returnCode = (uint8_t)SOMEIP_RETURN_E_OK;
                header.length = 0U;
                if (Sm_send(skeleton->binding, &header, payload, length) != CORE_E_OK)
                {
                    result = CORE_E_COMMUNICATION_ERROR;
                }
            }
        }
    }

    return result;
}

uint32_t Sm_SkeletonGetDroppedCount(const Sm_SkeletonType * skeleton)
{
    return (skeleton == NULL) ? 0U : skeleton->dropped;
}

Core_ErrorType Sm_BindingSetSecurity(Sm_BindingType * binding, Sm_SecurityProtectType protect,
                                     Sm_SecurityVerifyType verify, void * securityContext)
{
    Core_ErrorType result;

    if (binding == NULL)
    {
        result = CORE_E_INVALID_ARG;
    }
    else if ((protect == NULL) != (verify == NULL))
    {
        /* Protecting one direction only would make the peer unable to talk. */
        result = CORE_E_INVALID_ARG;
    }
    else
    {
        binding->protect = protect;
        binding->verify = verify;
        binding->securityContext = securityContext;
        result = CORE_E_OK;
    }

    return result;
}

Core_ErrorType Sm_BindingSetAccess(Sm_BindingType * binding, Sm_AccessCheckType access, void * context)
{
    Core_ErrorType result;

    if (binding == NULL)
    {
        result = CORE_E_INVALID_ARG;
    }
    else
    {
        binding->access = access;
        binding->accessContext = context;
        result = CORE_E_OK;
    }

    return result;
}

Core_ErrorType Sm_BindingSetProcess(Sm_BindingType * binding, uint16_t process)
{
    Core_ErrorType result;

    if (binding == NULL)
    {
        result = CORE_E_INVALID_ARG;
    }
    else
    {
        binding->process = process;
        result = CORE_E_OK;
    }

    return result;
}

/**
 * @brief Installs the hook that receives the messages no endpoint of a binding handled.
 * @param binding Binding. Must not be NULL.
 * @param unrouted Hook; NULL drops unhandled messages again.
 * @param context Handed to the hook. May be NULL.
 * @return CORE_E_OK, CORE_E_INVALID_ARG.
 */
Core_ErrorType Sm_BindingSetUnrouted(Sm_BindingType * binding, Sm_UnroutedType unrouted, void * context)
{
    Core_ErrorType result;

    if (binding == NULL)
    {
        result = CORE_E_INVALID_ARG;
    }
    else
    {
        binding->unrouted = unrouted;
        binding->unroutedContext = context;
        result = CORE_E_OK;
    }

    return result;
}

/**
 * @brief Sends a whole serialized message through a binding as it is.
 */
Core_ErrorType Sm_BindingForward(Sm_BindingType * binding, const uint8_t * message, uint32_t length)
{
    Core_ErrorType result;
    SomeIp_HeaderType header;
    const uint8_t * payload = NULL;
    uint32_t payloadLength = 0U;

    if ((binding == NULL) || (message == NULL))
    {
        result = CORE_E_INVALID_ARG;
    }
    else if (SomeIp_DeserializeMessage(message, length, &header, &payload, &payloadLength) != CORE_E_OK)
    {
        result = CORE_E_STATE_VIOLATION;
    }
    else
    {
        result = Sm_sendRaw(binding, &header, message, length);
    }

    return result;
}
