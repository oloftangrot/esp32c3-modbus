#include "app.h"
#include "registers.h"
#include "sdkconfig.h"
#include "esp_log.h"
#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lwip/sockets.h"
#include <unistd.h>
#include <stdint.h>
#include <string.h>
#include <errno.h>
static uint16_t get16(const uint8_t *p) { return ((uint16_t)p[0] << 8) | p[1]; }
static void put16(uint8_t *p, uint16_t v) { p[0] = v >> 8; p[1] = v; }
static size_t exception(uint8_t *out, uint8_t fc, uint8_t code)
{ out[0] = fc | 0x80; out[1] = code; return 2; }
static size_t process(const uint8_t *p, size_t n, uint8_t *out)
{
    uint8_t fc = p[0];
    if (fc != 3 && fc != 4 && fc != 6 && fc != 16) return exception(out, fc, 1);
#ifdef CONFIG_APP_THERMIA_I2C
    if (fc == 6 || fc == 16) return exception(out,fc,1);
#endif
    if (n < 5 || (fc != 16 && n != 5)) return exception(out, fc, 3);
    unsigned a = get16(p+1), q = get16(p+3);
    if (fc == 6) {
        uint16_t value = q;
        if (!registers_write(a,1,&value)) return exception(out,fc,2);
        memcpy(out,p,5); return 5;
    }
    if (!q || q > (fc == 16 ? 123 : 125)) return exception(out,fc,3);
    if (fc == 16 && (n < 6 || p[5] != 2*q || n != 6+2*q))
        return exception(out,fc,3);
    uint16_t regs[125];
    if (fc == 16) {
        for (unsigned i=0; i<q; ++i) regs[i] = get16(p+6+2*i);
        if (!registers_write(a,q,regs)) return exception(out,fc,2);
        memcpy(out,p,5); return 5;
    }
    unsigned status = registers_read_status(a,q,regs);
    if (status) return exception(out,fc,status);
    out[0]=fc; out[1]=2*q;
    for (unsigned i=0; i<q; ++i) put16(out+2+2*i,regs[i]);
    return 2+2*q;
}
static bool transfer(int fd, uint8_t *p, size_t n, bool tx)
{
    while (n) {
        int k = tx ? send(fd,p,n,0) : recv(fd,p,n,0);
        if (k < 0 && errno == EINTR) continue;
        if (k <= 0) return false;
        p += k; n -= k;
    }
    return true;
}
static void serve(int fd)
{
    struct timeval timeout = { .tv_sec = 10 };
    setsockopt(fd,SOL_SOCKET,SO_RCVTIMEO,&timeout,sizeof(timeout));
    setsockopt(fd,SOL_SOCKET,SO_SNDTIMEO,&timeout,sizeof(timeout));
    uint8_t req[260], res[260];
    while (transfer(fd,req,7,false)) {
        unsigned len = get16(req+4);
        if (get16(req+2) || len < 2 || len > 254) break;
        if (!transfer(fd,req+7,len-1,false)) break;
        memcpy(res,req,7);
        size_t n = process(req+7,len-1,res+7);
        put16(res+4,n+1);
        if (!transfer(fd,res,n+7,true)) break;
    }
}
static void run(void *arg)
{
    for (;;) {
        int fd = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        if (fd >= 0) {
            int yes = 1;
            setsockopt(fd,SOL_SOCKET,SO_REUSEADDR,&yes,sizeof(yes));
            struct sockaddr_in addr = { .sin_family=AF_INET,
                .sin_port=htons(CONFIG_APP_MODBUS_PORT), .sin_addr.s_addr=htonl(INADDR_ANY) };
            if (bind(fd,(struct sockaddr *)&addr,sizeof(addr)) == 0 && listen(fd,4) == 0) {
                ESP_LOGI("modbus","Modbus TCP listener on port %d",CONFIG_APP_MODBUS_PORT);
                for (;;) {
                    int client = accept(fd,NULL,NULL);
                    if (client < 0) break;
                    serve(client); close(client);
                }
            }
            close(fd);
        }
        ESP_LOGW("modbus","Listener retry");
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}
void modbus_start(void)
{
    ESP_ERROR_CHECK(xTaskCreate(run,"modbus",4096,NULL,4,NULL)==pdPASS ? ESP_OK : ESP_ERR_NO_MEM);
}
