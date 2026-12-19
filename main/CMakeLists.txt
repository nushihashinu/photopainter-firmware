idf_component_register(SRCS "main.c" "board.c" "panel.c" "picture.c"
                       INCLUDE_DIRS "." PRIV_REQUIRES esp_driver_gpio esp_driver_spi esp_driver_i2c esp_wifi esp_netif esp_event esp_timer esp_http_client mbedtls nvs_flash esp_psram lwip)
