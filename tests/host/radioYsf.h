// SPDX-License-Identifier: MIT
// Copyright (c) 2026 The sm00Z Authors
// System Fusion through the radio core (docs/spec/ysf.md 5): part of radioCoreTest.c, which includes it. A made-up sender
// (core/ysf, YSF_HOST_TEST) on the far fake air interface; its voice is made-up frames, no speech
#include "ysf/ysf.h"
#include "ysf/ysf_engine.h"
#include "ysf/ysf_codeplug.h"
#include "radio/radio_ysf.h"

#define YF_FRAMES	320			// the longest call, in frames of 100 ms
static struct {
	uint8_t syms[(YF_FRAMES + 8) * YSF_FRAME_BYTES];
	uint32_t n, at;
	uint32_t voices;			// voice frames in it
	bool on;
} yf;

static void yf_send(const uint8_t *syms, uint16_t first, uint16_t n)
{
	for (uint16_t i = 0; i < n && yf.n < sizeof yf.syms * 4u; i++)
		air_sym_put(yf.syms + yf.n / 4u, yf.n % 4u, air_sym_get(syms, (uint16_t)(first + i))), yf.n++;
}

static void yf_queue(void)
{
	air_tx_chunk_t c = { .nsyms = AIR_CHUNK };

	if (yf.at >= yf.n)
		return;
	if (yf.n - yf.at <= AIR_CHUNK) {
		c.nsyms = (uint16_t)(yf.n - yf.at);
		c.flags = AIR_TX_LAST;
	}
	for (uint16_t i = 0; i < c.nsyms; i++)
		air_sym_put(c.syms, i, air_sym_get(yf.syms + (yf.at + i) / 4u, (yf.at + i) % 4u));
	if (fake_air1.tx_queue(&c))
		yf.at += c.nsyms;
}

static void yf_event(const air_event_t *e, void *ctx)
{
	(void)ctx;
	if (e->kind == AIR_EV_TX_SPACE || e->kind == AIR_EV_TX_STARTED) {
		yf_queue();
		yf_queue();
	} else if (e->kind == AIR_EV_TX_DONE) {
		yf.on = false;
	}
}

static const air_profile_t far_profile = { .sym_rate = 4800, .levels = 4 };

// A call of so many frames goes on the air. dgid; vw: full-rate voice; pos: with a position north of us
static void yf_key(uint16_t frames, uint8_t dgid, bool vw, bool pos)
{
	static ysf_call_tx_t tx;
	ysf_tx_id_t id = { .callsign = "N0CALL", .radio_id = "K7Q2Z", .dgid = dgid, .vw = vw, .has_pos = pos,
			   .lat = 482000000, .lon = 115166667 };
	uint8_t quiet[YSF_VW_BYTES] = { 0xD8 }, bits[VOCODER_BITS] = { 0 };
	uint16_t first;

	memset(&yf, 0, sizeof yf);
	if (!vw)
		ambeFecEncode(bits, quiet);
	ysf_call_tx_begin(&tx, &id);
	while (!ysf_call_tx_done(&tx)) {
		uint16_t n = ysf_call_tx_ready(&tx, &first);

		if (n) {
			yf_send(ysf_call_tx_syms(&tx), first, n);
			ysf_call_tx_sent(&tx, n);
		} else if (yf.voices < frames * 5u) {
			uint8_t v[YSF_VW_BYTES] = { 0 };

			if (vw) {
				v[1] = (uint8_t)yf.voices;
			} else {
				(void)nf_tx(v, NULL);
			}
			yf.voices++;
			ysf_call_tx_voice(&tx, v);
		} else {
			ysf_call_tx_end(&tx, quiet);
		}
	}
	CHECK(fake_air1.open(&far_profile, yf_event, NULL));
	yf_queue();
	yf.on = fake_air1.tx_begin();
	CHECK(yf.on);
}

static void yf_stop(void)
{
	fake_air1.close();
	yf.on = false;
}

static void yf_wait(void)
{
	for (int i = 0; i < 4000 && yf.on; i++)
		run(10);
	run(900);
}

static bool yf_playing(void)
{
	return (sm.view.ysf.flags & (RADIO_YSF_RX | RADIO_YSF_PLAYED)) == (RADIO_YSF_RX | RADIO_YSF_PLAYED);
}

static void yf_channel(uint8_t rx_dgid)
{
	const ysf_chan_t c = { .rx_dgid = rx_dgid };

	setup_codeplug_nxdn();
#if CONFIG_P25_TRUNK
	memset(&site, 0, sizeof site);
#endif
	add(3, "YSF rptr", 446100000, RADIO_MODE_DMR, false, 2);	// the safe stand-in, zone Local position 2
	CHECK(ysf_chan_save(3, &chans[3], &c));
}

