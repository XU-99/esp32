#include <string.h>

#include "epd.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "refresh_server.h"
#include "sdkconfig.h"
#include "ui.h"
#include "usage_client.h"

static const char *TAG = "coding_balance";
static uint8_t framebuffer[UI_BUFFER_SIZE];

void app_main(void)
{
    ESP_LOGI(TAG, "starting coding balance display");
    ESP_ERROR_CHECK(epd_init());
#if CONFIG_USAGE_DISPLAY_CALIBRATION
    ui_render_calibration(framebuffer);
    ESP_LOGI(TAG, "refreshing static calibration display");
    ESP_ERROR_CHECK(epd_update_full(framebuffer, false));
    ESP_LOGI(TAG, "static calibration display complete");
    return;
#endif
    usage_snapshot_t snapshot = {.stale = true};
    bool first_frame = true;
    unsigned partial_refreshes = 0;
    refresh_request_t request = REFRESH_REQUEST_AUTO;
    usage_network_init();
    refresh_server_start(xTaskGetCurrentTaskHandle());
    while (true) {
        bool online = usage_fetch(&snapshot);
        if (!online && first_frame) {
            memset(&snapshot, 0, sizeof(snapshot));
            snapshot.stale = true;
        }
        ui_render(framebuffer, &snapshot, online);

        bool full_refresh = first_frame || request == REFRESH_REQUEST_FULL ||
                            (request == REFRESH_REQUEST_AUTO &&
                             partial_refreshes >= CONFIG_USAGE_FULL_REFRESH_EVERY);
        const char *refresh_mode = full_refresh ? "full" : "partial";
        ESP_LOGI(TAG, "refreshing display (%s)", refresh_mode);
        esp_err_t result = full_refresh
            ? epd_update_full(framebuffer, false)
            : epd_update_partial(framebuffer, 0, 0, UI_WIDTH, UI_HEIGHT);
        if (result != ESP_OK) {
            ESP_LOGE(TAG, "display refresh failed: %s", esp_err_to_name(result));
            partial_refreshes = CONFIG_USAGE_FULL_REFRESH_EVERY;
        } else {
            ESP_LOGI(TAG, "display refresh complete (%s)", refresh_mode);
            if (full_refresh) partial_refreshes = 0;
            else ++partial_refreshes;
        }
        first_frame = false;
        uint32_t notified = 0;
        BaseType_t notification_received = xTaskNotifyWait(
            0, UINT32_MAX, &notified,
            pdMS_TO_TICKS(CONFIG_USAGE_REFRESH_MINUTES * 60 * 1000));
        request = REFRESH_REQUEST_AUTO;
        if (notification_received == pdTRUE) {
            if (notified & REFRESH_REQUEST_FULL) request = REFRESH_REQUEST_FULL;
            else if (notified & REFRESH_REQUEST_PARTIAL) request = REFRESH_REQUEST_PARTIAL;
        }
        if (notified) {
            const char *requested_mode = request == REFRESH_REQUEST_FULL ? "full" :
                                         request == REFRESH_REQUEST_PARTIAL ? "partial" : "auto";
            ESP_LOGI(TAG, "starting manual %s refresh", requested_mode);
        }
    }
}
