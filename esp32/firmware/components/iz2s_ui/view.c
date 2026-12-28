// SPDX-License-Identifier: GPL-2.0-or-later
#include "iz2s_view.h"
#include <ctype.h>
#include <stdio.h>
#include <string.h>

/* Original compact 5x7 block alphabet. Lowercase status text is displayed as
 * uppercase. Keeping a small font in flash avoids a PSRAM/graphics dependency. */
static const struct { char letter; uint8_t rows[7]; } font[] = {
    {'A',{14,17,17,31,17,17,17}}, {'B',{30,17,17,30,17,17,30}},
    {'C',{14,17,16,16,16,17,14}}, {'D',{30,17,17,17,17,17,30}},
    {'E',{31,16,16,30,16,16,31}}, {'F',{31,16,16,30,16,16,16}},
    {'G',{14,17,16,23,17,17,15}}, {'H',{17,17,17,31,17,17,17}},
    {'I',{14,4,4,4,4,4,14}}, {'J',{7,2,2,2,2,18,12}},
    {'K',{17,18,20,24,20,18,17}}, {'L',{16,16,16,16,16,16,31}},
    {'M',{17,27,21,21,17,17,17}}, {'N',{17,25,25,21,19,19,17}},
    {'O',{14,17,17,17,17,17,14}}, {'P',{30,17,17,30,16,16,16}},
    {'Q',{14,17,17,17,21,18,13}}, {'R',{30,17,17,30,20,18,17}},
    {'S',{15,16,16,14,1,1,30}}, {'T',{31,4,4,4,4,4,4}},
    {'U',{17,17,17,17,17,17,14}}, {'V',{17,17,17,17,17,10,4}},
    {'W',{17,17,17,21,21,27,17}}, {'X',{17,17,10,4,10,17,17}},
    {'Y',{17,17,10,4,4,4,4}}, {'Z',{31,1,2,4,8,16,31}},
    {'0',{14,17,19,21,25,17,14}}, {'1',{4,12,4,4,4,4,14}},
    {'2',{14,17,1,2,4,8,31}}, {'3',{30,1,1,14,1,1,30}},
    {'4',{2,6,10,18,31,2,2}}, {'5',{31,16,16,30,1,1,30}},
    {'6',{14,16,16,30,17,17,14}}, {'7',{31,1,2,4,8,8,8}},
    {'8',{14,17,17,14,17,17,14}}, {'9',{14,17,17,15,1,1,14}},
    {'.',{0,0,0,0,0,12,12}}, {',',{0,0,0,0,4,4,8}},
    {':',{0,12,12,0,12,12,0}}, {';',{0,12,12,0,4,4,8}},
    {'-',{0,0,0,31,0,0,0}}, {'_',{0,0,0,0,0,0,31}},
    {'/',{1,1,2,4,8,16,16}}, {'\\',{16,16,8,4,2,1,1}},
    {'!',{4,4,4,4,4,0,4}}, {'?',{14,17,1,2,4,0,4}},
    {'(',{2,4,8,8,8,4,2}}, {')',{8,4,2,2,2,4,8}},
    {'[',{14,8,8,8,8,8,14}}, {']',{14,2,2,2,2,2,14}},
    {'%',{25,25,2,4,8,19,19}}, {'+',{0,4,4,31,4,4,0}},
    {'=',{0,0,31,0,31,0,0}}, {'>',{16,8,4,2,4,8,16}},
    {'<',{1,2,4,8,4,2,1}}, {'|',{4,4,4,4,4,4,4}},
    {'\'',{4,4,8,0,0,0,0}}, {'"',{10,10,10,0,0,0,0}},
};

typedef struct { int y, rows; uint16_t *pixels; } canvas_t;

