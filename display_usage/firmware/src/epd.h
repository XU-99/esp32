#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "esp_err.h"

esp_err_t epd_init(void);
esp_err_t epd_update_full(const uint8_t *framebuffer, bool fast);
esp_err_t epd_update_partial(const uint8_t *framebuffer, int x, int y, int width, int height);
