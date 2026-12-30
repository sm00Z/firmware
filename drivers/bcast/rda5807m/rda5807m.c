// SPDX-License-Identifier: MIT
// Copyright (c) 2026 The RadioFoundry Authors
// Copyright (c) 2026 lyra XE1POC (changes)
// RDA5807M broadcast FM receiver (rda5807m.h)
#include <stddef.h>
#include <string.h>
#include "rda5807m.h"

#define RESET_MS		5	// soft reset pulse
#define SETTLE_MS		60	// from the configuration to the first tune: the oscillator and the tuner start up
#define BLEND_TH_DEFAULT	0x10u	// 0x07 soft blend threshold, the datasheet default
#define VOLUME_DEFAULT		8u

bool rda5807m_chan(uint32_t khz, uint8_t *band, uint16_t *chan)
{
	if (khz < RDA5807M_LO_KHZ || khz > RDA5807M_HI_KHZ || khz % RDA5807M_GRID_KHZ != 0) {
		return false;
	}
	uint32_t base = khz < RDA5807M_SPLIT_KHZ ? RDA5807M_LO_KHZ : RDA5807M_SPLIT_KHZ;
	*band = khz < RDA5807M_SPLIT_KHZ ? RDA5807M_BAND_EAST : RDA5807M_BAND_WORLD;
	*chan = (uint16_t)((khz - base) / RDA5807M_GRID_KHZ);
	return true;
}

uint32_t rda5807m_khz(uint8_t band, uint16_t chan)
{
	uint32_t base = band == RDA5807M_BAND_EAST ? RDA5807M_LO_KHZ : RDA5807M_SPLIT_KHZ;
	return base + (uint32_t)(chan & RDA5807M_READCHAN_MASK) * RDA5807M_GRID_KHZ;
}

static bool wr(rda5807m_t *dev, uint8_t reg, uint16_t val)
{
	dev->writes++;
	return dev->bus->write(dev->bus->ctx, reg, val);
}

void rda5807m_attach(rda5807m_t *dev, const rda5807m_bus_t *bus, const rda5807m_cfg_t *cfg)
{
	dev->bus = bus;
	dev->cfg = *cfg;
	dev->r02 = dev->r03 = dev->r04 = dev->r07 = 0;
	dev->r05 = VOLUME_DEFAULT;
	dev->band = RDA5807M_BAND_WORLD;
	dev->on = false;
	dev->writes = 0;
}

bool rda5807m_probe(rda5807m_t *dev)
{
	uint16_t id = 0;
	return dev->bus->read(dev->bus->ctx, RDA5807M_REG_CHIPID, &id) && (id >> 8) == RDA5807M_CHIP_ID;
}

bool rda5807m_power(rda5807m_t *dev, bool on, uint32_t khz)
{
	if (!on) {
		dev->r02 &= (uint16_t)~(RDA5807M_ENABLE | RDA5807M_SEEK | RDA5807M_DMUTE);
		dev->on = false;
		return wr(dev, RDA5807M_REG_CTRL, dev->r02);
	}
	// Audio outputs driven, muted; the board's reference clock; the datasheet's recommended tuning method
	uint16_t r02 = (uint16_t)(RDA5807M_DHIZ | ((dev->cfg.clk_mode & 7u) << RDA5807M_CLK_SHIFT) | RDA5807M_NEW_METHOD | RDA5807M_RDS_EN |
		RDA5807M_ENABLE);
	if (dev->cfg.rclk_direct) {
		r02 |= RDA5807M_RCLK_DIRECT;
	}
	bool ok = wr(dev, RDA5807M_REG_CTRL, (uint16_t)(r02 | RDA5807M_SOFT_RESET));
	if (dev->bus->delay_ms != NULL) {
		dev->bus->delay_ms(RESET_MS);
	}
	dev->r02 = r02;
	ok = wr(dev, RDA5807M_REG_CTRL, dev->r02) && ok;
	dev->r04 = dev->cfg.de_50us ? RDA5807M_DE_50US : 0;
	ok = wr(dev, RDA5807M_REG_R4, dev->r04) && ok;
	uint8_t th = dev->cfg.seek_th <= 15 ? dev->cfg.seek_th : 8;
	dev->r05 = (uint16_t)(RDA5807M_INT_MODE | ((uint16_t)th << RDA5807M_SEEKTH_SHIFT) | RDA5807M_LNA_PORT2 |
		(dev->r05 & RDA5807M_VOLUME_MASK));
	ok = wr(dev, RDA5807M_REG_VOL, dev->r05) && ok;
	dev->r07 = (uint16_t)((BLEND_TH_DEFAULT << RDA5807M_BLEND_TH_SHIFT) | RDA5807M_65M_MODE | RDA5807M_SOFTBLEND);
	ok = wr(dev, RDA5807M_REG_R7, dev->r07) && ok;
	dev->on = ok;
	// A tune written straight after the reset is lost: the first one after power-up left static on air until a retune
	if (ok && dev->bus->delay_ms != NULL) {
		dev->bus->delay_ms(SETTLE_MS);
	}
	return ok && rda5807m_tune(dev, khz);
}

