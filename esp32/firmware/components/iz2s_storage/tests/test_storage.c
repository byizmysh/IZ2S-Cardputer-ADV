#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <openssl/sha.h>
#include "esp_partition.h"
#include "iz2s_storage.h"
#include "iz2s_layout.h"

static esp_partition_t payload;
static unsigned char keys_data[76];
static esp_partition_t keys = { sizeof(keys_data), keys_data };
static bool payload_present = true, keys_present = true, fail_read;

const esp_partition_t *esp_partition_find_first(int type, int subtype, const char *label) {
    assert(type == ESP_PARTITION_TYPE_DATA && subtype == ESP_PARTITION_SUBTYPE_ANY);
    if (!strcmp(label, "iz2s_payload")) return payload_present ? &payload : NULL;
    if (!strcmp(label, "iz2s_keys")) return keys_present ? &keys : NULL;
    /* No generic storage/keys or M5Launcher partition may be requested. */
    abort();
}

esp_err_t esp_partition_read(const esp_partition_t *part, size_t offset, void *out, size_t size) {
    assert(part == &payload || part == &keys);
    assert(offset <= part->size && size <= part->size - offset);
    if (fail_read) return ESP_FAIL;
    memcpy(out, part->data + offset, size);
    return ESP_OK;
}

static void reset_image(void) {
    memset(payload.data, 0xA5, IZ2S_PAYLOAD_FOOTER_OFF);
    unsigned char *footer = payload.data + IZ2S_PAYLOAD_FOOTER_OFF;
    memset(footer, 0, 64);
    memcpy(footer, "IZ2SPAY1", 8);
    footer[8] = 1;
    footer[14] = 0x20; /* LE 0x200000 */
    assert(SHA256(payload.data, IZ2S_PAYLOAD_FOOTER_OFF, footer + 16));
}

int main(void) {
    payload.size = IZ2S_STORAGE_SIZE;
    payload.data = malloc(payload.size);
    assert(payload.data);
    reset_image();
    assert(iz2s_storage_init() == ESP_OK && iz2s_storage_ready());
    unsigned char out[76];
    assert(iz2s_storage_read(IZ2S_PAYLOAD_FOOTER_OFF - 1, out, 1) == ESP_OK);
    assert(out[0] == 0xA5);
    assert(iz2s_storage_read(IZ2S_PAYLOAD_FOOTER_OFF, out, 1) == ESP_ERR_INVALID_ARG);
    assert(iz2s_storage_read(SIZE_MAX, out, 1) == ESP_ERR_INVALID_ARG);
    assert(iz2s_storage_read(0, out, SIZE_MAX) == ESP_ERR_INVALID_ARG);
    assert(iz2s_storage_read(0, NULL, 1) == ESP_ERR_INVALID_ARG);
    assert(iz2s_storage_read(IZ2S_PAYLOAD_FOOTER_OFF, NULL, 0) == ESP_OK);

    payload.data[123] ^= 1;
    assert(iz2s_storage_validate() == ESP_ERR_INVALID_CRC && !iz2s_storage_ready());
    assert(iz2s_storage_read(0, out, 1) == ESP_ERR_INVALID_STATE);
    reset_image();
    const unsigned int bad_fields[] = { 0, 8, 12, 48, 63 };
    for (size_t i = 0; i < sizeof(bad_fields) / sizeof(bad_fields[0]); ++i) {
        payload.data[IZ2S_PAYLOAD_FOOTER_OFF + bad_fields[i]] ^= 1;
        assert(iz2s_storage_validate() == ESP_ERR_INVALID_RESPONSE);
        reset_image();
    }
    payload.size--;
    assert(iz2s_storage_validate() == ESP_ERR_INVALID_SIZE);
    payload.size++;
    payload_present = false;
    assert(iz2s_storage_validate() == ESP_ERR_NOT_FOUND);
    payload_present = true;
    fail_read = true;
    assert(iz2s_storage_validate() == ESP_FAIL);
    fail_read = false;
    assert(iz2s_storage_validate() == ESP_OK);

    assert(iz2s_storage_read_keys(out, sizeof(out) - 1) == ESP_ERR_INVALID_ARG);
    assert(iz2s_storage_read_keys(out, sizeof(out)) == ESP_OK);
    keys_present = false;
    assert(iz2s_storage_read_keys(out, sizeof(out)) == ESP_ERR_NOT_FOUND);
    keys_present = true;
    assert(iz2s_storage_validate() == ESP_OK);
    fail_read = true;
    assert(iz2s_storage_read(0, out, 1) == ESP_FAIL);
    assert(!iz2s_storage_ready());
    free(payload.data);
    return 0;
}
