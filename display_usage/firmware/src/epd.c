#include "epd.h"

#include <string.h>

#include "driver/gpio.h"
#include "driver/spi_master.h"
#include "esp_log.h"
#include "esp_check.h"
#include "esp_rom_sys.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sdkconfig.h"
#include "ui.h"

static const char *TAG = "epd";
static uint8_t base_framebuffer[UI_BUFFER_SIZE];
static bool base_frame_valid;
#if !CONFIG_USAGE_EPD_SOFTWARE_SPI
static spi_device_handle_t spi;
#else
static portMUX_TYPE software_spi_lock = portMUX_INITIALIZER_UNLOCKED;
#endif

static const uint8_t PARTIAL_LUT[70] = {
    0x40,0,0,0,0,0,0, 0x80,0,0,0,0,0,0,
    0x40,0,0,0,0,0,0, 0x80,0,0,0,0,0,0,
    0,0,0,0,0,0,0,
    0x2f,0,0,0,0, 0,0,0,0,0, 0,0,0,0,0,
    0,0,0,0,0, 0,0,0,0,0, 0,0,0,0,0, 0,0,0,0,0,
};

static esp_err_t transfer(bool data, const uint8_t *bytes, size_t length)
{
#if CONFIG_USAGE_EPD_PROFILE_MOCK
    return ESP_OK;
#else
    gpio_set_level(CONFIG_USAGE_EPD_PIN_DC, data);
    esp_rom_delay_us(2);
#if CONFIG_USAGE_EPD_SOFTWARE_SPI
    for (size_t byte_index = 0; byte_index < length; ++byte_index) {
        portENTER_CRITICAL(&software_spi_lock);
        gpio_set_level(CONFIG_USAGE_EPD_PIN_CS, 0);
        esp_rom_delay_us(2);
        for (int bit = 7; bit >= 0; --bit) {
            gpio_set_level(CONFIG_USAGE_EPD_PIN_CLK, 0);
            gpio_set_level(CONFIG_USAGE_EPD_PIN_DIN, (bytes[byte_index] >> bit) & 1);
            esp_rom_delay_us(CONFIG_USAGE_EPD_SOFTWARE_SPI_DELAY_US);
            gpio_set_level(CONFIG_USAGE_EPD_PIN_CLK, 1);
            esp_rom_delay_us(CONFIG_USAGE_EPD_SOFTWARE_SPI_DELAY_US);
        }
        gpio_set_level(CONFIG_USAGE_EPD_PIN_CLK, 0);
        esp_rom_delay_us(2);
        gpio_set_level(CONFIG_USAGE_EPD_PIN_CS, 1);
        portEXIT_CRITICAL(&software_spi_lock);
        esp_rom_delay_us(2);
    }
    esp_err_t result = ESP_OK;
#else
    gpio_set_level(CONFIG_USAGE_EPD_PIN_CS, 0);
    esp_rom_delay_us(2);
    spi_transaction_t transaction = {.length = length * 8, .tx_buffer = bytes};
    esp_err_t result = spi_device_polling_transmit(spi, &transaction);
    esp_rom_delay_us(2);
    gpio_set_level(CONFIG_USAGE_EPD_PIN_CS, 1);
    esp_rom_delay_us(2);
#endif
    return result;
#endif
}

static esp_err_t command(uint8_t value)
{
    return transfer(false, &value, 1);
}

static esp_err_t data_byte(uint8_t value)
{
    return transfer(true, &value, 1);
}

static esp_err_t wait_idle(const char *operation, bool expect_busy)
{
#if CONFIG_USAGE_EPD_PROFILE_MOCK
    return ESP_OK;
#else
#if CONFIG_USAGE_EPD_BUSY_ACTIVE_HIGH
    int active = 1;
#else
    int active = 0;
#endif
    int64_t started = esp_timer_get_time();
    int64_t deadline = started + 15000000;
    bool saw_busy = gpio_get_level(CONFIG_USAGE_EPD_PIN_BUSY) == active;
    while (!saw_busy && expect_busy && esp_timer_get_time() - started < 100000) {
        vTaskDelay(pdMS_TO_TICKS(2));
        saw_busy = gpio_get_level(CONFIG_USAGE_EPD_PIN_BUSY) == active;
    }
    while (gpio_get_level(CONFIG_USAGE_EPD_PIN_BUSY) == active) {
        saw_busy = true;
        if (esp_timer_get_time() > deadline) {
            ESP_LOGE(TAG, "%s: BUSY timeout", operation);
            return ESP_ERR_TIMEOUT;
        }
        vTaskDelay(pdMS_TO_TICKS(10));
    }
    int64_t elapsed_ms = (esp_timer_get_time() - started) / 1000;
    if (expect_busy && !saw_busy) {
        ESP_LOGW(TAG, "%s: BUSY never asserted; check panel power and wiring", operation);
    } else {
        ESP_LOGI(TAG, "%s: BUSY %s, %lld ms", operation, saw_busy ? "cycled" : "idle", elapsed_ms);
    }
    return ESP_OK;
#endif
}

