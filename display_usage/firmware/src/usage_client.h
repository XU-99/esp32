#pragma once

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    bool available;
    float remaining_percent;
    int64_t resets_at;
    int window_minutes;
    char label[24];
} usage_window_t;

typedef struct {
    usage_window_t codex_primary;
    usage_window_t codex_secondary;
    usage_window_t cursor;
    usage_window_t cursor_secondary;
    bool weather_available;
    float weather_temperature_c;
    int weather_humidity_percent;
    int weather_code;
    char weather_location[16];
    bool stale;
    int64_t generated_at;
} usage_snapshot_t;

void usage_network_init(void);
bool usage_fetch(usage_snapshot_t *snapshot);
