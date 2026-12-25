/**
 * @file Dds_Sample.h
 * @module Dds_Sample
 * @brief Sample configuration of the two DDS participants of the test ECU.
 * @description
 *   Declarations of what Dds_Cfg.c defines. The transport callbacks and the
 *   listeners are set by the test; machining generates the rest.
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */
#ifndef DDS_SAMPLE_H
#define DDS_SAMPLE_H

#include "Dds.h"

extern Dds_ConfigType Dds_ConfigRequester;
extern Dds_ConfigType Dds_ConfigResponder;
extern Dds_ReaderConfigType Dds_ReadersRequester[1];
extern Dds_ReaderConfigType Dds_ReadersResponder[1];

extern const Dds_GuidPrefixType Dds_PrefixRequester;
extern const Dds_EntityIdType Dds_EntityRequestWriter;
extern const Dds_EntityIdType Dds_EntityRequestReader;
extern const Dds_LocatorType Dds_LocatorRequester;
extern const Dds_LocatorType Dds_LocatorResponder;

#endif /* DDS_SAMPLE_H */
