#pragma once
#include <stdbool.h>
#include <stdint.h>
void registers_init(void);
bool registers_read(unsigned address, unsigned count, uint16_t *out);
bool registers_write(unsigned address, unsigned count, const uint16_t *values);
