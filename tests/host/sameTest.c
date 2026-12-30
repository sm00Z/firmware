// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The sm00Z Authors
// Weather alerts (core/weather/same.c): whole transmissions through every fault a receiver's audio may have, headers
// that must be refused, more than an hour of sound that is no alert, and how much is read in how much noise.
//   ./sameTest [runs]	how many messages for each figure of the table (40)
#include <stdbool.h>
#include "same_signal.h"
#include "weather/same.h"
#include "weather/same_events.h"

static int checks, failures;
#define CHECK(c) do { checks++; if (!(c)) { failures++; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

#define HEADER	"ZCZC-WXR-TOR-099001-099003+0045-1231845-KXYZ/NWS-"

typedef struct {
	int messages, ends, alarms;
	size_t message_at;	// samples, the last one's
	same_msg_t msg, first;
} heard_t;

static same_t dec;

static void hear(const sig_t *s, size_t from, size_t block, heard_t *h)
{
	for (size_t at = from; at < s->n;) {
		size_t n = s->n - at < block ? s->n - at : block;
		const int16_t *p = s->pcm + at;
		at += n;
		while (n > 0) {
			same_ev_t ev;
			size_t k = same_feed(&dec, p, n, &ev);
			CHECK(k > 0 && k <= n);
			if (k == 0 || k > n)
				return;
			p += k;
			n -= k;
			CHECK(ev != SAME_EV_NONE || n == 0);
			if (ev == SAME_EV_MESSAGE) {
				h->msg = dec.u.msg;
				if (h->messages++ == 0)
					h->first = h->msg;
				h->message_at = (size_t)(p - s->pcm);
			}
			h->ends += ev == SAME_EV_END;
			h->alarms += ev == SAME_EV_ALARM;
		}
	}
}

static heard_t hear_new(const sig_t *s, size_t block)
{
	heard_t h = { 0 };
	same_init(&dec);
	hear(s, 0, block, &h);
	return h;
}

static bool is_header(const same_msg_t *m)
{
	return !strcmp(m->org, "WXR") && !strcmp(m->event, "TOR") && m->n_loc == 2 && m->loc[0] == 99001 &&
	       m->loc[1] == 99003 && m->minutes == 45 && m->day == 123 && m->hour == 18 && m->minute == 45;
}

// Header, alarm tone, voice, end
static void whole(sig_t *s, const char *header)
{
	sig_silence(s, 0.5);
	sig_three(s, header);
	sig_tone(s, 1050, 0, 8);
	sig_silence(s, 1);
	sig_speech(s, 5);
	sig_silence(s, 1);
	sig_three(s, "NNNN");
}

