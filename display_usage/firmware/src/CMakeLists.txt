idf_component_register(
    SRCS "app_main.c" "usage_client.c" "ui.c" "epd.c" "refresh_server.c"
    INCLUDE_DIRS "."
    REQUIRES esp_event esp_http_client esp_http_server esp_netif esp_wifi nvs_flash esp_driver_gpio esp_driver_spi esp_timer
)
