// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The sm00Z Authors
// The whole square root of a 64-bit number, without a library's. Each file that uses it brings it along, the linker keeps one
#ifndef ROOT64_H
#define ROOT64_H

#include <stdint.h>

uint32_t root64(uint64_t v);

__attribute__((weak, noinline)) uint32_t root64(uint64_t v)
{
	uint64_t r = 0, b = (uint64_t)1 << 62;
	while (b > v)
		b >>= 2;
	for (; b != 0; b >>= 2) {
		if (v >= r + b) {
			v -= r + b;
			r = (r >> 1) + b;
		} else {
			r >>= 1;
		}
	}
	return (uint32_t)r;
}
#endif
