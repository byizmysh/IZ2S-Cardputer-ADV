// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include "iz2s_keys.h"
/* IZ2S 0.7.0 ships one unified DualBoot package. The enum is retained for
 * source compatibility; the UI always selects IZ2S_UI_MODE_DUAL and never
 * passes a mode to the save installer. */
typedef enum { IZ2S_UI_MODE_IZ2S, IZ2S_UI_MODE_KAIHEN, IZ2S_UI_MODE_DUAL } iz2s_ui_mode_t;

typedef struct {
    size_t theme_index;
    bool menu;
    iz2s_ui_mode_t mode;
} iz2s_ui_input_t;

typedef enum { IZ2S_UI_NONE, IZ2S_UI_START, IZ2S_UI_CANCEL } iz2s_ui_action_t;
/* BACK while busy is sent even after the cancel boundary, so the service
 * explains why it cannot cancel. Enter starts the single 0.7.0 install
 * directly; digits and arrows only keep the one-screen menu active. */
iz2s_ui_action_t iz2s_ui_input(iz2s_ui_input_t *input, iz2s_key_t key, bool busy, bool ready);
