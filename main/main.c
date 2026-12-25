#include "app.h"
#include "thermia_bus.h"
#include "registers.h"
#include "esp_log.h"
void app_main(void)
{
    ESP_LOGI("app", "ESP32-C3 Modbus TCP v0.4.2");
    registers_init();
    status_led_start();
    thermia_bus_start();
    ethernet_start();
}
