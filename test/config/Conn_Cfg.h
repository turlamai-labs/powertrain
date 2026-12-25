/**
 * @file Conn_Cfg.h
 * @module Conn
 * @brief Sample configuration of the cloud connectivity module.
 * @description The project configuration tool generates this file.
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */
#ifndef CONN_CFG_H
#define CONN_CFG_H

/** Longest message id (UUID text). */
#define CONN_ID_MAX 40U

/** Longest outgoing event text including the newline. */
#define CONN_TX_MAX 512U

/** Longest incoming line including the newline. */
#define CONN_RX_MAX 1024U

/** Longest type name of a command or event. */
#define CONN_TYPE_MAX 32U

/** Longest signature token. */
#define CONN_SIGNATURE_MAX 128U

#endif /* CONN_CFG_H */
