#pragma once

#include <stdint.h>

#include "usage_client.h"

#define UI_WIDTH 400
#define UI_HEIGHT 300
#define UI_BUFFER_SIZE (UI_WIDTH * UI_HEIGHT / 8)

void ui_render(uint8_t *buffer, const usage_snapshot_t *snapshot, bool online);
void ui_render_calibration(uint8_t *buffer);
