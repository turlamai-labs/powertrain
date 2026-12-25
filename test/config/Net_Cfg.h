/**
 * @file Net_Cfg.h
 * @module Net
 * @brief Sample configuration of the socket abstraction.
 * @description The project configuration tool generates this file.
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */
#ifndef NET_CFG_H
#define NET_CFG_H

/** Sockets one manager can hold at the same time. */
#define NET_SOCKET_MAX 16U

/** Backlog of a listening socket when the project gives none. */
#define NET_DEFAULT_BACKLOG 4U

#endif /* NET_CFG_H */
