/**
 * @file Dds_Cfg.c
 * @module Dds_Cfg
 * @brief Two participants of the sample ECU (output of machining).
 * @description
 *   The requester (prefix 0A) calls a service of the responder (prefix 0B):
 *   its writer sends the requests, its reader receives the responses; the
 *   responder mirrors this. Both are reliable with a transient local
 *   history. The locators name the loopback ports of the host tests.
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */

#include <stddef.h>
#include <string.h>
#include "Dds.h"

/** GUID prefixes of the two participants. */
const Dds_GuidPrefixType Dds_PrefixRequester = { { 0x0AU, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x01U } };
const Dds_GuidPrefixType Dds_PrefixResponder = { { 0x0BU, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x01U } };

/** Entity identifiers: writer 0x03, reader 0x04, key 1 = requests, key 2 = responses. */
const Dds_EntityIdType Dds_EntityRequestWriter = { { 0U, 0U, 1U }, 0x03U };
const Dds_EntityIdType Dds_EntityRequestReader = { { 0U, 0U, 1U }, 0x04U };
const Dds_EntityIdType Dds_EntityResponseWriter = { { 0U, 0U, 2U }, 0x03U };
const Dds_EntityIdType Dds_EntityResponseReader = { { 0U, 0U, 2U }, 0x04U };

/** Loopback locators of the two participants. */
const Dds_LocatorType Dds_LocatorRequester = { 0x0100007FU, 7400U };
const Dds_LocatorType Dds_LocatorResponder = { 0x0100007FU, 7401U };

/** The responder's reader of requests and writer of responses, seen from the requester. */
const Dds_RemoteType Dds_RemotesOfRequesterWriter[1] =
{
    { { { { 0x0BU, 0U, 0U, 0U, 0U, 0U, 0U, 0U, 0U, 0U, 0U, 1U } }, { { 0U, 0U, 1U }, 0x04U } }, { 0x0100007FU, 7401U } }
};
const Dds_RemoteType Dds_RemotesOfRequesterReader[1] =
{
    { { { { 0x0BU, 0U, 0U, 0U, 0U, 0U, 0U, 0U, 0U, 0U, 0U, 1U } }, { { 0U, 0U, 2U }, 0x03U } }, { 0x0100007FU, 7401U } }
};

/** The requester's reader of responses and writer of requests, seen from the responder. */
const Dds_RemoteType Dds_RemotesOfResponderWriter[1] =
{
    { { { { 0x0AU, 0U, 0U, 0U, 0U, 0U, 0U, 0U, 0U, 0U, 0U, 1U } }, { { 0U, 0U, 2U }, 0x04U } }, { 0x0100007FU, 7400U } }
};
const Dds_RemoteType Dds_RemotesOfResponderReader[1] =
{
    { { { { 0x0AU, 0U, 0U, 0U, 0U, 0U, 0U, 0U, 0U, 0U, 0U, 1U } }, { { 0U, 0U, 1U }, 0x03U } }, { 0x0100007FU, 7400U } }
};

/** Writers of the requester: requests, reliable, transient local. */
const Dds_WriterConfigType Dds_WritersRequester[1] =
{
    { { { 0U, 0U, 1U }, 0x03U }, DDS_RELIABLE, DDS_TRANSIENT_LOCAL, 1U, Dds_RemotesOfRequesterWriter }
};

/** Readers of the requester: responses, reliable, no deadline. */
Dds_ReaderConfigType Dds_ReadersRequester[1] =
{
    { { { 0U, 0U, 2U }, 0x04U }, DDS_RELIABLE, 1U, Dds_RemotesOfRequesterReader, 0U, NULL, NULL, NULL }
};

/** Writers of the responder: responses, reliable, transient local. */
const Dds_WriterConfigType Dds_WritersResponder[1] =
{
    { { { 0U, 0U, 2U }, 0x03U }, DDS_RELIABLE, DDS_TRANSIENT_LOCAL, 1U, Dds_RemotesOfResponderWriter }
};

/** Readers of the responder: requests, reliable, no deadline. */
Dds_ReaderConfigType Dds_ReadersResponder[1] =
{
    { { { 0U, 0U, 1U }, 0x04U }, DDS_RELIABLE, 1U, Dds_RemotesOfResponderReader, 0U, NULL, NULL, NULL }
};

/** The two participants; the transport callbacks are set by the test. */
Dds_ConfigType Dds_ConfigRequester =
{
    { { 0x0AU, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x01U } },
    { 0x0100007FU, 7400U }, Dds_WritersRequester, 1U, Dds_ReadersRequester, 1U, 4U, NULL, NULL, NULL
};

Dds_ConfigType Dds_ConfigResponder =
{
    { { 0x0BU, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x01U } },
    { 0x0100007FU, 7401U }, Dds_WritersResponder, 1U, Dds_ReadersResponder, 1U, 4U, NULL, NULL, NULL
};
