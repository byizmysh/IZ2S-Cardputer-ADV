// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <stddef.h>
#include <stdint.h>

/* Presentation data only. There are deliberately no callbacks, file paths,
 * transport settings, or installer commands in a theme. RGB565, native endian. */
typedef struct {
    const char *id;
    const char *name;
    uint16_t background;
    uint16_t surface;
    uint16_t text;
    uint16_t muted;
    uint16_t accent;
    uint16_t on_accent;
    uint16_t success;
    uint16_t error;
    uint16_t link;
    uint16_t track;
} iz2s_theme_t;

size_t iz2s_theme_count(void);
/* Out-of-range indices resolve to the default; no global theme state. */
const iz2s_theme_t *iz2s_theme_at(size_t index);
