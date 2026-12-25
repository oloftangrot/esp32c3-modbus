#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>

#define THERMIA_ADDRESS 0x2Eu
#define THERMIA_IDLE 0xFFu
#define THERMIA_PING_TIMEOUT_US INT64_C(1000000)
#define THERMIA_POLL_COUNT 94u
#define THERMIA_PRIORITY_COUNT 4u
#define THERMIA_DISCOVERY_GROUP 4u
#define THERMIA_MAX_TRIES 50u // default, configurable 1..255

typedef struct {
    uint8_t address;
    bool valid;
    uint16_t raw, min_unsigned, max_unsigned;
    int16_t min_signed, max_signed;
    uint32_t requests, replies, matched, exhausted, changes;
    int64_t first_request_us, last_request_us, first_reply_us, last_reply_us, last_change_us;
} thermia_register_t;

typedef struct {
    thermia_register_t registers[THERMIA_POLL_COUNT];
    uint8_t index, next_discovery, tries, retry_budget;
    bool prepared, ping_seen;
    int64_t last_ping_us, link_start_us;
    uint32_t pings, boot_pings, reads, idle_reads, requests, data_frames, unexpected, malformed, exhausted, cycles;
} thermia_protocol_t;

void thermia_init(thermia_protocol_t *p);
void thermia_set_retry_budget(thermia_protocol_t *p, uint8_t budget);
void thermia_receive(thermia_protocol_t *p, const uint8_t *data, size_t len, int64_t now_us);
uint8_t thermia_prepare_read(const thermia_protocol_t *p, int64_t now_us);
void thermia_read_loaded(thermia_protocol_t *p, uint8_t byte, int64_t now_us);
bool thermia_link_up(const thermia_protocol_t *p, int64_t now_us);
int16_t thermia_signed(uint16_t raw);
const char *thermia_observation(const thermia_register_t *r);
uint32_t thermia_expected_scl(bool simulator);
uint32_t thermia_byte_time_us(bool simulator);
