# ESP32-C3 Modbus TCP bridge

Version 0.1.0 — Ethernet prototype, not yet hardware/build verified.

ESP32-C3 Mini + WIZnet W5500 over SPI. DHCP, UART0 logging, status LED and TCP diagnostic listener (1502). Modbus TCP (502), static IP and I2C slave are deferred. I2C pins are reserved, not driven.

| Signal | GPIO |
|---|---:|
| SDA / SCL (reserved) | 0 / 1 |
| W5500 INT | 3 |
| SCLK / MISO / MOSI / CS | 4 / 5 / 6 / 7 |
| LED (active low assumed) | 8 |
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

Connect Ethernet to DHCP network. LED off = no link, blinking = waiting for IP, steady = IP acquired. UART logs link, IP, mask and gateway. Test from Linux:

    python3 tools/modbus_test.py --host 192.168.2.100 ping

Replace IP with logged address. TCP port 1502 accepts and closes connections; no Modbus frames are processed. Python uses standard library in v0.1. pymodbus 3.8 dependency reserved for v0.2. Disconnect/reconnect Ethernet and repeat test.

## Roadmap

- v0.2: Modbus TCP and test registers
- v0.3: I2C slave and shared register table
- v0.4: concurrent access and stability testing

Build and hardware test pending.
