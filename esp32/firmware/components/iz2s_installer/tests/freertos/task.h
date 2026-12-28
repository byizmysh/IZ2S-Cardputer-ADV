#pragma once
#include "FreeRTOS.h"
void vTaskDelay(TickType_t ticks);
int xTaskCreate(void (*entry)(void *), const char *name, unsigned stack, void *arg, unsigned priority, void *handle);
