idf_component_register(SRCS "main.c" "ethernet.c" "status_led.c" "modbus.c" "registers.c" "thermia_bus.c" "thermia_protocol.c"
    INCLUDE_DIRS "." REQUIRES esp_eth esp_netif esp_event esp_driver_spi esp_driver_gpio lwip esp_driver_i2c esp_timer)