static void faults(void)
{
	static const struct {
		const char *name;
		sig_cfg_t c;
	} t[] = {
		{ "clean", { .snr_db = SIG_CLEAN, .level = 8000 } },
		{ "noise, 3 dB", { .snr_db = 3, .level = 8000 } },
		{ "noise of a discriminator, 3 dB", { .snr_db = 3, .fm_noise = true, .level = 8000 } },
		{ "300-3000 Hz", { .snr_db = 12, .narrow = true, .level = 8000 } },
		{ "falling 6 dB an octave", { .snr_db = 12, .tilt = SIG_TILT_FALLING, .narrow = true, .level = 8000 } },
		{ "rising 6 dB an octave", { .snr_db = 12, .tilt = SIG_TILT_RISING, .narrow = true, .level = 8000 } },
		{ "clock +0.1 %", { .snr_db = 12, .clock_ppm = 1000, .level = 8000 } },
		{ "clock -0.1 %", { .snr_db = 12, .clock_ppm = -1000, .level = 8000 } },
		{ "clock +0.25 %", { .snr_db = 12, .clock_ppm = 2500, .level = 8000 } },
		{ "very low", { .snr_db = 15, .level = 40 } },
		{ "full", { .snr_db = 15, .level = 32000 } },
		{ "clipped to a square", { .snr_db = 12, .clip = 0.3, .level = 30000 } },
		{ "twice too loud", { .snr_db = 12, .level = 65000 } },
		{ "DC 6000", { .snr_db = 12, .dc = 6000, .level = 4000 } },
		{ "DC -20000", { .snr_db = 12, .dc = -20000, .level = 3000 } },
		{ "1 bit in 100 turned", { .snr_db = 12, .bit_errors = 0.01, .level = 8000 } },
		{ "tones from a quarter turn", { .snr_db = 12, .phase = 0.25, .level = 8000 } },
		{ "tones upside down", { .snr_db = 12, .phase = 0.5, .level = 8000 } },
		{ "first burst lost", { .snr_db = 8, .drop = 1, .level = 8000 } },
		{ "second burst lost", { .snr_db = 8, .drop = 2, .level = 8000 } },
		{ "third burst lost", { .snr_db = 8, .drop = 4, .level = 8000 } },
		{ "one burst left", { .snr_db = 20, .drop = 5, .level = 8000 } },
		{ "all of it", { .snr_db = 6, .fm_noise = true, .tilt = SIG_TILT_FALLING, .narrow = true, .clock_ppm = -700,
				 .dc = 900, .clip = 1.2, .drop = 2, .level = 2500 } },
	};
	for (size_t k = 0; k < sizeof t / sizeof t[0]; k++) {
		int read = 0;
		for (unsigned r = 0; r < 8; r++) {
			sig_t s = { 0 };
			sig_init(&s, t[k].c, 100 * k + r);
			whole(&s, HEADER);
			heard_t h = hear_new(&s, 160);
			read += h.messages == 1 && is_header(&h.msg);
			CHECK(h.messages <= 1);
			CHECK(h.messages == 0 || is_header(&h.msg));
			CHECK(h.ends == 1);
			CHECK(h.alarms == 1);
			sig_free(&s);
		}
		printf("# %-32s %d of 8 read\n", t[k].name, read);
		CHECK(read >= (t[k].c.bit_errors > 0 ? 5 : 8));
	}
}

static void blocks(void)
{
	sig_t s = { 0 };
	sig_cfg_t c = SIG_DEFAULT;
	c.snr_db = 4;
	sig_init(&s, c, 7);
	sig_silence(&s, 0.2);
	sig_three(&s, HEADER);
	sig_three(&s, "NNNN");
	heard_t one = hear_new(&s, 1);
	CHECK(one.messages == 1 && one.ends == 1 && is_header(&one.msg));
	bool same = true;
	for (size_t b = 2; b <= 4096; b += b < 170 ? 1 : 97) {
		heard_t h = hear_new(&s, b);
		same &= h.messages == 1 && h.ends == 1 && h.message_at == one.message_at && !memcmp(&h.msg, &one.msg, sizeof h.msg);
	}
	heard_t h = hear_new(&s, 4096);
	same &= h.messages == 1 && h.message_at == one.message_at;
	CHECK(same);
	sig_free(&s);
}

