// SPDX-License-Identifier: GPL-2.0-or-later
#include "iz2s_ui_input.h"
#include "iz2s_theme.h"
iz2s_ui_action_t iz2s_ui_input(iz2s_ui_input_t *input, iz2s_key_t key, bool busy, bool ready) {
    if (!input) return IZ2S_UI_NONE;
    if (key == IZ2S_KEY_THEME)
        input->theme_index = (input->theme_index + 1) % iz2s_theme_count();
    if (key == IZ2S_KEY_BACK) {
        if (busy) return IZ2S_UI_CANCEL;
        input->menu = true;
        return IZ2S_UI_NONE;
    }
    /* 0.7.0 has one unified DualBoot package and one first screen. Digits and
     * arrows keep the menu active but cannot select another installation. */
    if (!busy && ((key >= IZ2S_KEY_MODE1 && key <= IZ2S_KEY_MODE3) ||
                  key == IZ2S_KEY_UP || key == IZ2S_KEY_DOWN)) {
        input->mode = IZ2S_UI_MODE_DUAL;
        input->menu = true;
    }
    if (key != IZ2S_KEY_ENTER || busy || !ready) return IZ2S_UI_NONE;
    input->menu = false;
    return IZ2S_UI_START;
}
