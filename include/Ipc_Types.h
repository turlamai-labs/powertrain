/**
 * @file Ipc_Types.h
 * @module Ipc
 * @brief Types of the inter-process channel.
 * @description
 *   A region is one block of shared memory that holds a ring of fixed-size
 *   slots. One process writes (the sender) and another reads (the
 *   receiver); the indexes are atomic words, so no lock is needed. The
 *   layout is fixed by this header and may be placed in shared memory by
 *   Osal_SharedMemoryOpen or by any other means the project has.
 * @srs SRS_Ipc_00001
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */
#ifndef IPC_TYPES_H
#define IPC_TYPES_H

#include <stdint.h>

#include "Core_Error.h"
#include "Ipc_Cfg.h"

/** Magic number of a region created by this version. */
#define IPC_REGION_MAGIC 0x49504331U

/** Ring of fixed-size slots in shared memory. */
typedef struct
{
    uint32_t magic; /* IPC_REGION_MAGIC once created. */
    uint32_t slotCount; /* IPC_SLOT_COUNT. */
    uint32_t slotSize; /* IPC_SLOT_SIZE. */
    volatile uint32_t writeIndex; /* Next slot the sender writes. */
    volatile uint32_t readIndex; /* Next slot the receiver reads. */
    uint32_t lengths[IPC_SLOT_COUNT]; /* Bytes in each slot, written before the index. */
    uint8_t slots[IPC_SLOT_COUNT][IPC_SLOT_SIZE]; /* Message bytes. */
} Ipc_RegionType;

/** One end of a channel. */
typedef struct
{
    Ipc_RegionType *region; /* Region shared with the other end. */
} Ipc_ChannelType;

#endif /* IPC_TYPES_H */
