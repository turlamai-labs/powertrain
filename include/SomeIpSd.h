/**
 * @file SomeIpSd.h
 * @module SomeIpSd
 * @brief SOME/IP service discovery: announce, find, subscribe.
 * @description
 *   One agent per ECU plays the server and the client role on one
 *   socket. The server announces the provided services with the phases of
 *   the specification (initial wait, repetition, main), answers searches
 *   at once and grants subscriptions of known clients to the skeleton.
 *   The client searches for the used services with the same phases, makes
 *   the proxy available on an offer, subscribes to the configured event
 *   groups and ends everything when the offer's time to live runs out.
 *   The transport is one send callback; the project hands every received
 *   discovery message to SomeIpSd_Receive and calls
 *   SomeIpSd_MainFunction every SOMEIPSD_TICK_MS. Everything is sized by
 *   SomeIpSd_Cfg.h.
 * @srs SRS_SomeIpSd_00001
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */
#ifndef SOMEIPSD_H
#define SOMEIPSD_H

#include "Core_Error.h"
#include "SomeIpSd_Types.h"

/* ----------------------------------------------------------------------- */
/* Agent                                                                   */
/* ----------------------------------------------------------------------- */

/**
 * @brief Initializes the discovery agent of one ECU.
 * @param[out] sd Agent object owned by the caller. Must not be NULL.
 * @param[in] send Callback that transmits one serialized message. Must not
 *            be NULL.
 * @param[in] context Transport context handed back to send. May be NULL.
 * @param[in] seed Start value of the random delay generator; different on
 *            every ECU.
 * @return CORE_E_OK, or CORE_E_INVALID_ARG for a NULL pointer.
 * @post No service is provided or used; the reboot flag is set.
 * @serviceId 0x30
 * @srs SRS_SomeIpSd_00002
 */
Core_ErrorType SomeIpSd_Init(SomeIpSdType * sd,
                             Core_ErrorType (* send)(void * context, const uint8_t * message, uint32_t length),
                             void * context, uint32_t seed);

/**
 * @brief Sets the own addresses written into the options.
 * @param[in] sd Agent to configure. Must not be NULL.
 * @param[in] address Own IPv4 address. Must not be NULL.
 * @param[in] sdPort Own discovery port.
 * @param[in] servicePort Own port for the SOME/IP services.
 * @return CORE_E_OK, or CORE_E_INVALID_ARG for a NULL pointer.
 * @pre Called before the first message is sent.
 * @serviceId 0x31
 * @srs SRS_SomeIpSd_00003
 */
Core_ErrorType SomeIpSd_SetOwnEndpoint(SomeIpSdType * sd, const uint8_t address[4], uint16_t sdPort,
                                       uint16_t servicePort);

/**
 * @brief Sets the handler that receives the multicast address of an event group.
 * @param[in] sd Agent to configure. Must not be NULL.
 * @param[in] handler Handler called on every acknowledgement that carries a
 *            multicast address. NULL removes the handler.
 * @param[in] context Context handed to the handler. May be NULL.
 * @return CORE_E_OK, or CORE_E_INVALID_ARG for a NULL pointer.
 * @serviceId 0x32
 * @srs SRS_SomeIpSd_00009
 */
Core_ErrorType SomeIpSd_SetMulticastHandler(SomeIpSdType * sd, SomeIpSd_MulticastHandlerType handler, void * context);

/* ----------------------------------------------------------------------- */
/* Server role                                                             */
/* ----------------------------------------------------------------------- */

/**
 * @brief Registers a service this ECU provides.
 * @param[in] sd Agent to configure. Must not be NULL.
 * @param[in] service Service number.
 * @param[in] instance Instance number.
 * @param[in] majorVersion Major service version.
 * @param[in] ttlSeconds Time to live announced in every offer.
 * @param[in] skeleton Service runtime object; subscribers are added to it.
 *            Must not be NULL.
 * @return CORE_E_OK, CORE_E_RESOURCE_UNAVAILABLE when the table is full,
 *         CORE_E_INVALID_ARG otherwise.
 * @post The service is in SOMEIPSD_PHASE_DOWN and not announced.
 * @serviceId 0x33
 * @srs SRS_SomeIpSd_00004
 */
