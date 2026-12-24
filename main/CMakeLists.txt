idf_component_register(SRCS "main.c" "ethernet.c" "status_led.c" "modbus.c" "registers.c"
    INCLUDE_DIRS "." REQUIRES esp_eth esp_netif esp_event esp_driver_spi esp_driver_gpio lwip)
