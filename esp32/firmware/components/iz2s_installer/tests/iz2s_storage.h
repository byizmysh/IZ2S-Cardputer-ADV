#pragma once
#include <stdint.h>
#include <stddef.h>
#define ESP_OK 0
int iz2s_storage_init(void);
int iz2s_storage_validate(void);
int iz2s_storage_read(uint32_t offset, void *destination, size_t length);
const char *iz2s_storage_error(void);
