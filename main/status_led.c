#include "app.h"
#include "sdkconfig.h"
#include "driver/gpio.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <stdatomic.h>
#include "esp_err.h"
#ifdef CONFIG_APP_LED_RGB
#include "led_strip.h"
static led_strip_handle_t strip;
#endif
static atomic_int state;
void status_led_set(int s) { atomic_store(&state, s); }
static void led(bool red, bool green)
{
#ifdef CONFIG_APP_LED_RGB
    led_strip_set_pixel(strip, 0, red ? 16 : 0, green ? 16 : 0, 0);
    led_strip_refresh(strip);
#else
    bool on = red || green;
#ifdef CONFIG_APP_LED_ACTIVE_LOW
    gpio_set_level(CONFIG_APP_LED, !on);
#else
    gpio_set_level(CONFIG_APP_LED, on);
#endif
#endif
}
static void run(void *arg)
{
    unsigned tick = 0;
    for (;;) {
        int s = atomic_load(&state);
#ifdef CONFIG_APP_LED_RGB
        led(s == 0 || (s == 3 && tick % 2 == 0),
            s == 2 || (s == 1 && tick % 8 < 4));
#else
        led(s == 3 && tick % 2 == 0, s == 2 || (s == 1 && tick % 8 < 4));
#endif
        ++tick;
        vTaskDelay(pdMS_TO_TICKS(125));
    }
}
void status_led_start(void)
{
#ifdef CONFIG_APP_LED_RGB
    led_strip_config_t cfg = { .strip_gpio_num = CONFIG_APP_LED, .max_leds = 1,
        .led_model = LED_MODEL_WS2812, .color_component_format = LED_STRIP_COLOR_COMPONENT_FMT_GRB };
    led_strip_rmt_config_t rmt = { .resolution_hz = 10000000 };
    ESP_ERROR_CHECK(led_strip_new_rmt_device(&cfg, &rmt, &strip));
#else
    ESP_ERROR_CHECK(gpio_reset_pin(CONFIG_APP_LED));
    ESP_ERROR_CHECK(gpio_set_direction(CONFIG_APP_LED, GPIO_MODE_OUTPUT));
#endif
    led(false, false);
    ESP_ERROR_CHECK(xTaskCreate(run, "led", 3072, NULL, 3, NULL) == pdPASS ? ESP_OK : ESP_ERR_NO_MEM);
}
