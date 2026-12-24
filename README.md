# ESP32-C3 Modbus TCP bridge

Version 0.3.0 — Thermia register emulation over Modbus TCP; build and hardware validation pending.

ESP32-C3 Mini + WIZnet W5500 over SPI. DHCP, UART0 logging, status LED and Modbus TCP (502). Static IP and I2C slave are deferred. I2C pins are reserved, not driven.

| Signal | GPIO |
|---|---:|
| SDA / SCL (reserved) | 0 / 1 |
| W5500 INT | 3 |
| SCLK / MISO / MOSI / CS | 4 / 5 / 6 / 7 |
| LED (WS2812 assumed, configurable) | 8 |
| W5500 RESET | 10 |
| UART0 RX / TX | 20 / 21 |

Use 3.3 V logic, common ground and module-specific power supply. Verify LED polarity and pinout on actual board. UART adapter must use 3.3 V logic. Do not connect 5 V signals directly. GPIO configuration under Ethernet prototype in menuconfig; avoid duplicate pins.

## Build (ESP-IDF 6.1.1)

    idf.py set-target esp32c3
    idf.py menuconfig
    idf.py build
    idf.py -p /dev/ttyUSB0 flash monitor

Use actual UART device path. Enter bootloader manually if needed.

## Test

RGB default assumes WS2812 on GPIO8; disable APP_LED_RGB in menuconfig for a single-color LED. RGB: red = no link, green blinking = waiting for IP, green steady = IP acquired, red fast blinking = W5500 init failure. Single-color fallback: off, slow blink, steady, fast blink respectively.

Existing sdkconfig may retain 2 MB: select 4 MB flash in menuconfig. Verify actual LED hardware before testing.

    python3 -m pip install -r tools/requirements.txt
    python3 tools/modbus_test.py --host 192.168.2.235 ping
    python3 tools/modbus_test.py --host 192.168.2.235 read
    python3 tools/modbus_test.py --host 192.168.2.235 test

Replace IP as needed. Port 502. Zero-based addresses match Thermia raw register addresses. FC03 and FC04 expose the same 94-register RAM table; FC06/16 modify synthetic values only. All other addresses (including six excluded service/reset/display addresses) return exception 02; a multi-register operation crossing a gap is rejected in full. Values are raw 16-bit words, signed values use two's complement. Writes are volatile. Unit ID echoed, not filtered. One active client at a time, 10 s socket timeout. No authentication: trusted LAN only. Test writes and restores registers 0x05–0x07; also tests rejected writes crossing a gap. Run with --defaults immediately after reboot to verify all synthetic defaults.

Register source: [Thermia register map](https://github.com/oloftangrot/esp32h2-zigbee-thermia/blob/main/docs/register_map.csv) (blob 3ac88d5ebd73db72abea1263229815aa73667a7b90848b4ba15d575261dcfa14); copied to docs/register_map.csv. Defaults cross-checked against Arduino simulator register_defaults.h (blob dba3124d98cfa201ae0cb729c721cc2bd63287d3b260c8eb67ca16d6c345b4a1). All 94 unique known_poll=yes addresses included; aliases share a word. Values and meanings are not verified on the actual pump. No I2C traffic in this version. SPI remains 10 MHz by default; do not increase for this wiring.

## v0.1.0 validation (2026-12-24)

User confirmed ESP-IDF 6.1.1 build, UART flashing/monitor, W5500 SPI, Ethernet link, DHCP on boot and cable reconnect, TCP ping from Linux, and acceptable AMS1117 temperature. Initial link instability and DHCP failure possibly related to Wi-Fi/Ethernet bridge; cause unconfirmed. Long-term stability not yet verified.

## v0.2.0 validation (2026-12-24)

User confirmed FC03/04 read values, automated FC06/16 write/readback and invalid address test (Modbus test OK), steady green RGB with IP, red on cable removal and green after reconnect. DHCP blink too brief to verify separately. Missing/unresponsive W5500 produced ESP_ERR_INVALID_VERSION without reboot, but repeated truncated-frame errors approximately every second. Initial partial disconnection removed VCC and MISO; full disconnection is recommended for retest.

## v0.2.1 failure cleanup

On MAC/PHY allocation or driver-install failure, delete owned MAC and PHY objects, release SPI bus and owned GPIO ISR service, and retain shared event loop/netif infrastructure. Netif allocation is deferred until successful driver installation. No automatic retry. Fast red LED remains active. Other post-install errors retain existing fatal checks.

Retest with power off, disconnect all W5500 wires, then power up. Expect W5500 init failure, resources released log, fast red LED, no repeated truncated-frame errors and no reboot. Reconnect with power off and repeat normal Modbus test and cable reconnect test.

## v0.2.1 validation

Owner confirmed missing W5500 reports invalid version and resources released, with no recurring errors in supplied log; normal operation restored after reconnect. Fast red LED not separately confirmed.

## Roadmap

- v0.3: shared Thermia register table and Modbus emulation (implemented)
- v0.4: C3 I2C slave at 0x2E, Arduino UNO master, receive raw register values and track validity; concurrency and stability testing. No pump control.
