#ifndef INSTALLER_H
#define INSTALLER_H
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
void installer_udp_reset(void);
bool installer_validate(void);
void installer_run(void);
bool installer_udp_run(void);
void installer_set_stages(const char *value);
void installer_loaderjs_run(void);
void installer_udp_rx(const uint8_t *data, size_t len);
bool installer_tcp_run(void);
void installer_tcp_reset(void);
#endif