static void content(void)
{
	sig_t s = { 0 };
	// Early: a clean first burst is enough, and the message is there with its last character
	sig_init(&s, SIG_DEFAULT, 1);
	sig_burst(&s, HEADER, true);
	size_t end = s.n;
	sig_silence(&s, 1);
	sig_burst(&s, HEADER, true);
	sig_silence(&s, 1);
	heard_t h = hear_new(&s, 160);
	CHECK(h.messages == 1 && h.message_at <= end + 40);
	CHECK(h.msg.sure == SAME_SURE_SINGLE && h.msg.bursts == 1 && !h.msg.repeat);
	CHECK(!strcmp(h.msg.station, "KXYZ/NWS"));
	sig_free(&s);

	// Every number of locations, clean and in noise
	for (unsigned n = 1; n <= SAME_LOC_MAX; n++) {
		char text[300] = "ZCZC-CIV-EVI";
		for (unsigned k = 0; k < n; k++)
			sprintf(text + strlen(text), "-%06u", (k * 111111u + 99001u * n) % 1000000u);
		strcat(text, "+9930-3662359-KXYZ/FM -");
		for (unsigned noisy = 0; noisy < 2; noisy++) {
			sig_cfg_t c = SIG_DEFAULT;
			c.snr_db = noisy ? 4 : SIG_CLEAN;
			sig_init(&s, c, n);
			sig_silence(&s, 0.3);
			sig_three(&s, text);
			h = hear_new(&s, 160);
			CHECK(h.messages == 1 && h.msg.n_loc == n);
			CHECK(!strcmp(h.msg.org, "CIV") && !strcmp(h.msg.event, "EVI"));
			CHECK(h.msg.minutes == 99 * 60 + 30 && h.msg.day == 366 && h.msg.hour == 23 && h.msg.minute == 59);
			bool all = true;
			for (unsigned k = 0; k < n; k++)
				all &= h.msg.loc[k] == (k * 111111u + 99001u * n) % 1000000u;
			CHECK(all);
			sig_free(&s);
		}
	}

	// Every known event, and codes the list doesn't have
	for (unsigned k = 0; k < same_event_count + 3u; k++) {
		const char *code = k < same_event_count ? same_events[k].code : k == same_event_count ? "QQW" : k == same_event_count + 1u ? "XJA" : "ZKE";
		char text[80];
		sprintf(text, "ZCZC-EAS-%s-099001+0015-0010000-KXYZ    -", code);
		sig_cfg_t c = SIG_DEFAULT;
		c.snr_db = 12;
		sig_init(&s, c, k);
		sig_three(&s, text);
		h = hear_new(&s, 160);
		CHECK(h.messages == 1 && !strcmp(h.msg.event, code) && !strcmp(h.msg.station, "KXYZ    "));
		sig_free(&s);
	}
}

// Three bursts, each with another third of its header gone: none can be read, together they can. The noise in the gap
// is the channel's own, or as loud as a discriminator's with no signal
static void damaged(void)
{
	static const double loud[] = { 0, 1200, 4000 };
	for (unsigned l = 0; l < 3; l++) {
		int none = 0, read = 0;
		for (unsigned r = 0; r < 20; r++) {
			sig_t s = { 0 };
			sig_cfg_t c = SIG_DEFAULT;
			c.snr_db = 10;
			sig_init(&s, c, 900 + r);
			sig_silence(&s, 0.3);
			size_t at[4];
			for (unsigned k = 0; k < 3; k++) {
				at[k] = s.n;
				sig_burst(&s, HEADER, true);
				double part = (double)(s.n - at[k]) / 65;	// a character
				size_t from = at[k] + (size_t)((21 + 14 * k) * part), to = from + (size_t)(14 * part);
				for (size_t j = from; j < to; j++)
					s.pcm[j] = (int16_t)lrint(loud[l] * sig_gauss(&s));
				sig_silence(&s, 1);
			}
			heard_t h = hear_new(&s, 160);
			CHECK(h.messages == 0 || is_header(&h.msg));
			read += h.messages == 1 && h.msg.bursts == 3;
			for (unsigned k = 0; k < 3; k++) {	// each one alone
				sig_t one = s;
				one.pcm = s.pcm + at[k];
				one.n = (k < 2 ? at[k + 1] : s.n) - at[k];
				h = hear_new(&one, 160);
				none += h.messages == 0;
			}
			sig_free(&s);
		}
		printf("# three damaged bursts, noise of %.0f in the gaps: %d of 20 read together, %d of 60 not read alone\n",
		       loud[l], read, none);
		CHECK((read >= 18 || l == 2) && none == 60);
	}
}

