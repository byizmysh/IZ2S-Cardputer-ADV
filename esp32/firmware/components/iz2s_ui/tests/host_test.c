// SPDX-License-Identifier: GPL-2.0-or-later
#include "iz2s_view.h"
#include "iz2s_keys.h"
#include "iz2s_ui_input.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { PIXELS = IZ2S_UI_WIDTH * IZ2S_UI_HEIGHT };
static uint16_t full[PIXELS];
static uint16_t strips[PIXELS + 2];

static void check_render(iz2s_view_t *view)
{
    memset(full, 0x55, sizeof(full));
    for (size_t i = 0; i < PIXELS + 2; ++i) strips[i] = 0x1234;
    assert(iz2s_view_render(view, 0, IZ2S_UI_HEIGHT, full, PIXELS));
    for (int y = 0; y < IZ2S_UI_HEIGHT; y += 8) {
        int rows = IZ2S_UI_HEIGHT - y;
        if (rows > 8) rows = 8;
        assert(iz2s_view_render(view, y, rows, strips + 1 + y * IZ2S_UI_WIDTH,
                                (size_t)rows * IZ2S_UI_WIDTH));
    }
    assert(strips[0] == 0x1234 && strips[PIXELS + 1] == 0x1234);
    assert(!memcmp(full, strips + 1, sizeof(full)));
}

static void save_preview(const char *directory, const iz2s_theme_t *theme, const char *state)
{
    char filename[512];
    snprintf(filename, sizeof(filename), "%s/%s-%s.ppm", directory, theme->id,
             state);
    FILE *file = fopen(filename, "wb");
    assert(file);
    fprintf(file, "P6\n%d %d\n255\n", IZ2S_UI_WIDTH, IZ2S_UI_HEIGHT);
    for (size_t i = 0; i < PIXELS; ++i) {
        uint16_t pixel = full[i];
        const uint8_t rgb[] = {
            ((pixel >> 11) & 31) * 255 / 31,
            ((pixel >> 5) & 63) * 255 / 63,
            (pixel & 31) * 255 / 31,
        };
        assert(fwrite(rgb, 1, sizeof(rgb), file) == sizeof(rgb));
    }
    assert(fclose(file) == 0);
}

int main(int argc, char **argv)
{
    assert(iz2s_theme_count() == 2);
    assert(iz2s_theme_at((size_t)-1) == iz2s_theme_at(0));
    assert(iz2s_theme_at(iz2s_theme_count()) == iz2s_theme_at(0));
    assert(iz2s_key_from_tca8418(0x80 | 67) == IZ2S_KEY_ENTER);
    assert(iz2s_key_from_tca8418(0x80 | 26) == IZ2S_KEY_THEME);
    assert(iz2s_key_from_tca8418(0x80 | 65) == IZ2S_KEY_BACK);
    assert(iz2s_key_from_tca8418(0x80 | 1) == IZ2S_KEY_BACK);
    unsigned commands = 0;
    for (unsigned event = 0; event < 256; ++event) {
        iz2s_key_t key = iz2s_key_from_tca8418((uint8_t)event);
        if (!(event & 0x80)) assert(key == IZ2S_KEY_NONE);
        if (key != IZ2S_KEY_NONE) ++commands;
    }
    assert(commands == 11); /* invalid matrix coordinates cannot start a job */
    iz2s_ui_input_t input = {.mode = IZ2S_UI_MODE_DUAL, .menu = true};
    assert(!iz2s_ui_input(&input, IZ2S_KEY_ENTER, false, false));
    assert(input.menu);
    assert(!iz2s_ui_input(&input, IZ2S_KEY_THEME, false, true));
    assert(input.theme_index == 1);
    assert(!iz2s_ui_input(&input, IZ2S_KEY_ENTER, true, true));
    assert(iz2s_ui_input(&input, IZ2S_KEY_BACK, true, true) == IZ2S_UI_CANCEL);
    assert(iz2s_ui_input(&input, IZ2S_KEY_BACK, true, true) == IZ2S_UI_CANCEL);
    /* One unified DualBoot package, one first screen: digits and arrows keep
     * the menu active but cannot select another installation. */
    iz2s_ui_input(&input, IZ2S_KEY_MODE1, false, true);
    assert(input.mode == IZ2S_UI_MODE_DUAL && input.menu);
    iz2s_ui_input(&input, IZ2S_KEY_DOWN, false, true);
    assert(input.mode == IZ2S_UI_MODE_DUAL && input.menu);
    assert(iz2s_ui_input(&input, IZ2S_KEY_BACK, false, true) == IZ2S_UI_NONE);
    assert(input.menu);
    assert(iz2s_ui_input(&input, IZ2S_KEY_ENTER, false, true) == IZ2S_UI_START);
    assert(!input.menu);
    assert(iz2s_ui_input(&input, IZ2S_KEY_BACK, false, true) == IZ2S_UI_NONE);
    assert(input.menu);
    iz2s_ui_input(&input, IZ2S_KEY_MODE2, true, true);
    assert(input.mode == IZ2S_UI_MODE_DUAL);
    assert(!iz2s_ui_input(&input, IZ2S_KEY_THEME, true, true));
    assert(input.theme_index == 0);
    assert(iz2s_key_from_tca8418(0x80 | 5) == IZ2S_KEY_MODE1);
    assert(iz2s_key_from_tca8418(0x80 | 11) == IZ2S_KEY_MODE2);
    assert(iz2s_key_from_tca8418(0x80 | 15) == IZ2S_KEY_MODE3);
    for (size_t t = 0; t < iz2s_theme_count(); ++t) {
        const iz2s_theme_t *theme = iz2s_theme_at(t);
        assert(theme->background != theme->text && theme->accent != theme->on_accent);
        iz2s_view_t view = {
            .mode = "DualBoot", .selected_mode = IZ2S_UI_MODE_DUAL, .cancellable = true,
            .state = "FINDING LOBBY", .message = "Open Civ VII wireless host lobby.",
            .progress = 5, .busy = true, .ready = true, .theme = theme,
        };
        check_render(&view);
        if (argc > 1) save_preview(argv[1], theme, "progress");
        view.busy = false; view.menu = true;
        view.selected_mode = IZ2S_UI_MODE_DUAL;
        check_render(&view);
        assert(full[36 * IZ2S_UI_WIDTH + 10] == theme->accent);
        if (argc > 1) save_preview(argv[1], theme, "menu");
        view.menu = false; view.error = true; view.progress = 250;
        view.message = "A_long_unbroken_error_string_that_cannot_exceed_the_display_or_overflow_the_render_strip_buffer_even_when_longer_than_96_characters";
        check_render(&view);
        view.error = false; view.succeeded = true; view.progress = 100;
        view.state = "SAVE VERIFIED"; view.cancellable = false; view.busy = false; view.ready = true;
        check_render(&view);
        if (argc > 1) save_preview(argv[1], theme, "done");
        view.message = ""; view.state = NULL; view.progress = 0;
        check_render(&view);
        uint16_t guard[] = {0xabcd, 0x1234};
        assert(!iz2s_view_render(&view, 0, 1, guard, 2));
        assert(!iz2s_view_render(&view, -1, 1, guard, 2));
        assert(!iz2s_view_render(&view, 134, 2, guard, 2));
        assert(!iz2s_view_render(&view, 0, -1, guard, 2));
        assert(!iz2s_view_render(NULL, 0, 1, guard, 2));
        assert(guard[0] == 0xabcd && guard[1] == 0x1234);
    }
    puts("UI: key mapping, one-enter start, busy/theme isolation, readiness loss, strip equivalence and bounds passed");
    return 0;
}
