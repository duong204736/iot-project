idf_component_register(SRCS "http_server.c" "main.c" "mqtt.c"
                       PRIV_REQUIRES driver spi_flash esp_wifi esp_event esp_netif nvs_flash esp_http_server mdns json esp_timer mqtt
                       INCLUDE_DIRS "")
