/**
 * @file Ipc.h
 * @module Ipc
 * @brief Lock-free message channel between two processes of one SoC.
 * @description
 *   The channel carries variable-length messages up to IPC_SLOT_SIZE bytes
 *   through a ring of IPC_SLOT_COUNT slots in shared memory. One sender
 *   and one receiver use the ring without a lock: the sender publishes a
 *   slot by storing the write index, the receiver publishes consumption by
 *   storing the read index, and both stores are ordered after the data.
 *
 *   A channel holds at most IPC_SLOT_COUNT - 1 messages; a full channel
 *   reports CORE_E_BUSY and the sender retries. Nothing is allocated by the
 *   stack: the project maps the region, the stack only uses it.
 * @srs SRS_Ipc_00001
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */
#ifndef IPC_H
#define IPC_H

#include "Core_Error.h"
#include "Ipc_Types.h"

/**
 * @brief Initializes a region before any process attaches to it.
 * @param[out] region Region in memory that is or will be shared. Must not
 *            be NULL.
 * @return CORE_E_OK, or CORE_E_INVALID_ARG for a NULL pointer.
 * @pre Called exactly once, before the sender and the receiver open the
 *      channel; every later user finds the magic number.
 * @post The region is empty and valid.
 * @reentrant Not reentrant (one region)
 * @isr Not callable from interrupt context
 * @serviceId 0x01
 * @srs SRS_Ipc_00002
 */
Core_ErrorType Ipc_CreateRegion(Ipc_RegionType *region);

/**
 * @brief Attaches the sender end to a region.
 * @param[out] channel Channel object owned by the caller. Must not be NULL.
 * @param[in] region Region created by Ipc_CreateRegion. Must not be NULL
 *            and must carry the magic number.
 * @return CORE_E_OK, CORE_E_INVALID_ARG for a NULL pointer or a region that
 *         was not created.
 * @reentrant Not reentrant (one sender per region)
 * @isr Not callable from interrupt context
 * @serviceId 0x02
 * @srs SRS_Ipc_00003
 */
Core_ErrorType Ipc_OpenSender(Ipc_ChannelType *channel, Ipc_RegionType *region);

/**
 * @brief Attaches the receiver end to a region.
 * @param[out] channel Channel object owned by the caller. Must not be NULL.
 * @param[in] region Region created by Ipc_CreateRegion. Must not be NULL
 *            and must carry the magic number.
 * @return CORE_E_OK, CORE_E_INVALID_ARG for a NULL pointer or a region that
 *         was not created.
 * @reentrant Not reentrant (one receiver per region)
 * @isr Not callable from interrupt context
 * @serviceId 0x03
 * @srs SRS_Ipc_00003
 */
Core_ErrorType Ipc_OpenReceiver(Ipc_ChannelType *channel, Ipc_RegionType *region);

/**
 * @brief Copies a message into the next free slot.
 * @param[in] channel Sender channel. Must not be NULL.
 * @param[in] data Message bytes. Must not be NULL when length is not 0.
 * @param[in] length Number of bytes, 0 to IPC_SLOT_SIZE.
 * @return CORE_E_OK: stored. CORE_E_INVALID_ARG: NULL channel, bad length
 *         or NULL data. CORE_E_BUSY: every slot is in use. CORE_E_NOT_OK:
 *         the channel is not a sender.
 * @post The message is visible to the receiver when the function returns.
 * @reentrant Not reentrant (one sender per channel)
 * @isr Not callable from interrupt context
 * @serviceId 0x04
 * @srs SRS_Ipc_00004
 */
Core_ErrorType Ipc_Send(Ipc_ChannelType *channel, const uint8_t *data, uint32_t length);

/**
 * @brief Copies the oldest message out of the channel.
 * @param[in] channel Receiver channel. Must not be NULL.
 * @param[out] data Buffer for the message. Must not be NULL.
 * @param[in] capacity Size of data in bytes; a longer message is reported
 *            as CORE_E_NOT_OK and dropped from the channel.
 * @param[out] length Number of bytes copied. Must not be NULL.
 * @return CORE_E_OK: copied. CORE_E_INVALID_ARG: NULL pointer. CORE_E_BUSY:
 *         no message. CORE_E_NOT_OK: the message does not fit the buffer.
 * @post On CORE_E_OK or CORE_E_NOT_OK the slot is free for the sender.
 * @reentrant Not reentrant (one receiver per channel)
 * @isr Not callable from interrupt context
 * @serviceId 0x05
 * @srs SRS_Ipc_00005
 */
Core_ErrorType Ipc_Receive(Ipc_ChannelType *channel, uint8_t *data, uint32_t capacity, uint32_t *length);

#endif /* IPC_H */
