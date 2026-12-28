#pragma once
#include <pthread.h>
#include <stdint.h>
#include <stddef.h>
typedef pthread_mutex_t portMUX_TYPE;
typedef uint32_t TickType_t;
#define portMUX_INITIALIZER_UNLOCKED PTHREAD_MUTEX_INITIALIZER
#define portENTER_CRITICAL(p) pthread_mutex_lock(p)
#define portEXIT_CRITICAL(p) pthread_mutex_unlock(p)
#define pdMS_TO_TICKS(v) (v)
#define pdPASS 1
