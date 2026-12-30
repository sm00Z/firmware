// SPDX-License-Identifier: MIT
// Copyright (c) 2026 The RadioFoundry Authors
#ifndef FEC_IMBE88_H
#define FEC_IMBE88_H
#include <stdint.h>

#define FEC_IMBE88_BYTES 11
// Eight systematic Golay/Hamming words, including whitening, before the mode's air interleaver.
// Decode returns the total corrections in bits 0–3, C0 corrections in 4–5, and C4 correction in bit 6.
void fec_imbe88_encode(const uint8_t imbe[FEC_IMBE88_BYTES], uint32_t words[8]);
uint8_t fec_imbe88_decode(const uint32_t words[8], uint8_t imbe[FEC_IMBE88_BYTES]);
// Where each bit of a frame's 72 dibits comes from (TIA-102.BAAA-A table 5-1): code word in bits 7-5, its bit number in
// bits 4-0. Two entries per symbol: bit 1, then bit 0
extern const uint8_t fec_imbe88_map[144];
#define FEC_IMBE88_AIR_BYTES 18
// A frame whose 144 bits lie in one piece (YSF's VW)
uint8_t fec_imbe88_get(const uint8_t air[FEC_IMBE88_AIR_BYTES], uint8_t imbe[FEC_IMBE88_BYTES]);
#endif
