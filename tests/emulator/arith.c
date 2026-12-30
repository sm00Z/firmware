// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The sm00Z Authors
// The emulator's own test: the same sums on this computer and, compiled for the radio's processor, in emu.c. Each group of operations
// leaves one number, and arith.py compares them. An instruction the emulator reads wrong shows here and not as a fault of the radio
#include <stdint.h>
#ifndef __csky__
#include <stdio.h>
#endif
#define GROUPS 17
#define ROUNDS 1500
typedef uint32_t u32;
typedef uint64_t u64;
volatile u32 result[GROUPS];
volatile u32 done;
static u32 seed;
static u32 table[64];
static uint8_t bytes[256];
static uint16_t halves[128];

#define NI __attribute__((noinline))
static NI u32 rnd(void)
{
	seed ^= seed << 13;
	seed ^= seed >> 17;
	return seed ^= seed << 5;
}
// Operands of every width, small and large, and the edges
static NI u32 op32(void)
{
	static const u32 edge[] = { 0, 1, 2, 0x7F, 0x80, 0xFF, 0x7FFF, 0x8000, 0xFFFF, 0x7FFFFFFF, 0x80000000u, 0xFFFFFFFFu, 0xFFFFFFFEu, 56, 0xFFFFFFC8u, 31 };
	u32 r = rnd();
	return r & 7 ? rnd() >> (r >> 27) : edge[r >> 28];
}
static NI u64 op64(void)
{
	u64 h = op32();
	u32 r = rnd();
	return r & 3 ? h << 32 | op32() : r & 4 ? op32() : (u64)(int64_t)(int32_t)op32();
}
static NI void mix(unsigned g, u32 v)
{
	result[g] = (result[g] ^ v) * 0x01000193u + (v >> 11);
}
static NI void mix64(unsigned g, u64 v)
{
	mix(g, (u32)v);
	mix(g, (u32)(v >> 32));
}

static NI u64 add64(u64 a, u64 b) { return a + b; }
static NI u64 sub64(u64 a, u64 b) { return a - b; }
static NI u64 neg64(u64 a) { return -a; }
static NI u64 three64(u64 a, u64 b, u64 c) { return (a - b) ^ (b + c) ^ (c - a) ^ (a + 1) ^ (b - 1); }
static NI int64_t mag64(int64_t a) { return a < 0 ? -a : a; }
static NI u64 mul64(u64 a, u64 b) { return a * b; }
static NI int64_t mulw(int32_t a, int32_t b) { return (int64_t)a * b; }
static NI int64_t div64(int64_t a, int64_t b) { return a / b; }
static NI int64_t mod64(int64_t a, int64_t b) { return a % b; }
static NI int64_t div64k(int64_t a) { return a / 56 - a / 30 + a / 12 - a / 2 + a / -7; }
static NI u64 shl(u64 a, u32 n) { return a << n; }
static NI u64 shr(u64 a, u32 n) { return a >> n; }
static NI int64_t sar(int64_t a, u32 n) { return a >> n; }
static NI u32 cmp64(int64_t a, int64_t b) { return (a < b) | (a > b) << 1 | ((u64)a < (u64)b) << 2 | (a == b) << 3 | ((u64)a <= (u64)b) << 4; }
static NI u32 bits(u32 a, u32 b)
{
	return (a & ~b) ^ ~(a | b) ^ (a << (b & 31)) ^ (a >> (b & 31)) ^ (u32)((int32_t)a >> (b & 31)) ^ (a << (b & 31) | a >> (-b & 31))
	       ^ __builtin_bswap32(a) ^ (a ? (u32)__builtin_clz(a) : 32) ^ (a & 0xFFFF00FFu) ^ (b | 0x10000u) ^ (a & ~0x4000u);
}
static NI u32 fields(u32 a, u32 b)
{
	struct { u32 a : 5, b : 11, c : 9, d : 7; } s;
	struct { int32_t a : 5, b : 11, c : 9, d : 7; } t;
	__builtin_memcpy(&s, &a, 4);
	s.b = b;
	s.d = b >> 9;
	__builtin_memcpy(&t, &s, 4);
	__builtin_memcpy(&a, &s, 4);
	return a ^ (u32)(t.a * 3 + t.b * 5 + t.c * 7 + t.d * 11) ^ (u32)(int32_t)(int8_t)b ^ (u32)(int32_t)(int16_t)a ^ (uint8_t)a ^ (uint16_t)b;
}
static NI u32 compare(u32 a, u32 b)
{
	int32_t x = (int32_t)a, y = (int32_t)b;
	u32 r = 0;
	r += a >= b;
	r = r * 2 + (x < y);
	r = r * 2 + (a != b);
	r = r * 2 + (x >= 0);
	r = r * 2 + (x > 0);
	r = r * 2 + (x <= 0);
	r = r * 2 + (y < 0);
	r = r * 2 + (a >= 26);
	r = r * 2 + (x < 300);
	r = r * 2 + (a != 255);
	if (a & 1u << 19)
		r++;
	r = (x > y ? r + 3 : r - 3);
	r = (a == b ? 77 : r);
	return r;
}
static NI u32 loops(const u32 *t, unsigned n)
{
	u32 s = 0;
	for (unsigned i = 0; i < n; i++)
		s += t[i] ^ (s << 3 | s >> 29);
	return s;
}
static NI int32_t mac16(const uint16_t *h, unsigned n)
{
	int32_t s = 0;
	for (unsigned i = 0; i + 8 < n; i++)
		s += (int16_t)h[i] * (int16_t)h[i + 8] >> 4;
	return s;
}
static NI u32 memory(u32 a)
{
	unsigned i = a & 63;
	table[i] = a;
	table[(i + 5) & 63] += a >> 3;
	halves[a >> 7 & 127] = (uint16_t)a;
	bytes[a >> 14 & 255] = (uint8_t)(a >> 5);
	return table[a >> 9 & 63] + halves[a >> 3 & 127] + (u32)(int32_t)(int16_t)halves[(a >> 5 & 126) + 1] + bytes[a >> 11 & 255]
	       + (u32)(int32_t)(int8_t)bytes[(a >> 4 & 254) + 1];
}
static NI u32 floats(u32 a, u32 b)
{
	float x = (float)(int32_t)a, y = (float)(b >> 5) + 0.5f, z = x / y;
	double d = (double)x * 0.001 + (double)y;
	if (z > 1e9f)
		z = 1e9f;
	if (z < -1e9f)
		z = -1e9f;
	return (u32)(int32_t)z ^ (u32)(int64_t)(d * 16) ^ (u32)(x < y) << 9;
}