static void test_ysf_calls(void)
{
	const radio_ysf_view_t *v = &sm.view.ysf;
	p25_voice_stats_t p0, p1;
	ambe_voice_stats_t a0, a1;
	radio_ysf_stats_t st;

	yf_channel(0);
	start();
	yf_stop();
	nxdn_defaults();
	far_hz = 0;
	aud.feed = true;
#if CONFIG_POSITION && CONFIG_DMR_GPS && CONFIG_IMBE
	own_position_is(false);
#endif
	CHECK(strstr(build_modes_now(), "YSF,") != NULL);
	req(RREQ_ZONE_POS, 2);
	run(300);
	CHECK(sm.view.channel_number == 3 && sm.view.ch.mode == RADIO_MODE_YSF && radio_ysf_running() && !sim.started);
	CHECK(v->flags == RADIO_YSF_ON && v->rx_dgid == 0 && sm.view.state == RS_IDLE);
	CHECK(hw.rx_hz == 446100000 && hw.rx_bw == RADIO_BW_12K5 && !radio_p25_running() && !radio_nxdn_running());

	// DN: heard from its first voice frame, in order, through the DMR side's voice path; who calls and from where
	dec_next = nfar_next = 0;
	dec_in_order = 0;
	v_decode_hook = dec_hook;
	ambeVoiceGetStats(&a0);
	yf_key(30, 12, false, true);
	run(2600);
	CHECK(sm.view.state == RS_RX && yf_playing() && hw.led[LED_GREEN]);
	CHECK(v->dgid == 12 && !(v->flags & (RADIO_YSF_LATE | RADIO_YSF_VW | RADIO_YSF_DATA)));
	CHECK(!strcmp(v->src, "N0CALL") && !strcmp(v->src_id, "K7Q2Z") && v->pos_valid);
#if CONFIG_POSITION && CONFIG_DMR_GPS && CONFIG_GPS
	CHECK(v->pos_range && v->pos_dist_m > 9100 && v->pos_dist_m < 9300 && (v->pos_bearing <= 1 || v->pos_bearing >= 359));
#endif
	yf_wait();
	ambeVoiceGetStats(&a1);
	printf("# ysf: DN %u of %u voice frames in order\n", (unsigned)dec_in_order, (unsigned)yf.voices);
	CHECK(dec_in_order >= yf.voices - 2 && dec_in_order <= yf.voices);
	CHECK(sm.view.state == RS_IDLE && v->flags == RADIO_YSF_ON && !strcmp(v->src, "N0CALL"));	// the last caller stays

	// VW: through P25's voice decoder; then DN again, and the other way round without a pause
	p25VoiceGetStats(&p0);
	yf_key(30, 0, true, false);
	run(1500);
	CHECK(yf_playing() && (v->flags & RADIO_YSF_VW) && p25VoiceStreaming());
	CHECK(beep_in_stream() && yf_playing());
	yf_wait();
	p25VoiceGetStats(&p1);
	printf("# ysf: VW %u of %u voice frames, %u played\n", (unsigned)(p1.rx_in - p0.rx_in), (unsigned)yf.voices,
	       (unsigned)(p1.rx_frames - p0.rx_frames));
	CHECK(p1.rx_in - p0.rx_in >= yf.voices - 5 && p1.rx_frames - p0.rx_frames >= yf.voices - 10);
	CHECK(sm.view.state == RS_IDLE);
	for (int k = 0; k < 6; k++) {
		bool vw = k & 1;

		dec_next = nfar_next = 0;
		dec_in_order = 0;
		p25VoiceGetStats(&p0);
		yf_key(8, 0, vw, false);
		while (yf.on)
			run(5);
		run(60);
		p25VoiceGetStats(&p1);
		CHECK(vw ? p1.rx_in - p0.rx_in >= 35 : dec_in_order >= 35);
	}
	run(1000);
	radio_ysf_stats(&st);
	CHECK(st.begins >= 1 && st.begin_fails == 0 && st.calls == 8);

	// It never transmits
	unsigned txs = hw.tx_calls;
	req(RREQ_PTT, 1);
	run(300);
	CHECK(!hw.keyed && hw.tx_calls == (int)txs && sm.view.state == RS_TX_DENIED);
	req(RREQ_PTT, 0);
	run(200);
	CHECK(radio_ysf_running());

	// Joined in the middle: its voice at once, its caller a moment later
	yf_key(30, 5, false, false);
	yf.at = 4 * YSF_FRAME_SYMS + 77;
	run(1500);
	CHECK(yf_playing() && (v->flags & RADIO_YSF_LATE) && !strcmp(v->src, "N0CALL"));
	// The channel left in the middle, and come back to
	req(RREQ_ZONE_POS, 0);
	run(200);
	CHECK(!radio_ysf_running() && sm.view.ch.mode != RADIO_MODE_YSF && !(v->flags & RADIO_YSF_RX));
	req(RREQ_ZONE_POS, 2);
	run(600);
	CHECK(yf_playing());
	yf_wait();
	v_decode_hook = NULL;

	// Another DG-ID: seen, not played; with Monitor it plays
	yf_channel(44);
	req(RREQ_RELOAD, 0);
	req(RREQ_ZONE_POS, 0);
	req(RREQ_ZONE_POS, 2);
	run(100);
	CHECK(v->rx_dgid == 44);
	ambeVoiceGetStats(&a0);
	yf_key(20, 33, false, false);
	run(1000);
	CHECK((v->flags & RADIO_YSF_RX) && !(v->flags & RADIO_YSF_PLAYED) && v->dgid == 33 && sm.view.state == RS_RX);
	CHECK(!hw.led[LED_GREEN]);
	req(RREQ_DMR_HEAR_ALL, 1);
	run(300);
	CHECK(yf_playing() && v->rx_dgid == 44);
	yf_wait();
	req(RREQ_DMR_HEAR_ALL, 0);
	yf_key(20, 44, true, false);
	run(1000);
	CHECK(yf_playing() && v->dgid == 44);
	yf_wait();
	yf_stop();
}

