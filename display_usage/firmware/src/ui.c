#include "ui.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "sdkconfig.h"

typedef struct {
    char character;
    uint8_t columns[5];
} glyph_t;

static const glyph_t FONT[] = {
    {' ',{0,0,0,0,0}}, {'!',{0,0,0x5f,0,0}}, {'%',{0x23,0x13,0x08,0x64,0x62}},
    {'-',{0x08,0x08,0x08,0x08,0x08}}, {'.',{0,0x60,0x60,0,0}}, {'/',{0x20,0x10,0x08,0x04,0x02}},
    {':',{0,0x36,0x36,0,0}}, {'0',{0x3e,0x51,0x49,0x45,0x3e}}, {'1',{0,0x42,0x7f,0x40,0}},
    {'2',{0x42,0x61,0x51,0x49,0x46}}, {'3',{0x21,0x41,0x45,0x4b,0x31}}, {'4',{0x18,0x14,0x12,0x7f,0x10}},
    {'5',{0x27,0x45,0x45,0x45,0x39}}, {'6',{0x3c,0x4a,0x49,0x49,0x30}}, {'7',{0x01,0x71,0x09,0x05,0x03}},
    {'8',{0x36,0x49,0x49,0x49,0x36}}, {'9',{0x06,0x49,0x49,0x29,0x1e}},
    {'A',{0x7e,0x11,0x11,0x11,0x7e}}, {'B',{0x7f,0x49,0x49,0x49,0x36}}, {'C',{0x3e,0x41,0x41,0x41,0x22}},
    {'D',{0x7f,0x41,0x41,0x22,0x1c}}, {'E',{0x7f,0x49,0x49,0x49,0x41}}, {'F',{0x7f,0x09,0x09,0x09,0x01}},
    {'G',{0x3e,0x41,0x49,0x49,0x7a}}, {'H',{0x7f,0x08,0x08,0x08,0x7f}}, {'I',{0,0x41,0x7f,0x41,0}},
    {'J',{0x20,0x40,0x41,0x3f,0x01}}, {'K',{0x7f,0x08,0x14,0x22,0x41}}, {'L',{0x7f,0x40,0x40,0x40,0x40}},
    {'M',{0x7f,0x02,0x0c,0x02,0x7f}}, {'N',{0x7f,0x04,0x08,0x10,0x7f}}, {'O',{0x3e,0x41,0x41,0x41,0x3e}},
    {'P',{0x7f,0x09,0x09,0x09,0x06}}, {'Q',{0x3e,0x41,0x51,0x21,0x5e}}, {'R',{0x7f,0x09,0x19,0x29,0x46}},
    {'S',{0x46,0x49,0x49,0x49,0x31}}, {'T',{0x01,0x01,0x7f,0x01,0x01}}, {'U',{0x3f,0x40,0x40,0x40,0x3f}},
    {'V',{0x1f,0x20,0x40,0x20,0x1f}}, {'W',{0x3f,0x40,0x38,0x40,0x3f}}, {'X',{0x63,0x14,0x08,0x14,0x63}},
    {'Y',{0x07,0x08,0x70,0x08,0x07}}, {'Z',{0x61,0x51,0x49,0x45,0x43}},
    {'a',{0x20,0x54,0x54,0x54,0x78}}, {'c',{0x38,0x44,0x44,0x44,0x20}},
    {'e',{0x38,0x54,0x54,0x54,0x18}}, {'h',{0x7f,0x08,0x04,0x04,0x78}},
    {'i',{0,0x44,0x7d,0x40,0}}, {'n',{0x7c,0x08,0x04,0x04,0x78}},
    {'s',{0x48,0x54,0x54,0x54,0x20}},
    {'u',{0x3c,0x40,0x40,0x20,0x7c}},
};

static void pixel(uint8_t *buffer, int x, int y, bool black)
{
    if (x < 0 || x >= UI_WIDTH || y < 0 || y >= UI_HEIGHT) return;
    uint8_t mask = 0x80 >> (x & 7);
    uint8_t *value = &buffer[y * (UI_WIDTH / 8) + x / 8];
    if (black) *value &= ~mask; else *value |= mask;
}

static void rect(uint8_t *buffer, int x, int y, int width, int height, bool fill)
{
    for (int row = 0; row < height; ++row) {
        for (int column = 0; column < width; ++column) {
            if (fill || row == 0 || row == height - 1 || column == 0 || column == width - 1) {
                pixel(buffer, x + column, y + row, true);
            }
        }
    }
}

static const uint8_t *glyph(char character)
{
    for (size_t i = 0; i < sizeof(FONT) / sizeof(FONT[0]); ++i) {
        if (FONT[i].character == character) return FONT[i].columns;
    }
    return FONT[0].columns;
}

static const uint8_t DEGREE_GLYPH[5] = {0x06, 0x09, 0x09, 0x06, 0};
static const uint8_t HEART_GLYPH[7] = {0x0e, 0x1f, 0x3f, 0x7e, 0x3f, 0x1f, 0x0e};

