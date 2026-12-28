// SPDX-License-Identifier: GPL-2.0-or-later
#include "iz2s_keys.h"

iz2s_key_t iz2s_key_from_tca8418(uint8_t event)
{
    if (!(event & 0x80)) return IZ2S_KEY_NONE;
    unsigned key = event & 0x7f;
    if (!key || key > 68) return IZ2S_KEY_NONE;
    --key;
    unsigned wire_row = key / 10;
    unsigned wire_col = key % 10;
    if (wire_row >= 7 || wire_col >= 8) return IZ2S_KEY_NONE;
    /* Physical positions from M5Stack's official ADV keyboard wiring. */
    unsigned row = wire_col % 4;
    unsigned column = wire_row * 2 + wire_col / 4;
    if (row == 2 && column == 13) return IZ2S_KEY_ENTER;
    if (row == 1 && column == 5) return IZ2S_KEY_THEME;
    if (row == 0 && (column == 0 || column == 13)) return IZ2S_KEY_BACK;
    if (row == 0 && column >= 1 && column <= 3)
        return (iz2s_key_t)(IZ2S_KEY_MODE1 + column - 1);
    /* Physical arrow legends: ; / . / , / /. No Fn is needed in this menu;
     * Fn+the same keys also works because Fn has no menu action. */
    if ((row == 2 && column == 11) || (row == 3 && column == 10)) return IZ2S_KEY_UP;
    if (row == 3 && (column == 11 || column == 12)) return IZ2S_KEY_DOWN;
    return IZ2S_KEY_NONE;
}
