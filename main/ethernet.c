#include "app.h"
#include "sdkconfig.h"
#include "esp_eth.h"
#include "esp_eth_mac_w5500.h"
#include "esp_eth_phy_w5500.h"
#include "esp_eth_netif_glue.h"
#include "esp_event.h"
#include "esp_netif.h"
#include "esp_mac.h"
#include "esp_log.h"
#include "driver/spi_master.h"
#include "driver/gpio.h"
static const char *TAG = "ethernet";
static bool test_started;
static bool link_up;
static void eth_event(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    switch (id) {
    case ETHERNET_EVENT_CONNECTED:
        link_up = true;
        ESP_LOGI(TAG, "Link up");
        status_led_set(1);
        break;
    case ETHERNET_EVENT_DISCONNECTED:
    case ETHERNET_EVENT_STOP:
        link_up = false;
        ESP_LOGI(TAG, "Link down");
        status_led_set(0);
        break;
    default: break;
    }
}
static void ip_event(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    if (id == IP_EVENT_ETH_LOST_IP) {
        status_led_set(link_up ? 1 : 0);
        ESP_LOGW(TAG, "IP lost");
        return;
    }
    ip_event_got_ip_t *e = data;
    ESP_LOGI(TAG, "IP: " IPSTR " mask: " IPSTR " gateway: " IPSTR,
        IP2STR(&e->ip_info.ip), IP2STR(&e->ip_info.netmask), IP2STR(&e->ip_info.gw));
    status_led_set(2);
    if (!test_started) { modbus_start(); test_started = true; }
}
void ethernet_start(void)
{
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    esp_err_t err = gpio_install_isr_service(0);
    bool own_isr = err == ESP_OK;
    if (err != ESP_ERR_INVALID_STATE && err != ESP_OK) {
        ESP_LOGE(TAG, "GPIO ISR init failed: %s", esp_err_to_name(err));
        status_led_set(3);
        return;
    }
    spi_bus_config_t bus = {
        .miso_io_num = CONFIG_APP_MISO, .mosi_io_num = CONFIG_APP_MOSI,
        .sclk_io_num = CONFIG_APP_SCLK, .quadwp_io_num = -1, .quadhd_io_num = -1,
        .max_transfer_sz = 1600
    };
    err = spi_bus_initialize(SPI2_HOST, &bus, SPI_DMA_CH_AUTO);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "SPI init failed: %s", esp_err_to_name(err));
        if (own_isr) gpio_uninstall_isr_service();
        status_led_set(3);
        return;
    }
    spi_device_interface_config_t dev = {
        .mode = 0, .clock_speed_hz = CONFIG_APP_SPI_MHZ * 1000000,
        .spics_io_num = CONFIG_APP_CS, .queue_size = 20
    };
    eth_w5500_config_t wc = ETH_W5500_DEFAULT_CONFIG(SPI2_HOST, &dev);
    wc.int_gpio_num = CONFIG_APP_INT;
    eth_mac_config_t mc = ETH_MAC_DEFAULT_CONFIG();
    eth_phy_config_t pc = ETH_PHY_DEFAULT_CONFIG();
    pc.phy_addr = 1;
    pc.reset_gpio_num = CONFIG_APP_RESET;
    esp_eth_mac_t *mac = esp_eth_mac_new_w5500(&wc, &mc);
    esp_eth_phy_t *phy = esp_eth_phy_new_w5500(&pc);
    if (!mac || !phy) { ESP_LOGE(TAG, "W5500 allocation failed"); goto cleanup; }
    esp_eth_config_t cfg = ETH_DEFAULT_CONFIG(mac, phy);
    esp_eth_handle_t eth = NULL;
    err = esp_eth_driver_install(&cfg, &eth);
    if (err != ESP_OK) { ESP_LOGE(TAG, "W5500 init failed: %s", esp_err_to_name(err)); goto cleanup; }
    esp_netif_config_t nc = ESP_NETIF_DEFAULT_ETH();
    esp_netif_t *netif = esp_netif_new(&nc);
    ESP_ERROR_CHECK(netif ? ESP_OK : ESP_ERR_NO_MEM);
    uint8_t addr[6];
    ESP_ERROR_CHECK(esp_read_mac(addr, ESP_MAC_ETH));
    ESP_ERROR_CHECK(esp_eth_ioctl(eth, ETH_CMD_S_MAC_ADDR, addr));
    ESP_ERROR_CHECK(esp_netif_attach(netif, esp_eth_new_netif_glue(eth)));
    ESP_ERROR_CHECK(esp_event_handler_register(ETH_EVENT, ESP_EVENT_ANY_ID, eth_event, NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_ETH_GOT_IP, ip_event, NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_ETH_LOST_IP, ip_event, NULL));
    ESP_ERROR_CHECK(esp_eth_start(eth));
    return;

cleanup:
    status_led_set(3);
    /* Driver install failed: no installed handle to uninstall.
     * The caller still owns the MAC and PHY objects. Delete the MAC
     * first to stop its RX task and release its SPI device. */
    bool mac_released = true;
    if (mac) {
        err = mac->del(mac);
        mac_released = err == ESP_OK;
        if (!mac_released) ESP_LOGE(TAG, "MAC delete failed: %s", esp_err_to_name(err));
    }
    bool phy_released = true;
    if (phy) {
        err = phy->del(phy);
        phy_released = err == ESP_OK;
        if (!phy_released) ESP_LOGE(TAG, "PHY delete failed: %s", esp_err_to_name(err));
    }
    if (mac_released) {
        err = spi_bus_free(SPI2_HOST);
        if (err != ESP_OK) ESP_LOGE(TAG, "SPI bus free failed: %s", esp_err_to_name(err));
        if (own_isr) gpio_uninstall_isr_service();
        if (err == ESP_OK && phy_released)
            ESP_LOGI(TAG, "W5500 resources released; Ethernet disabled");
    }
    /* Keep the shared default event loop and esp_netif initialized.
     * No retry; other application tasks can continue. */
}
