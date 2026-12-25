# ESP32-C3 Modbus TCP bridge

Version 0.4.2 — bench-tested development baseline with asynchronous I2C statistics logging.

ESP32-C3 Mini + WIZnet W5500 over SPI. DHCP, UART0 logging, status LED and Modbus TCP (502). Static IP deferred. I2C slave enabled by default; synthetic mode selectable.

| Signal | GPIO |
|---|---:|
| SDA / SCL | 0 / 1 |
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

The read/test commands above are for synthetic mode only. Replace IP as needed. Port 502. Zero-based addresses match Thermia raw register addresses. FC03 and FC04 expose the same 94-register RAM table; FC06/16 modify synthetic values only. All other addresses (including six excluded service/reset/display addresses) return exception 02; a multi-register operation crossing a gap is rejected in full. Values are raw 16-bit words, signed values use two's complement. Writes are volatile. Unit ID echoed, not filtered. One active client at a time, 10 s socket timeout. No authentication: trusted LAN only. Test writes and restores registers 0x05–0x07; also tests rejected writes crossing a gap. Run with --defaults immediately after reboot to verify all synthetic defaults.

Register source: [Thermia register map](https://github.com/oloftangrot/esp32h2-zigbee-thermia/blob/main/docs/register_map.csv) (blob 3ac88d5ebd73db72abea1263229815aa73667a7b90848b4ba15d575261dcfa14); copied to docs/register_map.csv. Defaults cross-checked against Arduino simulator register_defaults.h (blob dba3124d98cfa201ae0cb729c721cc2bd63287d3b260c8eb67ca16d6c345b4a1). All 94 unique known_poll=yes addresses included; aliases share a word. Values and meanings are not verified on the actual pump. No I2C traffic in synthetic mode. SPI remains 10 MHz by default; do not increase for this wiring.

## v0.1.0 validation (2026-12-24)

User confirmed ESP-IDF 6.1.1 build, UART flashing/monitor, W5500 SPI, Ethernet link, DHCP on boot and cable reconnect, TCP ping from Linux, and acceptable AMS1117 temperature. Initial link instability and DHCP failure possibly related to Wi-Fi/Ethernet bridge; cause unconfirmed. Long-term stability not yet verified.

## v0.2.0 validation (2026-12-24)

User confirmed FC03/04 read values, automated FC06/16 write/readback and invalid address test (Modbus test OK), steady green RGB with IP, red on cable removal and green after reconnect. DHCP blink too brief to verify separately. Missing/unresponsive W5500 produced ESP_ERR_INVALID_VERSION without reboot, but repeated truncated-frame errors approximately every second. Initial partial disconnection removed VCC and MISO; full disconnection is recommended for retest.

## v0.2.1 failure cleanup

On MAC/PHY allocation or driver-install failure, delete owned MAC and PHY objects, release SPI bus and owned GPIO ISR service, and retain shared event loop/netif infrastructure. Netif allocation is deferred until successful driver installation. No automatic retry. Fast red LED remains active. Other post-install errors retain existing fatal checks.

Retest with power off, disconnect all W5500 wires, then power up. Expect W5500 init failure, resources released log, fast red LED, no repeated truncated-frame errors and no reboot. Reconnect with power off and repeat normal Modbus test and cable reconnect test.

## v0.2.1 validation

Owner confirmed missing W5500 reports invalid version and resources released, with no recurring errors in supplied log; normal operation restored after reconnect. Fast red LED not separately confirmed.

## v0.3.0 validation (2026-12-25)

Windows PowerShell with pymodbus 3.8.6: all 94 defaults, FC03/04/06/16, gaps and atomic rejection passed. pymodbus 3.17 rejected slave keyword; use pinned requirements. Reboot restoration and long-term stability not separately verified.

## v0.4.0 I2C bench test

Menuconfig > Thermia interface > Enable Thermia I2C slave (default enabled). Disable for v0.3 regression tests. UNO is master at 100 kHz, nominal 13 ms ping, C3 slave 0x2E. Use bidirectional level shifter and pull-ups on both voltage domains, common ground; never connect UNO 5 V directly to C3. Start master after C3 ready. Protocol copied from esp32h2-zigbee-thermia firmware/esp32h2/main/thermia_protocol.c and .h. C3 slave communication verified in v0.4.0 bench tests.

    python3 tools/modbus_test.py --host 192.168.2.235 live

FC03/04 read same received raw values; FC06/16 return exception 01. Known registers without a reply or with link down return exception 04; unknown addresses return 02. Link timeout 1 s, invalidates all samples; while link is up last received values are retained even if individual replies stop (per-register expiry deferred). UART summary every 2 s. On queue overflow or TX failure, logical I2C processing stops and data becomes unavailable; restart required, Ethernet remains active; physical bus may remain stretched until restart. LED continues to indicate Ethernet only. No pump writes. Live scan returns exit 2 if not all registers available. Do not run live command in synthetic mode (it tests FC06 rejection).

Test with UNO stopped, then START, wait for 94/94, run live scan, change simulator value (SET), verify readback, STOP and verify unavailable, START and verify recovery. Also test synthetic mode separately.

## Roadmap

- v0.3: shared Thermia register table and Modbus emulation (implemented)
- v0.4: C3 I2C slave implemented; bench verification passed in v0.4.0. No pump control.

## v0.4.0 validation (2026-12-25)

All five bench tests passed: boot without UNO, I2C acquisition 94/94, live Modbus scan and FC06 rejection, dynamic SET values 0x00=-12, 0x05=42, 0x68=65000, STOP invalidation 0/94 and START recovery 94/94. At 1884 pings, no exhausted, malformed, unexpected or TX errors were reported; lifetime maximum service time 3125 us. Long-term, synthetic regression, separate live FC03/FC16 and real pump tests remain pending.

For the specific bench level shifter, owner instructs not to connect a separate 3.3 V supply and notes ground terminals are internally common. This is module-specific, not general wiring advice; verify actual voltage levels and maintain a common ground.

## v0.4.1 timing diagnostics

Existing lifetime max_service retained. Additional service_2s line reports count, minimum, integer mean, maximum (microseconds) and cumulative threshold counts within each nominal two-second reporting window (strictly greater than 1000, 2000, 3000 us; overlapping counts). Zero samples means min/avg/max are zero placeholders. Measurement unchanged: ISR read-request timestamp through return from i2c_slave_write, including queue/scheduling and driver time, not physical wire duration. All write attempts included. No per-transaction logging. First window may be shorter. Compare idle Modbus and repeated live scans; SPI stays 10 MHz. Additional summary logging may itself influence timing.

## v0.4.2 asynchronous statistics logging

v0.4.1 bench logs showed typical service times around 20 us, recurring peaks around 11.3–11.8 ms and lifetime maximum 12458 us, with 94/94 valid and no reported protocol/TX errors through 21005 pings. UART logging in the I2C task is a hypothesis, not a confirmed cause.

The priority-12 I2C task now copies a statistics snapshot to a four-entry queue with zero wait. A priority-4 logger task formats and prints the two existing summary lines. No shared protocol reads by logger. If the queue is full the new snapshot is dropped; log_dropped reports cumulative drops in subsequent delivered snapshots. Window counters reset even on a drop. Fatal error logs remain synchronous. Timing measurement and nominal two-second window unchanged; log timestamps now reflect printing rather than snapshot time. SPI, UART baud and I2C configuration unchanged. Retest idle and with Modbus traffic; compare maxima, threshold counts and log_dropped. Build and bench timing validation completed; see below.

## v0.4.2 validation (2026-12-25)

ESP-IDF 6.1.1 build passed on Windows; ESP32-C3 rev v0.3 boot and bench operation confirmed. The owner accepted v0.4.2 as the stable development baseline, without further timing optimization.

| Metric | v0.4.1 baseline | v0.4.2 idle reference | v0.4.2 subsequent run |
|---|---:|---:|---:|
| Pings since boot at end | 21005 | 15488 | 7053 |
| Typical quiet-window mean (us) | 20–21 | 20–21 | 20–21 |
| Lifetime maximum (us) | 12458 | 4118 | 1254 |
| Valid registers after acquisition | 94/94 | 94/94 | 94/94 |
| Reported protocol/TX errors | 0 | 0 | 0 |
| Dropped statistics snapshots | Not measured | 0 | 0 |

Idle reference: last log at 202.761 s, 85 register cycles. One sample above 1 ms in the first supplied window; subsequent windows had maxima no greater than 871 us. The 4118 us early peak remains unexplained. Subsequent run after reboot: last log at 92.481 s, 38 cycles, DHCP and Modbus listener ready at 3.341 s, 94/94 valid at 4.271 s. No samples above 2 ms. Period means reached 95 us during portions of the run and returned to about 20 us. Exact Modbus request timestamps and client-side results were not included in this timing log, so correlation with traffic and separate end-to-end regression in this version are not established by the log alone.

Recurring 11–12 ms peaks were absent in both v0.4.2 runs, strongly supporting (but not proving) the UART logging hypothesis. Keep the separate logger and timing diagnostics. SPI remains 10 MHz; do not increase with the existing long Molex wiring. Long-term stability, synthetic regression, separate live FC03/FC16 and real pump validation remain pending.

### Monitor logging during continuous tests

In ESP-IDF Monitor, Ctrl+T then Ctrl+L toggles logging to a file; Ctrl+T then Ctrl+Y toggles terminal output. Keep the monitor connected to avoid resetting the ESP and losing cumulative statistics. Record client test start/stop times separately when correlating Modbus load with I2C timing. Monitor reconnection may reset the board; use the installed monitor's help to check no-reset options and note that UART adapter DTR/RTS behavior can still affect reset.
