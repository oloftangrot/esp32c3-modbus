#include "app.h"
#include "esp_log.h"
void app_main(void)
{
    ESP_LOGI("app", "ESP32-C3 Ethernet prototype v0.1.0");
    status_led_start();
    ethernet_start();
}
