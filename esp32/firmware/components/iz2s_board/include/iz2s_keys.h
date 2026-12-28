// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <stdint.h>

typedef enum {
    IZ2S_KEY_NONE, IZ2S_KEY_ENTER, IZ2S_KEY_THEME, IZ2S_KEY_BACK,
    IZ2S_KEY_MODE1, IZ2S_KEY_MODE2, IZ2S_KEY_MODE3,
    IZ2S_KEY_UP, IZ2S_KEY_DOWN
} iz2s_key_t;

/* Convert a pressed TCA8418 event to an application key. Release and invalid
 * events never initiate an action. This is the ADV's 7x8 wiring, not the
 * original Cardputer's GPIO keyboard matrix. */
iz2s_key_t iz2s_key_from_tca8418(uint8_t event);
