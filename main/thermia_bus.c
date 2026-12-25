#include "thermia_bus.h"
#include "sdkconfig.h"
#include "esp_log.h"
#ifdef CONFIG_APP_THERMIA_I2C
#include "thermia_protocol.h"
#include "registers.h"
#include "driver/i2c_slave.h"
#include "esp_timer.h"
#include "esp_attr.h"
#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include <inttypes.h>
#include <stdatomic.h>
#define TAG "thermia"
#define PIN_OK(p) ((p)!=CONFIG_APP_SCLK && (p)!=CONFIG_APP_MISO && (p)!=CONFIG_APP_MOSI && (p)!=CONFIG_APP_CS && (p)!=CONFIG_APP_INT && (p)!=CONFIG_APP_RESET && (p)!=CONFIG_APP_LED && (p)!=20 && (p)!=21 && (p)!=18 && (p)!=19)
_Static_assert(PIN_OK(CONFIG_APP_I2C_SDA) && PIN_OK(CONFIG_APP_I2C_SCL) && CONFIG_APP_I2C_SDA != CONFIG_APP_I2C_SCL, "I2C pin conflict");
typedef struct { bool read; int64_t stamp; size_t len; uint8_t bytes[3]; } event_t;
static QueueHandle_t queue;
static i2c_slave_dev_handle_t slave;
static thermia_protocol_t protocol;
static portMUX_TYPE lock = portMUX_INITIALIZER_UNLOCKED;
static bool overrun;
static bool IRAM_ATTR push(event_t *e)
{
    BaseType_t woken=pdFALSE;
    if (xQueueSendFromISR(queue,e,&woken)!=pdTRUE) {
        portENTER_CRITICAL_ISR(&lock); overrun=true; portEXIT_CRITICAL_ISR(&lock);
    }
    return woken==pdTRUE;
}
static bool IRAM_ATTR rx(i2c_slave_dev_handle_t h,const i2c_slave_rx_done_event_data_t *d,void *arg)
{
    (void)h; (void)arg;
    event_t e={.stamp=esp_timer_get_time(),.len=d->length};
    for(size_t i=0;i<d->length && i<3;i++) e.bytes[i]=d->buffer[i];
    return push(&e);
}
static bool IRAM_ATTR request(i2c_slave_dev_handle_t h,const i2c_slave_request_event_data_t *d,void *arg)
{
    (void)h; (void)d; (void)arg;
    event_t e={.read=true,.stamp=esp_timer_get_time()};
    return push(&e);
}
typedef struct {
    bool link;
    unsigned valid;
    uint32_t pings, reads, requests, data_frames, exhausted, malformed, unexpected, cycles;
    uint32_t tx_errors, max_service, samples, min_service, window_max, over1, over2, over3, dropped;
    uint64_t sum_service;
} stats_t;
static QueueHandle_t stats_queue;
static void log_run(void *arg)
{
    (void)arg;
    stats_t v;
    for (;;) {
        if(xQueueReceive(stats_queue,&v,portMAX_DELAY)!=pdTRUE) continue;
        ESP_LOGI(TAG,"link=%s valid=%u/94 pings=%" PRIu32 " reads=%" PRIu32 " requests=%" PRIu32 " data=%" PRIu32 " exhausted=%" PRIu32 " malformed=%" PRIu32 " unexpected=%" PRIu32 " cycles=%" PRIu32 " tx_err=%" PRIu32 " max_service=%" PRIu32 "us",v.link?"UP":"DOWN",v.valid,v.pings,v.reads,v.requests,v.data_frames,v.exhausted,v.malformed,v.unexpected,v.cycles,v.tx_errors,v.max_service);
        ESP_LOGI(TAG,"service_2s n=%" PRIu32 " min=%" PRIu32 " avg=%" PRIu32 " max=%" PRIu32 "us gt1000=%" PRIu32 " gt2000=%" PRIu32 " gt3000=%" PRIu32 " log_dropped=%" PRIu32,
                 v.samples,v.samples?v.min_service:0,v.samples?(uint32_t)(v.sum_service/v.samples):0,v.window_max,v.over1,v.over2,v.over3,v.dropped);
    }
}
static void run(void *arg)
{
    (void)arg;
    bool link=false, failed=false;
    uint32_t tx_errors=0,max_service=0,dropped=0;
    uint32_t samples=0, min_service=UINT32_MAX, window_max=0;
    uint32_t over1=0, over2=0, over3=0;
    uint64_t sum_service=0;
    int64_t next_log=0;
    for (;;) {
        event_t e;
        bool got=xQueueReceive(queue,&e,pdMS_TO_TICKS(50))==pdTRUE;
        portENTER_CRITICAL(&lock); bool lost=overrun; portEXIT_CRITICAL(&lock);
        if (lost || failed) {
            registers_link(false);
            ESP_LOGE(TAG,"I2C disabled logically after queue/TX failure; restart required; Modbus remains active");
            vTaskDelete(NULL);
            return;
        }
        int64_t now=esp_timer_get_time();
        if (link && !thermia_link_up(&protocol,now)) {
            link=false; registers_link(false);
            for(unsigned i=0;i<THERMIA_POLL_COUNT;i++) protocol.registers[i].valid=false;
        }
        if (got && !e.read) {
            thermia_receive(&protocol,e.bytes,e.len,e.stamp);
            if (e.len==1 && (e.bytes[0]==0xfd || e.bytes[0]==0xfe) && thermia_link_up(&protocol,now)) {
                if (!link) { link=true; registers_link(true); }
            }
            if (link && e.len==3 && e.bytes[0]<=0x7f)
                registers_receive(e.bytes[0],(uint16_t)e.bytes[1]|((uint16_t)e.bytes[2]<<8));
        } else if (got) {
            uint8_t byte=thermia_prepare_read(&protocol,e.stamp);
            uint32_t written=0;
            esp_err_t err=i2c_slave_write(slave,&byte,1,&written,10);
            uint32_t elapsed=(uint32_t)(esp_timer_get_time()-e.stamp);
            if(elapsed>max_service) max_service=elapsed;
            samples++;
            sum_service+=elapsed;
            if(elapsed<min_service) min_service=elapsed;
            if(elapsed>window_max) window_max=elapsed;
            over1+=(elapsed>1000);
            over2+=(elapsed>2000);
            over3+=(elapsed>3000);
            if(err==ESP_OK && written==1) thermia_read_loaded(&protocol,byte,esp_timer_get_time());
            else { tx_errors++; failed=true; registers_link(false); ESP_LOGE(TAG,"TX failed: %s bytes=%" PRIu32,esp_err_to_name(err),written); }
        }
        if(now>=next_log) {
            unsigned valid=0;
            for(unsigned i=0;i<THERMIA_POLL_COUNT;i++) valid+=protocol.registers[i].valid;
            stats_t snapshot={
                .link=link,.valid=valid,.pings=protocol.pings,.reads=protocol.reads,
                .requests=protocol.requests,.data_frames=protocol.data_frames,
                .exhausted=protocol.exhausted,.malformed=protocol.malformed,
                .unexpected=protocol.unexpected,.cycles=protocol.cycles,
                .tx_errors=tx_errors,.max_service=max_service,.samples=samples,
                .min_service=min_service,.window_max=window_max,.sum_service=sum_service,
                .over1=over1,.over2=over2,.over3=over3,.dropped=dropped
            };
            if(xQueueSend(stats_queue,&snapshot,0)!=pdTRUE) dropped++;
            samples=0; min_service=UINT32_MAX; window_max=0;
            sum_service=0; over1=0; over2=0; over3=0;
            next_log=now+2000000;
        }
    }
}
void thermia_bus_start(void)
{
    thermia_init(&protocol);
    queue=xQueueCreate(32,sizeof(event_t));
    if(!queue) { ESP_LOGE(TAG,"Queue allocation failed"); return; }
    i2c_slave_config_t config={
        .i2c_port=0,.sda_io_num=CONFIG_APP_I2C_SDA,.scl_io_num=CONFIG_APP_I2C_SCL,
        .clk_source=I2C_CLK_SRC_DEFAULT,.send_buf_depth=64,.receive_buf_depth=64,
        .slave_addr=THERMIA_ADDRESS,.addr_bit_len=I2C_ADDR_BIT_LEN_7,
        .flags.enable_internal_pullup=false,
    };
    esp_err_t err=i2c_new_slave_device(&config,&slave);
    if(err!=ESP_OK) { ESP_LOGE(TAG,"I2C init failed: %s",esp_err_to_name(err)); vQueueDelete(queue); return; }
    stats_queue=xQueueCreate(4,sizeof(stats_t));
    if(!stats_queue) {
        i2c_del_slave_device(slave); vQueueDelete(queue);
        ESP_LOGE(TAG,"Statistics queue allocation failed"); return;
    }
    TaskHandle_t logger=NULL;
    if(xTaskCreate(log_run,"thermia_log",4096,NULL,4,&logger)!=pdPASS) {
        vQueueDelete(stats_queue); i2c_del_slave_device(slave); vQueueDelete(queue);
        ESP_LOGE(TAG,"Logger task allocation failed"); return;
    }
    TaskHandle_t task=NULL;
    if(xTaskCreate(run,"thermia",4096,NULL,12,&task)!=pdPASS) {
        vTaskDelete(logger); vQueueDelete(stats_queue); i2c_del_slave_device(slave); vQueueDelete(queue); ESP_LOGE(TAG,"Task allocation failed"); return;
    }
    i2c_slave_event_callbacks_t cb={.on_receive=rx,.on_request=request};
    err=i2c_slave_register_event_callbacks(slave,&cb,NULL);
    if(err!=ESP_OK) { vTaskDelete(task); vTaskDelete(logger); vQueueDelete(stats_queue); i2c_del_slave_device(slave); vQueueDelete(queue); ESP_LOGE(TAG,"Callback init failed: %s",esp_err_to_name(err)); return; }
    ESP_LOGI(TAG,"I2C slave ready SDA=%d SCL=%d address=0x2E; read-only",CONFIG_APP_I2C_SDA,CONFIG_APP_I2C_SCL);
}
#else
void thermia_bus_start(void) { ESP_LOGI("thermia","Synthetic register mode; I2C disabled"); }
#endif
