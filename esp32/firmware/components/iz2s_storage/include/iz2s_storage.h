#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "esp_err.h"

#define IZ2S_PAYLOAD_PARTITION_LABEL "iz2s_payload"
#define IZ2S_KEYS_PARTITION_LABEL "iz2s_keys"
#define IZ2S_KEYS_BLOB_SIZE 76u

/* Only dedicated IZ2S partitions are accessed. There is no write, erase,
 * partition-table update, NVS initialization or fallback backend in this API.
 * Call initialization/validation from the installer service's owner task. */
esp_err_t iz2s_storage_init(void);
/* Rechecks footer and the complete SHA-256 before every installation. */
esp_err_t iz2s_storage_validate(void);
esp_err_t iz2s_storage_read(size_t offset, void *buffer, size_t length);
esp_err_t iz2s_storage_read_keys(void *buffer, size_t length);
bool iz2s_storage_ready(void);
const char *iz2s_storage_error(void);