static void reset_panel(void)
{
#if !CONFIG_USAGE_EPD_PROFILE_MOCK
    gpio_set_level(CONFIG_USAGE_EPD_PIN_RST, 0);
    vTaskDelay(pdMS_TO_TICKS(10));
    gpio_set_level(CONFIG_USAGE_EPD_PIN_RST, 1);
    vTaskDelay(pdMS_TO_TICKS(10));
#endif
}

static void diagnose_busy_pin(void)
{
#if !CONFIG_USAGE_EPD_PROFILE_MOCK
    gpio_set_pull_mode(CONFIG_USAGE_EPD_PIN_BUSY, GPIO_PULLUP_ONLY);
    vTaskDelay(pdMS_TO_TICKS(5));
    int pull_up = gpio_get_level(CONFIG_USAGE_EPD_PIN_BUSY);
    gpio_set_pull_mode(CONFIG_USAGE_EPD_PIN_BUSY, GPIO_PULLDOWN_ONLY);
    vTaskDelay(pdMS_TO_TICKS(5));
    int pull_down = gpio_get_level(CONFIG_USAGE_EPD_PIN_BUSY);
    gpio_set_pull_mode(CONFIG_USAGE_EPD_PIN_BUSY, GPIO_FLOATING);
    ESP_LOGI(TAG, "BUSY wiring test: pull-up=%d pull-down=%d", pull_up, pull_down);
    if (pull_up != pull_down) {
        ESP_LOGW(TAG, "BUSY appears floating or disconnected");
    }
#endif
}

static esp_err_t set_full_window(void)
{
    ESP_RETURN_ON_ERROR(command(0x11), TAG, "data entry");
    ESP_RETURN_ON_ERROR(data_byte(0x03), TAG, "data entry mode");
    ESP_RETURN_ON_ERROR(command(0x44), TAG, "x range");
    const uint8_t x_range[] = {0x00, 0x31};
    ESP_RETURN_ON_ERROR(transfer(true, x_range, sizeof(x_range)), TAG, "x range data");
    ESP_RETURN_ON_ERROR(command(0x45), TAG, "y range");
    const uint8_t y_range[] = {0x00, 0x00, 0x2b, 0x01};
    ESP_RETURN_ON_ERROR(transfer(true, y_range, sizeof(y_range)), TAG, "y range data");
    ESP_RETURN_ON_ERROR(command(0x4e), TAG, "x counter");
    ESP_RETURN_ON_ERROR(data_byte(0x00), TAG, "x counter data");
    ESP_RETURN_ON_ERROR(command(0x4f), TAG, "y counter");
    const uint8_t y_counter[] = {0x00, 0x00};
    return transfer(true, y_counter, sizeof(y_counter));
}

static esp_err_t initialize_mode(bool fast)
{
    reset_panel();
    ESP_RETURN_ON_ERROR(wait_idle("hardware reset", false), TAG, "busy before reset");
    ESP_RETURN_ON_ERROR(command(0x12), TAG, "software reset");
    ESP_RETURN_ON_ERROR(wait_idle("software reset", true), TAG, "software reset busy");

    ESP_RETURN_ON_ERROR(command(0x21), TAG, "display mode");
    ESP_RETURN_ON_ERROR(data_byte(0x40), TAG, "display mode data");
    ESP_RETURN_ON_ERROR(data_byte(0x00), TAG, "display mode data 2");
    ESP_RETURN_ON_ERROR(command(0x3c), TAG, "border waveform");
    ESP_RETURN_ON_ERROR(data_byte(0x05), TAG, "border data");
    if (fast) {
        ESP_RETURN_ON_ERROR(command(0x1a), TAG, "temperature");
        ESP_RETURN_ON_ERROR(data_byte(0x6e), TAG, "temperature data");
        ESP_RETURN_ON_ERROR(command(0x22), TAG, "fast load");
        ESP_RETURN_ON_ERROR(data_byte(0x91), TAG, "fast load data");
        ESP_RETURN_ON_ERROR(command(0x20), TAG, "fast activate");
        ESP_RETURN_ON_ERROR(wait_idle("fast waveform load", true), TAG, "fast load busy");
    } else {
        ESP_RETURN_ON_ERROR(command(0x18), TAG, "temperature sensor");
        ESP_RETURN_ON_ERROR(data_byte(0x80), TAG, "internal temperature sensor");
    }
    return set_full_window();
}

