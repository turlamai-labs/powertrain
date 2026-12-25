/**
 * @file Rdiag_Cfg.h
 * @module Rdiag_Cfg
 * @brief Preprocessor configuration of the remote diagnostic session module.
 * @description
 *   The project provides this header. The values below are the ones of the
 *   test configuration; a project with longer paths or larger answers
 *   changes them here.
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */
#ifndef RDIAG_CFG_H
#define RDIAG_CFG_H

/** Bytes of a session or request identifier, including the terminator. */
#define RDIAG_ID_MAX 64U

/** Bytes of a resource path prefix, including the terminator. */
#define RDIAG_PATH_MAX 256U

/** Bytes of a request body (the contract limits it to 4 KiB). */
#define RDIAG_BODY_MAX 1024U

/** Bytes of a SOVD answer, including the terminator. */
#define RDIAG_RESPONSE_MAX 1024U

/** Resource prefixes of one session. */
#define RDIAG_RESOURCE_MAX 8U

/** Events kept while the channel still waits for an ack. */
#define RDIAG_QUEUE_MAX 4U

#endif /* RDIAG_CFG_H */