Core_ErrorType SomeIpSd_AddProvidedService(SomeIpSdType * sd, uint16_t service, uint16_t instance,
                                           uint8_t majorVersion, uint32_t ttlSeconds, Sm_SkeletonType * skeleton);

/**
 * @brief Registers an event group of a provided service.
 * @param[in] sd Agent to configure. Must not be NULL.
 * @param[in] service Service number of a registered service.
 * @param[in] eventgroup Event group number.
 * @param[in] multicast IPv4 multicast address of the group, or NULL for a
 *            unicast group.
 * @param[in] port Port of the multicast address; 0 for a unicast group.
 * @return CORE_E_OK, CORE_E_NOT_FOUND for an unknown service,
 *         CORE_E_RESOURCE_UNAVAILABLE when the table is full,
 *         CORE_E_INVALID_ARG otherwise.
 * @serviceId 0x34
 * @srs SRS_SomeIpSd_00004
 */
Core_ErrorType SomeIpSd_AddProvidedEventgroup(SomeIpSdType * sd, uint16_t service, uint16_t eventgroup,
                                              const uint8_t multicast[4], uint16_t port);

/**
 * @brief Registers a client that may subscribe to a provided service.
 * @param[in] sd Agent to configure. Must not be NULL.
 * @param[in] service Service number of a registered service.
 * @param[in] address IPv4 address the client writes into its options. Must
 *            not be NULL.
 * @param[in] clientId Client identifier of the client's proxy; notifications
 *            are addressed with it.
 * @return CORE_E_OK, CORE_E_NOT_FOUND for an unknown service,
 *         CORE_E_RESOURCE_UNAVAILABLE when the table is full,
 *         CORE_E_INVALID_ARG otherwise.
 * @serviceId 0x35
 * @srs SRS_SomeIpSd_00007
 */
Core_ErrorType SomeIpSd_AddKnownClient(SomeIpSdType * sd, uint16_t service, const uint8_t address[4],
                                       uint16_t clientId);

/**
 * @brief Starts announcing a provided service.
 * @param[in] sd Agent to run. Must not be NULL.
 * @param[in] service Service number of a registered service.
 * @return CORE_E_OK, CORE_E_NOT_FOUND for an unknown service,
 *         CORE_E_INVALID_ARG otherwise.
 * @post The service is in SOMEIPSD_PHASE_INITIAL_WAIT; the skeleton is
 *       offered.
 * @serviceId 0x36
 * @srs SRS_SomeIpSd_00005
 */
Core_ErrorType SomeIpSd_StartProviding(SomeIpSdType * sd, uint16_t service);

/**
 * @brief Stops announcing a provided service.
 * @param[in] sd Agent to run. Must not be NULL.
 * @param[in] service Service number of a registered service.
 * @return CORE_E_OK, CORE_E_NOT_FOUND for an unknown service,
 *         CORE_E_COMMUNICATION_ERROR when the final offer was not sent,
 *         CORE_E_INVALID_ARG otherwise.
 * @details Sends one offer with a time to live of 0 and clears the granted
 *          subscriptions. Idempotent for a service that is down.
 * @serviceId 0x37
 * @srs SRS_SomeIpSd_00005
 */
Core_ErrorType SomeIpSd_StopProviding(SomeIpSdType * sd, uint16_t service);

/* ----------------------------------------------------------------------- */
/* Client role                                                             */
/* ----------------------------------------------------------------------- */

/**
 * @brief Registers a service this ECU uses.
 * @param[in] sd Agent to configure. Must not be NULL.
 * @param[in] service Service number.
 * @param[in] instance Instance number, 0xFFFF for any.
 * @param[in] majorVersion Major version, 0 for any.
 * @param[in] proxy Service runtime object made available on an offer. Must
 *            not be NULL.
 * @return CORE_E_OK, CORE_E_RESOURCE_UNAVAILABLE when the table is full,
 *         CORE_E_INVALID_ARG otherwise.
 * @post The service is in SOMEIPSD_PHASE_DOWN and not searched.
 * @serviceId 0x38
 * @srs SRS_SomeIpSd_00006
 */
Core_ErrorType SomeIpSd_AddRequiredService(SomeIpSdType * sd, uint16_t service, uint16_t instance,
                                           uint8_t majorVersion, Sm_ProxyType * proxy);

