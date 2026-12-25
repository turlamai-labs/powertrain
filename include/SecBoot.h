/**
 * @file SecBoot.h
 * @module SecBoot
 * @brief Secure boot: manifest check, streamed image hash and slot fallback.
 * @description
 *   ABL calls SecBoot_Start with the manifest of the image to boot. The
 *   manifest is parsed, its certificate is checked against the KeyM trust
 *   anchors and its signature is verified by the project port. ABL then
 *   feeds the image to SecBoot_Update in any chunk size and SecBoot_Finish
 *   compares the hash and the length. The slot the image was installed in
 *   becomes TRIAL; the application confirms it with SecBoot_SlotConfirm once
 *   it runs, otherwise the next boot falls back to the previous VALID slot.
 * @copyright Copyright (c) 2026 Ren Ji (ren.ji). Licensed under the Apache License, Version 2.0.
 * @author ren.ji
 * @version 0.1.0
 * @misra MISRA C:2012 compliant. Deviations: none.
 */
#ifndef SECBOOT_H
#define SECBOOT_H

#include "Core_Error.h"
#include "SecBoot_Types.h"

/**
 * @brief Initializes one instance.
 * @description Both slots start EMPTY; a project that persists the slot
 *              records restores them afterwards with SecBoot_SlotSet.
 * @param[out] secboot Instance. Must not be NULL.
 * @param[in] crypto Service used for SHA-256, initialized by the caller. Must not be NULL.
 * @param[in] keym Service holding the trust anchors, initialized by the caller. Must not be NULL.
 * @param[in] port Signature verification of the project. Must not be NULL with a verifySignature function.
 * @return CORE_E_OK, CORE_E_INVALID_ARG.
 * @serviceId 0x80
 * @reentrant FALSE
 * @isr FALSE
 * @srs SRS_SecBoot_00001
 */
Core_ErrorType SecBoot_Init(SecBoot_Type * secboot, Crypto_Type * crypto, KeyM_Type * keym,
                            const SecBoot_PortType * port);

/**
 * @brief Checks a manifest and starts hashing its image.
 * @description The manifest layout is: magic "PWSB", manifest length,
 *              image length, image SHA-256 (all big endian), certificate
 *              length, signature length, certificate, signature. The
 *              signature covers the 52-byte header. After this call the
 *              image is fed with SecBoot_Update.
 * @param[in] secboot Instance. Must not be NULL.
 * @param[in] manifest Manifest bytes. Must not be NULL.
 * @param[in] length Bytes of manifest.
 * @param[out] imageLength Receives the length of the image. May be NULL.
 * @return CORE_E_OK, CORE_E_INVALID_ARG, CORE_E_BUSY while another image is
 *         being hashed, CORE_E_STATE_VIOLATION for a malformed manifest,
 *         an unknown certificate, a bad signature, CORE_E_NOT_SUPPORTED when
 *         the port cannot verify, the Crypto result otherwise.
 * @serviceId 0x81
 * @reentrant FALSE
 * @isr FALSE
 * @srs SRS_SecBoot_00002
 */
Core_ErrorType SecBoot_Start(SecBoot_Type * secboot, const uint8_t * manifest, uint32_t length,
                             uint32_t * imageLength);

/**
 * @brief Feeds a chunk of the image to the hash.
 * @param[in] secboot Instance. Must not be NULL.
 * @param[in] data Image bytes. Must not be NULL.
 * @param[in] length Bytes.
 * @return CORE_E_OK, CORE_E_INVALID_ARG, CORE_E_NOT_ALLOWED when no image is
 *         being hashed, CORE_E_OUT_OF_RANGE when more bytes than announced
 *         arrive, the Crypto result otherwise.
 * @serviceId 0x82
 * @reentrant FALSE
 * @isr FALSE
 * @srs SRS_SecBoot_00003
 */
Core_ErrorType SecBoot_Update(SecBoot_Type * secboot, const uint8_t * data, uint32_t length);

/**
 * @brief Compares the hash and the length of the image.
 * @description A mismatch rejects the image and counts it; the streaming
 *              state ends either way.
 * @param[in] secboot Instance. Must not be NULL.
 * @return CORE_E_OK when the image matches the manifest, CORE_E_INVALID_ARG,
 *         CORE_E_NOT_ALLOWED when no image is being hashed,
 *         CORE_E_STATE_VIOLATION when the hash or the length differs.
 * @serviceId 0x83
 * @reentrant FALSE
 * @isr FALSE
 * @srs SRS_SecBoot_00003
 */
Core_ErrorType SecBoot_Finish(SecBoot_Type * secboot);