#if CONFIG_VFO
static void test_ysf_vfo(void)
{
	yf_channel(0);
	start();
	yf_stop();
	aud.feed = true;
	req(RREQ_VFO, 1);
	req(RREQ_VFO_SET, 446100000);
	req(RREQ_MODE, RADIO_MODE_YSF);
	run(200);
	CHECK(sm.view.vfo && sm.view.ch.mode == RADIO_MODE_YSF && radio_ysf_running() && sm.view.ysf.rx_dgid == 0);
	yf_key(20, 77, false, false);
	run(900);
	CHECK(yf_playing() && sm.view.ysf.dgid == 77);
	yf_wait();
#if CONFIG_VFO_AUTO
	// Auto finds it by itself
	radio_req_t r = { .type = RREQ_VFO_AUTO, .arg = 1 };
	req(RREQ_MODE, RADIO_MODE_FM);
	radio_sm_request(&sm, &r, now);
	run(200);
	hw.st.rssi_dbm = -70;
	rssi_alt = false;
	yf_key(200, 9, true, false);
	for (int i = 0; i < 200 && !(sm.view.ch.mode == RADIO_MODE_YSF && yf_playing()); i++)
		run(50);
	run(1500);
	CHECK(sm.view.ch.mode == RADIO_MODE_YSF && yf_playing() && sm.view.vfo_auto == 3);
	r.arg = 0;
	radio_sm_request(&sm, &r, now);
	hw.st.rssi_dbm = -125;
#endif
	yf_stop();
	run(500);
	req(RREQ_VFO, 0);
}
#endif

#if CONFIG_MONITOR_SCAN
static void test_ysf_monitor_scan(void)
{
	CHECK(monitor_profile(RADIO_MODE_YSF, 0));
	CHECK(sm.view.monitor_scan.mode == MC_UNKNOWN);
	yf_key(20, 23, false, false);
	run(700);
	CHECK(sm.view.monitor_scan.state == MC_HELD && sm.view.monitor_scan.mode == MC_YSF);
	CHECK(sm.view.monitor_scan.id == 23 && !strcmp(sm.view.monitor_scan.source, "N0CALL"));
	yf_stop();
	req(RREQ_MONITOR_SCAN, RADIO_MONITOR_STOP);
	hw.st.rssi_dbm = -125;
}
#endif

#if CONFIG_SCAN
static void test_ysf_scan(void)
{
	uint16_t visits;

	yf_channel(20);
	start();
	yf_stop();
	aud.feed = true;
	far_hz = 446100000;
	req(RREQ_ZONE_POS, 0);
	req(RREQ_SCAN, RSCAN_ZONE);
	CHECK(!scan_holds_on(3, 3000, &visits) && visits >= 2);
	yf_key(100, 20, false, false);
	CHECK(scan_holds_on(3, 4000, &visits) && yf_playing());
	yf_wait();
	run(RADIO_SCAN_DELAY_MS + 600);
	for (int i = 0; i < 40 && sm.view.channel_number == 3; i++)
		run(50);				// (it may just be there again)
	CHECK(sm.view.channel_number != 3 && sm.view.scan == SCAN_ZONE);
	yf_key(100, 21, false, false);		// another DG-ID: not held
	CHECK(!scan_holds_on(3, 4000, &visits));
	yf_stop();
	req(RREQ_SCAN, 0);
	far_hz = 0;
}
#endif

