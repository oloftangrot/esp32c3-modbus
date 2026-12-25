#include "thermia_protocol.h"
#include <string.h>

// The first four entries are the existing ZHA sensors. The remaining entries
// are the distinct known_poll=yes addresses from docs/register_map.csv.
// No reset, excluded, write-command or arbitrary scan addresses are allowed.
static const uint8_t addresses[] = {
    0x00, 0x05, 0x06, 0x07, 0x01, 0x02, 0x03, 0x04,
    0x08, 0x09, 0x0A, 0x0B, 0x0C, 0x0D, 0x0E, 0x0F,
    0x10, 0x11, 0x12, 0x13, 0x14, 0x15, 0x16, 0x17,
    0x18, 0x19, 0x1A, 0x1B, 0x1C, 0x1D, 0x1E, 0x1F,
    0x20, 0x32, 0x33, 0x34, 0x35, 0x36, 0x37, 0x38,
    0x39, 0x3A, 0x3B, 0x3C, 0x3D, 0x3E, 0x3F, 0x40,
    0x41, 0x42, 0x43, 0x44, 0x45, 0x46, 0x47, 0x48,
    0x49, 0x4A, 0x4B, 0x4C, 0x4D, 0x4E, 0x4F, 0x50,
    0x51, 0x52, 0x53, 0x54, 0x57, 0x5B, 0x5C, 0x5D,
    0x5E, 0x5F, 0x60, 0x61, 0x62, 0x63, 0x64, 0x65,
    0x66, 0x67, 0x68, 0x69, 0x6A, 0x6B, 0x6C, 0x6D,
    0x6E, 0x6F, 0x70, 0x71, 0x72, 0x73,
};
_Static_assert(sizeof(addresses) == THERMIA_POLL_COUNT, "Known register count");

void thermia_init(thermia_protocol_t *p)
{
    memset(p, 0, sizeof(*p));
    for (size_t i = 0; i < THERMIA_POLL_COUNT; i++) p->registers[i].address = addresses[i];
    p->next_discovery = THERMIA_PRIORITY_COUNT;
    p->retry_budget = THERMIA_MAX_TRIES;
}
void thermia_set_retry_budget(thermia_protocol_t *p, uint8_t budget)
{
    p->retry_budget = budget ? budget : 1;
}

// Poll 4 priority temperatures, then 4 discovery registers, repeat.
// A cycle counts a full pass over the 90 discovery addresses, not every ping.
static void advance(thermia_protocol_t *p)
{
    if (p->index < THERMIA_PRIORITY_COUNT - 1) {
        p->index++;
    } else if (p->index == THERMIA_PRIORITY_COUNT - 1) {
        p->index = p->next_discovery;
    } else {
        p->next_discovery = p->index + 1;
        if (p->next_discovery == THERMIA_POLL_COUNT) {
            p->next_discovery = THERMIA_PRIORITY_COUNT;
            p->cycles++;
        }
        p->index = (p->next_discovery - THERMIA_PRIORITY_COUNT) % THERMIA_DISCOVERY_GROUP == 0
            ? 0 : p->next_discovery;
    }
    p->tries = 0;
    p->prepared = false;
}
bool thermia_link_up(const thermia_protocol_t *p, int64_t now_us)
{
    return p->ping_seen && now_us >= p->last_ping_us &&
        now_us - p->last_ping_us < THERMIA_PING_TIMEOUT_US;
}
int16_t thermia_signed(uint16_t raw)
{
    return (int16_t)(raw <= INT16_MAX ? (int32_t)raw : (int32_t)raw - 65536);
}
static void record_reply(thermia_register_t *r, uint16_t raw, int64_t now_us)
{
    int16_t signed_raw = thermia_signed(raw);
    if (!r->valid) {
        r->first_reply_us = now_us;
        r->min_unsigned = r->max_unsigned = raw;
        r->min_signed = r->max_signed = signed_raw;
        r->last_change_us = now_us;
    } else {
        if (raw != r->raw) {
            r->changes++;
            r->last_change_us = now_us;
        }
        if (raw < r->min_unsigned) r->min_unsigned = raw;
        if (raw > r->max_unsigned) r->max_unsigned = raw;
        if (signed_raw < r->min_signed) r->min_signed = signed_raw;
        if (signed_raw > r->max_signed) r->max_signed = signed_raw;
    }
    r->raw = raw;
    r->valid = true;
    r->replies++;
    r->last_reply_us = now_us;
}
void thermia_receive(thermia_protocol_t *p, const uint8_t *data, size_t len, int64_t now_us)
{
    if (len == 1 && (data[0] == 0xFD || data[0] == 0xFE)) {
        p->pings++;
        if (data[0] == 0xFD) p->boot_pings++;
        if (!thermia_link_up(p, now_us)) {
            p->link_start_us = now_us;
            // Do not count loss of the bus as an exhausted register attempt.
            p->tries = 0;
        }
        p->last_ping_us = now_us;
        p->ping_seen = true;
        if (p->tries >= p->retry_budget) {
            p->exhausted++;
            p->registers[p->index].exhausted++;
            advance(p);
        }
        p->prepared = true;
        return;
    }
    if (len == 3 && data[0] <= 0x7F) {
        p->data_frames++;
        for (size_t i = 0; i < THERMIA_POLL_COUNT; i++) {
            if (p->registers[i].address != data[0]) continue;
            thermia_register_t *r = &p->registers[i];
            record_reply(r, (uint16_t)data[1] | ((uint16_t)data[2] << 8), now_us);
            if (i == p->index && p->tries != 0 && thermia_link_up(p, now_us)) {
                r->matched++;
                advance(p);
            } else p->unexpected++;
            return;
        }
        p->unexpected++;
    } else {
        p->malformed++;
    }
}
uint8_t thermia_prepare_read(const thermia_protocol_t *p, int64_t now_us)
{
    return p->prepared && thermia_link_up(p, now_us)
        ? p->registers[p->index].address : THERMIA_IDLE;
}
void thermia_read_loaded(thermia_protocol_t *p, uint8_t byte, int64_t now_us)
{
    p->reads++;
    p->prepared = false;
    if (byte == THERMIA_IDLE) {
        p->idle_reads++;
    } else if (byte == p->registers[p->index].address) {
        thermia_register_t *r = &p->registers[p->index];
        if (!r->requests) r->first_request_us = now_us;
        r->last_request_us = now_us;
        r->requests++;
        p->requests++;
        if (p->tries < p->retry_budget) p->tries++;
    } else {
        p->unexpected++;
    }
}
const char *thermia_observation(const thermia_register_t *r)
{
    if (r->valid) {
        if (r->exhausted) return "intermittent";
        if (!r->requests) return "unsolicited";
        return "received_unknown";
    }
    if (!r->requests) return "never_tried";
    return r->exhausted ? "no_response_observed" : "pending";
}
uint32_t thermia_expected_scl(bool simulator) { return simulator ? 100000u : 20000u; }
uint32_t thermia_byte_time_us(bool simulator) { return 9000000u / thermia_expected_scl(simulator); }
