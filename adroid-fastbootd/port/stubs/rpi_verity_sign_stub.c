/*
 * (A)droid Bootloader — stub for librpi-verity-sign
 * (raspberrypi/rpi-verity-verifier, sign/).
 *
 * Slot validation still works (it's pure string logic) so `oem veritysetup`
 * reaches the real error path, which reports ERR_OTP_UNSET — the correct
 * outcome on a target with no provisioned signing key. Replace with a real
 * signer once key provisioning exists (see rpifwcrypto_stub.c).
 */
#include <stdlib.h>
#include <string.h>

#include "rpi_verity_sign.h"

static int stub_err(char **error_msg_out, const char *msg) {
    if (error_msg_out) {
        *error_msg_out = strdup(msg);
    }
    return RPI_VERITY_SIGN_ERR_OTP_UNSET;
}

int rpi_verity_sign_is_valid_slot(const char *slot) {
    if (!slot)
        return 0;
    return !strcmp(slot, "a") || !strcmp(slot, "b") ||
           !strcmp(slot, "_a") || !strcmp(slot, "_b");
}

void rpi_verity_sign_free_error(char *error_msg) {
    free(error_msg);
}

int rpi_verity_sign_apply(
    const char *slot,
    const char *data_device,
    const char *hash_device,
    uint64_t    data_size_bytes,
    const char *persistent_dir,
    uint32_t    fw_key_id,
    uint8_t     out_root_hash[32],
    char      **error_msg_out) {
    (void)slot; (void)data_device; (void)hash_device; (void)data_size_bytes;
    (void)persistent_dir; (void)fw_key_id;
    if (out_root_hash) memset(out_root_hash, 0, 32);
    return stub_err(error_msg_out, "rpi_verity_sign stub: no signing key on this target");
}

int rpi_verity_sign_from_params(
    const char    *slot,
    const uint8_t *root_hash,
    const uint8_t *salt,
    uint64_t       data_blocks,
    uint32_t       data_block_size,
    uint32_t       hash_block_size,
    uint32_t       hash_type,
    uint64_t       hash_area_offset,
    const char    *persistent_dir,
    uint32_t       fw_key_id,
    char         **error_msg_out) {
    (void)slot; (void)root_hash; (void)salt; (void)data_blocks;
    (void)data_block_size; (void)hash_block_size; (void)hash_type;
    (void)hash_area_offset; (void)persistent_dir; (void)fw_key_id;
    return stub_err(error_msg_out, "rpi_verity_sign stub: no signing key on this target");
}

int rpi_verity_sign_unlink_existing(
    const char    *slot,
    const char    *persistent_dir,
    char         **error_msg_out) {
    (void)slot; (void)persistent_dir;
    if (error_msg_out) *error_msg_out = NULL;
    return RPI_VERITY_SIGN_OK; /* nothing persisted — idempotent ENOENT */
}
