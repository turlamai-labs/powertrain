/**
 * @file Ucm.h
 * @module Ucm
 * @brief Update manager: verified packages, A/B activation and rollback.
 * @description
 *   The OTA client downloads a package and hands it to Ucm. Ucm checks the
 *   package signature, streams every image to the project port while
 *   hashing it, verifies the image against the manifest, and activates the
 *   new bank. The application confirms a good boot with Ucm_Confirm or
 *   returns to the previous bank with Ucm_Rollback; the state survives a
 *   reset through Persistency.
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */
#ifndef UCM_H
#define UCM_H

#include "Core_Error.h"
#include "Ucm_Types.h"

/**
 * @brief Initializes the manager and recovers the persisted update state.
 * @param[out] ucm Instance. Must not be NULL.
 * @param[in] crypto Service used for the image hash. Must not be NULL.
 * @param[in] keym Service holding the trust anchors. Must not be NULL.
 * @param[in] persistency Service holding the update state. May be NULL to keep it in RAM.
 * @param[in] port Project port with every callback set. Must not be NULL.
 * @return CORE_E_OK, CORE_E_INVALID_ARG.
 * @serviceId 0xc0
 * @reentrant FALSE
 * @isr FALSE
 * @srs SRS_Ucm_00001
 */
Core_ErrorType Ucm_Init(Ucm_Type * ucm, Crypto_Type * crypto, KeyM_Type * keym, Persistency_Type * persistency,
                        const Ucm_PortType * port);

/**
 * @brief Checks a package and takes its manifest.
 * @description The magic and version are checked, the certificate must be a
 *              trust anchor and the signature over header and manifest must
 *              be valid. The package buffer may be released afterwards.
 * @param[in] ucm Instance. Must not be NULL.
 * @param[in] package Package bytes. Must not be NULL.
 * @param[in] length Bytes of the package.
 * @return CORE_E_OK, CORE_E_INVALID_ARG, CORE_E_NOT_INITIALIZED,
 *         CORE_E_STATE_VIOLATION for a bad package or signature,
 *         CORE_E_NOT_SUPPORTED for another format version, CORE_E_BUSY while
 *         an update is activated.
 * @serviceId 0xc1
 * @reentrant FALSE
 * @isr FALSE
 * @srs SRS_Ucm_00002
 */
Core_ErrorType Ucm_LoadPackage(Ucm_Type * ucm, const uint8_t * package, uint32_t length);

/**
 * @brief Returns the number of components of the loaded package.
 * @param[in] ucm Instance. NULL returns 0.
 * @return Components, 0 when no package is loaded.
 * @serviceId 0xc2
 * @reentrant FALSE
 * @isr FALSE
 * @srs SRS_Ucm_00002
 */
uint16_t Ucm_GetComponentCount(const Ucm_Type * ucm);

/**
 * @brief Returns what is known about one component.
 * @param[in] ucm Instance. Must not be NULL.
 * @param[in] index Index into the manifest, below Ucm_GetComponentCount.
 * @param[out] info Receives the manifest entry and the progress. Must not be NULL.
 * @return CORE_E_OK, CORE_E_INVALID_ARG, CORE_E_OUT_OF_RANGE.
 * @serviceId 0xc3
 * @reentrant FALSE
 * @isr FALSE
 * @srs SRS_Ucm_00003
 */
Core_ErrorType Ucm_GetComponent(const Ucm_Type * ucm, uint16_t index, Ucm_ComponentInfoType * info);

/**
 * @brief Streams image bytes of one component to the project port.
 * @description The bytes are hashed while they are written. Components are
 *              written one after another; the hash of a component must be
 *              finished with Ucm_VerifyImage before the next one starts.
 * @param[in] ucm Instance. Must not be NULL.
 * @param[in] component Component id of the manifest.
 * @param[in] data Image bytes. Must not be NULL.
 * @param[in] length Bytes; the total may not exceed the manifest length.
 * @return CORE_E_OK, CORE_E_INVALID_ARG, CORE_E_NOT_INITIALIZED,
 *         CORE_E_NOT_FOUND for an unknown component, CORE_E_STATE_VIOLATION
 *         when more bytes than the manifest length arrive (the component
 *         fails), CORE_E_COMMUNICATION_ERROR when the port refuses the bytes
 *         (the component fails).
 * @serviceId 0xc4
 * @reentrant FALSE
 * @isr FALSE
 * @srs SRS_Ucm_00003
 */
