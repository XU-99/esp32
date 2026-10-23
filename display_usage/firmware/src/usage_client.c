#include "usage_client.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <sys/time.h>

#include "cJSON.h"
#include "esp_event.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "freertos/task.h"
#include "lwip/ip_addr.h"
#include "nvs_flash.h"
#include "sdkconfig.h"

#define RESPONSE_CAPACITY 8192
#define WIFI_CONNECTED BIT0

static const char *TAG = "usage_client";
static EventGroupHandle_t wifi_events;
static int retry_count;

typedef struct {
    char data[RESPONSE_CAPACITY];
    size_t length;
    bool overflow;
} response_buffer_t;

static response_buffer_t response;

static void set_static_ip(esp_netif_t *netif)
{
    if (!CONFIG_USAGE_WIFI_STATIC_IP[0]) {
        return;
    }

    esp_netif_ip_info_t ip = {0};
    ip.ip.addr = ipaddr_addr(CONFIG_USAGE_WIFI_STATIC_IP);
    ip.gw.addr = ipaddr_addr(CONFIG_USAGE_WIFI_GATEWAY);
    ip.netmask.addr = ipaddr_addr(CONFIG_USAGE_WIFI_NETMASK);
    uint32_t dns_addr = ipaddr_addr(CONFIG_USAGE_WIFI_DNS);
    if (ip.ip.addr == IPADDR_NONE || ip.gw.addr == IPADDR_NONE ||
        ip.netmask.addr == IPADDR_NONE || dns_addr == IPADDR_NONE) {
        ESP_LOGE(TAG, "invalid static IPv4 configuration");
        return;
    }

    esp_err_t result = esp_netif_dhcpc_stop(netif);
    if (result != ESP_OK && result != ESP_ERR_ESP_NETIF_DHCP_ALREADY_STOPPED) {
        ESP_LOGE(TAG, "could not stop DHCP client: %s", esp_err_to_name(result));
        return;
    }
    ESP_ERROR_CHECK_WITHOUT_ABORT(esp_netif_set_ip_info(netif, &ip));

    esp_netif_dns_info_t dns = {0};
    dns.ip.u_addr.ip4.addr = dns_addr;
    dns.ip.type = IPADDR_TYPE_V4;
    ESP_ERROR_CHECK_WITHOUT_ABORT(esp_netif_set_dns_info(netif, ESP_NETIF_DNS_MAIN, &dns));
    ESP_LOGI(TAG, "static IPv4 configured: %s", CONFIG_USAGE_WIFI_STATIC_IP);
}

static void wifi_event(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_START) {
        ESP_ERROR_CHECK_WITHOUT_ABORT(esp_wifi_set_band_mode(WIFI_BAND_MODE_2G_ONLY));
        ESP_ERROR_CHECK_WITHOUT_ABORT(esp_wifi_set_ps(WIFI_PS_NONE));
        ESP_ERROR_CHECK_WITHOUT_ABORT(esp_wifi_connect());
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_CONNECTED) {
        set_static_ip(arg);
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        xEventGroupClearBits(wifi_events, WIFI_CONNECTED);
        ++retry_count;
        ESP_LOGW(TAG, "Wi-Fi disconnected; reconnecting (attempt %d)", retry_count);
        ESP_ERROR_CHECK_WITHOUT_ABORT(esp_wifi_connect());
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        retry_count = 0;
        xEventGroupSetBits(wifi_events, WIFI_CONNECTED);
    }
}