esp_err_t epd_init(void)
{
#if CONFIG_USAGE_EPD_PROFILE_MOCK
    ESP_LOGW(TAG, "mock profile active; no panel commands will be sent");
    return ESP_OK;
#else
#if !CONFIG_USAGE_EPD_SOFTWARE_SPI
    spi_bus_config_t bus = {
        .mosi_io_num = CONFIG_USAGE_EPD_PIN_DIN,
        .miso_io_num = -1,
        .sclk_io_num = CONFIG_USAGE_EPD_PIN_CLK,
        .quadwp_io_num = -1,
        .quadhd_io_num = -1,
        .max_transfer_sz = UI_BUFFER_SIZE,
    };
    ESP_RETURN_ON_ERROR(spi_bus_initialize(SPI2_HOST, &bus, SPI_DMA_CH_AUTO), TAG, "SPI bus");
    spi_device_interface_config_t device = {
        .clock_speed_hz = CONFIG_USAGE_EPD_SPI_CLOCK_HZ,
        .mode = 0,
        .spics_io_num = -1,
        .queue_size = 1,
    };
    ESP_RETURN_ON_ERROR(spi_bus_add_device(SPI2_HOST, &device, &spi), TAG, "SPI device");
#endif
    gpio_config_t output = {
        .pin_bit_mask = (1ULL << CONFIG_USAGE_EPD_PIN_DC) | (1ULL << CONFIG_USAGE_EPD_PIN_RST) |
                        (1ULL << CONFIG_USAGE_EPD_PIN_CS)
#if CONFIG_USAGE_EPD_SOFTWARE_SPI
                        | (1ULL << CONFIG_USAGE_EPD_PIN_CLK) | (1ULL << CONFIG_USAGE_EPD_PIN_DIN)
#endif
                        ,
        .mode = GPIO_MODE_OUTPUT,
    };
    gpio_config_t input = {
        .pin_bit_mask = 1ULL << CONFIG_USAGE_EPD_PIN_BUSY,
        .mode = GPIO_MODE_INPUT,
    };
    ESP_RETURN_ON_ERROR(gpio_config(&output), TAG, "output GPIO");
    gpio_set_level(CONFIG_USAGE_EPD_PIN_CS, 1);
#if CONFIG_USAGE_EPD_SOFTWARE_SPI
    gpio_set_level(CONFIG_USAGE_EPD_PIN_CLK, 0);
    gpio_set_level(CONFIG_USAGE_EPD_PIN_DIN, 0);
    ESP_LOGI(TAG, "software SPI active, half-period %d us", CONFIG_USAGE_EPD_SOFTWARE_SPI_DELAY_US);
#endif
    ESP_RETURN_ON_ERROR(gpio_config(&input), TAG, "busy GPIO");
    diagnose_busy_pin();
    return ESP_OK;
#endif
}

static esp_err_t activate(uint8_t control)
{
    ESP_RETURN_ON_ERROR(command(0x22), TAG, "update control");
    ESP_RETURN_ON_ERROR(data_byte(control), TAG, "update control data");
    ESP_RETURN_ON_ERROR(command(0x20), TAG, "activate update");
    return wait_idle("display update", true);
}

static esp_err_t sleep_panel(void)
{
    ESP_RETURN_ON_ERROR(command(0x10), TAG, "deep sleep");
    ESP_RETURN_ON_ERROR(data_byte(0x01), TAG, "deep sleep data");
    vTaskDelay(pdMS_TO_TICKS(100));
    return ESP_OK;
}

esp_err_t epd_update_full(const uint8_t *framebuffer, bool fast)
{
#if CONFIG_USAGE_EPD_PROFILE_MOCK
    ESP_LOGI(TAG, "mock %s refresh (%d bytes)", fast ? "fast" : "full", UI_BUFFER_SIZE);
    return ESP_OK;
#else
    ESP_RETURN_ON_ERROR(initialize_mode(fast), TAG, "mode init");
    ESP_RETURN_ON_ERROR(command(0x24), TAG, "new RAM");
    ESP_RETURN_ON_ERROR(transfer(true, framebuffer, UI_BUFFER_SIZE), TAG, "new RAM data");
    ESP_RETURN_ON_ERROR(command(0x26), TAG, "old RAM");
    ESP_RETURN_ON_ERROR(transfer(true, framebuffer, UI_BUFFER_SIZE), TAG, "old RAM data");
    ESP_RETURN_ON_ERROR(activate(0xf7), TAG, "full update");
    memcpy(base_framebuffer, framebuffer, UI_BUFFER_SIZE);
    base_frame_valid = true;
    return sleep_panel();
#endif
}