// Forms the compiler picks only now and then, by name
static NI u32 rare(u32 a, u32 b)
{
#ifdef __csky__
	u32 r, s, k = b & 31;
	__asm__("and %0, %1, %2" : "=r"(s) : "r"(a), "r"(b));
	r = s;
	__asm__("mov %0, %1\n andn %0, %2" : "=&r"(s) : "r"(a), "r"(b));
	r = r * 5 + s;
	__asm__("bclri %0, %1, 14" : "=r"(s) : "r"(a));
	r = r * 5 + s;
	__asm__("bseti %0, %1, 17" : "=r"(s) : "r"(a));
	r = r * 5 + s;
	__asm__("ixw %0, %1, %2" : "=r"(s) : "r"(a), "r"(b));
	r = r * 5 + s;
	__asm__("mulsh %0, %1, %2" : "=r"(s) : "r"(a), "r"(b));
	r = r * 5 + s;
	__asm__("mov %0, %1\n rotl %0, %2" : "=&r"(s) : "r"(a), "r"(k));
	r = r * 5 + s;
	__asm__("cmphs %0, %0\n addc %0, %1, %2" : "=&r"(s) : "r"(a), "r"(b) : "cc");
	r = r * 5 + s;
	__asm__("cmplt %0, %0\n subc %0, %1, %2" : "=&r"(s) : "r"(a), "r"(b) : "cc");
	r = r * 5 + s;
	__asm__("str.h %1, (%2, %3 << 0)" : "=m"(halves) : "r"(a), "r"(halves), "r"(b & 254) : "memory");
	__asm__("ldr.h %0, (%1, %2 << 1)" : "=r"(s) : "r"(halves), "r"(b >> 1 & 127) : "memory");
	return r * 5 + s;
#else
	u32 k = b & 31, r = a & b;
	r = r * 5 + (a & ~b);
	r = r * 5 + (a & ~(1u << 14));
	r = r * 5 + (a | 1u << 17);
	r = r * 5 + (a + (b << 2));
	r = r * 5 + (u32)((int32_t)(int16_t)a * (int16_t)b);
	r = r * 5 + (k ? a << k | a >> (32 - k) : a);
	r = r * 5 + (a + b + 1);
	r = r * 5 + (a - b - 1);
	halves[b >> 1 & 127] = (uint16_t)a;
	return r * 5 + (uint16_t)a;
#endif
}

static u32 (*volatile through)(u32, u32) = rare;	// (called by its address: jsr)

int main(void)
{
#ifdef __csky__
	through = rare;
#endif
	seed = 0x1234567u;	// (nothing loads the test's data section)
	for (unsigned i = 0; i < ROUNDS; i++) {
		u32 a = op32(), b = op32();
		u64 c = op64(), d = op64(), e = op64();
		mix64(0, add64(c, d));
		mix64(1, sub64(c, d));
		mix64(2, neg64(c) ^ (u64)mag64((int64_t)(d >> 1)));
		mix64(3, three64(c, d, e));
		mix64(4, mul64(c, d));
		mix64(5, (u64)mulw((int32_t)a, (int32_t)b));
		if (d != 0 && !((int64_t)c == INT64_MIN && (int64_t)d == -1)) {
			mix64(6, (u64)div64((int64_t)c, (int64_t)d));
			mix64(6, (u64)mod64((int64_t)c, (int64_t)d));
			mix64(6, c / d ^ c % d);
		}
		mix64(7, (u64)div64k((int64_t)(c >> 3)));
		mix64(8, shl(c, a & 63) ^ shr(d, b & 63) ^ (u64)sar((int64_t)e, a >> 8 & 63));
		mix(9, cmp64((int64_t)c, (int64_t)d) + cmp64((int64_t)c, (int64_t)c));
		mix(10, bits(a, b));
		mix(11, fields(a, b));
		mix(12, compare(a, b) + compare(b, a) * 3 + compare(a, a));
		if (b != 0 && !(a == 0x80000000u && b == ~0u))
			mix(13, a / b ^ a % b ^ (u32)((int32_t)a / (int32_t)b) ^ (u32)((int32_t)a % (int32_t)b) ^ a / 10 ^ a % 7);
		mix(14, memory(a) + memory(b));
		if (!(i & 31))
			mix(14, loops(table, 64) + (u32)mac16(halves, 128));
		mix(15, floats(a, b));
		mix(16, through(a, b));
	}
	done = 1;
#ifndef __csky__
	for (unsigned g = 0; g < GROUPS; g++)
		printf("%08x\n", (unsigned)result[g]);
	return 0;
#else
	for (;;)
		;
#endif
}