// Another station: nothing is known of it yet, only which group was the old one's last
static void rds_forget(rda5807m_t *dev)
{
	uint16_t last[4];
	memcpy(last, dev->rds.last, sizeof last);
	memset(&dev->rds, 0, sizeof dev->rds);
	memcpy(dev->rds.last, last, sizeof last);
}

bool rda5807m_tune(rda5807m_t *dev, uint32_t khz)
{
	uint8_t band;
	uint16_t chan;
	if (!dev->on || !rda5807m_chan(khz, &band, &chan)) {
		return false;
	}
	if (dev->r02 & RDA5807M_SEEK) {
		dev->r02 &= (uint16_t)~RDA5807M_SEEK;	// a tune ends a seek still running
		wr(dev, RDA5807M_REG_CTRL, dev->r02);
	}
	rds_forget(dev);
	dev->band = band;
	dev->r03 = (uint16_t)(((uint16_t)chan << RDA5807M_CHAN_SHIFT) | ((uint16_t)band << RDA5807M_BAND_SHIFT) |
		RDA5807M_SPACE_50K);
	// The channel first with TUNE low, then TUNE: the chip tunes on TUNE's rising edge, so a write that carries the
	// channel and TUNE together is missed when TUNE is still high from a tune in progress
	bool ok = wr(dev, RDA5807M_REG_CHAN, dev->r03);
	return wr(dev, RDA5807M_REG_CHAN, (uint16_t)(dev->r03 | RDA5807M_TUNE)) && ok;
}

bool rda5807m_seek(rda5807m_t *dev, bool up)
{
	if (!dev->on) {
		return false;
	}
	rds_forget(dev);
	dev->r02 &= (uint16_t)~(RDA5807M_SEEKUP | RDA5807M_SKMODE);	// wrap at the band edge: one round
	dev->r02 |= RDA5807M_SEEK | (up ? RDA5807M_SEEKUP : 0u);
	return wr(dev, RDA5807M_REG_CTRL, dev->r02);
}

bool rda5807m_volume(rda5807m_t *dev, uint8_t level)
{
	if (level > 15) {
		level = 15;
	}
	dev->r05 = (uint16_t)((dev->r05 & ~RDA5807M_VOLUME_MASK) | level);
	return !dev->on || wr(dev, RDA5807M_REG_VOL, dev->r05);
}

bool rda5807m_mute(rda5807m_t *dev, bool mute)
{
	if (mute) {
		dev->r02 &= (uint16_t)~RDA5807M_DMUTE;
	} else {
		dev->r02 |= RDA5807M_DMUTE;
	}
	return !dev->on || wr(dev, RDA5807M_REG_CTRL, dev->r02);	// SEEK stays set while a seek runs
}

