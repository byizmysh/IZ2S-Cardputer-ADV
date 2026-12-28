// SPDX-License-Identifier: GPL-2.0-or-later
#include "iz2s_theme.h"

#define RGB(r, g, b) ((((r) & 0xf8) << 8) | (((g) & 0xfc) << 3) | ((b) >> 3))

static const iz2s_theme_t themes[] = {
    {
        .id = "midnight", .name = "MIDNIGHT",
        .background = RGB(13, 19, 30), .surface = RGB(24, 34, 49),
        .text = RGB(238, 245, 255), .muted = RGB(157, 177, 200),
        .accent = RGB(76, 222, 189), .on_accent = RGB(13, 29, 34),
        .success = RGB(76, 222, 189), .error = RGB(255, 116, 128),
        .link = RGB(104, 176, 255), .track = RGB(45, 59, 76),
    },
    {
        .id = "paper", .name = "PAPER",
        .background = RGB(247, 246, 239), .surface = RGB(229, 232, 224),
        .text = RGB(22, 38, 43), .muted = RGB(78, 98, 102),
        .accent = RGB(0, 99, 86), .on_accent = RGB(255, 255, 255),
        .success = RGB(0, 99, 65), .error = RGB(172, 26, 48),
        .link = RGB(0, 92, 184), .track = RGB(197, 207, 204),
    },
};

size_t iz2s_theme_count(void) { return sizeof(themes) / sizeof(themes[0]); }
const iz2s_theme_t *iz2s_theme_at(size_t index)
{
    return &themes[index < iz2s_theme_count() ? index : 0];
}