static void refused(void)
{
	static const char *const bad[] = {
		"ZCZC-XYZ-TOR-099001+0030-1231845-KXYZ/NWS-",	// no such originator
		"ZCZC-WXS-TOR-099001+0030-1231845-KXYZ/NWS-",	// one bit from one
		"ZCZC-WXR-T1R-099001+0030-1231845-KXYZ/NWS-",	// a digit in the event
		"ZCZC-WXR-tor-099001+0030-1231845-KXYZ/NWS-",
		"ZCZC-WXR-TOR+0030-1231845-KXYZ/NWS-",		// no location
		"ZCZC-WXR-TOR-09900+0030-1231845-KXYZ/NWS-",	// five digits
		"ZCZC-WXR-TOR-0990011+0030-1231845-KXYZ/NWS-",
		"ZCZC-WXR-TOR-09A001+0030-1231845-KXYZ/NWS-",
		"ZCZC-WXR-TOR-099001-0030-1231845-KXYZ/NWS-",	// no plus
		"ZCZC-WXR-TOR-099001+0031-1231845-KXYZ/NWS-",	// 31 minutes
		"ZCZC-WXR-TOR-099001+0075-1231845-KXYZ/NWS-",
		"ZCZC-WXR-TOR-099001+0030-0001845-KXYZ/NWS-",	// day 0
		"ZCZC-WXR-TOR-099001+0030-3671845-KXYZ/NWS-",
		"ZCZC-WXR-TOR-099001+0030-1232445-KXYZ/NWS-",	// hour 24
		"ZCZC-WXR-TOR-099001+0030-1231860-KXYZ/NWS-",
		"ZCZC-WXR-TOR-099001+0030-1231845-KXYZ/NW-",	// a short name
		"ZCZC WXR TOR 099001 0030 1231845 KXYZ/NWS ",
		"ZCZC-WXR-TOR-099001+0030-1231845",
		"ZCZC-WXR-TOR-",
		"ZCZC",
		"NNNZ",
	};
	for (size_t k = 0; k < sizeof bad / sizeof bad[0]; k++)
		for (unsigned noisy = 0; noisy < 3; noisy++) {
			sig_t s = { 0 };
			sig_cfg_t c = SIG_DEFAULT;
			c.snr_db = noisy == 0 ? SIG_CLEAN : noisy == 1 ? 10 : 4;
			sig_init(&s, c, k);
			sig_silence(&s, 0.3);
			sig_three(&s, bad[k]);
			sig_silence(&s, 3);
			heard_t h = hear_new(&s, 160);
			if (h.messages || h.ends)
				printf("# taken, %u: %s\n", noisy, bad[k]);
			CHECK(h.messages == 0 && h.ends == 0);
			sig_free(&s);
		}
}

static void sequences(void)
{
	static const char *const second = "ZCZC-WXR-SVR-099005+0100-1231850-KXYZ/NWS-";
	sig_t s = { 0 };
	sig_cfg_t c = SIG_DEFAULT;
	for (unsigned noisy = 0; noisy < 2; noisy++) {
		c.snr_db = noisy ? 3 : SIG_CLEAN;
		// Two messages with nothing but the end between them, then the first one again
		sig_init(&s, c, 31 + noisy);
		sig_silence(&s, 0.3);
		sig_three(&s, HEADER);
		sig_three(&s, "NNNN");
		sig_three(&s, second);
		sig_three(&s, "NNNN");
		size_t two = s.n;
		sig_silence(&s, 5);
		sig_three(&s, second);
		sig_silence(&s, 5);
		sig_three(&s, HEADER);
		heard_t h = { 0 }, g = { 0 };
		same_init(&dec);
		sig_t part = s;
		part.n = two;
		hear(&part, 0, 160, &h);
		CHECK(h.messages == 2 && h.ends == 2 && is_header(&h.first) && !strcmp(h.msg.event, "SVR"));
		CHECK(!h.msg.repeat && h.msg.loc[0] == 99005 && h.msg.minutes == 60);
		hear(&s, two, 160, &g);
		CHECK(g.messages == 2 && g.ends == 0 && g.first.repeat && !g.msg.repeat && is_header(&g.msg));
		sig_free(&s);

		// Without its end, with 8 s of tone between
		sig_init(&s, c, 41 + noisy);
		sig_three(&s, HEADER);
		sig_tone(&s, 1050, 0, 8);
		sig_three(&s, second);
		h = hear_new(&s, 160);
		CHECK(h.messages == 2 && h.alarms == 1 && !strcmp(h.msg.event, "SVR"));
		sig_free(&s);

		// A message, another channel, the message again
		sig_init(&s, c, 51 + noisy);
		sig_three(&s, HEADER);
		h = hear_new(&s, 160);
		CHECK(h.messages == 1);
		same_reset(&dec);
		hear(&s, 0, 160, &h);
		CHECK(h.messages == 2 && h.msg.repeat);
		same_init(&dec);
		hear(&s, 0, 160, &h);
		CHECK(h.messages == 3 && !h.msg.repeat);
		sig_free(&s);
	}
	// The start of the preamble cut off, as when a squelch opens late
	for (unsigned cut = 0; cut <= 6; cut++) {
		c.snr_db = 15;
		sig_init(&s, c, 61);
		sig_burst(&s, HEADER, true);
		sig_silence(&s, 1);
		sig_t part = s;
		part.pcm = s.pcm + (size_t)(cut * 122.88);
		part.n = s.n - (size_t)(cut * 122.88);
		heard_t h = hear_new(&part, 160);
		if (h.messages != 1)
			printf("# %u bytes of the preamble gone: not read\n", cut);
		CHECK(h.messages == 1 || cut > 4);
		sig_free(&s);
	}
}

