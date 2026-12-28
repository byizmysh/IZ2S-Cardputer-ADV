#pragma once
#include <stdbool.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
/* Original PC 0.7.0 has one unified DualBoot save. The startup mode is
 * selected on Switch, not passed to the installer. */
typedef enum { IZ2S_MODE_FROM_SD } iz2s_install_mode_t;
typedef enum {
    IZ2S_INSTALL_IDLE, IZ2S_INSTALL_PREFLIGHT, IZ2S_INSTALL_SCANNING,
    IZ2S_INSTALL_CONNECTING, IZ2S_INSTALL_SENDING, IZ2S_INSTALL_INSTALLING,
    IZ2S_INSTALL_SUCCEEDED, IZ2S_INSTALL_FAILED, IZ2S_INSTALL_CANCELLING,
    IZ2S_INSTALL_CANCELLED, IZ2S_INSTALL_UNKNOWN
} iz2s_install_state_t;
typedef struct {
    iz2s_install_state_t state;
    iz2s_install_mode_t mode;
    uint32_t attempt;
    uint8_t progress;
    bool busy;
    bool keys_ready;
    bool cancellable;
    bool cancel_pending;
    char message[96];
} iz2s_install_snapshot_t;
void iz2s_installer_start(void);
void iz2s_installer_snapshot(iz2s_install_snapshot_t *out);
const char *iz2s_installer_mode_name(iz2s_install_mode_t mode);
/* A request reserves busy immediately, before the worker takes it. */
bool iz2s_installer_request_install(iz2s_install_mode_t mode);
bool iz2s_installer_request_cancel(void);
/* BOOT gesture is tied to the state observed on key-down, never queued. */
void iz2s_installer_button(uint32_t attempt, bool was_busy);
#ifdef __cplusplus
}
#endif