esp_err_t epd_update_partial(const uint8_t *framebuffer, int x, int y, int width, int height)
{
#if CONFIG_USAGE_EPD_PROFILE_MOCK
    ESP_LOGI(TAG, "mock partial refresh x=%d y=%d w=%d h=%d", x, y, width, height);
    return ESP_OK;
#else
    if (!base_frame_valid) return ESP_ERR_INVALID_STATE;
    int x_start = x / 8;
    int x_end = (x + width + 7) / 8;
    int source_y_end = y + height;
    if (x_start < 0 || x_end > UI_WIDTH / 8 || y < 0 || source_y_end > UI_HEIGHT || x_start >= x_end || y >= source_y_end) {
        return ESP_ERR_INVALID_ARG;
    }
    int controller_y_start = y;
    int controller_y_end = source_y_end - 1;

    ESP_RETURN_ON_ERROR(initialize_mode(false), TAG, "partial base init");
    ESP_RETURN_ON_ERROR(command(0x24), TAG, "partial base new RAM");
    ESP_RETURN_ON_ERROR(transfer(true, base_framebuffer, UI_BUFFER_SIZE), TAG, "partial base new RAM data");
    ESP_RETURN_ON_ERROR(command(0x26), TAG, "partial base old RAM");
    ESP_RETURN_ON_ERROR(transfer(true, base_framebuffer, UI_BUFFER_SIZE), TAG, "partial base old RAM data");
    ESP_LOGI(TAG, "partial base RAM restored");

    reset_panel();
    ESP_RETURN_ON_ERROR(wait_idle("partial reset", false), TAG, "partial reset busy");
    ESP_RETURN_ON_ERROR(command(0x3c), TAG, "partial border");
    ESP_RETURN_ON_ERROR(data_byte(0x80), TAG, "partial border data");
    ESP_RETURN_ON_ERROR(command(0x21), TAG, "partial mode");
    const uint8_t partial_mode[] = {0x00, 0x00};
    ESP_RETURN_ON_ERROR(transfer(true, partial_mode, sizeof(partial_mode)), TAG, "partial mode data");
    ESP_RETURN_ON_ERROR(command(0x44), TAG, "partial x range");
    const uint8_t xr[] = {(uint8_t)x_start, (uint8_t)(x_end - 1)};
    ESP_RETURN_ON_ERROR(transfer(true, xr, sizeof(xr)), TAG, "partial x range data");
    ESP_RETURN_ON_ERROR(command(0x45), TAG, "partial y range");
    const uint8_t yr[] = {
        (uint8_t)controller_y_start, (uint8_t)(controller_y_start >> 8),
        (uint8_t)controller_y_end, (uint8_t)(controller_y_end >> 8),
    };
    ESP_RETURN_ON_ERROR(transfer(true, yr, sizeof(yr)), TAG, "partial y range data");
    ESP_RETURN_ON_ERROR(command(0x4e), TAG, "partial x counter");
    ESP_RETURN_ON_ERROR(data_byte((uint8_t)x_start), TAG, "partial x counter data");
    ESP_RETURN_ON_ERROR(command(0x4f), TAG, "partial y counter");
    const uint8_t yc[] = {(uint8_t)controller_y_start, (uint8_t)(controller_y_start >> 8)};
    ESP_RETURN_ON_ERROR(transfer(true, yc, sizeof(yc)), TAG, "partial y counter data");
    ESP_RETURN_ON_ERROR(command(0x24), TAG, "partial RAM");
    int row_bytes = x_end - x_start;
    for (int row = y; row < source_y_end; ++row) {
        const uint8_t *source = framebuffer + row * (UI_WIDTH / 8) + x_start;
        ESP_RETURN_ON_ERROR(transfer(true, source, row_bytes), TAG, "partial row");
    }
    ESP_RETURN_ON_ERROR(command(0x32), TAG, "partial LUT");
    ESP_RETURN_ON_ERROR(transfer(true, PARTIAL_LUT, sizeof(PARTIAL_LUT)), TAG, "partial LUT data");
    ESP_RETURN_ON_ERROR(wait_idle("partial LUT", false), TAG, "partial LUT busy");
    ESP_RETURN_ON_ERROR(activate(0xc7), TAG, "partial update");
    memcpy(base_framebuffer, framebuffer, UI_BUFFER_SIZE);
    return sleep_panel();
#endif
}
