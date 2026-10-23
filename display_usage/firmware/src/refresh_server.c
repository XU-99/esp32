#include "refresh_server.h"

#include <stdio.h>
#include <string.h>

#include "esp_http_server.h"
#include "esp_log.h"
#include "sdkconfig.h"

static const char *TAG = "refresh_server";
static TaskHandle_t target_task;

static esp_err_t requested_mode(httpd_req_t *request, refresh_request_t *mode,
                                const char **mode_name)
{
    char query[64] = {0};
    char value[16] = {0};
    if (httpd_req_get_url_query_str(request, query, sizeof(query)) != ESP_OK ||
        httpd_query_key_value(query, "mode", value, sizeof(value)) != ESP_OK) {
        return ESP_ERR_INVALID_ARG;
    }
    if (strcmp(value, "partial") == 0) {
        *mode = REFRESH_REQUEST_PARTIAL;
        *mode_name = "partial";
    } else if (strcmp(value, "full") == 0) {
        *mode = REFRESH_REQUEST_FULL;
        *mode_name = "full";
    } else {
        return ESP_ERR_INVALID_ARG;
    }
    return ESP_OK;
}

static esp_err_t refresh_handler(httpd_req_t *request)
{
    char authorization[192] = {0};
    char expected[192];
    snprintf(expected, sizeof(expected), "Bearer %s", CONFIG_USAGE_BRIDGE_TOKEN);
    if (httpd_req_get_hdr_value_str(request, "Authorization", authorization,
                                    sizeof(authorization)) != ESP_OK ||
        strcmp(authorization, expected) != 0) {
        httpd_resp_set_status(request, "401 Unauthorized");
        return httpd_resp_sendstr(request, "{\"status\":\"unauthorized\"}\n");
    }

    refresh_request_t mode;
    const char *mode_name;
    if (requested_mode(request, &mode, &mode_name) != ESP_OK) {
        httpd_resp_set_status(request, "400 Bad Request");
        return httpd_resp_sendstr(request, "{\"status\":\"invalid_mode\"}\n");
    }

    if (xTaskNotify(target_task, mode, eSetValueWithoutOverwrite) != pdPASS) {
        httpd_resp_set_status(request, "409 Conflict");
        return httpd_resp_sendstr(request, "{\"status\":\"busy\",\"message\":\"refresh already queued\"}\n");
    }
    httpd_resp_set_type(request, "application/json");
    ESP_LOGI(TAG, "manual %s refresh requested", mode_name);
    char response[64];
    snprintf(response, sizeof(response), "{\"status\":\"accepted\",\"mode\":\"%s\"}\n", mode_name);
    return httpd_resp_sendstr(request, response);
}

void refresh_server_start(TaskHandle_t display_task)
{
    target_task = display_task;
    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.server_port = CONFIG_USAGE_REFRESH_HTTP_PORT;
    httpd_handle_t server = NULL;
    ESP_ERROR_CHECK(httpd_start(&server, &config));
    const httpd_uri_t refresh = {
        .uri = "/refresh",
        .method = HTTP_POST,
        .handler = refresh_handler,
    };
    ESP_ERROR_CHECK(httpd_register_uri_handler(server, &refresh));
    ESP_LOGI(TAG, "manual refresh endpoint listening on port %d", config.server_port);
}
