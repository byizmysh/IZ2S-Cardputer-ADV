#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "esp_partition.h"
#include "psa/crypto.h"
#include "iz2s_layout.h"
#include "iz2s_storage.h"

typedef struct __attribute__((packed)) {
    uint8_t magic[8];
    uint32_t version;
    uint32_t total_size;
    uint8_t digest[32];
    uint8_t reserved[16];
} payload_footer_t;

_Static_assert(sizeof(payload_footer_t) == 64, "Payload footer ABI");
_Static_assert(IZ2S_PAYLOAD_FOOTER_SIZE == sizeof(payload_footer_t), "Footer layout mismatch");
_Static_assert(IZ2S_PAYLOAD_FOOTER_OFF + IZ2S_PAYLOAD_FOOTER_SIZE == IZ2S_STORAGE_SIZE,
               "Footer must end the payload partition");
_Static_assert(IZ2S_APPLY_OFF + IZ2S_APPLY_REGION <= IZ2S_PAYLOAD_FOOTER_OFF,
               "Installer region must not overlap its integrity footer");

static const esp_partition_t *s_payload;
static bool s_ready;
static char s_error[96] = "IZ2S payload is not initialized";

static esp_err_t fail(esp_err_t error, const char *message) {
    s_ready = false;
    snprintf(s_error, sizeof(s_error), "%s", message);
    return error;
}

bool iz2s_storage_ready(void) { return s_ready; }
const char *iz2s_storage_error(void) { return s_error; }

esp_err_t iz2s_storage_validate(void) {
    s_ready = false;
    s_payload = esp_partition_find_first(ESP_PARTITION_TYPE_DATA,
        ESP_PARTITION_SUBTYPE_ANY, IZ2S_PAYLOAD_PARTITION_LABEL);
    if (!s_payload)
        return fail(ESP_ERR_NOT_FOUND, "Dedicated IZ2S payload partition missing");
    if (s_payload->size != IZ2S_STORAGE_SIZE)
        return fail(ESP_ERR_INVALID_SIZE, "IZ2S payload partition has wrong size");

    payload_footer_t footer;
    esp_err_t result = esp_partition_read(s_payload, IZ2S_PAYLOAD_FOOTER_OFF,
                                          &footer, sizeof(footer));
    if (result != ESP_OK) return fail(result, "Cannot read IZ2S payload footer");
    static const uint8_t zero[16] = {0};
    if (memcmp(footer.magic, "IZ2SPAY1", 8) || footer.version != 1 ||
        footer.total_size != IZ2S_STORAGE_SIZE || memcmp(footer.reserved, zero, 16))
        return fail(ESP_ERR_INVALID_RESPONSE, "IZ2S payload footer is invalid");
    if (psa_crypto_init() != PSA_SUCCESS)
        return fail(ESP_FAIL, "Cannot initialize payload verification");

    uint8_t *block = malloc(4096);
    if (!block) return fail(ESP_ERR_NO_MEM, "Not enough memory to verify payload");
    psa_hash_operation_t hash = PSA_HASH_OPERATION_INIT;
    psa_status_t status = psa_hash_setup(&hash, PSA_ALG_SHA_256);
    for (size_t offset = 0; status == PSA_SUCCESS && offset < IZ2S_PAYLOAD_FOOTER_OFF;) {
        size_t length = IZ2S_PAYLOAD_FOOTER_OFF - offset;
        if (length > 4096) length = 4096;
        result = esp_partition_read(s_payload, offset, block, length);
        if (result != ESP_OK) break;
        status = psa_hash_update(&hash, block, length);
        offset += length;
    }
    uint8_t digest[32];
    size_t written = 0;
    if (result == ESP_OK && status == PSA_SUCCESS)
        status = psa_hash_finish(&hash, digest, sizeof(digest), &written);
    psa_hash_abort(&hash);
    free(block);
    if (result != ESP_OK) return fail(result, "Cannot read IZ2S payload data");
    if (status != PSA_SUCCESS || written != sizeof(digest))
        return fail(ESP_FAIL, "IZ2S payload verification failed");
    if (memcmp(digest, footer.digest, sizeof(digest)))
        return fail(ESP_ERR_INVALID_CRC, "IZ2S payload SHA-256 does not match");
    s_ready = true;
    s_error[0] = 0;
    return ESP_OK;
}

esp_err_t iz2s_storage_init(void) {
    return s_ready ? ESP_OK : iz2s_storage_validate();
}

esp_err_t iz2s_storage_read(size_t offset, void *buffer, size_t length) {
    if (!s_ready || !s_payload) return ESP_ERR_INVALID_STATE;
    if ((!buffer && length) || offset > IZ2S_PAYLOAD_FOOTER_OFF ||
        length > IZ2S_PAYLOAD_FOOTER_OFF - offset)
        return ESP_ERR_INVALID_ARG;
    if (!length) return ESP_OK;
    esp_err_t result = esp_partition_read(s_payload, offset, buffer, length);
    return result == ESP_OK ? ESP_OK : fail(result, "Cannot read verified IZ2S payload");
}

esp_err_t iz2s_storage_read_keys(void *buffer, size_t length) {
    if (!buffer || length != IZ2S_KEYS_BLOB_SIZE) return ESP_ERR_INVALID_ARG;
    const esp_partition_t *keys = esp_partition_find_first(ESP_PARTITION_TYPE_DATA,
        ESP_PARTITION_SUBTYPE_ANY, IZ2S_KEYS_PARTITION_LABEL);
    if (!keys || keys->size < length)
        return fail(ESP_ERR_NOT_FOUND, "Dedicated IZ2S keys partition missing");
    esp_err_t result = esp_partition_read(keys, 0, buffer, length);
    return result == ESP_OK ? ESP_OK : fail(result, "Cannot read IZ2S keys partition");
}