// IEC 62106 groups 0A/0B and 2A/2B. Keep broadcast control bytes out of
// the UI, including its in-band formatting commands. CR terminates RadioText.
static char display_char(uint8_t c)
{
	// RDS G0 to the UI's Latin-1, approximating unsupported glyphs.
	static const uint8_t upper[128] = {
		0xe1, 0xe0, 0xe9, 0xe8, 0xed, 0xec, 0xf3, 0xf2, 0xfa, 0xf9, 0xd1, 0xc7, 0x53, 0xdf, 0xa1, 0x49,
		0xe2, 0xe4, 0xea, 0xeb, 0xee, 0xef, 0xf4, 0xf6, 0xfb, 0xfc, 0xf1, 0xe7, 0x73, 0x67, 0x69, 0x69,
		0xaa, 0x61, 0xa9, 0x25, 0x47, 0x65, 0x6e, 0x6f, 0x70, 0x45, 0xa3, 0x24, 0x3c, 0x5e, 0x3e, 0x76,
		0xba, 0xb9, 0xb2, 0xb3, 0xb1, 0x49, 0x6e, 0x75, 0xb5, 0xbf, 0xf7, 0xb0, 0xbc, 0xbd, 0xbe, 0xa7,
		0xc1, 0xc0, 0xc9, 0xc8, 0xcd, 0xcc, 0xd3, 0xd2, 0xda, 0xd9, 0x52, 0x43, 0x53, 0x5a, 0xd0, 0x4c,
		0xc2, 0xc4, 0xca, 0xcb, 0xce, 0xcf, 0xd4, 0xd6, 0xdb, 0xdc, 0x72, 0x63, 0x73, 0x7a, 0x64, 0x6c,
		0xc3, 0xc5, 0xc6, 0x4f, 0x57, 0xdd, 0xd5, 0xd8, 0xde, 0xd0, 0x52, 0x43, 0x53, 0x5a, 0x54, 0xf0,
		0xe3, 0xe5, 0xe6, 0x6f, 0x77, 0xfd, 0xf5, 0xf8, 0xfe, 0xf0, 0x72, 0x63, 0x73, 0x7a, 0x74, 0x20,
	};
	if (c >= 128)
		return (char)upper[c - 128];
	return c >= 32 && c <= 126 ? (char)c : ' ';
}

#if CONFIG_RDS_EXTRA
#define RDS_SURE	3u	// times in a row the program type is heard before it is believed (block B, in every group)
#define RDS_SURE_TA	2u	// the same for an announcement: its groups are fewer
#define RDS_PTY_ALARM	31u	// the program type of an emergency message (30 is its test)
#define RDS_TP		0x20u

// v heard sure times in a row
static bool rds_sure(rda5807m_t *dev, unsigned i, uint8_t v, uint8_t sure)
{
	if (dev->rds.heard[i] != v) {
		dev->rds.heard[i] = v;
		dev->rds.times[i] = 0;
	}
	if (dev->rds.times[i] < sure)
		dev->rds.times[i]++;
	return dev->rds.times[i] == sure;
}

// Traffic news or an emergency message on this station now, and where else its program is sent. The chip has no error
// flag for the group's second half, so a frequency counts at its second time, within about two of the longest lists
static void rds_extra(rda5807m_t *dev, const uint16_t g[4])
{
	uint8_t kind = (uint8_t)(g[1] >> 11);	// group type and version
	uint8_t pty = (uint8_t)((g[1] >> 5) & 0x3Fu);
	bool alarm = dev->rds.notice == BCAST_NOTICE_ALARM, traffic = dev->rds.notice == BCAST_NOTICE_TRAFFIC;
	if (rds_sure(dev, 0, pty, RDS_SURE)) {
		alarm = (pty & 0x1Fu) == RDS_PTY_ALARM;
		traffic = traffic && (pty & RDS_TP);
	}
	if (kind <= 1 || kind == 31) {		// 0A, 0B, 15B
		uint8_t ta = (g[1] & 0x10u) != 0;
		if (rds_sure(dev, 1, ta, RDS_SURE_TA))
			traffic = ta && (dev->rds.heard[0] & RDS_TP);
	}
	dev->rds.notice = alarm ? BCAST_NOTICE_ALARM : traffic ? BCAST_NOTICE_TRAFFIC : BCAST_NOTICE_NONE;
	if (kind != 0)
		return;
	if (++dev->rds.af_groups >= 28u) {
		dev->rds.af_groups = 0;
		memset(dev->rds.af_once, 0, sizeof dev->rds.af_once);
	}
	if (g[2] >> 8 == 250u)			// the next one is on long or medium wave
		return;
	for (unsigned s = 0; s < 16; s += 8) {
		uint8_t c = (uint8_t)(g[2] >> s), bit = (uint8_t)(1u << (c & 7u));
		if (c < 1 || c > BCAST_AF_CODES)	// a count or a filler
			continue;
		if (dev->rds.af_once[c >> 3] & bit)
			dev->rds.af[c >> 3] |= bit;
		dev->rds.af_once[c >> 3] |= bit;
	}
}
#endif

