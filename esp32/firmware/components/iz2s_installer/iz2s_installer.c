#include <stdio.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "iz2s_installer.h"
#include "iz2s_events.h"

static portMUX_TYPE s_lock = portMUX_INITIALIZER_UNLOCKED;
static iz2s_install_snapshot_t s_snapshot = {
    .state = IZ2S_INSTALL_IDLE, .message = "Starting installer..."
};
static bool s_ready, s_pending, s_started, s_transfer, s_rx_open, s_cancel_denied;
static unsigned s_receivers;

const char *iz2s_installer_mode_name(iz2s_install_mode_t mode) {
    (void)mode;
    return "DualBoot";
}
void iz2s_installer_snapshot(iz2s_install_snapshot_t *out) {
    if (!out) return;
    portENTER_CRITICAL(&s_lock);
    *out = s_snapshot;
    portEXIT_CRITICAL(&s_lock);
}
void iz2s_installer_publish(iz2s_install_state_t state, uint8_t progress, const char *message) {
    portENTER_CRITICAL(&s_lock);
    if (!s_snapshot.cancel_pending) {
        s_snapshot.state = state;
        s_snapshot.progress = progress > 100 ? 100 : progress;
        if (!s_cancel_denied || state == IZ2S_INSTALL_FAILED || state == IZ2S_INSTALL_UNKNOWN)
            snprintf(s_snapshot.message, sizeof(s_snapshot.message), "%s", message ? message : "");
    }
    portEXIT_CRITICAL(&s_lock);
}
void iz2s_installer_set_ready(bool keys_ready) {
    portENTER_CRITICAL(&s_lock);
    s_snapshot.keys_ready = keys_ready;
    s_ready = true;
    portEXIT_CRITICAL(&s_lock);
}
static bool request_install(iz2s_install_mode_t mode) {
    if (!s_ready || !s_snapshot.keys_ready || s_snapshot.busy || s_pending ||
        mode != IZ2S_MODE_FROM_SD) return false;
    s_pending = true;
    s_transfer = false;
    s_cancel_denied = false;
    s_snapshot.busy = true;
    s_snapshot.cancellable = true;
    s_snapshot.cancel_pending = false;
    s_snapshot.mode = mode;
    ++s_snapshot.attempt;
    s_snapshot.state = IZ2S_INSTALL_PREFLIGHT;
    s_snapshot.progress = 0;
    strcpy(s_snapshot.message, "Checking installation package...");
    return true;
}
static bool request_cancel(void) {
    if (!s_snapshot.busy) return false;
    if (s_snapshot.cancel_pending) return true;
    if (!s_snapshot.cancellable) {
        s_cancel_denied = true;
        strcpy(s_snapshot.message, "Cancel unavailable: save may be writing.\nWaiting for verified result.");
        return false;
    }
    s_snapshot.cancel_pending = true;
    s_snapshot.cancellable = false;
    s_snapshot.state = IZ2S_INSTALL_CANCELLING;
    strcpy(s_snapshot.message, "Cancelling. Closing wireless session...");
    return true;
}
bool iz2s_installer_request_install(iz2s_install_mode_t mode) {
    portENTER_CRITICAL(&s_lock);
    bool accepted = request_install(mode);
    portEXIT_CRITICAL(&s_lock);
    return accepted;
}
bool iz2s_installer_request_cancel(void) {
    portENTER_CRITICAL(&s_lock);
    bool accepted = request_cancel();
    portEXIT_CRITICAL(&s_lock);
    return accepted;
}
void iz2s_installer_button(uint32_t attempt, bool was_busy) {
    portENTER_CRITICAL(&s_lock);
    if (attempt == s_snapshot.attempt) {
        if (was_busy) request_cancel();
        else if (!s_snapshot.busy) request_install(IZ2S_MODE_FROM_SD);
    }
    portEXIT_CRITICAL(&s_lock);
}
bool iz2s_installer_take_request(void) {
    portENTER_CRITICAL(&s_lock);
    bool pending = s_pending;
    s_pending = false;
    portEXIT_CRITICAL(&s_lock);
    return pending;
}
bool iz2s_installer_cancel_requested(void) {
    portENTER_CRITICAL(&s_lock);
    bool cancelled = s_snapshot.cancel_pending;
    portEXIT_CRITICAL(&s_lock);
    return cancelled;
}
bool iz2s_installer_begin_transfer(void) {
    portENTER_CRITICAL(&s_lock);
    bool allowed = s_snapshot.busy && !s_snapshot.cancel_pending;
    if (allowed) { s_snapshot.cancellable = false; s_transfer = true; }
    portEXIT_CRITICAL(&s_lock);
    return allowed;
}
bool iz2s_installer_wait(uint32_t milliseconds) {
    while (milliseconds) {
        if (iz2s_installer_cancel_requested()) return false;
        uint32_t step = milliseconds > 20 ? 20 : milliseconds;
        TickType_t ticks = pdMS_TO_TICKS(step);
        vTaskDelay(ticks ? ticks : 1);
        milliseconds -= step;
    }
    return !iz2s_installer_cancel_requested();
}
void iz2s_installer_rx_open(void) {
    portENTER_CRITICAL(&s_lock);
    s_rx_open = true;
    portEXIT_CRITICAL(&s_lock);
}
bool iz2s_installer_rx_enter(void) {
    portENTER_CRITICAL(&s_lock);
    bool allowed = s_rx_open && s_snapshot.busy && !s_snapshot.cancel_pending;
    if (allowed) ++s_receivers;
    portEXIT_CRITICAL(&s_lock);
    return allowed;
}
void iz2s_installer_rx_leave(void) {
    portENTER_CRITICAL(&s_lock);
    --s_receivers;
    portEXIT_CRITICAL(&s_lock);
}
void iz2s_installer_rx_close(void) {
    portENTER_CRITICAL(&s_lock);
    s_rx_open = false;
    portEXIT_CRITICAL(&s_lock);
    for (;;) {
        portENTER_CRITICAL(&s_lock);
        unsigned active = s_receivers;
        portEXIT_CRITICAL(&s_lock);
        if (!active) break;
        vTaskDelay(1);
    }
}
void iz2s_installer_finish(bool installed) {
    portENTER_CRITICAL(&s_lock);
    if (s_snapshot.cancel_pending) {
        s_snapshot.state = IZ2S_INSTALL_CANCELLED;
        strcpy(s_snapshot.message, "Cancelled before save transfer.\nEnter to try again.");
    } else if (installed) {
        s_snapshot.state = IZ2S_INSTALL_SUCCEEDED;
        s_snapshot.progress = 100;
        strcpy(s_snapshot.message, "Save verified. Startup mode is selected on Switch.\nRestart console, then Load Game.");
    } else if (s_snapshot.state != IZ2S_INSTALL_FAILED && s_snapshot.state != IZ2S_INSTALL_UNKNOWN) {
        s_snapshot.state = s_transfer ? IZ2S_INSTALL_UNKNOWN : IZ2S_INSTALL_FAILED;
        strcpy(s_snapshot.message, s_transfer ? "Save result unknown. Check console." : "Installation failed. Enter to retry.");
    }
    s_snapshot.busy = false;
    s_snapshot.cancellable = false;
    s_snapshot.cancel_pending = false;
    /* Do not drain starts here: no new request is accepted until this unlock. */
    portEXIT_CRITICAL(&s_lock);
}
void iz2s_installer_start(void) {
    if (s_started) return;
    s_started = true;
    if (xTaskCreate(iz2s_transport_run, "iz2s-install", 12288, NULL, 3, NULL) != pdPASS)
        iz2s_installer_publish(IZ2S_INSTALL_FAILED, 0, "Cannot start installer task");
}