static void alarm_tone(void)
{
	static const struct {
		double hz, seconds, snr;
		int alarms;
	} t[] = {
		{ 1050, 8, SIG_CLEAN, 1 }, { 1050, 10, 0, 1 }, { 1050, 5, -4, 1 }, { 1052, 8, 3, 1 }, { 1048, 8, 3, 1 },
		{ 1050, 3, SIG_CLEAN, 0 }, { 1050, 3.5, 3, 0 }, { 1035, 10, 10, 0 }, { 1065, 10, 10, 0 }, { 1000, 10, SIG_CLEAN, 0 },
		{ 1075, 10, SIG_CLEAN, 0 }, { 1100, 10, SIG_CLEAN, 0 }, { 525, 10, SIG_CLEAN, 0 }, { 2100, 10, SIG_CLEAN, 0 },
	};
	for (size_t k = 0; k < sizeof t / sizeof t[0]; k++) {
		sig_t s = { 0 };
		sig_cfg_t c = SIG_DEFAULT;
		c.snr_db = t[k].snr;
		sig_init(&s, c, k);
		sig_silence(&s, 1);
		sig_tone(&s, t[k].hz, 0, t[k].seconds);
		sig_silence(&s, 2);
		heard_t h = hear_new(&s, 160);
		if (h.alarms != t[k].alarms)
			printf("# %.0f Hz, %.1f s, %.0f dB: %d\n", t[k].hz, t[k].seconds, t[k].snr, h.alarms);
		CHECK(h.alarms == t[k].alarms && h.messages == 0 && h.ends == 0);
		sig_free(&s);
	}
	// Twice, with a pause, is two alarms
	sig_t s = { 0 };
	sig_init(&s, SIG_DEFAULT, 1);
	sig_tone(&s, 1050, 0, 8);
	sig_silence(&s, 2);
	sig_tone(&s, 1050, 0, 8);
	CHECK(hear_new(&s, 160).alarms == 2);
	sig_free(&s);
}

