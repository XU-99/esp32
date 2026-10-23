#pragma once

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

typedef enum {
    REFRESH_REQUEST_AUTO = 1U << 0,
    REFRESH_REQUEST_PARTIAL = 1U << 1,
    REFRESH_REQUEST_FULL = 1U << 2,
} refresh_request_t;

void refresh_server_start(TaskHandle_t display_task);
