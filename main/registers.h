#pragma once
#include <stdbool.h>
#include <stdint.h>
void registers_init(void);
bool registers_read(unsigned address, unsigned count, uint16_t *out);
bool registers_write(unsigned address, unsigned count, const uint16_t *values);

// Modbus result: 0 success, 2 invalid address, 4 unavailable.
unsigned registers_read_status(unsigned address, unsigned count, uint16_t *out);
void registers_receive(unsigned address, uint16_t value);
void registers_link(bool up);