Core_ErrorType Ucm_WriteImage(Ucm_Type * ucm, uint16_t component, const uint8_t * data, uint32_t length);

/**
 * @brief Finishes the hash of a component and compares it with the manifest.
 * @param[in] ucm Instance. Must not be NULL.
 * @param[in] component Component id of the manifest.
 * @return CORE_E_OK, CORE_E_INVALID_ARG, CORE_E_NOT_INITIALIZED,
 *         CORE_E_NOT_FOUND for an unknown component, CORE_E_STATE_VIOLATION
 *         when the length or the SHA-256 differ (the component fails),
 *         CORE_E_COMMUNICATION_ERROR when the hash service fails.
 * @serviceId 0xc5
 * @reentrant FALSE
 * @isr FALSE
 * @srs SRS_Ucm_00003
 */
Core_ErrorType Ucm_VerifyImage(Ucm_Type * ucm, uint16_t component);

/**
 * @brief Makes the written images bootable.
 * @description Every component must be verified. The port switches the boot
 *              slot; the state ACTIVATED is persisted so the next boot can
 *              decide between Confirm and Rollback.
 * @param[in] ucm Instance. Must not be NULL.
 * @return CORE_E_OK, CORE_E_INVALID_ARG, CORE_E_NOT_INITIALIZED,
 *         CORE_E_NOT_ALLOWED while no package is loaded or a component is
 *         not verified, CORE_E_COMMUNICATION_ERROR when the port fails.
 * @serviceId 0xc6
 * @reentrant FALSE
 * @isr FALSE
 * @srs SRS_Ucm_00004
 */
Core_ErrorType Ucm_Activate(Ucm_Type * ucm);

/**
 * @brief Keeps the activated images after a successful boot.
 * @param[in] ucm Instance. Must not be NULL.
 * @return CORE_E_OK, CORE_E_INVALID_ARG, CORE_E_NOT_INITIALIZED,
 *         CORE_E_NOT_ALLOWED when nothing is activated, CORE_E_COMMUNICATION_ERROR.
 * @serviceId 0xc7
 * @reentrant FALSE
 * @isr FALSE
 * @srs SRS_Ucm_00004
 */
Core_ErrorType Ucm_Confirm(Ucm_Type * ucm);

/**
 * @brief Returns to the previous bank after a failed boot.
 * @description The port switches back; the failed images stay in their bank
 *              until the next package overwrites them.
 * @param[in] ucm Instance. Must not be NULL.
 * @return CORE_E_OK, CORE_E_INVALID_ARG, CORE_E_NOT_INITIALIZED,
 *         CORE_E_NOT_ALLOWED when nothing is activated, CORE_E_COMMUNICATION_ERROR.
 * @serviceId 0xc8
 * @reentrant FALSE
 * @isr FALSE
 * @srs SRS_Ucm_00004
 */
Core_ErrorType Ucm_Rollback(Ucm_Type * ucm);

/**
 * @brief Returns the current update state.
 * @param[in] ucm Instance. NULL returns UCM_STATE_IDLE.
 * @return Ucm_StateType.
 * @serviceId 0xc9
 * @reentrant FALSE
 * @isr FALSE
 * @srs SRS_Ucm_00001
 */
uint8_t Ucm_GetState(const Ucm_Type * ucm);

/**
 * @brief Returns the number of packages and images rejected since Ucm_Init.
 * @param[in] ucm Instance. NULL returns 0.
 * @return Rejections, a sensor value for IdsM.
 * @serviceId 0xca
 * @reentrant FALSE
 * @isr FALSE
 * @srs SRS_Ucm_00003
 */
uint32_t Ucm_GetRejectedCount(const Ucm_Type * ucm);

#endif /* UCM_H */
