#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include <zlib.h>

#include "ui.h"

static void write_u32(FILE *file, uint32_t value)
{
    fputc((value >> 24) & 0xff, file);
    fputc((value >> 16) & 0xff, file);
    fputc((value >> 8) & 0xff, file);
    fputc(value & 0xff, file);
}

static void write_chunk(FILE *file, const char type[4], const uint8_t *data, uint32_t length)
{
    write_u32(file, length);
    fwrite(type, 1, 4, file);
    if (length) fwrite(data, 1, length, file);
    uLong crc = crc32(0, (const Bytef *)type, 4);
    if (length) crc = crc32(crc, data, length);
    write_u32(file, (uint32_t)crc);
}

static int write_png(const char *path, const uint8_t *framebuffer)
{
    size_t row_size = UI_WIDTH + 1;
    size_t raw_size = row_size * UI_HEIGHT;
    uint8_t *raw = malloc(raw_size);
    if (!raw) return 1;
    for (int y = 0; y < UI_HEIGHT; ++y) {
        raw[y * row_size] = 0;
        for (int x = 0; x < UI_WIDTH; ++x) {
            uint8_t source = framebuffer[y * (UI_WIDTH / 8) + x / 8];
            raw[y * row_size + x + 1] = source & (0x80 >> (x & 7)) ? 0xff : 0x00;
        }
    }

    uLongf compressed_size = compressBound(raw_size);
    uint8_t *compressed = malloc(compressed_size);
    if (!compressed || compress2(compressed, &compressed_size, raw, raw_size, Z_BEST_COMPRESSION) != Z_OK) {
        free(compressed);
        free(raw);
        return 1;
    }

    FILE *file = fopen(path, "wb");
    if (!file) {
        free(compressed);
        free(raw);
        return 1;
    }
    static const uint8_t signature[8] = {0x89, 'P', 'N', 'G', 0x0d, 0x0a, 0x1a, 0x0a};
    fwrite(signature, 1, sizeof(signature), file);
    uint8_t ihdr[13] = {
        0, 0, (UI_WIDTH >> 8) & 0xff, UI_WIDTH & 0xff,
        0, 0, (UI_HEIGHT >> 8) & 0xff, UI_HEIGHT & 0xff,
        8, 0, 0, 0, 0,
    };
    write_chunk(file, "IHDR", ihdr, sizeof(ihdr));
    write_chunk(file, "IDAT", compressed, (uint32_t)compressed_size);
    write_chunk(file, "IEND", NULL, 0);
    fclose(file);
    free(compressed);
    free(raw);
    return 0;
}

int main(int argc, char **argv)
{
    if (argc != 2) {
        fprintf(stderr, "Usage: %s OUTPUT.png\n", argv[0]);
        return 2;
    }
    usage_snapshot_t snapshot = {
        .codex_primary = {
            .available = true,
            .remaining_percent = 78,
            .resets_at = time(NULL) + 5 * 86400,
            .label = "CODEX",
        },
        .codex_secondary = {
            .available = true,
            .remaining_percent = 100,
            .resets_at = time(NULL) + 7 * 86400,
            .label = "CODEX SPARK",
        },
        .cursor = {
            .available = true,
            .remaining_percent = 83,
            .resets_at = time(NULL) + 26 * 86400,
            .label = "CURSOR MODELS",
        },
        .cursor_secondary = {
            .available = true,
            .remaining_percent = 100,
            .resets_at = time(NULL) + 26 * 86400,
            .label = "OTHER MODELS",
        },
        .weather_available = true,
        .weather_temperature_c = 31,
        .weather_humidity_percent = 72,
        .weather_code = 61,
        .weather_location = "SHANGHAI",
    };
    uint8_t framebuffer[UI_BUFFER_SIZE];
    ui_render(framebuffer, &snapshot, true);
    return write_png(argv[1], framebuffer);
}
