#pragma once
#include <stddef.h>
#include "esp_err.h"
enum { ESP_PARTITION_TYPE_DATA = 1, ESP_PARTITION_SUBTYPE_ANY = 255 };
typedef struct { size_t size; unsigned char *data; } esp_partition_t;
const esp_partition_t *esp_partition_find_first(int type, int subtype, const char *label);
esp_err_t esp_partition_read(const esp_partition_t *, size_t, void *, size_t);
