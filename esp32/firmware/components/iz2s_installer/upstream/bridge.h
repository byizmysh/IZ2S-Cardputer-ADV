#pragma once
#include <stdint.h>
#include <stddef.h>
void bridge_start(void);
void bridge_udp_rx(const uint8_t *data, size_t len, const uint8_t src_ip[4]);
void bridge_reset(void);
