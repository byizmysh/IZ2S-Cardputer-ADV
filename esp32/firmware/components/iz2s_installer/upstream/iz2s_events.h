#pragma once
#include "iz2s_installer.h"
/* Progress never releases busy. Only the owner calls finish after cleanup. */
void iz2s_installer_publish(iz2s_install_state_t state, uint8_t progress, const char *message);
void iz2s_installer_set_ready(bool keys_ready);
bool iz2s_installer_take_request(void);
bool iz2s_installer_cancel_requested(void);
/* Same lock as request_cancel: no installation bytes may be sent before this. */
bool iz2s_installer_begin_transfer(void);
bool iz2s_installer_wait(uint32_t milliseconds);
void iz2s_installer_finish(bool installed);
/* Gate all receive callbacks; close then wait before resetting any buffers. */
void iz2s_installer_rx_open(void);
bool iz2s_installer_rx_enter(void);
void iz2s_installer_rx_leave(void);
void iz2s_installer_rx_close(void);
void iz2s_transport_run(void *argument);