void usage_network_init(void)
{
    esp_err_t nvs_result = nvs_flash_init();
    if (nvs_result == ESP_ERR_NVS_NO_FREE_PAGES || nvs_result == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ESP_ERROR_CHECK(nvs_flash_init());
    }
    wifi_events = xEventGroupCreate();
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    esp_netif_t *station = esp_netif_create_default_wifi_sta();
    assert(station);
    wifi_init_config_t init = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&init));
    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, wifi_event, station));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, wifi_event, station));

    wifi_config_t config = {0};
    strlcpy((char *)config.sta.ssid, CONFIG_USAGE_WIFI_SSID, sizeof(config.sta.ssid));
    strlcpy((char *)config.sta.password, CONFIG_USAGE_WIFI_PASSWORD, sizeof(config.sta.password));
    unsigned bssid[6];
    if (CONFIG_USAGE_WIFI_BSSID[0] &&
        sscanf(CONFIG_USAGE_WIFI_BSSID, "%02x:%02x:%02x:%02x:%02x:%02x",
               &bssid[0], &bssid[1], &bssid[2], &bssid[3], &bssid[4], &bssid[5]) == 6) {
        config.sta.bssid_set = true;
        for (size_t i = 0; i < sizeof(config.sta.bssid); ++i) {
            config.sta.bssid[i] = (uint8_t)bssid[i];
        }
        ESP_LOGI(TAG, "Wi-Fi BSSID lock enabled: %s", CONFIG_USAGE_WIFI_BSSID);
    } else if (CONFIG_USAGE_WIFI_BSSID[0]) {
        ESP_LOGW(TAG, "ignoring invalid Wi-Fi BSSID: %s", CONFIG_USAGE_WIFI_BSSID);
    }
    config.sta.threshold.authmode = WIFI_AUTH_WPA2_PSK;
    config.sta.sae_pwe_h2e = WPA3_SAE_PWE_BOTH;
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &config));
    ESP_ERROR_CHECK(esp_wifi_start());

    EventBits_t bits = xEventGroupWaitBits(
        wifi_events, WIFI_CONNECTED, pdFALSE, pdFALSE, pdMS_TO_TICKS(30000));
    if (!(bits & WIFI_CONNECTED)) {
        ESP_LOGW(TAG, "Wi-Fi was not ready within 30 seconds; the next fetch will retry");
    }
}

static esp_err_t http_event(esp_http_client_event_t *event)
{
    response_buffer_t *buffer = event->user_data;
    if (event->event_id == HTTP_EVENT_ON_DATA && event->data_len > 0) {
        size_t available = sizeof(buffer->data) - buffer->length - 1;
        if ((size_t)event->data_len > available) {
            buffer->overflow = true;
            return ESP_FAIL;
        }
        memcpy(buffer->data + buffer->length, event->data, event->data_len);
        buffer->length += event->data_len;
        buffer->data[buffer->length] = '\0';
    }
    return ESP_OK;
}

static void parse_window(const cJSON *item, usage_window_t *window)
{
    const cJSON *remaining = cJSON_GetObjectItemCaseSensitive(item, "remaining_percent");
    const cJSON *reset = cJSON_GetObjectItemCaseSensitive(item, "resets_at");
    const cJSON *minutes = cJSON_GetObjectItemCaseSensitive(item, "window_minutes");
    const cJSON *label = cJSON_GetObjectItemCaseSensitive(item, "label");
    if (!cJSON_IsNumber(remaining)) {
        return;
    }
    window->available = true;
    window->remaining_percent = (float)remaining->valuedouble;
    window->resets_at = cJSON_IsNumber(reset) ? (int64_t)reset->valuedouble : 0;
    window->window_minutes = cJSON_IsNumber(minutes) ? minutes->valueint : 0;
    if (cJSON_IsString(label)) {
        strlcpy(window->label, label->valuestring, sizeof(window->label));
    }
}

