#include "registers.h"
#include "sdkconfig.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "esp_err.h"
#include <string.h>
#define NREG 128
static const struct { uint8_t address; uint16_t value; } defaults[] = {
    {0x00, (uint16_t)(-4)},
    {0x01, 21},
    {0x02, 4},
    {0x03, 22},
    {0x04, 0},
    {0x05, 38},
    {0x06, 31},
    {0x07, 52},
    {0x08, 0},
    {0x09, 3},
    {0x0a, 18},
    {0x0b, 35},
    {0x0c, 7},
    {0x0d, 0},
    {0x0e, 40},
    {0x0f, 35},
    {0x10, 7},
    {0x11, 0},
    {0x12, 45},
    {0x13, 0},
    {0x14, 0},
    {0x15, 1},
    {0x16, 0},
    {0x17, 75},
    {0x18, 55},
    {0x19, (uint16_t)(-120)},
    {0x1a, 0},
    {0x1b, 0},
    {0x1c, 3},
    {0x1d, 123},
    {0x1e, 60},
    {0x1f, 80},
    {0x20, 0},
    {0x32, 21},
    {0x33, 1},
    {0x34, 40},
    {0x35, 15},
    {0x36, 55},
    {0x37, 0},
    {0x38, 0},
    {0x39, 0},
    {0x3a, 17},
    {0x3b, 2},
    {0x3c, 0},
    {0x3d, 35},
    {0x3e, 15},
    {0x3f, 50},
    {0x40, 35},
    {0x41, 32},
    {0x42, 20},
    {0x43, 120},
    {0x44, 45},
    {0x45, 30},
    {0x46, 20},
    {0x47, 7},
    {0x48, 60},
    {0x49, (uint16_t)(-60)},
    {0x4a, 10},
    {0x4b, 55},
    {0x4c, 20},
    {0x4d, (uint16_t)(-10)},
    {0x4e, 18},
    {0x4f, 60},
    {0x50, 10},
    {0x51, 2},
    {0x52, 16},
    {0x53, 60},
    {0x54, 55},
    {0x57, 0},
    {0x5b, 0},
    {0x5c, 0},
    {0x5d, 0},
    {0x5e, 0},
    {0x5f, 0},
    {0x60, 0},
    {0x61, 4},
    {0x62, 0},
    {0x63, 1},
    {0x64, 6},
    {0x65, 6},
    {0x66, 1},
    {0x67, 1},
    {0x68, 64270},
    {0x69, 128},
    {0x6a, 200},
    {0x6b, 16},
    {0x6c, 1200},
    {0x6d, 64},
    {0x6e, 0},
    {0x6f, 0},
    {0x70, 0},
    {0x71, 0},
    {0x72, 300},
    {0x73, 32},
};
_Static_assert(sizeof(defaults)/sizeof(defaults[0]) == 94, "Thermia register count");
static uint16_t values[NREG];
static bool valid[NREG];
static SemaphoreHandle_t mutex;
static bool received[NREG], link_up;
void registers_init(void)
{
    mutex = xSemaphoreCreateMutex();
    ESP_ERROR_CHECK(mutex ? ESP_OK : ESP_ERR_NO_MEM);
    for (unsigned i=0; i<sizeof(defaults)/sizeof(defaults[0]); ++i) {
        valid[defaults[i].address] = true;
        #ifndef CONFIG_APP_THERMIA_I2C
        values[defaults[i].address] = defaults[i].value;
#endif
    }
}
static bool range_valid(unsigned a, unsigned n)
{
    if (!n || a >= NREG || n > NREG-a) return false;
    for (unsigned i=0; i<n; ++i) if (!valid[a+i]) return false;
    return true;
}
unsigned registers_read_status(unsigned a, unsigned n, uint16_t *out)
{
    if (!range_valid(a,n)) return 2;
    xSemaphoreTake(mutex,portMAX_DELAY);
#ifdef CONFIG_APP_THERMIA_I2C
    if (!link_up) { xSemaphoreGive(mutex); return 4; }
    for (unsigned i=0; i<n; ++i) {
        if (!received[a+i]) { xSemaphoreGive(mutex); return 4; }
    }
#endif
    memcpy(out,values+a,n*sizeof(*out));
    xSemaphoreGive(mutex);
    return 0;
}
bool registers_read(unsigned a, unsigned n, uint16_t *out)
{
    return registers_read_status(a,n,out)==0;
}
void registers_receive(unsigned a, uint16_t value)
{
    if (!range_valid(a,1)) return;
    xSemaphoreTake(mutex,portMAX_DELAY);
    values[a]=value;
    received[a]=true;
    xSemaphoreGive(mutex);
}
void registers_link(bool up)
{
    xSemaphoreTake(mutex,portMAX_DELAY);
    if (!up) memset(received,0,sizeof(received));
    link_up=up;
    xSemaphoreGive(mutex);
}
bool registers_write(unsigned a, unsigned n, const uint16_t *in)
{
    if (!range_valid(a,n)) return false;
#ifdef CONFIG_APP_THERMIA_I2C
    return false;
#endif
    xSemaphoreTake(mutex,portMAX_DELAY);
    memcpy(values+a,in,n*sizeof(*in));
    xSemaphoreGive(mutex);
    return true;
}
