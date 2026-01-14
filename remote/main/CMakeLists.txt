idf_component_register(SRCS "main.c"
                       PRIV_REQUIRES spi_flash esp_wifi esp_netif nvs_flash esp_event driver
                       INCLUDE_DIRS "")