#if CONFIG_DTMF_VOICE
// A page sent as touch tones in DN voice opens a channel that is quiet until paged
static int ysf_dial(const char *digits)
{
	int peak = 0;

	amb_dial = digits;
	amb_at = 0;
	yf_key(20, 0, false, false);
	for (int i = 0; i < 40; i++) {
		page_run(50);
		if (page_peak > peak)
			peak = page_peak;
	}
	yf_wait();
	amb_dial = NULL;
	return peak;
}

static void test_ysf_digits_page(void)
{
	const radio_fire_view_t *f = &sm.view.fire;

	yf_channel(0);
	start();
	yf_stop();
	aud.feed = true;
	v_pcm_hook = dial_pcm;
	digits_area(3, FIRETONE_MUTE_TIMED, "4172");
	req(RREQ_ZONE_POS, 2);
	run(300);
	CHECK(sm.view.ch.mode == RADIO_MODE_YSF && sm.fire_on && f->mute == RADIO_FIRE_WAITS);
	uint16_t seq = f->seq;
	CHECK(ysf_dial("417") == 0 && f->seq == seq && f->mute == RADIO_FIRE_WAITS);
	CHECK(ysf_dial("4172") > 0 && f->seq == (uint16_t)(seq + 1) && f->mute == RADIO_FIRE_OPEN && f->channel == 3);
	run(31000);
	CHECK(f->mute == RADIO_FIRE_WAITS && ysf_dial(NULL) == 0);
	yf_stop();
	v_pcm_hook = NULL;
	aud.feed = false;
}
#endif

// The memory YSF shares: channels of every mode picked at random, at any moment of a call, 600 times
static void test_ysf_shared_memory(void)
{
	static const uint8_t modes[] = { RADIO_MODE_YSF, RADIO_MODE_P25, RADIO_MODE_NXDN, RADIO_MODE_DMR, RADIO_MODE_FM,
#if CONFIG_M17
		RADIO_MODE_M17,
#endif
#if CONFIG_DSTAR
		RADIO_MODE_DSTAR,
#endif
	};
	uint32_t rnd = 0x51F0A3u, heard = 0, tried = 0;
	radio_ysf_stats_t s0, s1;

	yf_channel(0);
	start();
	yf_stop();
	aud.feed = true;
	req(RREQ_VFO, 1);
	req(RREQ_VFO_SET, 446100000);
	radio_ysf_stats(&s0);
	for (int i = 0; i < 600; i++) {
		rnd ^= rnd << 13;
		rnd ^= rnd >> 17;
		rnd ^= rnd << 5;
		if (!yf.on || yf.n - yf.at < 5000u)
			yf_key(300, 0, (rnd >> 9) & 1u, (rnd >> 10) & 1u);
		uint8_t m = rnd % 3u == 0 ? RADIO_MODE_YSF : modes[(rnd >> 4) % sizeof modes];
		req(RREQ_MODE, m);
		if (sm.view.ch.mode != m) {
			CHECK(sm.view.ch.mode == m);
			break;
		}
		CHECK(radio_ysf_running() == (m == RADIO_MODE_YSF) && radio_p25_running() == (m == RADIO_MODE_P25) &&
		      radio_nxdn_running() == (m == RADIO_MODE_NXDN));
		run(5u * ((rnd >> 12) % 180u));
		if (m == RADIO_MODE_YSF && ((rnd >> 12) % 180u) >= 100u) {
			tried++;
			heard += yf_playing();
		}
	}
	radio_ysf_stats(&s1);
	printf("# ysf: 600 mode changes, %u to YSF, %u of %u calls heard half a second after them\n", (unsigned)(s1.begins - s0.begins),
	       (unsigned)heard, (unsigned)tried);
	CHECK(s1.begins > s0.begins + 120 && s1.begin_fails == s0.begin_fails && tried > 50 && heard == tried);
	yf_stop();
	req(RREQ_VFO, 0);
	aud.feed = false;
}

static void test_ysf(void)
{
	test_ysf_calls();
#if CONFIG_VFO
	test_ysf_vfo();
#endif
#if CONFIG_MONITOR_SCAN
	test_ysf_monitor_scan();
#endif
#if CONFIG_SCAN
	test_ysf_scan();
#endif
#if CONFIG_DTMF_VOICE
	test_ysf_digits_page();
#endif
	test_ysf_shared_memory();
	setup_codeplug();
	req(RREQ_RELOAD, 0);
	run(50);
}