static bool parse_payload(const char *json, usage_snapshot_t *snapshot)
{
    cJSON *root = cJSON_Parse(json);
    if (!root) {
        return false;
    }
    memset(snapshot, 0, sizeof(*snapshot));
    const cJSON *generated = cJSON_GetObjectItemCaseSensitive(root, "generated_at");
    const cJSON *stale = cJSON_GetObjectItemCaseSensitive(root, "stale");
    snapshot->generated_at = cJSON_IsNumber(generated) ? (int64_t)generated->valuedouble : 0;
    snapshot->stale = cJSON_IsTrue(stale);
    if (snapshot->generated_at > 0) {
        struct timeval now = {.tv_sec = snapshot->generated_at};
        settimeofday(&now, NULL);
    }

    const cJSON *providers = cJSON_GetObjectItemCaseSensitive(root, "providers");
    const cJSON *provider = NULL;
    cJSON_ArrayForEach(provider, providers) {
        const cJSON *name = cJSON_GetObjectItemCaseSensitive(provider, "name");
        const cJSON *windows = cJSON_GetObjectItemCaseSensitive(provider, "windows");
        const cJSON *status = cJSON_GetObjectItemCaseSensitive(provider, "status");
        if (cJSON_IsString(status) && strcmp(status->valuestring, "stale") == 0) {
            snapshot->stale = true;
        }
        if (!cJSON_IsString(name) || !cJSON_IsArray(windows)) {
            continue;
        }
        if (strcmp(name->valuestring, "codex") == 0) {
            const cJSON *first = cJSON_GetArrayItem(windows, 0);
            const cJSON *second = cJSON_GetArrayItem(windows, 1);
            if (first) parse_window(first, &snapshot->codex_primary);
            if (second) parse_window(second, &snapshot->codex_secondary);
        } else if (strcmp(name->valuestring, "cursor") == 0) {
            const cJSON *first = cJSON_GetArrayItem(windows, 0);
            const cJSON *second = cJSON_GetArrayItem(windows, 1);
            if (first) parse_window(first, &snapshot->cursor);
            if (second) parse_window(second, &snapshot->cursor_secondary);
        }
    }

    const cJSON *weather = cJSON_GetObjectItemCaseSensitive(root, "weather");
    if (cJSON_IsObject(weather)) {
        const cJSON *status = cJSON_GetObjectItemCaseSensitive(weather, "status");
        const cJSON *location = cJSON_GetObjectItemCaseSensitive(weather, "location");
        const cJSON *temperature = cJSON_GetObjectItemCaseSensitive(weather, "temperature_c");
        const cJSON *humidity = cJSON_GetObjectItemCaseSensitive(weather, "humidity_percent");
        const cJSON *code = cJSON_GetObjectItemCaseSensitive(weather, "weather_code");
        if (cJSON_IsString(location)) {
            strlcpy(snapshot->weather_location, location->valuestring, sizeof(snapshot->weather_location));
        }
        snapshot->weather_available = cJSON_IsString(status) &&
                                      strcmp(status->valuestring, "error") != 0 &&
                                      cJSON_IsNumber(temperature) && cJSON_IsNumber(humidity) &&
                                      cJSON_IsNumber(code);
        if (snapshot->weather_available) {
            snapshot->weather_temperature_c = (float)temperature->valuedouble;
            snapshot->weather_humidity_percent = humidity->valueint;
            snapshot->weather_code = code->valueint;
        }
    }
    cJSON_Delete(root);
    return snapshot->codex_primary.available || snapshot->cursor.available;
}

bool usage_fetch(usage_snapshot_t *snapshot)
{
    EventBits_t bits = xEventGroupGetBits(wifi_events);
    if (!(bits & WIFI_CONNECTED)) {
        retry_count = 0;
        ESP_ERROR_CHECK_WITHOUT_ABORT(esp_wifi_connect());
        bits = xEventGroupWaitBits(
            wifi_events, WIFI_CONNECTED, pdFALSE, pdFALSE, pdMS_TO_TICKS(15000));
        if (!(bits & WIFI_CONNECTED)) {
            ESP_LOGW(TAG, "usage fetch skipped: Wi-Fi offline");
            return false;
        }
    }

    memset(&response, 0, sizeof(response));
    esp_http_client_config_t config = {
        .url = CONFIG_USAGE_BRIDGE_URL,
        .event_handler = http_event,
        .user_data = &response,
        .timeout_ms = CONFIG_USAGE_BRIDGE_TIMEOUT_SECONDS * 1000,
        .buffer_size = 1024,
    };
    esp_http_client_handle_t client = esp_http_client_init(&config);
    if (!client) {
        return false;
    }
    char authorization[192];
    snprintf(authorization, sizeof(authorization), "Bearer %s", CONFIG_USAGE_BRIDGE_TOKEN);
    esp_http_client_set_header(client, "Authorization", authorization);
    esp_err_t result = esp_http_client_perform(client);
    int status = esp_http_client_get_status_code(client);
    esp_http_client_cleanup(client);
    if (result != ESP_OK || status != 200 || response.overflow) {
        ESP_LOGW(TAG, "bridge request failed: %s, HTTP %d", esp_err_to_name(result), status);
        return false;
    }
    return parse_payload(response.data, snapshot);
}
