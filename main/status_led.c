#include "app.h"
#include "sdkconfig.h"
#include "driver/gpio.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <stdatomic.h>
#include "esp_err.h"
static atomic_int state;
void status_led_set(int s) { atomic_store(&state, s); }
static void led(bool on)
{
#ifdef CONFIG_APP_LED_ACTIVE_LOW
    gpio_set_level(CONFIG_APP_LED, !on);
#else
    gpio_set_level(CONFIG_APP_LED, on);
#endif
}
static void run(void *arg)
{
    bool phase = false;
    for (;;) {
        int s = atomic_load(&state);
        phase = !phase;
        led(s == 2 || (s == 1 && phase));
        vTaskDelay(pdMS_TO_TICKS(500));
    }
}
void status_led_start(void)
{
    ESP_ERROR_CHECK(gpio_reset_pin(CONFIG_APP_LED));
    ESP_ERROR_CHECK(gpio_set_direction(CONFIG_APP_LED, GPIO_MODE_OUTPUT));
    led(false);
    ESP_ERROR_CHECK(xTaskCreate(run, "led", 2048, NULL, 3, NULL) == pdPASS ? ESP_OK : ESP_ERR_NO_MEM);
}
