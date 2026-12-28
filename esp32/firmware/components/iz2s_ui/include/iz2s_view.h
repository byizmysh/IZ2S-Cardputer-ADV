// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "iz2s_theme.h"

#define IZ2S_UI_WIDTH 240
#define IZ2S_UI_HEIGHT 135

typedef struct {
    const char *state;
    const char *mode;
    unsigned selected_mode;
    bool menu;
    const char *message;
    unsigned progress;
    bool busy;
    bool cancellable;
    bool cancelling;
    bool error;
    bool succeeded;
    bool ready;
    const iz2s_theme_t *theme;
} iz2s_view_t;

/* Pure renderer, also usable on the host. Output contains exactly width*rows
 * native-endian RGB565 pixels; no board/network/installer dependencies. */
bool iz2s_view_render(const iz2s_view_t *view, int y, int rows,
                      uint16_t *pixels, size_t capacity);