// Sound that is no alert
static void quiet(void)
{
	static const char *const name[] = { "white noise", "discriminator noise", "speech", "speech in noise", "music", "tones",
					    "two-tone pages", "the two tones, random bits", "the preamble's bits, no text" };
	double total = 0;
	int heard = 0;
	same_init(&dec);
	for (unsigned kind = 0; kind < 9; kind++) {
		heard_t h = { 0 };
		double seconds = 0;
		for (unsigned r = 0; r < 9; r++) {
			sig_t s = { 0 };
			sig_cfg_t c = SIG_DEFAULT;
			c.level = r % 3 == 0 ? 8000 : r % 3 == 1 ? 300 : 30000;
			c.tilt = (sig_tilt_t)(r / 3);
			c.snr_db = kind < 2 ? -12 : kind == 3 ? 6 : kind >= 5 ? 15 : SIG_CLEAN;
			c.fm_noise = kind == 1;
			sig_init(&s, c, 5000 + 10 * kind + r);
			while (s.n < 60 * SAME_RATE) {
				double a = 300 + 2700 * sig_random(&s), b = 300 + 2700 * sig_random(&s);
				uint8_t bits[64];
				switch (kind) {
				case 0:
				case 1:
					sig_silence(&s, 60);
					break;
				case 2:
				case 3:
					sig_speech(&s, 60);
					break;
				case 4:
					sig_music(&s, 60);
					break;
				case 5:
					sig_tone(&s, a, r & 1 ? b : 0, 0.05 + 3 * sig_random(&s));
					break;
				case 6:	// A, then B, and at times both for long; 1050 Hz itself for as long as a page has it
					sig_tone(&s, a, 0, 1);
					sig_tone(&s, r == 4 ? 1050 : b, 0, 3);
					sig_silence(&s, 0.5);
					sig_tone(&s, a > 1035 && a < 1065 ? 700 : a, 0, 8);
					break;
				case 7:
					for (unsigned k = 0; k < sizeof bits; k++)
						bits[k] = (uint8_t)(sig_random(&s) * 256);
					sig_bytes(&s, bits, sizeof bits, true);
					break;
				default:
					memset(bits, 0xAB, sizeof bits);
					for (unsigned k = 16 + r; k < sizeof bits; k++)
						bits[k] = (uint8_t)(sig_random(&s) * 128);
					sig_bytes(&s, bits, sizeof bits, true);
					sig_silence(&s, 0.2);
					break;
				}
			}
			hear(&s, 0, 160, &h);
			seconds += (double)s.n / SAME_RATE;
			sig_free(&s);
		}
		printf("# %-28s %4.0f s: %d messages, %d ends, %d alarms\n", name[kind], seconds, h.messages, h.ends, h.alarms);
		CHECK(h.messages == 0 && h.ends == 0 && h.alarms == 0);
		heard += h.messages + h.ends + h.alarms;
		total += seconds;
	}
	printf("# %.0f minutes that are no alert: %d false\n", total / 60, heard);
	CHECK(total >= 3600);
}

static void helpers(void)
{
	CHECK(same_urgency("TOR") == SAME_WARNING && same_urgency("TOA") == SAME_WATCH && same_urgency("SVS") == SAME_ADVISORY);
	CHECK(same_urgency("RWT") == SAME_TEST && same_urgency("DMO") == SAME_TEST && same_urgency("CAE") == SAME_WARNING);
	CHECK(same_urgency("QQW") == SAME_WARNING && same_urgency("QQE") == SAME_WARNING && same_urgency("QQA") == SAME_WATCH);
	CHECK(same_urgency("QQS") == SAME_ADVISORY && same_urgency("QQT") == SAME_TEST && same_urgency("QQQ") == SAME_UNKNOWN);
	CHECK(same_event("QQW") == NULL && same_event("RMT") != NULL);
	for (unsigned k = 0; k < same_event_count; k++) {
		CHECK(strlen(same_events[k].code) == 3);
		CHECK(k == 0 || strcmp(same_events[k - 1].code, same_events[k].code) < 0);
		CHECK(same_event(same_events[k].code) == &same_events[k] && same_events[k].urgency != SAME_UNKNOWN);
	}
	CHECK(same_loc_covers(99001, 99001) && !same_loc_covers(99001, 99003));
	CHECK(same_loc_covers(599001, 99001) && same_loc_covers(99001, 599001));	// a part, and the whole
	CHECK(same_loc_covers(599001, 599001) && !same_loc_covers(599001, 699001));
	CHECK(same_loc_covers(99000, 99123) && !same_loc_covers(99000, 98123) && same_loc_covers(0, 99123));
	CHECK(!same_loc_covers(99001, 99000));	// a county isn't the state asked for
	same_msg_t m = { .loc = { 99001, 98000 }, .n_loc = 2 };
	CHECK(same_covers(&m, 98077) && same_covers(&m, 99001) && !same_covers(&m, 99002));
	m.n_loc = 0;
	CHECK(!same_covers(&m, 99001));
}