/**
 * @brief Registers an event group of a used service and its events.
 * @param[in] sd Agent to configure. Must not be NULL.
 * @param[in] service Service number of a registered service.
 * @param[in] eventgroup Event group number.
 * @param[in] events Events of the group; the proxy subscribes to each. Must
 *            not be NULL when eventCount is not 0.
 * @param[in] eventCount Number of events.
 * @return CORE_E_OK, CORE_E_NOT_FOUND for an unknown service,
 *         CORE_E_RESOURCE_UNAVAILABLE when a table is full,
 *         CORE_E_INVALID_ARG otherwise.
 * @serviceId 0x39
 * @srs SRS_SomeIpSd_00008
 */
Core_ErrorType SomeIpSd_AddRequiredEventgroup(SomeIpSdType * sd, uint16_t service, uint16_t eventgroup,
                                              const uint32_t * events, uint32_t eventCount);

/**
 * @brief Starts searching a used service.
 * @param[in] sd Agent to run. Must not be NULL.
 * @param[in] service Service number of a registered service.
 * @return CORE_E_OK, CORE_E_NOT_FOUND for an unknown service,
 *         CORE_E_INVALID_ARG otherwise.
 * @post The service is in SOMEIPSD_PHASE_INITIAL_WAIT.
 * @serviceId 0x3a
 * @srs SRS_SomeIpSd_00006
 */
Core_ErrorType SomeIpSd_StartRequiring(SomeIpSdType * sd, uint16_t service);

/**
 * @brief Stops using a service.
 * @param[in] sd Agent to run. Must not be NULL.
 * @param[in] service Service number of a registered service.
 * @return CORE_E_OK, CORE_E_NOT_FOUND for an unknown service,
 *         CORE_E_COMMUNICATION_ERROR when a stop message was not sent,
 *         CORE_E_INVALID_ARG otherwise.
 * @details Ends every subscription with a subscribe of time to live 0,
 *          makes the proxy unavailable and stops the search. Idempotent for
 *          a service that is down.
 * @serviceId 0x3b
 * @srs SRS_SomeIpSd_00006
 */
Core_ErrorType SomeIpSd_StopRequiring(SomeIpSdType * sd, uint16_t service);

/* ----------------------------------------------------------------------- */
/* Runtime                                                                 */
/* ----------------------------------------------------------------------- */

/**
 * @brief Hands one received discovery message to the agent.
 * @param[in] sd Agent that received the message. Must not be NULL.
 * @param[in] data Serialized SOME/IP-SD message. Must not be NULL.
 * @param[in] length Length of data in bytes.
 * @return CORE_E_OK, CORE_E_INVALID_ARG for a NULL pointer,
 *         CORE_E_STATE_VIOLATION for a message that is not a discovery
 *         message or is malformed, CORE_E_COMMUNICATION_ERROR when an
 *         answer could not be sent.
 * @details Searches are answered with an offer, offers make the proxy
 *          available and start the subscriptions, acknowledgements finish
 *          them. Offers and searches of other agents clear the reboot flag.
 * @reentrant Not reentrant (one agent)
 * @isr Not callable from interrupt context
 * @serviceId 0x3c
 * @srs SRS_SomeIpSd_00010, SRS_SomeIpSd_00011
 */
Core_ErrorType SomeIpSd_Receive(SomeIpSdType * sd, const uint8_t * data, uint32_t length);

/**
 * @brief Advances the phases and the timers by one tick.
 * @param[in] sd Agent to run. Must not be NULL.
 * @return CORE_E_OK, or CORE_E_INVALID_ARG for a NULL pointer.
 * @details Sends the cyclic offers and searches, doubles the intervals of
 *          the repetition phase and ends offers and subscriptions whose
 *          time to live ran out. Call every SOMEIPSD_TICK_MS.
 * @reentrant Not reentrant (one agent)
 * @isr Not callable from interrupt context
 * @serviceId 0x3d
 * @srs SRS_SomeIpSd_00005, SRS_SomeIpSd_00006, SRS_SomeIpSd_00007
 */
Core_ErrorType SomeIpSd_MainFunction(SomeIpSdType * sd);

#endif /* SOMEIPSD_H */
