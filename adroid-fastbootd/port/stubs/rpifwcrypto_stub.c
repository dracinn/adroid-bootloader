/*
 * (A)droid Bootloader — stub for librpifwcrypto (raspberrypi/utils).
 *
 * The real library talks to the Raspberry Pi firmware mailbox + OTP key
 * store. On Apple Silicon there is no equivalent yet; every entry point
 * fails cleanly so provisioning/verity commands report "not supported"
 * instead of breaking the daemon. Replace with a real backend (e.g. a
 * software key store, or a future SEP-backed implementation) keyed by
 * the same ABI.
 */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "rpifwcrypto.h"

int rpi_fw_crypto_get_num_otp_keys(void) {
    return 0;
}

int rpi_fw_crypto_get_key_status(uint32_t key_id, uint32_t *status) {
    (void)key_id;
    if (!status)
        return -RPI_FW_CRYPTO_EINVAL;
    *status = 0; /* slot exists, all bits clear => treated as not provisioned */
    return 0;
}

int rpi_fw_crypto_set_key_status(uint32_t key_id, uint32_t status) {
    (void)key_id;
    (void)status;
    return -RPI_FW_CRYPTO_NOT_SUPPORTED;
}

RPI_FW_CRYPTO_STATUS rpi_fw_crypto_get_last_error(void) {
    return RPI_FW_CRYPTO_NOT_SUPPORTED;
}

const char *rpi_fw_crypto_strerror(RPI_FW_CRYPTO_STATUS status) {
    switch (status) {
        case RPI_FW_CRYPTO_SUCCESS:          return "success";
        case RPI_FW_CRYPTO_NOT_SUPPORTED:    return "operation not supported (mac stub)";
        case RPI_FW_CRYPTO_KEY_NOT_FOUND:    return "key not found (mac stub)";
        case RPI_FW_CRYPTO_KEY_NOT_SET:      return "key not set (mac stub)";
        case RPI_FW_CRYPTO_KEY_NOT_BLANK:    return "key slot not blank (mac stub)";
        case RPI_FW_CRYPTO_OPERATION_FAILED: return "operation failed (mac stub)";
        default:                             return "unknown error (mac stub)";
    }
}

int rpi_fw_crypto_ecdsa_sign(uint32_t flags, uint32_t key_id, const uint8_t *hash, size_t hash_len,
                             uint8_t *sig, size_t sig_max_len, size_t *sig_len) {
    (void)flags; (void)key_id; (void)hash; (void)hash_len;
    (void)sig; (void)sig_max_len;
    if (sig_len) *sig_len = 0;
    return -RPI_FW_CRYPTO_NOT_SUPPORTED;
}

int rpi_fw_crypto_hmac_sha256(uint32_t flags, uint32_t key_id, const uint8_t *message, size_t message_len,
                              uint8_t *hmac) {
    (void)flags; (void)key_id; (void)message; (void)message_len;
    if (hmac) memset(hmac, 0, 32);
    return -RPI_FW_CRYPTO_NOT_SUPPORTED;
}

int rpi_fw_crypto_get_pubkey(uint32_t flags, uint32_t key_id, uint8_t *pubkey, size_t pubkey_max_len,
                             size_t *pubkey_len) {
    (void)flags; (void)key_id; (void)pubkey; (void)pubkey_max_len;
    if (pubkey_len) *pubkey_len = 0;
    return -RPI_FW_CRYPTO_KEY_NOT_SET;
}

int rpi_fw_crypto_get_private_key(uint32_t flags, uint32_t key_id, uint8_t *private_key,
                                  size_t private_key_max_len, size_t *private_key_len) {
    (void)flags; (void)key_id; (void)private_key; (void)private_key_max_len;
    if (private_key_len) *private_key_len = 0;
    return -RPI_FW_CRYPTO_KEY_NOT_SET;
}

const char *rpi_fw_crypto_key_status_str(uint32_t key_status) {
    (void)key_status;
    return "stub";
}

int rpi_fw_crypto_get_key_usage(uint32_t key_id, RPI_FW_CRYPTO_KEY_USAGE *usage) {
    (void)key_id;
    if (!usage)
        return -RPI_FW_CRYPTO_EINVAL;
    *usage = RPI_FW_CRYPTO_KEY_USAGE_UNDEFINED;
    return -RPI_FW_CRYPTO_NOT_SUPPORTED;
}

int rpi_fw_crypto_set_key_usage(uint32_t key_id, RPI_FW_CRYPTO_KEY_USAGE usage) {
    (void)key_id; (void)usage;
    return -RPI_FW_CRYPTO_NOT_SUPPORTED;
}

const char *rpi_fw_crypto_key_usage_str(RPI_FW_CRYPTO_KEY_USAGE key_usage) {
    (void)key_usage;
    return "stub";
}

int rpi_fw_crypto_gen_ecdsa_key(uint32_t flags, uint32_t key_id) {
    (void)flags; (void)key_id;
    return -RPI_FW_CRYPTO_NOT_SUPPORTED;
}
