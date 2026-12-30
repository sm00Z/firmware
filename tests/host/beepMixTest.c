// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The sm00Z Authors
// A beep while the P25 voice stream runs, down to what the speaker plays: core/radio/beep.c mixed into
// core/p25/p25Voice.c over a model of the queue in platform/hrc7000/audio_pcm.c. Turning the speaker route on or off
// empties that queue, the block being filled included, and the first two blocks wait in it, so a beep that starts with
// the route or ends with it is lost.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "p25/p25Voice.h"
#include "radio/beep.h"

static int failures, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { failures++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

#define SLOTS	4u
#define PRIME	2u
static int16_t q[SLOTS][AUDIO_BLOCK_SAMPLES];
static unsigned head, tail, gen;
static bool primed, routed;
static audio_block_cb_t cb;

static void drop(void) { head = tail = 0; primed = false; gen++; }
static bool start(audio_block_cb_t c, void *ctx) { (void)ctx; cb = c; drop(); return true; }
static void stop(void) { cb = NULL; }
static void speaker(bool on) { if (on != routed) drop(); routed = on; }
static void warm(bool on) { (void)on; }
static const hal_audio_t audio = { .start = start, .stop = stop, .speaker_pcm = speaker, .speaker_lead_ms = 100,
				   .speaker_warm = warm, .speaker_hang_s = 6, .speaker_warm_beeps = true };

static uint32_t now;
static unsigned heard;		// samples other than 0 the speaker played

// 20 ms: the callback fills a block, the queue plays one
static void tick(void)
{
	static const int16_t mic[AUDIO_BLOCK_SAMPLES];
	if (cb != NULL) {
		unsigned g = gen, h = head;
		cb(mic, q[h], NULL);
		if (g == gen && (h + 1u) % SLOTS != tail)
			head = (h + 1u) % SLOTS;
		if (!primed && (head + SLOTS - tail) % SLOTS >= PRIME)
			primed = true;
		if (routed && primed && tail != head) {
			for (int i = 0; i < AUDIO_BLOCK_SAMPLES; i++)
				heard += q[tail][i] != 0;
			tail = (tail + 1u) % SLOTS;
		}
	}
	now += 20;
	beep_service(p25VoiceStreaming(), now);
}

static unsigned press(uint8_t ms, unsigned wait_ms)
{
	beep_seg_t s = { 700, ms };
	heard = 0;
	beep_play_custom(&s, 1, 17, p25VoiceStreaming());
	for (unsigned t = 0; t < wait_ms; t += 20)
		tick();
	return heard;
}

int main(void)
{
	static p25_voice_mem_t mem;
	static const uint8_t len[] = { 6, 20, 40 };	// click, soft beep, beep

	beep_init(&audio);
	p25VoiceInit(&audio);
	p25VoiceSetMixer(beep_mix);
	p25VoiceBegin(&mem, P25_VOICE_FRAMES);
	for (int call = 0; call < 2; call++) {		// before the first call, and after it
		if (call == 1) {
			const p25_engine_hooks_t *hk = p25VoiceHooks();
			hk->rx_start(NULL, NULL);
			hk->rx_end(NULL);
			p25VoicePoll();
			CHECK(p25VoiceStreaming(), "no voice stream");
		}
		for (int i = 0; i < 3; i++) {
			unsigned all = len[i] * 8u * 9u / 10u;	// a few samples of a sine are 0
			for (int t = 0; t < 400; t++)
				tick();		// 8 s: the amplifier is off again
			unsigned cold = press(len[i], 400), then = press(len[i], 400), fast = press(len[i], 100);
			printf("%s, %2u ms: cold %3u, next %3u, quick %3u of %u samples\n", call ? "after a call " : "before a call",
			       len[i], cold, then, fast, len[i] * 8u);
			CHECK(cold >= all && then >= all && fast >= all, "a beep was cut");
			for (int t = 0; t < 20; t++)
				tick();
			CHECK(!routed && !beep_busy(), "the speaker stayed on");
		}
	}
	// A press at every moment around a call's end: the call turns the speaker off, not under the beep
	const p25_engine_hooks_t *hk = p25VoiceHooks();
	for (int at = 0; at < 30; at++) {
		static const uint8_t f[P25_IMBE_BYTES];
		hk->rx_start(NULL, NULL);
		for (int i = 0; i < P25_VOICE_FRAMES; i++)
			hk->rx_voice(f, IMBE_ERRS_LOST, NULL);	// nothing to decode: a silent call
		hk->rx_end(NULL);
		for (int t = 0; t < at; t++)
			tick();
		CHECK(press(20, 600) >= 144, "a beep %d blocks into a call was cut: %u", at, heard);
		CHECK(!routed, "the speaker stayed on after the call");
	}
	printf("%d checks, %d failed\n", checks, failures);
	return failures != 0;
}