static void text(uint8_t *buffer, int x, int y, const char *value, int scale)
{
    while (*value) {
        const uint8_t *columns;
        int column_count = 5;
        int advance = 6;
        if ((uint8_t)value[0] == 0xc2 && (uint8_t)value[1] == 0xb0) {
            columns = DEGREE_GLYPH;
            value += 2;
        } else if ((uint8_t)value[0] == 0xe2 && (uint8_t)value[1] == 0x99 &&
                   (uint8_t)value[2] == 0xa5) {
            columns = HEART_GLYPH;
            column_count = 7;
            advance = 8;
            value += 3;
        } else {
            columns = glyph(*value++);
        }
        for (int column = 0; column < column_count; ++column) {
            for (int row = 0; row < 7; ++row) {
                if (columns[column] & (1 << row)) {
                    for (int sx = 0; sx < scale; ++sx)
                        for (int sy = 0; sy < scale; ++sy)
                            pixel(buffer, x + column * scale + sx, y + row * scale + sy, true);
                }
            }
        }
        x += advance * scale;
    }
}

static int text_width(const char *value, int scale)
{
    int width = 0;
    while (*value) {
        if ((uint8_t)value[0] == 0xc2 && (uint8_t)value[1] == 0xb0) {
            value += 2;
            width += 6 * scale;
        }
        else if ((uint8_t)value[0] == 0xe2 && (uint8_t)value[1] == 0x99 &&
                 (uint8_t)value[2] == 0xa5) {
            value += 3;
            width += 8 * scale;
        } else {
            ++value;
            width += 6 * scale;
        }
    }
    return width;
}

static void progress(uint8_t *buffer, int x, int y, int width, float percent)
{
    rect(buffer, x, y, width, 18, false);
    if (percent < 0) percent = 0;
    if (percent > 100) percent = 100;
    int filled_width = (int)((width - 4) * percent / 100.0f + 0.5f);
    if (filled_width > 0) rect(buffer, x + 2, y + 2, filled_width, 14, true);
}

static void reset_text(char *output, size_t output_size, int64_t resets_at)
{
    if (resets_at <= 0) {
        output[0] = '\0';
        return;
    }
    time_t value = (time_t)resets_at;
    struct tm local = {0};
    localtime_r(&value, &local);
    strftime(output, output_size, "RESET %m/%d", &local);
}

static void card(uint8_t *buffer, int y, const char *name, const usage_window_t *primary,
                 const usage_window_t *secondary, bool show_primary_detail)
{
    rect(buffer, 12, y, 376, 92, false);
    rect(buffer, 12, y, 6, 92, true);
    text(buffer, 29, y + 5, name, 3);
    char value[24];
    if (primary->available) snprintf(value, sizeof(value), "%.0F%% LEFT", primary->remaining_percent);
    else snprintf(value, sizeof(value), "N/A");
    text(buffer, 376 - text_width(value, 2), y + 9, value, 2);
    progress(buffer, 29, y + 36, 347, primary->available ? primary->remaining_percent : 0);

    char detail[48];
    if (primary->available) {
        snprintf(detail, sizeof(detail), "%s %.0F%%", primary->label[0] ? primary->label : "PRIMARY", primary->remaining_percent);
    } else {
        snprintf(detail, sizeof(detail), "NO DATA");
    }
    if (show_primary_detail) text(buffer, 29, y + 63, detail, 2);
    if (secondary && secondary->available) {
        snprintf(detail, sizeof(detail), "%s %.0F%%", secondary->label[0] ? secondary->label : "SECONDARY", secondary->remaining_percent);
        int detail_x = show_primary_detail ? 376 - text_width(detail, 2) : 29;
        text(buffer, detail_x, y + 63, detail, 2);
        if (!show_primary_detail) {
            reset_text(detail, sizeof(detail), secondary->resets_at);
            if (detail[0]) text(buffer, 376 - text_width(detail, 1), y + 66, detail, 1);
        }
    } else {
        reset_text(detail, sizeof(detail), primary->resets_at);
        if (detail[0]) text(buffer, 376 - text_width(detail, 1), y + 66, detail, 1);
    }
}

void ui_render(uint8_t *buffer, const usage_snapshot_t *snapshot, bool online)
{
    memset(buffer, 0xff, UI_BUFFER_SIZE);
    setenv("TZ", CONFIG_USAGE_TIMEZONE, 1);
    tzset();
    time_t now = time(NULL);
    struct tm local = {0};
    localtime_r(&now, &local);
    char clock[8] = "--:--";
    char date[16] = "----/--/--";
    if (now > 1700000000) {
        strftime(clock, sizeof(clock), "%H:%M", &local);
        strftime(date, sizeof(date), "%Y/%m/%d", &local);
    }
    text(buffer, 14, 9, clock, 4);
    text(buffer, 151, 8, "CODING BALANCE", 2);
    text(buffer, 151, 28, date, 2);
    text(buffer, 337, 30, online ? "ONLINE" : "OFFLINE", 1);
    card(buffer, 57, "CODEX", &snapshot->codex_primary, &snapshot->codex_secondary, false);
    card(buffer, 157, "CURSOR", &snapshot->cursor, &snapshot->cursor_secondary, false);
    text(buffer, (UI_WIDTH - text_width(CONFIG_USAGE_FOOTER_TEXT, 3)) / 2, 274,
         CONFIG_USAGE_FOOTER_TEXT, 3);
}

void ui_render_calibration(uint8_t *buffer)
{
    memset(buffer, 0xff, UI_BUFFER_SIZE);
    const int verticals[] = {8, 17, 49, 50, 97, 151, 199, 200, 257, 319, 383, 391};
    for (size_t i = 0; i < sizeof(verticals) / sizeof(verticals[0]); ++i) {
        rect(buffer, verticals[i], 0, 1, UI_HEIGHT, true);
    }
}