static void rectangle(canvas_t *canvas, int x, int y, int width, int height, uint16_t color)
{
    int x0 = x < 0 ? 0 : x, x1 = x + width;
    int y0 = y < canvas->y ? canvas->y : y, y1 = y + height;
    if (x1 > IZ2S_UI_WIDTH) x1 = IZ2S_UI_WIDTH;
    if (y1 > canvas->y + canvas->rows) y1 = canvas->y + canvas->rows;
    for (int row = y0; row < y1; ++row)
        for (int col = x0; col < x1; ++col)
            canvas->pixels[(row - canvas->y) * IZ2S_UI_WIDTH + col] = color;
}

static const uint8_t *glyph(char ch)
{
    ch = (char)toupper((unsigned char)ch);
    for (size_t i = 0; i < sizeof(font) / sizeof(font[0]); ++i)
        if (font[i].letter == ch) return font[i].rows;
    return NULL;
}

static void text(canvas_t *canvas, int x, int y, const char *value, int scale,
                 uint16_t color, size_t limit)
{
    if (!value) return;
    for (size_t i = 0; value[i] && i < limit; ++i, x += 6 * scale) {
        if (x >= IZ2S_UI_WIDTH) break;
        const uint8_t *rows = glyph(value[i]);
        if (!rows) continue;
        for (int row = 0; row < 7; ++row)
            for (int col = 0; col < 5; ++col)
                if (rows[row] & (1 << (4 - col)))
                    rectangle(canvas, x + col * scale, y + row * scale, scale, scale, color);
    }
}

/* Draw a command path with the non-interactive context muted and the exact
 * button sequence in the contrast color. Scale 1 keeps the 240x135 layout. */
static void command_line(canvas_t *canvas, int x, int y, const char *prefix,
                         const char *command, uint16_t prefix_color,
                         uint16_t command_color, size_t limit)
{
    size_t used = prefix ? strlen(prefix) : 0;
    if (used > limit) used = limit;
    if (used) text(canvas, x, y, prefix, 1, prefix_color, used);
    if (command && used < limit)
        text(canvas, x + (int)used * 6, y, command, 1, command_color,
             limit - used);
}

static void message(canvas_t *canvas, const char *value, uint16_t color)
{
    if (!value) return;
    size_t position = 0;
    for (int line = 0; line < 3 && value[position]; ++line) {
        char buffer[38];
        size_t used = 0, last_space = 0;
        while (used < 37 && value[position + used] && value[position + used] != '\n') {
            buffer[used] = value[position + used];
            if (buffer[used] == ' ') last_space = used;
            ++used;
        }
        if (used == 37 && value[position + used] && value[position + used] != '\n' && last_space)
            used = last_space;
        buffer[used] = 0;
        if (line == 2 && value[position + used] && used >= 3) {
            buffer[used - 3] = '.'; buffer[used - 2] = '.'; buffer[used - 1] = '.';
        }
        text(canvas, 8, 65 + line * 10, buffer, 1, color, 37);
        position += used;
        while (value[position] == ' ') ++position;
        if (value[position] == '\n') ++position;
    }
}