// The share of messages read against the noise. Another decoder can be put on the same signals (same_signal.h)
static void table(int runs)
{
	static const struct {
		const char *name;
		sig_cfg_t c;
		const char *text;
	} t[] = {
		{ "2 locations", { .level = 8000 }, HEADER },
		{ "FM noise", { .fm_noise = true, .level = 8000 }, HEADER },
		{ "falling", { .tilt = SIG_TILT_FALLING, .narrow = true, .level = 8000 }, HEADER },
		{ "1 burst lost", { .drop = 2, .level = 8000 }, HEADER },
		{ "1 burst only", { .drop = 6, .level = 8000 }, HEADER },
		{ "12 locations", { .level = 8000 }, "ZCZC-WXR-TOR-099001-099003-099005-099007-099009-099011-099013-099015-"
						     "099017-099019-099021-099023+0045-1231845-KXYZ/NWS-" },
	};
	enum { N = sizeof t / sizeof t[0] };
	int wrong = 0, all = 0;
	printf("# Messages read (%%), %d for each figure. SNR: the tones' power over white noise's in 0-4000 Hz (Eb/N0 is\n"
	       "# 8.9 dB more). Clock errors to 0.1 %%\n# SNR dB", runs);
	for (int k = 0; k < N; k++)
		printf(" %13s", t[k].name);
	printf("\n");
	for (int snr = -6; snr <= 10; snr += snr < 2 ? 1 : 2) {
		printf("# %6d", snr);
		for (int k = 0; k < N; k++) {
			int read = 0;
			for (int r = 0; r < runs; r++) {
				sig_t s = { 0 };
				sig_cfg_t c = t[k].c;
				c.snr_db = snr;
				c.clock_ppm = (r % 5 - 2) * 500;
				sig_init(&s, c, (uint64_t)(1 + r + 10000 * (snr + 10) + 1000000 * k));
				sig_silence(&s, 0.3 + 0.01 * sig_random(&s));
				sig_three(&s, t[k].text);
				sig_silence(&s, 2.5);
				heard_t h = hear_new(&s, 160);
				bool good = h.messages == 1 && !strcmp(h.msg.org, "WXR") && !strcmp(h.msg.event, "TOR") &&
					    h.msg.n_loc == (k == N - 1 ? 12 : 2) && h.msg.minutes == 45 && h.msg.day == 123 &&
					    h.msg.hour == 18 && h.msg.minute == 45;
				for (unsigned j = 0; good && j < h.msg.n_loc; j++)
					good = h.msg.loc[j] == 99001 + 2 * j;
				read += good;
				wrong += h.messages > 0 && !good;
				all += h.messages;
				sig_free(&s);
			}
			printf(" %13.0f", 100.0 * read / runs);
			CHECK(k == 4 || snr < 4 || read * 100 >= runs * 97);
			CHECK(k != 0 || snr < 0 || read * 100 >= runs * 95);
			CHECK(k != 4 || snr < 10 || read * 100 >= runs * 90);
		}
		printf("\n");
	}
	printf("# %d reported, %d of them with something misread\n", all, wrong);
	CHECK(wrong * 200 <= all);
}

int main(int argc, char **argv)
{
	int runs = argc > 1 ? atoi(argv[1]) : 40;
	printf("# decoder %zu bytes, the message in it %zu\n", sizeof(same_t), sizeof(same_msg_t));
	CHECK(sizeof(same_t) <= 1040);
	helpers();
	faults();
	blocks();
	content();
	damaged();
	refused();
	sequences();
	alarm_tone();
	quiet();
	table(runs > 0 ? runs : 1);
	printf("# sameTest: %d checks, %s\n", checks, failures ? "FAILED" : "PASSED");
	return failures != 0;
}
