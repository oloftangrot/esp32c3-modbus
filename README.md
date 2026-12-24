# ESP32-C3 Modbus TCP bridge

Version 0.2.0 — Modbus TCP prototype; build and hardware validation pending.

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

Replace IP as needed. Port 502. Zero-based addresses 0–31 in each table. Holding registers 0/1 start at 0x1234/0x5678, others zero; FC03/06/16. Input registers 0–2 are 0x0200, 0x1234, 0x5678, others zero; FC04. Writes are volatile. Unit ID echoed, not filtered. One active client at a time, 10 s socket timeout. No authentication: trusted LAN only. Test writes and restores holding registers 10–12.

## v0.1.0 validation (2026-12-24)

User confirmed ESP-IDF 6.1.1 build, UART flashing/monitor, W5500 SPI, Ethernet link, DHCP on boot and cable reconnect, TCP ping from Linux, and acceptable AMS1117 temperature. Initial link instability and DHCP failure possibly related to Wi-Fi/Ethernet bridge; cause unconfirmed. Long-term stability not yet verified.

## Roadmap

- v0.3: I2C slave and shared register table
- v0.4: concurrent access and stability testing
