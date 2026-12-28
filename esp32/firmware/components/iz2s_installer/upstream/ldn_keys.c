/*
 * Loads the LDN key material from the dedicated `iz2s_keys` partition.
 *
 * The prebuilt ESP32 package is keyless on purpose: prod.keys is copyrighted
 * console data and must never be part of a release zip. The flash helper writes
 * a small, checksummed blob into this partition; the firmware reads it at boot.
 */
#include <stddef.h>
#include <string.h>

#include "esp_log.h"
#include "iz2s_storage.h"
#include "esp_rom_crc.h"

#include "ldn_keys.h"

static const char *TAG = "ldnkeys";

typedef struct __attribute__((packed)) {
    uint8_t magic[4];
    uint16_t version;
    uint16_t reserved;
    uint8_t kek_gen[16];
    uint8_t key_gen[16];
    uint8_t master_00[16];
    uint8_t master_12[16];
    uint32_t crc;
} ldn_keys_blob_t;

_Static_assert(sizeof(ldn_keys_blob_t) == IZ2S_KEYS_BLOB_SIZE, "LDN keys record ABI");

uint8_t g_kek_gen[16];
uint8_t g_key_gen[16];
uint8_t g_master_00[16];
uint8_t g_master_12[16];

static bool s_ready;

bool ldn_keys_ready(void) {
    return s_ready;
}

bool ldn_keys_load(void) {
    s_ready = false;

    memset(g_kek_gen, 0, sizeof(g_kek_gen));
    memset(g_key_gen, 0, sizeof(g_key_gen));
    memset(g_master_00, 0, sizeof(g_master_00));
    memset(g_master_12, 0, sizeof(g_master_12));
    if (iz2s_storage_init() != ESP_OK) {
        ESP_LOGE(TAG, "%s", iz2s_storage_error());
        return false;
    }
    ldn_keys_blob_t blob;
    esp_err_t err = iz2s_storage_read_keys(&blob, sizeof(blob));
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "%s", iz2s_storage_error());
        return false;
    }

    if (memcmp(blob.magic, "CIVK", 4) != 0 ||
        blob.version != LDN_KEYS_VERSION || blob.reserved != 0) {
        ESP_LOGE(TAG, "keys partition is empty or has the wrong version");
        return false;
    }

    uint32_t crc = esp_rom_crc32_le(
        0, (const uint8_t *)&blob, (uint32_t)offsetof(ldn_keys_blob_t, crc));
    if (crc != blob.crc) {
        ESP_LOGE(TAG, "keys partition checksum mismatch");
        return false;
    }

    memcpy(g_kek_gen, blob.kek_gen, sizeof(g_kek_gen));
    memcpy(g_key_gen, blob.key_gen, sizeof(g_key_gen));
    memcpy(g_master_00, blob.master_00, sizeof(g_master_00));
    memcpy(g_master_12, blob.master_12, sizeof(g_master_12));

    s_ready = true;
    ESP_LOGI(TAG, "LDN keys loaded from `%s`", IZ2S_KEYS_PARTITION_LABEL);
    return true;
}