/**
 * @brief Marks the slot of a verified image as TRIAL.
 * @description Called by ABL after SecBoot_Finish accepted the image and
 *              before the application starts. The attempt counter is
 *              cleared; the other slot keeps its state so it remains the
 *              fallback.
 * @param[in] secboot Instance. Must not be NULL.
 * @param[in] slot Slot number, 0 or 1.
 * @return CORE_E_OK, CORE_E_INVALID_ARG, CORE_E_OUT_OF_RANGE.
 * @serviceId 0x84
 * @reentrant FALSE
 * @isr FALSE
 * @srs SRS_SecBoot_00004
 */
Core_ErrorType SecBoot_SlotSetTrial(SecBoot_Type * secboot, uint32_t slot);

/**
 * @brief Confirms that the application in the slot runs.
 * @description The application (Exec) calls this after startup. The slot
 *              becomes VALID and stays the preferred one; the other slot
 *              keeps its state for the next update.
 * @param[in] secboot Instance. Must not be NULL.
 * @param[in] slot Slot number, 0 or 1.
 * @return CORE_E_OK, CORE_E_INVALID_ARG, CORE_E_OUT_OF_RANGE,
 *         CORE_E_STATE_VIOLATION when the slot is EMPTY or BAD.
 * @serviceId 0x85
 * @reentrant FALSE
 * @isr FALSE
 * @srs SRS_SecBoot_00004
 */
Core_ErrorType SecBoot_SlotConfirm(SecBoot_Type * secboot, uint32_t slot);

/**
 * @brief Marks the slot BAD so it is never selected again.
 * @description ABL calls this when it finds the image of the slot unusable
 *              at boot time. A TRIAL slot that simply never gets confirmed
 *              is handled by the attempt counter of SecBoot_SlotSelect.
 * @param[in] secboot Instance. Must not be NULL.
 * @param[in] slot Slot number, 0 or 1.
 * @return CORE_E_OK, CORE_E_INVALID_ARG, CORE_E_OUT_OF_RANGE.
 * @serviceId 0x86
 * @reentrant FALSE
 * @isr FALSE
 * @srs SRS_SecBoot_00005
 */
Core_ErrorType SecBoot_SlotReportFailure(SecBoot_Type * secboot, uint32_t slot);

/**
 * @brief Selects the slot to boot.
 * @description A TRIAL slot with attempts below SECBOOT_TRIAL_MAX is
 *              preferred and this selection counts as one attempt (the
 *              port persists the record before jumping); otherwise a
 *              VALID slot. A BAD or EMPTY slot is never selected.
 * @param[in] secboot Instance. Must not be NULL.
 * @param[out] slot Receives the slot number. Must not be NULL.
 * @return CORE_E_OK, CORE_E_INVALID_ARG, CORE_E_NOT_FOUND when no slot can
 *         be booted (the project port enters its recovery mode).
 * @serviceId 0x87
 * @reentrant FALSE
 * @isr FALSE
 * @srs SRS_SecBoot_00005
 */
Core_ErrorType SecBoot_SlotSelect(SecBoot_Type * secboot, uint32_t * slot);

/**
 * @brief Restores the record of a slot from persistent storage.
 * @param[in] secboot Instance. Must not be NULL.
 * @param[in] slot Slot number, 0 or 1.
 * @param[in] record Record read by the project port.
 * @return CORE_E_OK, CORE_E_INVALID_ARG, CORE_E_OUT_OF_RANGE.
 * @serviceId 0x88
 * @reentrant FALSE
 * @isr FALSE
 * @srs SRS_SecBoot_00005
 */
Core_ErrorType SecBoot_SlotSet(SecBoot_Type * secboot, uint32_t slot, const SecBoot_SlotType * record);

/**
 * @brief Returns the record of a slot for persistent storage.
 * @param[in] secboot Instance. Must not be NULL.
 * @param[in] slot Slot number, 0 or 1.
 * @param[out] record Receives the record. Must not be NULL.
 * @return CORE_E_OK, CORE_E_INVALID_ARG, CORE_E_OUT_OF_RANGE.
 * @serviceId 0x89
 * @reentrant FALSE
 * @isr FALSE
 * @srs SRS_SecBoot_00005
 */
Core_ErrorType SecBoot_SlotGet(SecBoot_Type * secboot, uint32_t slot, SecBoot_SlotType * record);

/**
 * @brief Returns the number of images rejected since SecBoot_Init.
 * @param[in] secboot Instance. NULL returns 0.
 * @return Rejected images.
 * @serviceId 0x8a
 * @reentrant FALSE
 * @isr FALSE
 * @srs SRS_SecBoot_00003
 */
uint32_t SecBoot_GetRejectedCount(const SecBoot_Type * secboot);

#endif /* SECBOOT_H */