static void rds_group(rda5807m_t *dev, bool b_good)
{
	uint16_t g[4];
	for (uint8_t i = 0; i < 4; i++)
		if (!dev->bus->read(dev->bus->ctx, (uint8_t)(0x0Cu + i), &g[i]))
			return;
	// The same group read again tells nothing: a damaged one would count twice, and after a tune it is the old station's
	if (!g[0] || memcmp(g, dev->rds.last, sizeof g) == 0)
		return;
	memcpy(dev->rds.last, g, sizeof g);
	// A single damaged block A must not discard the station name and text.
	if (g[0] != dev->rds.pi && g[0] != dev->rds.candidate) {
		dev->rds.candidate = g[0];
		return;
	}
	dev->rds.candidate = 0;
	if (g[0] != dev->rds.pi) {
		rds_forget(dev);
		dev->rds.pi = g[0];
	}
#if CONFIG_RDS_EXTRA
	if (b_good)
		rds_extra(dev, g);
#else
	(void)b_good;
#endif
	unsigned type = g[1] >> 12;
	if (type == 0) {
		unsigned seg = g[1] & 3u;
		dev->rds.ps[2 * seg] = display_char((uint8_t)(g[3] >> 8));
		dev->rds.ps[2 * seg + 1] = display_char((uint8_t)g[3]);
		dev->rds.ps_mask |= (uint8_t)(1u << seg);
	} else if (type == 2) {
		// Reset on either a Text A/B toggle or a change of group version.
		uint8_t format = (uint8_t)(((g[1] >> 10) & 2u) | ((g[1] >> 4) & 1u));
		if (format != dev->rds.format) {
			dev->rds.format = format;
			memset(dev->rds.text, 0, sizeof dev->rds.text);
		}
		unsigned count = (format & 2u) ? 2u : 4u;
		unsigned at = count * (g[1] & 15u);
		for (unsigned i = 0; i < count; i++) {
			uint8_t c = (uint8_t)(g[4 - count / 2 + i / 2] >> (i & 1u ? 0 : 8));
			if (c == 13) {
				dev->rds.text[at + i] = 0;
				break;
			}
			dev->rds.text[at + i] = display_char(c);
		}
	}
}

bool rda5807m_status(rda5807m_t *dev, rda5807m_status_t *st)
{
	uint16_t a = 0, b = 0;
	if (!dev->on || !dev->bus->read(dev->bus->ctx, RDA5807M_REG_STATUS, &a) ||
	    !dev->bus->read(dev->bus->ctx, RDA5807M_REG_RSSI, &b)) {
		return false;
	}
	st->khz = rda5807m_khz(dev->band, (uint16_t)(a & RDA5807M_READCHAN_MASK));
	st->done = (a & RDA5807M_STC) != 0;
	st->seek_failed = (a & RDA5807M_SF) != 0;
	// RDA5807M v1.1, 0x0A/0x0B. Ignore block E and uncorrectable A or B.
	// An RDS read failure must never interrupt FM audio.
	if (st->done && !st->seek_failed && (a & RDA5807M_RDS_READY) && !(a & 0x0800u) &&
	    !(b & 0x10u) && (b & 12u) != 12u && (b & 3u) != 3u)
		rds_group(dev, (b & 3u) < 2u);
	st->stereo = (a & RDA5807M_ST) != 0;
	st->station = (b & RDA5807M_FM_TRUE) != 0;
	st->rssi = (uint8_t)(b >> RDA5807M_RSSI_SHIFT);
	if (st->done && (dev->r02 & RDA5807M_SEEK)) {
		// The chip cleared SEEK; the shadow follows, and keeps the channel it stopped on
		dev->r02 &= (uint16_t)~RDA5807M_SEEK;
		dev->r03 = (uint16_t)((dev->r03 & ~(RDA5807M_READCHAN_MASK << RDA5807M_CHAN_SHIFT)) |
			((a & RDA5807M_READCHAN_MASK) << RDA5807M_CHAN_SHIFT));
	}
	return true;
}
