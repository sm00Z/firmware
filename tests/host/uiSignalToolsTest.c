// SPDX-License-Identifier: GPL-3.0-or-later
#include <stdio.h>
#include "sim/ui_sim.h"
#include "radio/monitor_cw.h"

static unsigned failures;

#define CHECK(condition) do { \
	if (!(condition)) { \
		fprintf(stderr, "line %u: %s\n", __LINE__, #condition); \
		++failures; \
	} \
} while (0)

static bool run(const char *script)
{
	char message[160];
	if (sim_run(script, message, sizeof message))
		return true;
	fprintf(stderr, "script %s: %s\n", script, message);
	++failures;
	return false;
}

// Nearby repeaters: channel n is n km north of us. A search of every zone goes on a part at a time, the screen drawn between
static unsigned places;		// channels' places read
bool codeplug_channel_location(uint16_t n, int32_t *lat, int32_t *lon)
{
	places++;
	*lat = n;
	*lon = 0;
	return true;
}
uint32_t ui_svc_gps_distance(int32_t a, int32_t b, int32_t c, int32_t d)
{
	(void)a; (void)b; (void)d;
	return (uint32_t)c * 1000u;
}

static void nearby_test(const sim_geom_t *screen)
{
	sim_reset(screen, SIM_MAP_K);
	zone_t z;
	const uint16_t zones = codeplug_zone_count();
	for (uint16_t i = 0; i < zones; i++) {
		CHECK(codeplug_zone(i, &z));
		const uint16_t was = z.count;
		z.count = CODEPLUG_ZONE_MAX;
		for (uint16_t k = was; k < z.count; k++)
			z.channels[k] = (uint16_t)(100u + i * CODEPLUG_ZONE_MAX + k);
		CHECK(codeplug_set_zone(i, &z));
	}
	if (!run("ok 6 to:Position long:ok expect:screen=nearby-repeaters wait:2000 expect:hides=Searching expect:hides=No_located"))
		return;
	places = 0;
	CHECK(run("ok expect:shows=Searching"));
	CHECK(places < 200);		// one after the other they were all read in the key's own time
	CHECK(run("wait:5000 expect:hides=Searching"));
	CHECK(places >= zones * (CODEPLUG_ZONE_MAX - 20u));
	// One picked while the radio scans: the scan ends and it is there
	CHECK(run("long:back ok 6 1 expect:scanning=1 ok 6 to:Position long:ok wait:3000 to:Scan_nearby down down ok wait:300 "
		  "expect:screen=home expect:scanning=0"));
}

static void monitor_test(const sim_geom_t *screen)
{
	sim_reset(screen, SIM_MAP_K);
	const uint32_t previous = sim_view()->ch.rx_hz;
	if (!run("vfokey quick ctx expect:screen=signal-tools ok expect:screen=monitor-scan"))
		return;
	if (!run("down down ok 1 4 4 ok up up ok wait:200"))
		return;
	CHECK(sim_view()->monitor_scan.hz == 144000000 && sim_view()->monitor_scan.state == MC_LISTEN);
	CHECK(run("ptt ok"));
	CHECK(sim_rec.tx_count == 0 && sim_view()->monitor_scan.state == MC_PAUSED);
	CHECK(run("ok monhit:144012500 wait:200"));
	CHECK(sim_view()->monitor_scan.state == MC_HELD);
	CHECK(run("down down ok"));
	channel_t saved;
	CHECK(sim_rec.codeplug_writes == 1);
	CHECK(codeplug_channel(41, &saved) && saved.rx_only && saved.rx_hz == 144012500 &&
	      saved.rx_hz == saved.tx_hz && saved.color_code == 0 && saved.timeslot == 2);
	CHECK(run("up ok wait:200"));
	CHECK(sim_view()->monitor_scan.hz == 144025000 && sim_view()->monitor_scan.state == MC_LISTEN);
	CHECK(run("long:back expect:screen=home"));
	CHECK(sim_view()->monitor_scan.state == MC_OFF);
	// The scanner's temporary hit is separate from the selected VFO/zone.
	CHECK(sim_view()->ch.rx_hz != saved.rx_hz && previous != saved.rx_hz);
}

