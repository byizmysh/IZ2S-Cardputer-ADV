#pragma once
#include "FreeRTOS.h"
typedef struct test_queue *QueueHandle_t;
#define pdTRUE 1
QueueHandle_t xQueueCreate(unsigned count, unsigned size);
int xQueueReset(QueueHandle_t q);
int xQueueSend(QueueHandle_t q, const void *value, TickType_t wait);
int xQueueReceive(QueueHandle_t q, void *value, TickType_t wait);
