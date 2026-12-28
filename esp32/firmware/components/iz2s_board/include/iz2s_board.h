// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"
#include "iz2s_keys.h"

#define IZ2S_DISPLAY_WIDTH 240
#define IZ2S_DISPLAY_HEIGHT 135
#define IZ2S_DISPLAY_STRIP_ROWS 8

esp_err_t iz2s_board_init(void);
bool iz2s_board_keyboard_ready(void);
iz2s_key_t iz2s_board_poll_key(void);
/* Blocking DMA transfer. Pixels are byte-swapped in place for the LCD. */
esp_err_t iz2s_board_write_strip(int y, int rows, uint16_t *pixels);