// The knob changes the value being edited and doesn't leave its row
static void knob_test(const sim_geom_t *screen)
{
	sim_reset(screen, SIM_MAP_V);
	if (!run("vfokey quick ctx expect:screen=signal-tools ok expect:screen=monitor-scan"))
		return;
	CHECK(run("to:RSSI_threshold ok expect:shows=-75 enc+ expect:focus=RSSI_threshold expect:shows=-74 enc- expect:focus=RSSI_threshold expect:shows=-75"));
}

#if CONFIG_SPECTRUM
static void spectrum_test(const sim_geom_t *screen)
{
	sim_reset(screen, SIM_MAP_K);
	if (!run("vfokey spectrum 3 expect:screen=spectrum wait:300"))
		return;
	const uint32_t mid = sim_view()->ch.rx_hz;
	const spectrum_t *s = radio_spectrum();
	CHECK(sim_view()->monitor_scan.state != MC_OFF && s->bins == 61 && s->step_hz == 6250 && s->first_hz == mid - 30u * 6250u);
	CHECK(run("sweeps:3 expect:shows=-62_dBm expect:shows=375_kHz"));	// the line is on the strongest
	CHECK(run("down expect:hides=-62_dBm sweeps:2 expect:hides=-62_dBm 0 sweeps:1 expect:shows=-62_dBm"));
	CHECK(run("1 expect:shows=125_kHz wait:100"));
	CHECK(s->bins == 21 && s->first_hz == mid - 10u * 6250u);
	CHECK(run("5 expect:shows=1.5_MHz sweeps:40"));
	CHECK(s->bins == 61 && s->step_hz == 25000 && s->first_hz == mid - 30u * 25000u);
	// Moved by hand: the next width is around the line; past the edge the picture goes on by half a width
	CHECK(run("up 1 wait:100"));
	CHECK(s->first_hz == mid + 50000u - 10u * 6250u);
	CHECK(run("up up up up up up up up up up up wait:100"));
	CHECK(s->first_hz == mid + 50000u);
	// OK hands the frequency to Monitor Scan, and Back comes back to the sweep
	CHECK(run("ok expect:screen=monitor-scan"));
	CHECK(sim_view()->monitor_scan.hz == mid + 50000u + 11u * 6250u);
	CHECK(run("back expect:screen=spectrum wait:700"));
	CHECK(sim_view()->monitor_scan.state != MC_OFF && sim_view()->monitor_scan.hz == mid + 50000u + 10u * 6250u);
	// Left: the sweep ends. A long OK: the frequency in the VFO
	CHECK(run("back wait:100"));
	CHECK(sim_view()->monitor_scan.state == MC_OFF && sim_view()->ch.rx_hz == mid);
	CHECK(run("spectrum expect:screen=spectrum wait:100 sweeps:1 long:ok expect:screen=home wait:100"));
	CHECK(sim_view()->monitor_scan.state == MC_OFF && sim_view()->vfo && sim_view()->ch.rx_hz == mid + 25000u);
}
#endif

static void morse_test(const sim_geom_t *screen)
{
	sim_reset(screen, SIM_MAP_K);
	if (!run("vfokey dlmode:fm quick 8 ctx expect:screen=signal-tools down ok expect:screen=morse"))
		return;
	CHECK(run("ok cwdecoded:CQ wait:200"));
	CHECK(sim_view()->cw.active);
	CHECK(run("down down ok up ok down ok up ok"));
	CHECK(sim_view()->cw.wpm == 16 && sim_view()->cw.pitch_hz == 675);
	CHECK(run("down ok mon"));
	CHECK(sim_view()->cw.key_armed && !sim_view()->cw.preview && sim_rec.tx_count == 0);
	CHECK(run("down ok wait:200"));
	CHECK(sim_view()->cw.preview && sim_rec.tx_count == 0);
	CHECK(run("long:back expect:screen=home"));
	CHECK(!sim_view()->cw.active && !sim_view()->cw.preview && !sim_view()->cw.key_armed);
}

int main(void)
{
	const sim_geom_t *screen = sim_geom_find("160x128");
	if (screen == NULL)
		return 1;
	monitor_test(screen);
	nearby_test(sim_geom_find("240x320i10x5"));
	knob_test(sim_geom_find("240x320i10x5"));
#if CONFIG_SPECTRUM
	spectrum_test(sim_geom_find("240x320i10x5"));
	spectrum_test(screen);
#endif
	morse_test(screen);
	if (failures)
		return 1;
	puts("Monitor Scan and Morse UI flows passed");
	return 0;
}
