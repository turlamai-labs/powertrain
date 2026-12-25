/**
 * @file Ota_Cfg.h
 * @module Ota
 * @brief Sample configuration of the OTA client.
 * @description The project configuration tool generates this file.
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */
#ifndef OTA_CFG_H
#define OTA_CFG_H

/** Longest assignment id, package id or install detail. */
#define OTA_TEXT_MAX 64U

/** Longest package object kept for the install command. */
#define OTA_PACKAGE_MAX 1024U

/** Longest download url. */
#define OTA_URL_MAX 256U

/** Longest slot-policy object. */
#define OTA_POLICY_MAX 256U

/** Components tracked for per-component hash checking. */
#define OTA_COMPONENT_MAX 4U

/** Largest chunk fetched per main function. */
#define OTA_CHUNK_MAX 8192U

#endif /* OTA_CFG_H */
