// SPDX-License-Identifier: GPL-2.0-or-later
#include "iz2s_ui.h"
#include "iz2s_view.h"
#include "iz2s_ui_input.h"
#include "iz2s_board.h"
#include "iz2s_installer.h"
#include <string.h>
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "iz2s-ui";
static TaskHandle_t ui_task_handle;

static const char *state_name(iz2s_install_state_t state)
{
    switch (state) {
        case IZ2S_INSTALL_IDLE: return "READY";
        case IZ2S_INSTALL_PREFLIGHT: return "CHECKING PACKAGE";
        case IZ2S_INSTALL_SCANNING: return "FINDING LOBBY";
        case IZ2S_INSTALL_CONNECTING: return "CONNECTING";
        case IZ2S_INSTALL_SENDING: return "SENDING FILES";
        case IZ2S_INSTALL_INSTALLING: return "WRITING SAVE";
        case IZ2S_INSTALL_SUCCEEDED: return "SAVE VERIFIED";
        case IZ2S_INSTALL_CANCELLING: return "CANCELLING";
        case IZ2S_INSTALL_CANCELLED: return "CANCELLED";
        case IZ2S_INSTALL_UNKNOWN: return "RESULT UNKNOWN";
        case IZ2S_INSTALL_FAILED: return "INSTALL FAILED";
        default: return "STARTING";
    }
}

static void ui_task(void *argument)
{
    (void)argument;
    esp_err_t err = iz2s_board_init();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Display initialization failed: %s", esp_err_to_name(err));
        ui_task_handle = NULL;
        vTaskDelete(NULL);
        return;
    }
    uint16_t *pixels = heap_caps_malloc(IZ2S_UI_WIDTH * IZ2S_DISPLAY_STRIP_ROWS * sizeof(*pixels),
                                        MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
    if (!pixels) {
        ESP_LOGE(TAG, "Cannot allocate display strip");
        ui_task_handle = NULL;
        vTaskDelete(NULL);
        return;
    }
    iz2s_ui_input_t input = {.mode = IZ2S_UI_MODE_DUAL, .menu = true};
    size_t drawn_theme = (size_t)-1;
    iz2s_ui_mode_t drawn_mode = IZ2S_UI_MODE_DUAL;
    bool drawn_menu = false, has_drawn = false, drawn_keyboard_ready = false;
    bool request_rejected = false, drawn_rejection = false;
    iz2s_install_snapshot_t previous = {0};
    for (;;) {
        iz2s_install_snapshot_t snapshot = {0};
        iz2s_installer_snapshot(&snapshot);
        iz2s_key_t key = iz2s_board_poll_key();
        if (key != IZ2S_KEY_NONE && key != IZ2S_KEY_THEME) request_rejected = false;
        bool keyboard_ready = iz2s_board_keyboard_ready();
        /* A start from USB/G0 also leaves the one-screen menu. */
        if (snapshot.attempt != previous.attempt) {
            input.menu = false;
            request_rejected = false;
        }
        iz2s_ui_action_t action = iz2s_ui_input(&input, key, snapshot.busy,
            snapshot.keys_ready && keyboard_ready);
        if (action == IZ2S_UI_START && !iz2s_installer_request_install(IZ2S_MODE_FROM_SD)) {
            /* A rejected request must never look like a started installation. */
            iz2s_installer_snapshot(&snapshot);
            request_rejected = !snapshot.busy;
        }
        else if (action == IZ2S_UI_CANCEL) {
            /* Return to the one first screen only when cancellation was
             * accepted; a denied late ESC keeps the truthful wait screen. */
            if (iz2s_installer_request_cancel()) input.menu = true;
        }
        if (action != IZ2S_UI_NONE) iz2s_installer_snapshot(&snapshot);
        iz2s_view_t view = {
            .state = state_name(snapshot.state), .message = snapshot.message,
            .progress = snapshot.progress, .busy = snapshot.busy,
            .mode = iz2s_installer_mode_name(snapshot.mode),
            .selected_mode = input.mode, .menu = input.menu && !snapshot.busy,
            .cancellable = snapshot.cancellable, .cancelling = snapshot.cancel_pending,
            .error = (snapshot.state == IZ2S_INSTALL_FAILED || snapshot.state == IZ2S_INSTALL_UNKNOWN) || !keyboard_ready,
            .succeeded = snapshot.state == IZ2S_INSTALL_SUCCEEDED,
            .ready = snapshot.keys_ready && keyboard_ready,
            .theme = iz2s_theme_at(input.theme_index),
        };
        if (!keyboard_ready) {
            view.menu = false;
            view.state = "KEYBOARD UNAVAILABLE";
            view.message = "Cardputer ADV keyboard not found.\nCheck device and restart.";
        } else if (!snapshot.keys_ready && snapshot.state == IZ2S_INSTALL_IDLE) {
            view.menu = false;
            view.state = "SETUP REQUIRED";
        } else if (request_rejected) {
            view.menu = false;
            view.state = "INSTALL NOT STARTED";
            view.message = "Check setup and try again.";
            view.error = true;
            view.succeeded = false;
        }
        /* Compare values, not struct padding. A keyboard disconnect must also
         * repaint even when the installer snapshot has not changed. */
        if (!has_drawn || input.mode != drawn_mode || snapshot.mode != previous.mode ||
            snapshot.cancellable != previous.cancellable || snapshot.cancel_pending != previous.cancel_pending ||
            input.theme_index != drawn_theme || input.menu != drawn_menu ||
            request_rejected != drawn_rejection ||
            keyboard_ready != drawn_keyboard_ready || snapshot.state != previous.state ||
            snapshot.progress != previous.progress || snapshot.busy != previous.busy ||
            snapshot.keys_ready != previous.keys_ready ||
            strncmp(snapshot.message, previous.message, sizeof(snapshot.message))) {
            for (int y = 0; y < IZ2S_UI_HEIGHT; y += IZ2S_DISPLAY_STRIP_ROWS) {
                int rows = IZ2S_UI_HEIGHT - y;
                if (rows > IZ2S_DISPLAY_STRIP_ROWS) rows = IZ2S_DISPLAY_STRIP_ROWS;
                iz2s_view_render(&view, y, rows, pixels, IZ2S_UI_WIDTH * IZ2S_DISPLAY_STRIP_ROWS);
                err = iz2s_board_write_strip(y, rows, pixels);
                if (err != ESP_OK) {
                    ESP_LOGE(TAG, "Display transfer failed: %s", esp_err_to_name(err));
                    /* Keep the buffer allocated: a timed out DMA may own it. */
                    ui_task_handle = NULL;
                    vTaskDelete(NULL);
                    return;
                }
            }
            previous = snapshot;
            drawn_mode = input.mode;
            drawn_theme = input.theme_index;
            drawn_menu = input.menu;
            drawn_rejection = request_rejected;
            drawn_keyboard_ready = keyboard_ready;
            has_drawn = true;
        }
        vTaskDelay(pdMS_TO_TICKS(40));
    }
}

void iz2s_ui_start(void)
{
    if (ui_task_handle) return;
    if (xTaskCreate(ui_task, "iz2s-ui", 4096, NULL, 2, &ui_task_handle) != pdPASS)
        ESP_LOGE(TAG, "Cannot start display task");
}
