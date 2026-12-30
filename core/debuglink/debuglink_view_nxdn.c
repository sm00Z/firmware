// SPDX-License-Identifier: MIT
// Copyright (c) 2026 The RadioFoundry Authors
// The nxdn section: NXDN conventional on the channel (docs/spec/nxdn.md 6, core/radio/radio_nxdn.h): the call heard,
// the settings, what the board's provider gives the rate, the engine's counters. The voice path's are the DMR side's
// (dmr_stats, ambe.*). "nxdn.built=0" without CONFIG_NXDN
#include "config.h"
#include "debuglink/debuglink.h"
#if CONFIG_NXDN
#include "radio/radio_nxdn.h"
#endif

void debuglink_view_nxdn(const radio_view_t *v, dl_text_t *t)
{
#if CONFIG_NXDN
	const radio_nxdn_view_t *n = &v->nxdn;
	radio_nxdn_settings_t s;
	radio_nxdn_stats_t c;

	// The call heard now, or the last one (on=0: the engine is not running on this channel)
	dl_text(t, "nxdn.\1built=1\non=%u\nrx=%u\nplayed=%u\nenc=%u\nunit=%u\nlate=%u\n",
		(n->flags & RADIO_NXDN_ON) != 0, (n->flags & RADIO_NXDN_RX) != 0, (n->flags & RADIO_NXDN_PLAYED) != 0,
		(n->flags & RADIO_NXDN_ENC) != 0, (n->flags & RADIO_NXDN_UNIT) != 0, (n->flags & RADIO_NXDN_LATE) != 0);
	dl_text(t, "nxdn.\1ran=%u\nsrc=%u\ndst=%u\nemergency=%u\ntx=%u\ndeny=%u\n", n->ran, n->src,
		n->dst, n->emergency, n->tx, v->tx_deny);
	// What the board's provider gives the rate in force (AIR_FIT_*: 1 receive, 2 transmit, 4 soft values, 32 rate
	// doubled, 32768 untested), each rate's too
	dl_text(t, "nxdn.\1fit=%u\nfit4800=%u\nfit9600=%u\n", n->fit, (unsigned)radio_nxdn_fit(false),
		(unsigned)radio_nxdn_fit(true));
	radio_nxdn_settings(&s);
	dl_text(t, "nxdn.\1rate=%u\nrx_ran=%u\ntx_ran=%u\nrx_gid=%u\nunit_id=%u\n",
		s.rate9600 ? 9600u : 4800u, s.rx_ran, s.tx_ran, s.rx_gid, s.unit_id);
	dl_text(t, "nxdn.\1unit_call=%u\ntx_dst=%u\ntx_emergency=%u\n", s.unit_call, s.tx_dst, s.emergency);
	if (radio_nxdn_in_force(&s)) {
		// What the engine runs on: a stored NXDN channel's own, else the settings above
		dl_text(t, "nxdn.run.\1rate=%u\nrx_ran=%u\ntx_ran=%u\nrx_gid=%u\n",
			s.rate9600 ? 9600u : 4800u, s.rx_ran, s.tx_ran, s.rx_gid);
		dl_text(t, "nxdn.run.\1unit_id=%u\nunit_call=%u\ntx_dst=%u\n", s.unit_id, s.unit_call,
			s.tx_dst);
	}
	radio_nxdn_stats(&c);
	dl_text(t, "nxdn.\1begins=%u\nbegin_fails=%u\nrx_calls=%u\ntx_calls=%u\ntx_filler=%u\n",
		(unsigned)c.begins, (unsigned)c.begin_fails, (unsigned)c.rx_calls, (unsigned)c.tx_calls,
		(unsigned)c.tx_filler);
	dl_text(t, "nxdn.\1frames=%u\nlich_fail=%u\nsacch_fail=%u\nfacch_fail=%u\nvoice=%u\n",
		(unsigned)c.frames, (unsigned)c.lich_fail, (unsigned)c.sacch_fail, (unsigned)c.facch_fail,
		(unsigned)c.voice);
	dl_text(t, "nxdn.\1voice_held=%u\nfec_bits=%u\nran_rejects=%u\nrx_chunks=%u\n",
		(unsigned)c.voice_held, (unsigned)c.fec_bits, (unsigned)c.ran_rejects, (unsigned)c.rx_chunks);
	dl_text(t, "nxdn.tx_\1underruns=%u\nsyms=%u\n", (unsigned)c.tx_underruns, (unsigned)c.tx_syms);
#else
	(void)v;
	dl_text(t, "nxdn.built=0\n");
#endif
}

void debuglink_nxdn_reset(void)
{
#if CONFIG_NXDN
	radio_nxdn_reset_stats();
#endif
}

void debuglink_view_nxdn_trunk(const radio_view_t *v, dl_text_t *t)
{
#if CONFIG_NXDN
	radio_nxdn_trunk_diag_t trunk;
	if (radio_nxdn_trunk_diag(&trunk)) {
		const radio_nxdn_view_t *n = &v->nxdn;
		dl_text(t, "nxdn.trunk.\1mode=%u\nstate=%u\ntx_enabled=%u\n", n->trunk,
			n->tstate, trunk.tx_enabled);
		dl_text(t, "nxdn.trunk.cac_\1ok=%u\nfail=%u\ndropped=%u\n",
			(unsigned)trunk.cac_ok, (unsigned)trunk.cac_fail, (unsigned)trunk.cac_dropped);
		dl_text(t, "nxdn.trunk.\1control_hz=%u\nlisten_hz=%u\nsite_known=%u\n"
			"location=%06x\ndfa=%u\nbase=%u\nstep=%u\n",
			(unsigned)trunk.control_hz, (unsigned)trunk.listen_hz, trunk.site_known,
			(unsigned)trunk.location, trunk.dfa, trunk.base, trunk.step);
		dl_text(t, "nxdn.trunk.\1assigns=%u\nfollows=%u\nrefusals=%u\n"
			"reason=%u\nassigned_chan=%u\nassigned_hz=%u\n",
			(unsigned)trunk.assigns, (unsigned)trunk.follows, (unsigned)trunk.refusals, trunk.reason,
			trunk.assigned_chan, (unsigned)trunk.assigned_hz);
	} else {
		dl_text(t, "nxdn.trunk.mode=0\n");
	}
#else
	(void)v;
	dl_text(t, "nxdn.built=0\n");
#endif
}
