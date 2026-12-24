#include "app.h"
#include "sdkconfig.h"
#include "esp_log.h"
#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lwip/sockets.h"
#include <unistd.h>
#include <errno.h>
static void run(void *arg)
{
    for (;;) {
        int fd = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        if (fd >= 0) {
            int yes = 1;
            setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(yes));
            struct sockaddr_in addr = { .sin_family = AF_INET,
                .sin_port = htons(CONFIG_APP_TEST_PORT), .sin_addr.s_addr = htonl(INADDR_ANY) };
            if (bind(fd, (struct sockaddr *)&addr, sizeof(addr)) == 0 && listen(fd, 4) == 0) {
                ESP_LOGI("tcp", "Diagnostic listener on port %d", CONFIG_APP_TEST_PORT);
                for (;;) {
                    int client = accept(fd, NULL, NULL);
                    if (client < 0) break;
                    ESP_LOGI("tcp", "Diagnostic connection");
                    close(client);
                }
            }
            close(fd);
        }
        ESP_LOGW("tcp", "Listener retry, errno=%d", errno);
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}
void tcp_test_start(void)
{
    ESP_ERROR_CHECK(xTaskCreate(run, "tcp_test", 4096, NULL, 4, NULL) == pdPASS ? ESP_OK : ESP_ERR_NO_MEM);
}
