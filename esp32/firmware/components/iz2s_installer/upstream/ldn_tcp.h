#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
bool ldn_tcp_start(const uint8_t ip[4], const uint8_t host[4], const uint8_t mac[6]);
void ldn_tcp_input(const void *frame, size_t length);
void ldn_tcp_stop(void);
