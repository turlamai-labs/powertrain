/**
 * @file Dds_Cfg.h
 * @module Dds_Cfg
 * @brief Preprocessor configuration of the DDS binding.
 * @description
 *   The project provides this header. The values below are the ones of the
 *   test configuration: one participant with two writers, two readers and a
 *   history of four samples per reliable writer.
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */
#ifndef DDS_CFG_H
#define DDS_CFG_H

/** Longest writers and readers of the participant. */
#define DDS_WRITER_MAX                 (4U)
#define DDS_READER_MAX                 (4U)

/** Longest peer list of one writer or reader (static discovery). */
#define DDS_PEER_MAX                   (4U)

/** Samples a reliable writer keeps for retransmission. */
#define DDS_HISTORY_MAX                (4U)

/** Longest payload of one sample, including the serialized Sm message. */
#define DDS_PAYLOAD_MAX                (256U)

/** Longest datagram the participant accepts (one RTPS header plus submessages). */
#define DDS_DATAGRAM_MAX               (1024U)

/** Bits of the sequence-number bitmap of an ACKNACK or GAP submessage. */
#define DDS_BITMAP_BITS                (32U)

#endif /* DDS_CFG_H */