bool iz2s_view_render(const iz2s_view_t *view, int y, int rows,
                      uint16_t *pixels, size_t capacity)
{
    if (!view || !view->theme || !pixels || y < 0 || rows < 1 ||
        y >= IZ2S_UI_HEIGHT || rows > IZ2S_UI_HEIGHT - y ||
        capacity < (size_t)IZ2S_UI_WIDTH * (size_t)rows) return false;
    const iz2s_theme_t *theme = view->theme;
    canvas_t canvas = {y, rows, pixels};
    for (size_t i = 0; i < (size_t)rows * IZ2S_UI_WIDTH; ++i) pixels[i] = theme->background;
    rectangle(&canvas, 0, 0, 240, 23, theme->surface);
    rectangle(&canvas, 8, 3, 3, 14, theme->accent);
    text(&canvas, 17, 3, "IZ2S ADV", 2, theme->text, 8);
    text(&canvas, 125, 8, "ESP32-S3FN8", 1, theme->muted, 11);
    text(&canvas, 202, 8, "0.7.0", 1, theme->muted, 5);
    rectangle(&canvas, 0, 22, 240, 1, theme->track);

    if (view->menu) {
        /* 0.7.0 ships one unified DualBoot package on one first screen. */
        rectangle(&canvas, 8, 32, 224, 14, theme->accent);
        text(&canvas, 12, 36, "DUALBOOT (IZ2S + KAIHEN)", 1, theme->on_accent, 34);
        command_line(&canvas, 8, 54, "SET LANGUAGE: ", "HOME > SYSTEM",
                     theme->muted, theme->text, 37);
        command_line(&canvas, 8, 64, "SETTINGS > SYSTEM > LANGUAGE > ", "ENGLISH",
                     theme->text, theme->link, 38);
        text(&canvas, 8, 80, "OPEN A FRESH WIRELESS LOBBY:", 1, theme->muted, 37);
        text(&canvas, 8, 90, "CIVILIZATION VII 1.0.0 > MULTIPLAYER", 1, theme->text, 37);
        command_line(&canvas, 8, 100, "> WIRELESS > CREATE GAME > ", "HOST LOBBY",
                     theme->text, theme->link, 38);
        rectangle(&canvas, 8, 114, 224, 1, theme->track);
        rectangle(&canvas, 5, 117, 90, 15, theme->accent);
        text(&canvas, 8, 121, "ENTER INSTALL", 1, theme->on_accent, 13);
        text(&canvas, 175, 121, "T THEME", 1, theme->muted, 7);
        return true;
    }

    uint16_t status_color = view->error ? theme->error :
        view->succeeded ? theme->success : theme->accent;
    rectangle(&canvas, 8, 41, 5, 5, status_color);
    text(&canvas, 20, 40, view->state, 1, status_color, 29);

    if (view->succeeded) {
        command_line(&canvas, 8, 54, "1. CLOSE CIVILIZATION 7: HOME > ", "X",
                     theme->text, theme->link, 37);
        command_line(&canvas, 8, 70, "2. OPEN CIVILIZATION 7: ", "LOAD GAME",
                     theme->text, theme->link, 37);
        text(&canvas, 8, 90, "IF FROZEN: HOLD POWER 15 SEC", 1, theme->error, 37);
        text(&canvas, 8, 100, "AND REPEAT", 1, theme->error, 37);
    } else {
        char mode_line[40];
        snprintf(mode_line, sizeof(mode_line), "MODE: %s", view->mode ? view->mode : "DUALBOOT");
        text(&canvas, 8, 53, mode_line, 1, theme->accent, 37);
        char percent[5];
        unsigned progress = view->progress > 100 ? 100 : view->progress;
        snprintf(percent, sizeof(percent), "%3u%%", progress);
        text(&canvas, 208, 40, percent, 1, theme->muted, 4);
        message(&canvas, view->message, theme->text);
        rectangle(&canvas, 8, 98, 224, 6, theme->track);
        rectangle(&canvas, 8, 98, (int)(224 * progress / 100), 6, status_color);
    }
    rectangle(&canvas, 8, 114, 224, 1, theme->track);
    const char *action = view->cancellable ? "ESC CANCEL" :
        view->cancelling ? "CANCELLING..." : view->busy ? "WAIT FOR RESULT" :
        view->ready ? "ENTER INSTALL" : "CHECK SETUP";
    if (view->cancellable) {
        rectangle(&canvas, 5, 117, 67, 15, theme->accent);
        text(&canvas, 8, 121, action, 1, theme->on_accent, 22);
    } else text(&canvas, 8, 121, action, 1, theme->muted, 22);
    char theme_label[18];
    snprintf(theme_label, sizeof(theme_label), "T %s", theme->name);
    size_t theme_len = strlen(theme_label);
    text(&canvas, 232 - (int)theme_len * 6, 121, theme_label, 1, theme->muted, 17);
    return true;
}
