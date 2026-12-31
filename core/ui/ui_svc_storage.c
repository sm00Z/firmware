// SPDX-License-Identifier: MIT
// Copyright (c) 2026 The RadioFoundry Authors
// Copyright (c) 2026 lyra XE1POC (changes)
// The ui_svc.h calls storage-cps answers (docs/spec/settings-store.md, core/codeplug editing):
//   - settings: each UI setting is read from where it is kept across power cycles. The radio core's own settings
//     (key tones, tone volume, TX timeout, backlight time, battery saver) from radio_get_settings, which the radio
//     core saves and restores itself (ui_svc_apply sends changes there); the preferences in settings_t (brightness,
//     default squelch, hotspot allowed) directly; the DMR data service's answers (radio check, call alert, LRRP) from
//     its settings, which the radio core saves; the UI's own (reply window, mic gain, auto lock, key timing, GPS
//     options) from their settings_t fields; the position settings from the position service, which saves them.
//     Settings nobody stores yet stay in the stub's RAM table.
//   - save to channel, the permanent talk target and the factory reset: the UI task only takes a copy of what to
//     write and hands a job to the housekeeping task (storage_job_post), so the UI never waits for a flash erase. The
//     channel is written with codeplug_set_channel; the radio core re-reads it when codeplug_serial() changes. A job
//     that fails tells the UI with a UI_EV_SAVE_FAILED event (a toast).
#include <string.h>
#include "board.h"
#include "ui_svc.h"
#include "radio/alert_sound.h"
#include "fmt.h"
#include "i18n.h"
#include "radio/voice_audio.h"
#include "radio/radio.h"
#include "settings/settings.h"
#include "settings/settings_pin.h"
#include "radio/ref_trim.h"
#include "radio/digital_rx_trim.h"
#include "storage/storage.h"
#include "storage/tracelog.h"
#include "codeplug/codeplug.h"
#include "codeplug/scan_sets.h"
#include "codeplug/learned_tones.h"
#include "codeplug/codeplug_kv.h"
#include "codeplug/codeplug_keys.h"
#include "radio/radio_keys.h"
#include "dmr/dmr_emergency.h"	// the emergency tone (Settings > Sound); stubs without CONFIG_DMR_EMERGENCY
#include "hal_time.h"
#include "config.h"
#if CONFIG_HOSTLINK
#include "hostlink/hostlink.h"
#endif
#if CONFIG_DMR_DATA_CORE
#include "dmr/dmr_data_api.h"
#endif
#if CONFIG_TFTP
#include "net/tftp_codeplug.h"
#endif
#if CONFIG_ZONE_SHARE
#include "dmr/zone_share_api.h"
#endif
#if CONFIG_DMR_PRIVACY
#include "dmr/dmrPrivacy.h"
#endif
#if CONFIG_POSITION
#include "position/position.h"
#endif
#include "codeplug/codeplug_tag.h"
#if CONFIG_P25
#include "p25/p25_codeplug.h"
#include "radio/radio_p25.h"
#endif
#if CONFIG_NXDN
#include "nxdn/nxdn_codeplug.h"
#include "radio/radio_nxdn.h"
#endif
#if CONFIG_DSTAR
#include "dstar/dstar_codeplug.h"
#endif
#if CONFIG_M17
#include "m17/m17_codeplug.h"
#include "radio/radio_m17.h"
#endif
#if CONFIG_YSF
#include "ysf/ysf_codeplug.h"
#endif
#if CONFIG_KEY_ASSIGN
#include "input/input.h"
#include "input/input_engine.h"
#include "input/keyassign.h"
#endif

// The crash report's target is a contact number in 11 spare bits (settings.h)
#if CONFIG_CRASH_REPORT
#endif

uint32_t ui_svc_feat_storage(void)
{
	return UI_FEAT_SAVE_CHANNEL | UI_FEAT_FACTORY_RESET;
}

static uint16_t clamp16(int32_t v, int32_t lo, int32_t hi)
{
	return (uint16_t)(v < lo ? lo : v > hi ? hi : v);
}

// The UI's on / off settings kept as settings_t.ui_flags bits (0: not one of them)
static uint8_t ui_flag(uint8_t id)
{
	switch (id) {
	case UI_SET_LARGE_TEXT: return SETTINGS_UI_LARGE_TEXT;
	case UI_SET_HINTS: return SETTINGS_UI_HINTS;
	case UI_SET_MESSAGE_TONE: return SETTINGS_UI_MESSAGE_TONE;
	case UI_SET_ALIAS_SHOW: return SETTINGS_UI_ALIAS;
	case UI_SET_PTT_LOCKED: return SETTINGS_UI_PTT_LOCKED;
	case UI_SET_HEAR_ALL_DEFAULT: return SETTINGS_UI_HEAR_ALL;
#if CONFIG_DUAL_WATCH
	case UI_SET_DUAL_TALK_BACK: return SETTINGS_UI_DUAL_TALK_BACK;
#endif
	default: return 0;
	}
}

radio_view_t ui_svc_view;	// ui_svc.h

#if CONFIG_DMR_PRIVACY
// Privacy key slot 1 (settings-store.md 3.1), typed in on the radio. While privacy is on, the radio core holds the
// key in use and writes it back to slot 1 itself, so it gets the new one too (type off turns privacy off)
static void privacy_store(uint8_t type, uint32_t key)
{
	if (type >= DMR_PRIVACY_NUM_TYPES) {
		type = DMR_PRIVACY_OFF;
	}
	if (type == DMR_PRIVACY_MOTOROLA_BP && (key < 1 || key > 255)) {
		key = key == 0 ? 1 : 255;
	}
	key &= 0xFFFFu;
	settings_t *st = settings_begin();
	st->privacy_type[0] = type;
	st->privacy_key[0] = type != DMR_PRIVACY_OFF ? key : 0;
	if (type == DMR_PRIVACY_OFF && st->privacy_active == 1) {
		st->privacy_active = 0;
	}
	settings_end(hal_millis());
	radio_get_view(&ui_svc_view);
	if (ui_svc_view.dmr.privacy) {
		radio_req_dmr_privacy(type, (uint16_t)key);
	}
}
#endif

#if CONFIG_KEY_ASSIGN
static int32_t key_get(uint8_t id);
static bool key_set(uint8_t id, int32_t value);
#endif

#if CONFIG_DMR
static bool dmr_id_post(uint32_t id);	// a job: the codeplug write is the housekeeping task's
#endif
// The settings area's key of a Settings > Sound tone row (radio_keys.h radio_tone_rows)
static uint16_t tone_row_key(uint8_t id)
{
	return id == UI_SET_CALL_END_TONE ? CODEPLUG_KEY_CALL_END_TONE : id == UI_SET_TOT_WARN_TONE ? CODEPLUG_KEY_TOT_WARN_TONE :
		id == UI_SET_BATTERY_TONE ? CODEPLUG_KEY_BATTERY_TONE : CODEPLUG_KEY_TX_DENY_TONE;
}
static bool tone_post(uint16_t key, bool on);
#if CONFIG_DMR_DATA_CORE
// The menu row of a setting kept as a key of the settings area (radio_keys.h), else 0
static uint16_t data_row_key(uint8_t id)
{
	return id == UI_SET_ARS_SERVER ? CODEPLUG_KEY_ARS_SERVER : id == UI_SET_IP_GATEWAY ? CODEPLUG_KEY_IP_GATEWAY : 0;
}
static bool data_id_post(uint16_t key, uint32_t id);	// a job too: the key's write is the housekeeping task's
#endif

static uint8_t w2_home;		// W2WFP: UI_SET_W2_HOME, RAM only, the codeplug is its store (w2_ui_keys)
static uint8_t w2_tg;		// W2WFP: UI_SET_W2_TG, the same
#if CONFIG_W2_STYLES
static uint8_t w2_style;	// W2WFP: UI_SET_W2_STYLE and UI_SET_W2_UTC_OFF, the same (w2wfp.md 30)
// The display styles' count: Standard, Tactical, Modern, WaveX (N2UGS: ui_screens.h UI_W2_STYLE_*)
#define W2_STYLE_MAX	3
static bool w2_style_dirty;	// set on the radio, not yet in the codeplug (style_write_job)
static int8_t w2_utc_off = UI_UTC_AUTO;	// scanner fork: automatic until a codeplug sets an offset
#endif

// A stored value the settings can hold, else what stands for it: the field is read once, so another task's change can't
// come between the check and the value
static int32_t in_range(uint32_t v, uint32_t lo, uint32_t hi, int32_t other)
{
	return v >= lo && v <= hi ? (int32_t)v : other;
}

// Each case reads just its field (SETTINGS_FIELD): a whole settings_t on this frame made it one of the deepest on the
// tasks' paths (docs/dev/stack-check.md)
#if CONFIG_SATELLITES
// The satellite reminder's settings (settings_t.sat)
static uint8_t sat_field(uint8_t i)
{
	uint8_t sat[4];
	for (uint8_t k = 0; k < sizeof sat; k++)
		sat[k] = SETTINGS_FIELD(sat[k]);
	return settings_sat(sat, i);
}
static settings_t *sat_begin(void)	// settings_begin, the bytes the reminder's from now on
{
	settings_t *st = settings_begin();
	uint8_t sat[4];
	for (uint8_t k = 0; k < sizeof sat; k++)
		sat[k] = settings_sat(st->sat, k);
	memcpy(st->sat, sat, sizeof sat);
	return st;
}
#endif

int32_t ui_svc_setting_get(uint8_t id)
{
	radio_settings_t rs;
	// W2WFP: the codeplug's UI keys, kept in RAM (w2_ui_keys)
	if (id == UI_SET_W2_HOME) {
		return w2_home;
	}
	if (id == UI_SET_W2_TG) {
		return w2_tg;
	}
#if CONFIG_W2_STYLES
	if (id == UI_SET_W2_STYLE) {
		return w2_style;
	}
	if (id == UI_SET_W2_UTC_OFF) {
		return w2_utc_off;
	}
#endif
#if CONFIG_KEY_ASSIGN
	if (id >= UI_SET_KEY_FIRST && id <= UI_SET_KEY_LAST) {
		return key_get(id);
	}
#endif
	switch (id) {
	case UI_SET_KEY_TONES:
	case UI_SET_TONE_VOLUME:
#if CONFIG_KEY_SOUND
	case UI_SET_KEY_SOUND:
	case UI_SET_KEY_PITCH:
	case UI_SET_KEY_VOLUME:
#endif
	case UI_SET_TOT_S:
	case UI_SET_BACKLIGHT_S:
	case UI_SET_BATTERY_SAVER:
		radio_get_settings(&rs);
		if (id == UI_SET_KEY_TONES)
			return rs.key_beep;
		if (id == UI_SET_TONE_VOLUME)
			return (rs.beep_level + 5) / 10;
#if CONFIG_KEY_SOUND
		if (id == UI_SET_KEY_SOUND)
			return RADIO_KEY_SOUND(rs.key_sound);
		if (id == UI_SET_KEY_PITCH)
			return RADIO_KEY_PITCH(rs.key_sound);
		if (id == UI_SET_KEY_VOLUME)
			return RADIO_KEY_VOLUME(rs.key_sound);
#endif
		if (id == UI_SET_TOT_S)
			return rs.tot_s;
		if (id == UI_SET_BACKLIGHT_S)	// < 0: dims, never goes off
			return rs.backlight_off_s == 0 && rs.backlight_dim_s != 0 ? -(int32_t)rs.backlight_dim_s
										    : rs.backlight_dim_s;
		return rs.rx_save != 0;
	case UI_SET_VOLUME:
		return radio_volume_step(SETTINGS_FIELD(volume));
	case UI_SET_KNOB_WHEN_LOCKED:
		return (SETTINGS_FIELD(sound_flags) & SETTINGS_KNOB_LOCK) == 0;	// stored as the lock, shown as the knob working
	case UI_SET_BRIGHTNESS:
		return in_range(SETTINGS_FIELD(brightness), 10, 100, 100);
	case UI_SET_SQUELCH:
		return in_range(SETTINGS_FIELD(squelch), 0, 9, ui_svc_ram_get(id));
#if CONFIG_RX_EXT
	case UI_SET_RX_EXT:
		return (SETTINGS_FIELD(cp_flags) & SETTINGS_CP_RX_EXT) != 0;
#endif
#if CONFIG_SCAN_P25T
	case UI_SET_SCAN_P25T:
#endif
#if CONFIG_SCAN_THOROUGH
	case UI_SET_SCAN_THOROUGH:
#endif
#if CONFIG_MONITOR_DMR
	case UI_SET_MONITOR_DMR:
#endif
#if CONFIG_WEAK_UHF
	case UI_SET_WEAK_UHF:
#endif
#if CONFIG_RX_OPTIONS
		return (SETTINGS_FIELD(cp_flags) & (uint32_t)SETTINGS_CP_OPT_SCAN_P25T << (id - UI_SET_SCAN_P25T)) != 0;
#endif
	case UI_SET_HOTSPOT_AUTO:
		return SETTINGS_FIELD(hotspot_allowed) != 0;
	case UI_SET_REPLY_S:
		radio_get_settings(&rs);
		return ui_svc_reply_shown(&rs);
#if CONFIG_SFR
	case UI_SET_SFR_RX:
		radio_get_settings(&rs);
		return rs.sfr_rx;
#endif
#if CONFIG_SFR_CWID
	case UI_SET_SFR_CWID:
		radio_get_settings(&rs);
		return rs.sfr_cwid;
#endif
#if CONFIG_DUAL_WATCH
	case UI_SET_DUAL_DELAY_MS:
		radio_get_settings(&rs);
		return rs.dual_delay_ms;
#endif
#if CONFIG_BCAST_FM
	case UI_SET_BCAST_STEP:
		radio_get_settings(&rs);
		return rs.bcast_step == RADIO_BCAST_STEP_100 ? 100 : 200;
#endif
	case UI_SET_MIC_GAIN:
		return in_range(SETTINGS_FIELD(mic_gain), 0, 10, 5);
#if CONFIG_DIGITAL_RX_TRIM
	case UI_SET_DIGITAL_RX_TRIM:
		return digital_rx_trim_db(SETTINGS_FIELD(digital_rx_trim));
#endif
	case UI_SET_REF_TRIM:
		return ref_trim_clamp(SETTINGS_FIELD(ref_trim_ppb));
	case UI_SET_VFO_STEP:
		return in_range(SETTINGS_FIELD(vfo_step_hz), 1000u, 1000000u, 0) / 10;
#if CONFIG_DUAL_WATCH
	case UI_SET_DUAL_B: {
		int32_t b = SETTINGS_FIELD(dual_b);
		if (b == SETTINGS_DUAL_VFO || b == SETTINGS_DUAL_VFO + 1u)
			b = UI_DUAL_B_VFO + (b - (int32_t)SETTINGS_DUAL_VFO);
		else if (b > (int32_t)SETTINGS_DUAL_VFO)
			b -= 2;		// sm00Z: channels from 1025 on are kept past the two VFOs' numbers
		if (b > UI_DUAL_B_VFO2)
			return 0;
		return b | ((SETTINGS_FIELD(dual_state) & SETTINGS_DUAL_ON) ? UI_DUAL_ON : 0) |
		       ((SETTINGS_FIELD(dual_state) & SETTINGS_DUAL_B_SEL) ? UI_DUAL_B_SEL : 0);
	}
#endif
	case UI_SET_AUTO_LOCK_S:
		return SETTINGS_FIELD(auto_lock_s);
	case UI_SET_LONG_PRESS_MS:
		return in_range(SETTINGS_FIELD(long_press_ms), 1, UINT16_MAX, ui_svc_ram_get(id));
	case UI_SET_REPEAT_MS:
		return in_range(SETTINGS_FIELD(repeat_ms), 1, UINT16_MAX, ui_svc_ram_get(id));
	case UI_SET_GPS:
		return SETTINGS_FIELD(gps) != 0;
	case UI_SET_POS_FORMAT:
		return in_range(SETTINGS_FIELD(pos_format), 0, UI_POS_FORMAT_MAX, UI_POS_DEGREES);
	case UI_SET_POS_SEND_S:
		return SETTINGS_FIELD(pos_send_s);
	case UI_SET_LANGUAGE:
		return (int32_t)((uint8_t)SETTINGS_FIELD(lang[0]) << 8 | (uint8_t)SETTINGS_FIELD(lang[1]));
	case UI_SET_LARGE_TEXT:
	case UI_SET_HINTS:
	case UI_SET_MESSAGE_TONE:
	case UI_SET_ALIAS_SHOW:
	case UI_SET_PTT_LOCKED:
	case UI_SET_HEAR_ALL_DEFAULT:
#if CONFIG_DUAL_WATCH
	case UI_SET_DUAL_TALK_BACK:
#endif
		return (SETTINGS_FIELD(ui_flags) & ui_flag(id)) != 0;
	case UI_SET_VIBRATE:
		return (SETTINGS_FIELD(ui_flags) & SETTINGS_UI_NO_VIBRATE) == 0;
#if CONFIG_KEY_SOUND
	case UI_SET_KEY_IN_CALL:
		return (SETTINGS_FIELD(sound_flags) & SETTINGS_KEYS_QUIET) == 0;	// stored as quiet, shown as heard
#endif
	case UI_SET_HOME_ZONE:
	case UI_SET_HOME_COMPACT_DUAL:
		return id == UI_SET_HOME_ZONE ? !(SETTINGS_FIELD(home_flags) & SETTINGS_HOME_NO_ZONE) :
		       (SETTINGS_FIELD(home_flags) & SETTINGS_HOME_COMPACT_DUAL) != 0;
	case UI_SET_SCAN_CHANNEL_NUMBER:
		return !(SETTINGS_FIELD(home_flags) & SETTINGS_HOME_NO_SCAN_NUMBER);
#if CONFIG_ALERTS
	case UI_SET_ALERT_PAGE:
	case UI_SET_ALERT_EMERGENCY:
	case UI_SET_ALERT_WEATHER: {
		uint8_t k = (uint8_t)(id - UI_SET_ALERT_PAGE);
		k = SETTINGS_FIELD(alert[k / 2u]) >> (k % 2u * 4u) & 0x0Fu;
		return k < ALERT_SND_COUNT ? k : ALERT_SND_STANDARD;
	}
	case UI_SET_ALERT_PAGER:
		return in_range(SETTINGS_FIELD(pager_sound) & 0x0F, 0, ALERT_SND_COUNT - 1, ALERT_SND_STANDARD);
#if CONFIG_SATELLITES
	case UI_SET_ALERT_SATELLITE:
		return in_range(sat_field(SETTINGS_SAT_SOUND) & 0x0F, 0, ALERT_SND_COUNT - 1, ALERT_SND_STANDARD);
#endif
#if CONFIG_WEATHER
	case UI_SET_WEATHER:
		return SETTINGS_FIELD(alert[1]) >> SETTINGS_ALERT_WEATHER_SHIFT & 3u;
	case UI_SET_WEATHER_QUIET:
		return (SETTINGS_FIELD(alert[1]) & SETTINGS_ALERT_WEATHER_QUIET) != 0;
#endif
	case UI_SET_ALERT_ALL_EMERG:
		return (SETTINGS_FIELD(alert[1]) & SETTINGS_ALERT_ALL_EMERGENCIES) != 0;
#endif
#if CONFIG_TRACE_LOG
	case UI_SET_TRACE:
		return (SETTINGS_FIELD(sound_flags) & SETTINGS_TRACE) != 0;
#endif
#if CONFIG_FIRE_TONES
#if CONFIG_TONE_LEARN
	case UI_SET_TONE_LEARN:
		return (SETTINGS_FIELD(sound_flags) & SETTINGS_TONE_LEARN) != 0;
#endif
	case UI_SET_FIRE_QUIET:
		return (SETTINGS_FIELD(home_flags) & SETTINGS_HOME_NO_FIRE_QUIET) == 0;
#endif
#if CONFIG_UNITS
	case UI_SET_UNITS:
		return (SETTINGS_FIELD(home_flags) & SETTINGS_HOME_IMPERIAL) ? UI_UNITS_IMPERIAL : UI_UNITS_METRIC;
#endif
#if CONFIG_DMR_REPLAY
	case UI_SET_DMR_REPLAY:
		return ui_svc_view.dmr.replay_enabled;
#elif CONFIG_CALL_RECORD
	case UI_SET_DMR_REPLAY:
		return in_range(SETTINGS_FIELD(rec_mode), 0, RADIO_REC_MODES - 1, RADIO_REC_ALL);
#endif
#if CONFIG_SATELLITES
	case UI_SET_SAT_REMIND:
		return (sat_field(SETTINGS_SAT_SOUND) & SETTINGS_SAT_REMIND) != 0;
	case UI_SET_SAT_BEFORE:
		return in_range(sat_field(SETTINGS_SAT_BEFORE), 1, 60, 5);
	case UI_SET_SAT_HEIGHT:
		return in_range(sat_field(SETTINGS_SAT_HEIGHT) & 0x7F, 0, 90, 20);
#endif
#if CONFIG_FM_RECORD
	case UI_SET_FM_REC:
		return in_range(SETTINGS_FIELD(fm_rec), 0, 100u, 0);
#endif
#if UI_ALERT_SCREENS
	case UI_SET_SHOW_PAGE: case UI_SET_SHOW_EMERGENCY: case UI_SET_SHOW_WEATHER: case UI_SET_SHOW_PAGER:
		return in_range(SETTINGS_FIELD(alert_screen[id - UI_SET_SHOW_PAGE]) & 0x0F, 0, UI_SHOW_COUNT - 1, UI_SHOW_KEEP);
	case UI_SET_COLOR_PAGE: case UI_SET_COLOR_EMERGENCY: case UI_SET_COLOR_WEATHER: case UI_SET_COLOR_PAGER:
		return in_range(SETTINGS_FIELD(alert_screen[id - UI_SET_COLOR_PAGE]) >> 4, 0, UI_ALERT_COLORS, 0);
#if CONFIG_SATELLITES
	case UI_SET_SHOW_SATELLITE:
		return in_range(sat_field(SETTINGS_SAT_SCREEN) & 0x0F, 0, UI_SHOW_COUNT - 1, UI_SHOW_KEEP);
	case UI_SET_COLOR_SATELLITE:
		return in_range(sat_field(SETTINGS_SAT_SCREEN) >> 4, 0, UI_ALERT_COLORS, 0);
#endif
	case UI_SET_ALERT_REMIND:
		return SETTINGS_FIELD(pager_sound) >> 4 & 3u;
#endif
#if CONFIG_P25_TRUNK
	case UI_SET_REPLY_WAIT:
	{
		const int v = SETTINGS_FIELD(pager_sound) >> 6;
		return (int16_t)(v == RADIO_P25_REPLY_OLD_OFF ? RADIO_P25_REPLY_OFF : v);
	}
#endif
	case UI_SET_HOME_TEXT_COLOR:
		return in_range(SETTINGS_FIELD(home_text_color), 0, UI_ACCENT_COUNT - 1, UI_ACCENT_DEFAULT);
	case UI_SET_THEME:
		return settings_theme_of(SETTINGS_FIELD(theme));
	case UI_SET_ACCENT:
		return SETTINGS_FIELD(accent) & SETTINGS_ACCENT_COLOR;
	case UI_SET_STRIP:
		return (SETTINGS_FIELD(accent) & SETTINGS_ACCENT_PLAIN) == 0;
	case UI_SET_UPDOWN_HOME:
		return settings_updown_home_of(SETTINGS_FIELD(updown_home));
	case UI_SET_LABEL_FIRST:
		return (SETTINGS_FIELD(updown_home) & SETTINGS_HOME_LABEL_FIRST) != 0;
	case UI_SET_LOW_BATTERY:
		return SETTINGS_FIELD(low_batt_pct);
	case UI_SET_AUTO_OFF_MIN:
		return SETTINGS_FIELD(auto_off_min);
	case UI_SET_TALK_PERMIT:
	case UI_SET_SCAN_TONE:
		radio_get_settings(&rs);
		return id == UI_SET_TALK_PERMIT ? rs.talk_permit : rs.scan_beep;
	case UI_SET_PERMIT_STYLE:
		radio_get_settings(&rs);
		return rs.permit_style;
	case UI_SET_ROGER_BEEP:
		radio_get_settings(&rs);
		return !CONFIG_MDC1200 && rs.roger_beep == RADIO_FM_ROGER_MDC ? RADIO_FM_ROGER_OFF : rs.roger_beep;
	case UI_SET_FM_ROGER_MDC_ID:
		radio_get_settings(&rs);
		return rs.fm_roger_mdc_id;
	case UI_SET_MDC_TX:
		radio_get_settings(&rs);
		return !rs.mdc_tx_off;
	case UI_SET_MDC_LEVEL:
		radio_get_settings(&rs);
		return rs.mdc_level;
	case UI_SET_VFO_SCAN_LOW:
	case UI_SET_VFO_SCAN_HIGH:
		radio_get_settings(&rs);
		return (int32_t)(id == UI_SET_VFO_SCAN_LOW ? rs.scan_lo_hz : rs.scan_hi_hz);
	case UI_SET_RADIO_LED_MODE:
		radio_get_settings(&rs);
		return rs.led_mode;
	case UI_SET_ZONE_SCAN_DWELL:
		radio_get_settings(&rs);
		return rs.zone_scan_dwell_ms;
	case UI_SET_SCAN_DELAY_MS:
		radio_get_settings(&rs);
		return rs.scan_delay_ms;
	case UI_SET_DMR_ROGER:
		radio_get_settings(&rs);
		return rs.dmr_roger;
	case UI_SET_CALL_END_TONE:
	case UI_SET_TOT_WARN_TONE:
	case UI_SET_BATTERY_TONE:
	case UI_SET_TX_DENY_TONE: {
		// The keys' bits come from the radio core (no flash read here, which sat on the radio and UI tasks' deepest
		// paths)
		radio_get_settings(&rs);
		int row = radio_tone_row(tone_row_key(id));
		return row < 0 || (rs.tones_off >> row & 1u) == 0;
	}
	case UI_SET_EMERGENCY_TONE: {
		dmr_emergency_settings_t es;
		dmr_emergency_get_settings(&es);
		return es.rx_tone;
	}
	case UI_SET_TFTP_WRITE:
		return (SETTINGS_FIELD(net_flags) & SETTINGS_NET_TFTP_NO_WRITE) == 0;
#if CONFIG_ZONE_SHARE
	case UI_SET_ZONE_OFFERS:
		return settings_zs_accept_of(SETTINGS_FIELD(zs_offers));
#endif
#if CONFIG_DMR
	case UI_SET_DMR_ID:
		return (int32_t)codeplug_dmr_id();
#endif
	// W2WFP audio (w2wfp.md 36)
	case UI_SET_W2_MIC_SENS: {
		uint8_t v = SETTINGS_FIELD(w2_audio[0]) & 3u;
		return v <= MIC_SENS_HIGH ? v : MIC_SENS_MEDIUM;
	}
	case UI_SET_W2_RX_SENS:
		return (SETTINGS_FIELD(w2_audio[0]) >> 2) & 3u;
	case UI_SET_W2_EQ_RX:
	case UI_SET_W2_EQ_TX: {
		uint8_t v = id == UI_SET_W2_EQ_RX ? (SETTINGS_FIELD(w2_audio[0]) >> 4) & 7u : SETTINGS_FIELD(w2_audio[1]) & 7u;
		return v < VOICE_EQ_STYLES ? v : VOICE_EQ_FLAT;
	}
	case UI_SET_NOISE_REDUCTION:
		return (SETTINGS_FIELD(accent) & SETTINGS_AUDIO_NO_NOISE_REDUCTION) == 0;
	case UI_SET_MIC_AGC:
		return (SETTINGS_FIELD(accent) & SETTINGS_AUDIO_AGC) != 0;
#if CONFIG_DMR_ROAMING
	case UI_SET_ROAM_SURVEY:
	case UI_SET_ROAM_BEACON_S:
	case UI_SET_ROAM_BEACON_LEN:
	case UI_SET_ROAM_PROBE:
		radio_get_settings(&rs);
		return id == UI_SET_ROAM_SURVEY ? rs.roam_survey : id == UI_SET_ROAM_BEACON_S ? rs.roam_beacon_s :
			id == UI_SET_ROAM_BEACON_LEN ? rs.roam_beacon_len_s : rs.roam_probe;
#endif
#if CONFIG_DMR_PRIVACY
	case UI_SET_PRIVACY_TYPE:
		return in_range(SETTINGS_FIELD(privacy_type[0]), 0, DMR_PRIVACY_NUM_TYPES - 1, DMR_PRIVACY_OFF);
	case UI_SET_PRIVACY_KEY:
		return (int32_t)(SETTINGS_FIELD(privacy_key[0]) & 0xFFFFu);
#endif
#if CONFIG_DMR_DATA_CORE
	case UI_SET_CHECK_REPLY:
	case UI_SET_ALERT_ANSWER:
	case UI_SET_POS_REPLY:
	case UI_SET_ARS_SERVER:
	case UI_SET_IP_GATEWAY: {
		dmrDataSettings_t ds;
		dmr_data_get_settings(&ds);
		if (data_row_key(id) != 0) {
			const codeplug_key_row_t *k = codeplug_keys_find(radio_keys, RADIO_KEYS_N, data_row_key(id));
			return k != NULL ? (int32_t)codeplug_keys_field(k, &ds) : 0;
		}
		return id == UI_SET_CHECK_REPLY ? ds.radioCheckReply : id == UI_SET_ALERT_ANSWER ? ds.callAlertAck :
			ds.lrrpReply;
	}
#endif
	case UI_SET_MSG_FORMAT:
#if CONFIG_DMR_SMS
		{
			dmrDataSettings_t ds;
			dmr_data_get_settings(&ds);
			return ds.smsFormat;
		}
#else
		return 2;
#endif
#if CONFIG_CRASH_REPORT
	case UI_SET_CRASH_MODE:
		return in_range(settings_crash_mode_of(SETTINGS_FIELD(accent)), 0, UI_CRASH_SEND_AUTO, UI_CRASH_SEND_OFF);
	case UI_SET_CRASH_CONTACT:
		return settings_crash_contact_of(SETTINGS_FIELD(theme), SETTINGS_FIELD(updown_home));
#endif
#if CONFIG_USB_NETWORK && CONFIG_HOSTLINK
	case UI_SET_USB_BOOT_NET:
		return SETTINGS_FIELD(usb_mode) == 1;
	case UI_SET_PC_ENDPOINT:
		return (SETTINGS_FIELD(net_flags) & SETTINGS_NET_PASSTHROUGH) != 0;
	case UI_SET_USB_FIXED_LINK:
		return (SETTINGS_FIELD(net_flags) & SETTINGS_NET_FIXED_LINK) != 0;
#endif
#if CONFIG_POSITION
	case UI_SET_POS_SOURCE:
	case UI_SET_POS_FIXED_LAT:
	case UI_SET_POS_FIXED_LON:
	case UI_SET_POS_DMR_CALLS: {
		position_cfg_t pc;
		position_get_cfg(&pc);
		return id == UI_SET_POS_SOURCE ? pc.pref : id == UI_SET_POS_FIXED_LAT ? pc.fix_lat :
		       id == UI_SET_POS_FIXED_LON ? pc.fix_lon : pc.dmr_gps;
	}
#endif
	default:
		return ui_svc_ram_get(id);
	}
}


bool ui_svc_setting_set(uint8_t id, int32_t value)
{
	settings_t *st;
	if (id == UI_SET_W2_HOME) {
		w2_home = value != 0;
		return true;
	}
	if (id == UI_SET_W2_TG) {
		w2_tg = (uint8_t)(value >= 0 && value <= 2 ? value : 0);
		return true;
	}
#if CONFIG_W2_STYLES
	if (id == UI_SET_W2_STYLE) {
		w2_style = (uint8_t)(value >= 0 && value <= W2_STYLE_MAX ? value : 0);
		// Chosen on the radio (Settings > Display): written back to the codeplug's key, so the CPS reads it and a
		// power cycle keeps it. A codeplug landing sets the value it holds, which needs no write
		uint8_t stored = 0;
		if (codeplug_kv_get(CODEPLUG_KEY_W2_STYLE, &stored, 1) < 1 || stored > W2_STYLE_MAX)
			stored = 0;	// absent or out of range: Standard, as w2_ui_keys reads it
		w2_style_dirty = stored != w2_style;
		return true;
	}
	if (id == UI_SET_W2_UTC_OFF) {
		w2_utc_off = (int8_t)((value >= -12 && value <= 14) || value == UI_UTC_AUTO ? value : UI_UTC_AUTO);
		return true;
	}
#endif
#if CONFIG_KEY_ASSIGN
	if (id >= UI_SET_KEY_FIRST && id <= UI_SET_KEY_LAST) {
		return key_set(id, value);
	}
#endif
	switch (id) {
	case UI_SET_KEY_TONES:
	case UI_SET_TONE_VOLUME:
#if CONFIG_KEY_SOUND
	case UI_SET_KEY_SOUND:
	case UI_SET_KEY_PITCH:
	case UI_SET_KEY_VOLUME:
#endif
	case UI_SET_TOT_S:
	case UI_SET_BACKLIGHT_S:
	case UI_SET_BATTERY_SAVER:
	case UI_SET_REPLY_S:
	case UI_SET_TALK_PERMIT:
	case UI_SET_SCAN_TONE:
	case UI_SET_RADIO_LED_MODE:
	case UI_SET_PERMIT_STYLE:
	case UI_SET_ROGER_BEEP:
	case UI_SET_FM_ROGER_MDC_ID:
	case UI_SET_MDC_TX:
	case UI_SET_MDC_LEVEL:
	case UI_SET_VFO_SCAN_LOW:
	case UI_SET_VFO_SCAN_HIGH:
	case UI_SET_ZONE_SCAN_DWELL:
	case UI_SET_SCAN_DELAY_MS:
	case UI_SET_DMR_ROGER:
#if CONFIG_SFR
	case UI_SET_SFR_RX:
#endif
#if CONFIG_SFR_CWID
	case UI_SET_SFR_CWID:
#endif
#if CONFIG_DUAL_WATCH
	case UI_SET_DUAL_DELAY_MS:
#endif
#if CONFIG_BCAST_FM
	case UI_SET_BCAST_STEP:
#endif
#if CONFIG_DMR_ROAMING
	case UI_SET_ROAM_SURVEY:
	case UI_SET_ROAM_BEACON_S:
	case UI_SET_ROAM_BEACON_LEN:
	case UI_SET_ROAM_PROBE:
#endif
		return true;	// ui_svc_apply hands it to the radio core, which saves it
	case UI_SET_LARGE_TEXT:
	case UI_SET_HINTS:
	case UI_SET_MESSAGE_TONE:
	case UI_SET_ALIAS_SHOW:
	case UI_SET_PTT_LOCKED:
	case UI_SET_HEAR_ALL_DEFAULT:
#if CONFIG_DUAL_WATCH
	case UI_SET_DUAL_TALK_BACK:
#endif
		st = settings_begin();
		st->ui_flags = (uint8_t)(value != 0 ? st->ui_flags | ui_flag(id) : st->ui_flags & ~ui_flag(id));
		settings_end(hal_millis());
		return true;
	case UI_SET_LABEL_FIRST:
		st = settings_begin();
		st->updown_home = (uint8_t)(value != 0 ? st->updown_home | SETTINGS_HOME_LABEL_FIRST :
					    st->updown_home & ~SETTINGS_HOME_LABEL_FIRST);
		settings_end(hal_millis());
		return true;
	case UI_SET_VIBRATE:
		st = settings_begin();
		st->ui_flags = (uint8_t)(value != 0 ? st->ui_flags & ~SETTINGS_UI_NO_VIBRATE :
					 st->ui_flags | SETTINGS_UI_NO_VIBRATE);
		settings_end(hal_millis());
		return true;
	case UI_SET_HOME_ZONE:
	case UI_SET_HOME_COMPACT_DUAL: {
		uint8_t flag = id == UI_SET_HOME_ZONE ? SETTINGS_HOME_NO_ZONE : SETTINGS_HOME_COMPACT_DUAL;
		bool set = (value != 0) != (id == UI_SET_HOME_ZONE);
		st = settings_begin();
		st->home_flags = (uint8_t)(set ? st->home_flags | flag : st->home_flags & ~flag);
		settings_end(hal_millis());
		return true;
	}
	case UI_SET_SCAN_CHANNEL_NUMBER:
		st = settings_begin();
		st->home_flags = (uint8_t)(value != 0 ? st->home_flags & ~SETTINGS_HOME_NO_SCAN_NUMBER :
					   st->home_flags | SETTINGS_HOME_NO_SCAN_NUMBER);
		settings_end(hal_millis());
		return true;
#if CONFIG_KEY_SOUND
	case UI_SET_KEY_IN_CALL:
		st = settings_begin();
		st->sound_flags = (uint8_t)(value != 0 ? st->sound_flags & ~SETTINGS_KEYS_QUIET : st->sound_flags | SETTINGS_KEYS_QUIET);
		radio_keys_quiet(value == 0);
		settings_end(hal_millis());
		return true;
#endif
#if CONFIG_ALERTS
#if CONFIG_SATELLITES
	case UI_SET_ALERT_SATELLITE:
		st = sat_begin();
		st->sat[SETTINGS_SAT_SOUND] = (uint8_t)((st->sat[SETTINGS_SAT_SOUND] & 0xF0u) | (uint8_t)clamp16(value, 0, ALERT_SND_COUNT - 1));
		radio_satellite_sound(st->sat[SETTINGS_SAT_SOUND] & 0x0Fu);
		settings_end(hal_millis());
		return true;
#endif
	case UI_SET_ALERT_PAGER:
		st = settings_begin();
		st->pager_sound = (uint8_t)((st->pager_sound & 0xF0u) | (uint8_t)clamp16(value, 0, ALERT_SND_COUNT - 1));
		radio_pager_sound(st->pager_sound & 0x0Fu);
		settings_end(hal_millis());
		return true;
	case UI_SET_ALERT_PAGE:
	case UI_SET_ALERT_EMERGENCY:
	case UI_SET_ALERT_WEATHER: {
		uint8_t k = (uint8_t)(id - UI_SET_ALERT_PAGE), shift = (uint8_t)(k % 2u * 4u);
		st = settings_begin();
		st->alert[k / 2u] = (uint8_t)((st->alert[k / 2u] & ~(0x0Fu << shift)) |
					      (uint32_t)clamp16(value, 0, ALERT_SND_COUNT - 1) << shift);
		radio_alert_sounds(st->alert);
		settings_end(hal_millis());
		return true;
	}
#if CONFIG_WEATHER
	case UI_SET_WEATHER_QUIET:
		st = settings_begin();
		st->alert[1] = (uint8_t)(value != 0 ? st->alert[1] | SETTINGS_ALERT_WEATHER_QUIET : st->alert[1] & ~SETTINGS_ALERT_WEATHER_QUIET);
		radio_alert_sounds(st->alert);
		settings_end(hal_millis());
		return true;
	case UI_SET_WEATHER:
		st = settings_begin();
		st->alert[1] = (uint8_t)((st->alert[1] & ~(3u << SETTINGS_ALERT_WEATHER_SHIFT)) |
					 (uint32_t)clamp16(value, 0, 3) << SETTINGS_ALERT_WEATHER_SHIFT);
		radio_alert_sounds(st->alert);
		settings_end(hal_millis());
		return true;
#endif
	case UI_SET_ALERT_ALL_EMERG:
		st = settings_begin();
		st->alert[1] = (uint8_t)(value != 0 ? st->alert[1] | SETTINGS_ALERT_ALL_EMERGENCIES :
					 st->alert[1] & ~SETTINGS_ALERT_ALL_EMERGENCIES);
		settings_end(hal_millis());
		return true;
#endif
#if CONFIG_TRACE_LOG
	case UI_SET_TRACE:
		st = settings_begin();
		st->sound_flags = (uint8_t)(value != 0 ? st->sound_flags | SETTINGS_TRACE : st->sound_flags & ~SETTINGS_TRACE);
		tracelog_set(value != 0);
		settings_end(hal_millis());
		return true;
#endif
#if CONFIG_FIRE_TONES
#if CONFIG_TONE_LEARN
	case UI_SET_TONE_LEARN:
		st = settings_begin();
		st->sound_flags = (uint8_t)(value != 0 ? st->sound_flags | SETTINGS_TONE_LEARN : st->sound_flags & ~SETTINGS_TONE_LEARN);
		radio_tone_learn(value != 0);
		settings_end(hal_millis());
		return true;
#endif
	case UI_SET_FIRE_QUIET:
		st = settings_begin();
		st->home_flags = (uint8_t)(value != 0 ? st->home_flags & ~SETTINGS_HOME_NO_FIRE_QUIET :
					   st->home_flags | SETTINGS_HOME_NO_FIRE_QUIET);
		settings_end(hal_millis());
		return true;
#endif
#if CONFIG_UNITS
	case UI_SET_UNITS:
		st = settings_begin();
		st->home_flags = (uint8_t)(value == UI_UNITS_IMPERIAL ? st->home_flags | SETTINGS_HOME_IMPERIAL :
					   st->home_flags & ~SETTINGS_HOME_IMPERIAL);
		settings_end(hal_millis());
		return true;
#endif
#if CONFIG_DMR_REPLAY
	case UI_SET_DMR_REPLAY:
		return (value == 0 || ui_svc_view.dmr.codec) &&
		       radio_req_dmr_replay(value ? RADIO_DMR_REPLAY_ON : RADIO_DMR_REPLAY_OFF);
#elif CONFIG_CALL_RECORD
	case UI_SET_DMR_REPLAY:
		st = settings_begin();
		st->rec_mode = (uint8_t)clamp16(value, 0, RADIO_REC_MODES - 1);
		radio_rec_set_mode(st->rec_mode);
		settings_end(hal_millis());
		return true;
#endif
#if CONFIG_FM_RECORD
	case UI_SET_FM_REC:
		st = settings_begin();
		st->fm_rec = (uint8_t)clamp16(value, 0, 100);
		radio_rec_set_share(st->fm_rec);
		settings_end(hal_millis());
		return true;
#endif
#if UI_ALERT_SCREENS
	case UI_SET_SHOW_PAGE: case UI_SET_SHOW_EMERGENCY: case UI_SET_SHOW_WEATHER: case UI_SET_SHOW_PAGER: case UI_SET_SHOW_SATELLITE:
	case UI_SET_COLOR_PAGE: case UI_SET_COLOR_EMERGENCY: case UI_SET_COLOR_WEATHER: case UI_SET_COLOR_PAGER: case UI_SET_COLOR_SATELLITE: {
		bool color = id >= UI_SET_COLOR_PAGE;
		uint8_t kind = (uint8_t)(id - (color ? UI_SET_COLOR_PAGE : UI_SET_SHOW_PAGE)), *b;
#if CONFIG_SATELLITES
		st = kind == ALERT_SND_SATELLITE ? sat_begin() : settings_begin();
		b = kind == ALERT_SND_SATELLITE ? &st->sat[SETTINGS_SAT_SCREEN] : &st->alert_screen[kind];
#else
		if (kind >= sizeof st->alert_screen)
			return false;
		st = settings_begin();
		b = &st->alert_screen[kind];
#endif
		*b = (uint8_t)(color ? (*b & 0x0Fu) | (uint8_t)clamp16(value, 0, UI_ALERT_COLORS) << 4 :
			       (*b & 0xF0u) | (uint8_t)clamp16(value, 0, UI_SHOW_COUNT - 1));
		settings_end(hal_millis());
		return true;
	}
#if CONFIG_SATELLITES
	case UI_SET_SAT_REMIND: case UI_SET_SAT_BEFORE: case UI_SET_SAT_HEIGHT:
		st = sat_begin();
		if (id == UI_SET_SAT_REMIND)
			st->sat[SETTINGS_SAT_SOUND] = (uint8_t)((st->sat[SETTINGS_SAT_SOUND] & 0x0Fu) | (value != 0 ? SETTINGS_SAT_REMIND : 0u));
		else if (id == UI_SET_SAT_BEFORE)
			st->sat[SETTINGS_SAT_BEFORE] = (uint8_t)clamp16(value, 1, 60);
		else
			st->sat[SETTINGS_SAT_HEIGHT] = (uint8_t)(clamp16(value, 0, 90) | (int16_t)SETTINGS_SAT_SET);
		settings_end(hal_millis());
		return true;
#endif
	case UI_SET_ALERT_REMIND:
		st = settings_begin();
		st->pager_sound = (uint8_t)((st->pager_sound & 0xCFu) | (uint8_t)clamp16(value, 0, UI_REMIND_COUNT - 1) << 4);
		settings_end(hal_millis());
		return true;
#endif
#if CONFIG_P25_TRUNK
	case UI_SET_REPLY_WAIT:
		value = value != RADIO_P25_REPLY_1_S && value != RADIO_P25_REPLY_2_5_S ? RADIO_P25_REPLY_OFF : value;
		st = settings_begin();
		st->pager_sound = (uint8_t)((st->pager_sound & 0x3Fu) | (uint8_t)value << 6);
		settings_end(hal_millis());
		radio_p25_reply_wait((uint8_t)value);
		return true;
#endif
	case UI_SET_HOME_TEXT_COLOR:
		st = settings_begin();
		st->home_text_color = (uint8_t)clamp16(value, 0, UI_ACCENT_COUNT - 1);
		settings_end(hal_millis());
		return true;
	case UI_SET_THEME:
	case UI_SET_ACCENT:
	case UI_SET_STRIP:
	case UI_SET_UPDOWN_HOME:
	case UI_SET_LOW_BATTERY:
	case UI_SET_AUTO_OFF_MIN:
		st = settings_begin();
		if (id == UI_SET_THEME) {
			st->theme = (uint8_t)((st->theme & ~SETTINGS_SMALL_MASK) | clamp16(value, 0, CONFIG_THEME_RED ? 3 : 2));
		} else if (id == UI_SET_ACCENT) {
			st->accent = (uint8_t)((st->accent & ~SETTINGS_ACCENT_COLOR) |
					       clamp16(value, 0, SETTINGS_ACCENT_COLOR));
		} else if (id == UI_SET_STRIP) {
			st->accent = (uint8_t)(value ? st->accent & ~SETTINGS_ACCENT_PLAIN : st->accent | SETTINGS_ACCENT_PLAIN);
		} else if (id == UI_SET_UPDOWN_HOME) {
			st->updown_home = (uint8_t)((st->updown_home & ~SETTINGS_SMALL_MASK) | clamp16(value, 0, 2));
		} else if (id == UI_SET_LOW_BATTERY) {
			st->low_batt_pct = (uint8_t)clamp16(value, 0, 50);
		} else {
			st->auto_off_min = clamp16(value, 0, 24u * 60u);
		}
		settings_end(hal_millis());
		return true;
#if CONFIG_DMR_PRIVACY
	case UI_SET_PRIVACY_TYPE:
		privacy_store((uint8_t)clamp16(value, 0, DMR_PRIVACY_NUM_TYPES - 1),
			      (uint32_t)ui_svc_setting_get(UI_SET_PRIVACY_KEY));
		return true;
	case UI_SET_PRIVACY_KEY:
		privacy_store((uint8_t)ui_svc_setting_get(UI_SET_PRIVACY_TYPE), (uint32_t)clamp16(value, 0, 0xFFFF));
		return true;
#endif
#if CONFIG_CRASH_REPORT
	case UI_SET_CRASH_MODE:
	case UI_SET_CRASH_CONTACT:
		st = settings_begin();
		if (id == UI_SET_CRASH_MODE)
			settings_set_crash_mode(st, (uint8_t)clamp16(value, UI_CRASH_SEND_OFF, UI_CRASH_SEND_AUTO));
		else
			settings_set_crash_contact(st, clamp16(value, 0, CODEPLUG_CONTACTS_MAX < 0x7FF ? CODEPLUG_CONTACTS_MAX : 0x7FF));	// 11 bits
		settings_end(hal_millis());
		return true;
#endif
	case UI_SET_REF_TRIM:
		st = settings_begin();
		st->ref_trim_ppb = ref_trim_clamp(value);
		settings_end(hal_millis());
		return true;
	case UI_SET_MIC_GAIN:
	case UI_SET_AUTO_LOCK_S:
	case UI_SET_LONG_PRESS_MS:
	case UI_SET_REPEAT_MS:
	case UI_SET_GPS:
	case UI_SET_POS_FORMAT:
	case UI_SET_POS_SEND_S:
		st = settings_begin();
		if (id == UI_SET_MIC_GAIN) {
			st->mic_gain = (uint8_t)clamp16(value, 0, 10);
		} else if (id == UI_SET_AUTO_LOCK_S) {
			st->auto_lock_s = clamp16(value, 0, 3600);
		} else if (id == UI_SET_LONG_PRESS_MS) {
			st->long_press_ms = clamp16(value, 200, 3000);
		} else if (id == UI_SET_REPEAT_MS) {
			st->repeat_ms = clamp16(value, 40, 1000);
		} else if (id == UI_SET_GPS) {
			st->gps = value != 0;
		} else if (id == UI_SET_POS_FORMAT) {
			st->pos_format = (uint8_t)clamp16(value, UI_POS_DEGREES, UI_POS_FORMAT_MAX);
		} else {
			st->pos_send_s = clamp16(value, 0, 0xFFFF);
		}
		settings_end(hal_millis());
		return true;
	case UI_SET_LANGUAGE:
		if (value < 0 || value > 0xFFFF)
			return false;
		st = settings_begin();
		st->lang[0] = (char)(value >> 8);
		st->lang[1] = (char)value;
		settings_end(hal_millis());
		return true;
	case UI_SET_KNOB_WHEN_LOCKED:
		st = settings_begin();
		st->sound_flags = (uint8_t)(value == 0 ? st->sound_flags | SETTINGS_KNOB_LOCK :
							st->sound_flags & ~SETTINGS_KNOB_LOCK);
		settings_end(hal_millis());
		return true;
#if CONFIG_DIGITAL_RX_TRIM
	case UI_SET_DIGITAL_RX_TRIM: {
		uint8_t step;
		if (CONFIG_DIGITAL_RX_AUTO && value == DIGITAL_RX_AUTO_VALUE) {
			step = DIGITAL_RX_AUTO_STEP;
		} else if (CONFIG_DIGITAL_RX_AUTO && value == DIGITAL_RX_AUTO_LEVEL_VALUE) {
			step = DIGITAL_RX_AUTO_LEVEL_STEP;
		} else {
			if (value < -DIGITAL_RX_TRIM_DB * DIGITAL_RX_TRIM_MAX ||
			    value > DIGITAL_RX_TRIM_DB * DIGITAL_RX_BOOST_MAX || value % DIGITAL_RX_TRIM_DB != 0)
				return false;
			step = value > 0 ? (uint8_t)(DIGITAL_RX_TRIM_MAX + value / DIGITAL_RX_TRIM_DB) :
				(uint8_t)(value / -DIGITAL_RX_TRIM_DB);
		}
		st = settings_begin();
		st->digital_rx_trim = step;
		settings_end(hal_millis());
		digital_rx_trim_set(step);
		return true;
	}
#endif
	case UI_SET_VOLUME:
		st = settings_begin();
		st->volume = radio_volume_stored((uint8_t)clamp16(value, 0, RADIO_VOLUME_MAX));
		settings_end(hal_millis());
		radio_req_volume((uint8_t)clamp16(value, 0, RADIO_VOLUME_MAX));	// in force now, not at the next reload
		return true;
	case UI_SET_BRIGHTNESS:
		st = settings_begin();
		st->brightness = (uint8_t)(value < 10 ? 10 : value > 100 ? 100 : value);
		settings_end(hal_millis());
		return true;
	case UI_SET_SQUELCH:
		st = settings_begin();
		st->squelch = (uint8_t)(value < 0 ? 0 : value > 9 ? 9 : value);
		settings_end(hal_millis());
		radio_req_reload();	// the default squelch is a preference the radio core reads on reload
		return true;
#if CONFIG_RX_EXT
	case UI_SET_RX_EXT:
		st = settings_begin();
		st->cp_flags = (uint8_t)((st->cp_flags & ~SETTINGS_CP_RX_EXT) | SETTINGS_CP_RX_EXT_SET |
					 (value != 0 ? SETTINGS_CP_RX_EXT : 0));
		settings_end(hal_millis());
		board_rx_ext_set(value != 0);
		radio_req_reload();	// a VFO past the table goes back in band when this goes off
		return true;
#endif
#if CONFIG_SCAN_P25T
	case UI_SET_SCAN_P25T:
#endif
#if CONFIG_SCAN_THOROUGH
	case UI_SET_SCAN_THOROUGH:
#endif
#if CONFIG_MONITOR_DMR
	case UI_SET_MONITOR_DMR:
#endif
#if CONFIG_WEAK_UHF
	case UI_SET_WEAK_UHF:
#endif
#if CONFIG_RX_OPTIONS
	{
		uint8_t bit = (uint8_t)(SETTINGS_CP_OPT_SCAN_P25T << (id - UI_SET_SCAN_P25T));
		st = settings_begin();
		st->cp_flags = (uint8_t)(value != 0 ? st->cp_flags | bit : st->cp_flags & ~bit);
		radio_rx_options(st->cp_flags);
		settings_end(hal_millis());
		return true;
	}
#endif
	case UI_SET_HOTSPOT_AUTO:
		st = settings_begin();
		st->hotspot_allowed = value != 0;
		settings_end(hal_millis());
#if CONFIG_HOSTLINK
		hostlink_set_hotspot_allowed(value != 0);
#endif
		return true;
	case UI_SET_TFTP_WRITE:
		st = settings_begin();
		st->net_flags = (uint8_t)(value != 0 ? (st->net_flags & ~SETTINGS_NET_TFTP_NO_WRITE) :
					  (st->net_flags | SETTINGS_NET_TFTP_NO_WRITE));
		settings_end(hal_millis());
#if CONFIG_TFTP
		tftp_codeplug_allow_write(value != 0);
#endif
		return true;
#if CONFIG_ZONE_SHARE
	case UI_SET_ZONE_OFFERS:
		if (value != 0 && value != 1)
			return false;
		st = settings_begin();
		st->zs_offers = value ? 1u : SETTINGS_ZS_OFF;
		settings_end(hal_millis());
		zone_share_set_offers(value ? ZS_OFFERS_ASK : ZS_OFFERS_OFF);
		return true;
#endif
#if CONFIG_DMR
	case UI_SET_DMR_ID:
		return dmr_id_post((uint32_t)value);
#endif
	case UI_SET_W2_MIC_SENS:	// W2WFP audio (w2wfp.md 36); ui_svc_apply hands them on
	case UI_SET_W2_RX_SENS:
	case UI_SET_W2_EQ_RX:
	case UI_SET_W2_EQ_TX: {
		st = settings_begin();
		uint8_t a = st->w2_audio[0], b = st->w2_audio[1];
		if (id == UI_SET_W2_MIC_SENS) {
			a = (uint8_t)((a & ~3u) | (uint8_t)clamp16(value, 0, MIC_SENS_HIGH));
		} else if (id == UI_SET_W2_RX_SENS) {
			a = (uint8_t)((a & ~0x0Cu) | (uint8_t)(clamp16(value, 0, RX_SENS_LEVELS - 1) << 2));
		} else if (id == UI_SET_W2_EQ_RX) {
			a = (uint8_t)((a & ~0x70u) | (uint8_t)(clamp16(value, 0, VOICE_EQ_STYLES - 1) << 4));
		} else {
			b = (uint8_t)((b & ~7u) | (uint8_t)clamp16(value, 0, VOICE_EQ_STYLES - 1));
		}
		st->w2_audio[0] = a;
		st->w2_audio[1] = b;
		settings_end(hal_millis());
		return true;
	}
	case UI_SET_NOISE_REDUCTION:	// ui_svc_apply hands them to the vocoder
	case UI_SET_MIC_AGC: {
		// The stored bit is set for "on" with AGC, for "off" with noise reduction (0 = the defaults)
		uint8_t bit = id == UI_SET_MIC_AGC ? SETTINGS_AUDIO_AGC : SETTINGS_AUDIO_NO_NOISE_REDUCTION;
		bool set = (value != 0) == (id == UI_SET_MIC_AGC);
		st = settings_begin();
		st->accent = (uint8_t)(set ? (st->accent | bit) : (st->accent & ~bit));
		settings_end(hal_millis());
		return true;
	}
#if CONFIG_DMR_DATA_CORE
	case UI_SET_CHECK_REPLY:
	case UI_SET_ALERT_ANSWER:
	case UI_SET_POS_REPLY: {
		dmrDataSettings_t ds;
		dmr_data_get_settings(&ds);
		if (id == UI_SET_CHECK_REPLY)
			ds.radioCheckReply = value != 0;
		else if (id == UI_SET_ALERT_ANSWER)
			ds.callAlertAck = value != 0;
		else
			ds.lrrpReply = value != 0;
		dmr_data_set_settings(&ds);	// the radio core saves the data service's settings when they change
		return true;
	}
	case UI_SET_ARS_SERVER:
	case UI_SET_IP_GATEWAY:
		return data_id_post(data_row_key(id), (uint32_t)value);
#endif
	case UI_SET_CALL_END_TONE:
	case UI_SET_TOT_WARN_TONE:
	case UI_SET_BATTERY_TONE:
	case UI_SET_TX_DENY_TONE:
		return tone_post(tone_row_key(id), value != 0);
	case UI_SET_EMERGENCY_TONE: {
		dmr_emergency_settings_t es;
		dmr_emergency_get_settings(&es);
		es.rx_tone = value != 0;
		dmr_emergency_set_settings(&es);	// the radio core saves them when they change (em_flags)
		return CONFIG_DMR_EMERGENCY;
	}
	case UI_SET_MSG_FORMAT:
#if CONFIG_DMR_SMS
		if ((value != DMR_SMS_FORMAT_ETSI_IP) && (value != DMR_SMS_FORMAT_ETSI) &&
		    !(CONFIG_DMR_TMS && (value == DMR_SMS_FORMAT_TMS)))
			return false;
		{
			dmrDataSettings_t ds;
			dmr_data_get_settings(&ds);
			ds.smsFormat = (uint8_t)value;
			dmr_data_set_settings(&ds);
		}
		return true;
#else
		return false;
#endif
#if CONFIG_USB_NETWORK && CONFIG_HOSTLINK
	case UI_SET_USB_BOOT_NET:
	case UI_SET_PC_ENDPOINT:
	case UI_SET_USB_FIXED_LINK:
		st = settings_begin();
		if (id == UI_SET_USB_BOOT_NET)
			st->usb_mode = value != 0;
		else if (CONFIG_DMR_CONTROL_STATION) {
			uint8_t bit = id == UI_SET_PC_ENDPOINT ? SETTINGS_NET_PASSTHROUGH : SETTINGS_NET_FIXED_LINK;
			st->net_flags = (uint8_t)(value ? (st->net_flags | bit) : (st->net_flags & ~bit));
		}
		settings_end(hal_millis());
		hostlink_settings_changed();
		return true;
#endif
	case UI_SET_VFO_STEP:
		return true;	// ui_svc_apply hands it to the radio core, which saves it
#if CONFIG_DUAL_WATCH
	case UI_SET_DUAL_B:
		st = settings_begin();
		{
			int32_t b = clamp16(value & UI_DUAL_CODE, 0, UI_DUAL_B_VFO2);
			st->dual_b = (uint16_t)(b >= UI_DUAL_B_VFO ? (int32_t)SETTINGS_DUAL_VFO + (b - UI_DUAL_B_VFO) :
						b >= (int32_t)SETTINGS_DUAL_VFO ? b + 2 : b);
		}
		st->dual_state = (uint8_t)(((value & UI_DUAL_ON) ? SETTINGS_DUAL_ON : 0) |
					   ((value & UI_DUAL_B_SEL) ? SETTINGS_DUAL_B_SEL : 0));
		settings_end(hal_millis());
		return true;
#endif
#if CONFIG_POSITION
	case UI_SET_POS_SOURCE:
	case UI_SET_POS_FIXED_LAT:
	case UI_SET_POS_FIXED_LON:
	case UI_SET_POS_DMR_CALLS: {
		position_cfg_t pc;
		position_get_cfg(&pc);
		if (id == UI_SET_POS_SOURCE) {
			if (value < 0 || value >= POSITION_PREF_COUNT)
				return false;
			pc.pref = (uint8_t)value;
		} else if (id == UI_SET_POS_FIXED_LAT) {
			if (value < -900000000 || value > 900000000)
				return false;
			pc.fix_lat = value;
		} else if (id == UI_SET_POS_FIXED_LON) {
			if (value < -1800000000 || value > 1800000000)
				return false;
			pc.fix_lon = value;
		} else {
			pc.dmr_gps = value != 0;
		}
		position_set_cfg(&pc, hal_millis());	// in use at once, and saved
		return true;
	}
#endif
	default:
		return ui_svc_ram_set(id, value);
	}
}

// --- Codeplug writes, on the housekeeping task (storage_job_post) ---

// why: a key (TRN). The UI shows it in the language in use (tr), so this task needs no language
static void save_failed(tr_id_t why)
{
	ui_event_t ev;
	memset(&ev, 0, sizeof ev);
	ev.kind = UI_EV_SAVE_FAILED;
	ev.why = why;
	ui_notify(&ev);
}

// What the job writes: a copy of the radio's view taken when the UI asked (the job runs up to 100 ms later), and the
// talk target for a permanent one. Only the UI task fills it, and only while no job is pending
static struct {
	uint16_t channel;
	uint16_t temp;
	uint8_t power;
	uint8_t squelch;
	uint8_t held;		// a write held for the foreign codeplug question: cp_jobs[held - 1], 0 none (in padding)
	union {
		channel_t now;		// the channel as the radio has it now (temporary changes included)
#if CONFIG_CONTACT_EDIT
		contact_t contact;	// the contact editor's, at index channel (one job at a time: RAM is short)
#endif
		char name[CODEPLUG_NAME_LEN + 1];	// a name field's new text, UI_NAME_* in channel
#if CONFIG_DMR
		contact_t target;	// save_target_job's search: the stored contact found
#endif
	};
	uint32_t id;		// the talk target's, or the radio's own DMR ID
	bool private_call;
#if CONFIG_P25 || CONFIG_NXDN || CONFIG_DSTAR
	bool air_set;		// write_channel_job: air is the channel's block
	bool air_own;		// ... and the channel's talk target and talkaround are its own, not the radio's settings
	ui_air_conv_t air;
#endif
#if CONFIG_P25 || CONFIG_NXDN
	uint8_t air_quick_mask;
	union {
#if CONFIG_P25
		radio_p25_settings_t p25;
#endif
#if CONFIG_NXDN
		radio_nxdn_settings_t nxdn;
#endif
	} air_quick;
#endif
} job;

// Another firmware's codeplug (codeplug_foreign, docs/spec/codeplug-native.md 2): the radio erases nothing of it on
// its own. The first codeplug write is held (job.held) and the UI asks (UI_EV_CODEPLUG_FOREIGN,
// ui_svc_codeplug_answer). While one is held no other write starts (job_busy), so the job struct keeps what the held
// write needs. An index into this table, not a pointer: no RAM of its own (some radios have none to spare)
static void save_channel_job(void *ctx);
static void write_channel_job(void *ctx);
static void name_job(void *ctx);
#if CONFIG_DMR
static void dmr_id_job(void *ctx);
static void save_target_job(void *ctx);
#endif
#if CONFIG_CONTACT_EDIT
static void write_contact_job(void *ctx);
#endif
#if CONFIG_ZONE_EDIT
static void zone_edit_job(void *ctx);
#endif
#if CONFIG_KEY_ASSIGN
static void key_write_job(void *ctx);
#endif
#if CONFIG_W2_STYLES && CONFIG_KEY_ASSIGN
static void style_write_job(void *ctx);
#endif
#if CONFIG_P25_TRUNK
static void trunk_job(void *ctx);
#endif
static void (*const cp_jobs[])(void *ctx) = {
	save_channel_job, write_channel_job, name_job,
#if CONFIG_DMR
	dmr_id_job, save_target_job,
#endif
#if CONFIG_CONTACT_EDIT
	write_contact_job,
#endif
#if CONFIG_ZONE_EDIT
	zone_edit_job,
#endif
#if CONFIG_KEY_ASSIGN
	key_write_job,
#endif
#if CONFIG_W2_STYLES && CONFIG_KEY_ASSIGN
	style_write_job,
#endif
#if CONFIG_P25_TRUNK
	trunk_job,
#endif
};

static bool job_busy(void)
{
	return storage_job_busy() || job.held != 0;
}

// A codeplug write as a storage job, or held for the question
static bool cp_post(void (*fn)(void *ctx))
{
	if (job.held != 0) {
		return false;
	}
	if (!codeplug_foreign()) {
		return storage_job_post(fn, NULL);
	}
	const uint8_t n = (uint8_t)(sizeof(cp_jobs) / sizeof(cp_jobs[0]));
	uint8_t i = 0;
	while (i < n && cp_jobs[i] != fn) {
		i++;
	}
	if (i == n) {
		return false;
	}
	ui_event_t ev;
	memset(&ev, 0, sizeof ev);
	ev.kind = UI_EV_CODEPLUG_FOREIGN;
	job.held = (uint8_t)(i + 1u);
	if (!ui_notify(&ev)) {
		job.held = 0;
		return false;
	}
	return true;
}

#if CONFIG_ZONE_EDIT
static void zone_drop(void);
#endif
#if CONFIG_KEY_ASSIGN
static void key_reload(void);
#endif

// What a held write changed on the UI task alone goes back to the codeplug's: the side keys, the zone edits queued
static void cp_drop(void)
{
	job.held = 0;
#if CONFIG_KEY_ASSIGN
	key_reload();
#endif
#if CONFIG_ZONE_EDIT
	zone_drop();
#endif
}

static void cp_answer_job(void *ctx)
{
	void (*fn)(void *ctx) = cp_jobs[job.held - 1u];
	if ((uintptr_t)ctx == UI_CP_USE) {
		codeplug_accept(true);		// app.c stores it
		codeplug_reload();		// the old codeplug's records shown; the write made on the built-in set dropped
		cp_drop();
	} else if (codeplug_start_new()) {
		job.held = 0;
		fn(NULL);
	} else {
		cp_drop();
		save_failed(TRN(STORE_ERR_CODEPLUG_WRITE, "Couldn't write the codeplug: not saved"));
	}
}

bool ui_svc_codeplug_answer(uint8_t answer)
{
	if (job.held == 0 || storage_job_busy()) {
		return false;
	}
	if (answer != UI_CP_NEW && answer != UI_CP_USE) {
		cp_drop();
		return true;
	}
	return storage_job_post(cp_answer_job, (void *)(uintptr_t)answer);	// the answer in ctx: no RAM of its own
}

#if CONFIG_DMR
// The radio's own DMR ID, written into the codeplug (Settings > My radio): the radio core takes it when
// codeplug_serial() changes, and a CPS read shows it
static void dmr_id_job(void *ctx)
{
	(void)ctx;
	if (!codeplug_set_dmr_id(job.id))
		save_failed(TRN(STORE_ERR_CODEPLUG_WRITE, "Couldn't write the codeplug: not saved"));
}

static bool dmr_id_post(uint32_t id)
{
	if (id == 0 || id > CODEPLUG_DMR_ID_MAX || job_busy())
		return false;
	job.id = id;
	return cp_post(dmr_id_job);
}
#endif

#if CONFIG_DMR_DATA_CORE
// The ARS server or the IP gateway (Settings > Connections > Data services), set as every keyed setting is
// (docs/spec/codeplug-settings.md 5): the key is written when the settings area can be, so a CPS read shows it, and
// the data service takes the setting, which the radio core saves as the radio's own. Not a codeplug write that asks
// about another firmware's codeplug: there the area can't be written and holds no key, so the setting is only the
// radio's own. Refused only when the codeplug has the key and it couldn't be updated (a CPS session holds the
// flash), since the key would put the old value back. The key in job.channel, the ID in job.id
static void data_id_job(void *ctx)
{
	(void)ctx;
	const codeplug_key_row_t *row = codeplug_keys_find(radio_keys, RADIO_KEYS_N, job.channel);
	dmrDataSettings_t was, set;
	dmr_data_get_settings(&set);
	was = set;
	codeplug_keys_set_field(row, &set, job.id);
	if (!codeplug_keys_store(radio_keys, RADIO_KEYS_N, &was, &set))
		save_failed(TRN(STORE_ERR_CODEPLUG_WRITE, "Couldn't write the codeplug: not saved"));
	else
		dmr_data_set_settings(&set);
}

static bool data_id_post(uint16_t key, uint32_t id)
{
	const codeplug_key_row_t *row = codeplug_keys_find(radio_keys, RADIO_KEYS_N, key);
	if (row == NULL || !codeplug_keys_valid(row, id) || job_busy())
		return false;
	job.channel = key;
	job.id = id;
	return storage_job_post(data_id_job, NULL);
}
#endif

// A Settings > Sound tone on or off, set as every keyed setting is (docs/spec/codeplug-settings.md 5.2, data_id_job):
// the key is written when the settings area can be, and the radio core takes the tone into its settings, which it
// saves as the radio's own. Refused only when the codeplug has the key and it couldn't be updated. The key in
// job.channel, on or off in job.temp
static void tone_job(void *ctx)
{
	(void)ctx;
	radio_settings_t rs;
	radio_get_settings(&rs);
	radio_tones_t was, now;
	radio_tones_unpack(rs.tones_off, &was);
	now = was;
	codeplug_keys_set_field(codeplug_keys_find(radio_tone_rows, RADIO_TONE_ROWS_N, job.channel), &now, job.temp);
	if (!codeplug_keys_store(radio_tone_rows, RADIO_TONE_ROWS_N, &was, &now)) {
		save_failed(TRN(STORE_ERR_CODEPLUG_WRITE, "Couldn't write the codeplug: not saved"));
		return;
	}
	// Read again after the write (a flash write can take a while): a setting the UI or the debug link changed
	// meanwhile stays, only this tone's bit changes
	uint8_t bit = (uint8_t)(1u << radio_tone_row(job.channel));
	radio_get_settings(&rs);
	rs.tones_off = (uint8_t)(job.temp != 0 ? rs.tones_off & ~bit : rs.tones_off | bit);
	radio_set_settings(&rs);
}

static bool tone_post(uint16_t key, bool on)
{
	if (codeplug_keys_find(radio_tone_rows, RADIO_TONE_ROWS_N, key) == NULL || job_busy())
		return false;
	job.channel = key;
	job.temp = on ? 1u : 0u;
	return storage_job_post(tone_job, NULL);
}

static channel_t job_ch;	// the job's working copy of the stored channel

#if CONFIG_P25
// A plain channel in P25 (the VFO, a mode changed for now) made a stored P25 channel from the radio's P25 settings
// (p25-codeplug.md 2.3): its NACs, the squelch, the talk target's stored contact (none: talk group 1), talkaround
// on or automatic; the NACs and squelch from conv instead when given (the channel editor's). Uses job_ch
static bool p25_save_now(uint16_t number, const channel_t *ch, const p25_conv_t *given, bool own)
{
	radio_p25_settings_t s;
	radio_p25_settings(&s);
	p25_conv_t conv = { .rx_nac = s.rx_nac, .tx_nac = s.tx_nac,
			    .squelch = s.rx_tgid != 0 ? P25_SQUELCH_SELECTIVE : P25_SQUELCH_NORMAL,
			    .aes = (ch->vfo_digital & VFO_DIG_P25_AES) != 0, .kid = ch->vfo_p25_kid };
	if (given != NULL)
		conv = *given;
	if (ch != &job_ch)
		job_ch = *ch;
	// A channel the editor's Mode row made P25 (own) has its contact and talkaround already: they are the user's, and
	// the radio's P25 settings are those of a mode it is in, which this channel is not
	if (!own) {
#if CONFIG_DMR
		job_ch.contact = codeplug_contact_find_index(s.tx_dst, !s.unit_call, NULL);
#else
		job_ch.contact = 0;
#endif
		job_ch.dmo = s.talkaround == RADIO_P25_TA_ON;
	}
	return p25_conv_save(number, &job_ch, &conv);
}
#endif

#if CONFIG_NXDN
// A plain channel in NXDN (the VFO, a mode changed for now) made a stored NXDN channel from the radio's NXDN settings
// (nxdn-codeplug.md 2.2): the rate, the RANs, the squelch, the talk target's stored contact (none: group 1); the
// block from conv instead when given (the channel editor's). Uses job_ch
static bool nxdn_save_now(uint16_t number, const channel_t *ch, const nxdn_conv_t *given, bool own)
{
	radio_nxdn_settings_t s;
	radio_nxdn_settings(&s);
	nxdn_conv_t conv = { .rate9600 = s.rate9600, .rx_ran = s.rx_ran, .tx_ran = s.tx_ran,
			     .squelch = s.rx_gid != 0 ? NXDN_SQUELCH_SELECTIVE : NXDN_SQUELCH_RAN,
			     .trunk = s.trunk != RADIO_NXDN_TRUNK_OFF, .trunk_all = s.trunk == RADIO_NXDN_TRUNK_ALL,
			     .aes = ch->vfo_nxdn_key != 0,
			     .kid = ch->vfo_nxdn_key == 0 ? 0 : ch->vfo_nxdn_key - 1u };
	uint8_t variant = ch->vfo_digital & VFO_DIG_NXDN_MASK;
	if (variant != 0)
		conv.rate9600 = variant == VFO_VARIANT_SECOND;
	if (given != NULL)
		conv = *given;
	if (ch != &job_ch)
		job_ch = *ch;
	if (!own)
		job_ch.contact = codeplug_contact_find_index(s.tx_dst, !s.unit_call, NULL);	// CONFIG_NXDN needs CONFIG_DMR
	return nxdn_conv_save(number, &job_ch, &conv);
}
#endif


#if CONFIG_M17
// A plain channel in M17 made a stored M17 channel from the radio's M17 settings (the CAN, the destination), or from
// conv when given (the channel editor's). The source is the radio-wide record's. Uses job_ch
static bool m17_save_now(uint16_t number, const channel_t *ch, const m17_conv_t *given)
{
	radio_m17_settings_t s;
	m17_conv_t conv;

	radio_m17_settings(&s);
	conv.can = s.can;
	strcpy(conv.dest, s.dest);
	if (given != NULL)
		conv = *given;
	if (ch != &job_ch)
		job_ch = *ch;
	return m17_conv_save(number, &job_ch, &conv);
}
#endif

// A plain channel in an air mode written as a stored channel of its kind (the VFO, a mode changed for now); false in
// *ok's place when it isn't one: the caller writes it as a plain channel
static bool air_save_now(uint16_t number, uint16_t from, const channel_t *ch, bool *ok)
{
#if CONFIG_DSTAR
	if (ch->kind == CODEPLUG_KIND_DSTAR || (ch->kind == CODEPLUG_KIND_NONE && ch->mode == RADIO_MODE_DSTAR)) {
		*ok = dstar_channel_save(number, from, ch, NULL);
		return true;
	}
#else
	(void)from;
#endif
	if (ch->kind != CODEPLUG_KIND_NONE)
		return false;
#if CONFIG_P25
	if (ch->mode == RADIO_MODE_P25) {
		*ok = p25_save_now(number, ch, NULL, false);
		return true;
	}
#endif
#if CONFIG_NXDN
	if (ch->mode == RADIO_MODE_NXDN) {
		*ok = nxdn_save_now(number, ch, NULL, false);
		return true;
	}
#endif
#if CONFIG_M17
	if (ch->mode == RADIO_MODE_M17) {
		*ok = m17_save_now(number, ch, NULL);
		return true;
	}
#endif
#if CONFIG_YSF
	if (ch->mode == RADIO_MODE_YSF) {
		static const ysf_chan_t every;		// the VFO hears every DG-ID
		*ok = ysf_chan_save(number, ch, &every);
		return true;
	}
#endif
	(void)number;
	(void)ok;
	return false;
}

#if CONFIG_P25 || CONFIG_NXDN
// Quick's masked digital fields into the channel's block. The block and every field Quick didn't touch stay as read.
// P25/NXDN targets are contacts in this codeplug format: an unknown TG remains temporary, never silently becomes TG 1.
static bool air_quick_save(bool *ok, bool *missing)
{
	*ok = false;
	*missing = false;
	if (job.air_quick_mask == 0)
		return false;
#if CONFIG_P25
	if (job_ch.kind == CODEPLUG_KIND_P25 ||
	    (job_ch.kind == CODEPLUG_KIND_NONE && job_ch.mode == RADIO_MODE_P25)) {
		p25_conv_t conv;
		if (job_ch.kind == CODEPLUG_KIND_P25) {
			p25_conv_cfg_t cc;
			if (!p25_conv_load(job.channel, &job_ch, &cc))
				return true;
			conv = cc.conv;
		} else {
			radio_p25_settings_t base;
			radio_p25_settings(&base);
			conv = (p25_conv_t){ .rx_nac = base.rx_nac, .tx_nac = base.tx_nac,
				.squelch = base.rx_tgid != 0 ? P25_SQUELCH_SELECTIVE : P25_SQUELCH_NORMAL,
				.aes = (job_ch.vfo_digital & VFO_DIG_P25_AES) != 0, .kid = job_ch.vfo_p25_kid };
			job_ch.contact = codeplug_contact_find_index(base.tx_dst, !base.unit_call, NULL);
			job_ch.dmo = base.talkaround == RADIO_P25_TA_ON;
		}
		if (job.air_quick_mask & RADIO_P25_QUICK_NAC) {
			conv.rx_nac = job.air_quick.p25.rx_nac;
			conv.tx_nac = job.air_quick.p25.tx_nac;
		}
		if (job.air_quick_mask & RADIO_P25_QUICK_TG) {
			uint16_t contact = codeplug_contact_find_index(job.air_quick.p25.tx_dst, true, NULL);
			if (contact == 0) {
				*missing = true;
				return true;
			}
			job_ch.contact = contact;
		}
		*ok = p25_conv_save(job.channel, &job_ch, &conv);
		return true;
	}
#endif
#if CONFIG_NXDN
	if (nxdn_cp_kind(job_ch.kind) ||
	    (job_ch.kind == CODEPLUG_KIND_NONE && job_ch.mode == RADIO_MODE_NXDN)) {
		nxdn_conv_t conv;
		if (nxdn_cp_kind(job_ch.kind)) {
			nxdn_conv_cfg_t cc;
			if (!nxdn_conv_load(job.channel, &job_ch, &cc))
				return true;
			conv = cc.conv;
		} else {
			radio_nxdn_settings_t base;
			radio_nxdn_settings(&base);
			conv = (nxdn_conv_t){ .rate9600 = base.rate9600, .rx_ran = base.rx_ran, .tx_ran = base.tx_ran,
				.squelch = base.rx_gid != 0 ? NXDN_SQUELCH_SELECTIVE : NXDN_SQUELCH_RAN,
				.aes = job_ch.vfo_nxdn_key != 0,
				.kid = job_ch.vfo_nxdn_key == 0 ? 0 : job_ch.vfo_nxdn_key - 1u };
			uint8_t variant = job_ch.vfo_digital & VFO_DIG_NXDN_MASK;
			if (variant != 0)
				conv.rate9600 = variant == VFO_VARIANT_SECOND;
			job_ch.contact = codeplug_contact_find_index(base.tx_dst, !base.unit_call, NULL);
		}
		if (job.air_quick_mask & RADIO_NXDN_QUICK_RAN) {
			conv.rx_ran = job.air_quick.nxdn.rx_ran;
			conv.tx_ran = job.air_quick.nxdn.tx_ran;
		}
		if (job.air_quick_mask & RADIO_NXDN_QUICK_TG) {
			uint16_t contact = codeplug_contact_find_index(job.air_quick.nxdn.tx_dst, true, NULL);
			if (contact == 0) {
				*missing = true;
				return true;
			}
			job_ch.contact = contact;
		}
		*ok = nxdn_conv_save(job.channel, &job_ch, &conv);
		return true;
	}
#endif
	return false;
}
#endif

// Power, bandwidth, tones, mode, color code and timeslot go into the channel; the squelch is radio-wide (the default
// squelch preference). The radio core re-reads the channel (codeplug_serial), and the clear makes the remaining
// flags follow the new values
static void save_channel_job(void *ctx)
{
	(void)ctx;
	if (!codeplug_channel(job.channel, &job_ch)) {
		save_failed(TRN(STORE_ERR_CHANNEL_READ, "Couldn't read the channel: not saved"));
		return;
	}
	if (job.temp & RADIO_TEMP_POWER)
		job_ch.power = job.power;
	if (job.temp & RADIO_TEMP_BW)
		job_ch.bw = job.now.bw;
	if (job.temp & RADIO_TEMP_TX_TONE)
		job_ch.tx_tone = job.now.tx_tone;
	if (job.temp & RADIO_TEMP_RX_TONE)
		job_ch.rx_tone = job.now.rx_tone;
	if (job.temp & RADIO_TEMP_MODE)
		job_ch.mode = job.now.mode;
	if (job.temp & RADIO_TEMP_CC)
		job_ch.color_code = job.now.color_code;
	if (job.temp & RADIO_TEMP_TS)
		job_ch.timeslot = job.now.timeslot;
	bool ok = false, missing = false;
	bool done = false;
#if CONFIG_P25 || CONFIG_NXDN
	if (job.temp & RADIO_TEMP_AIR)
		done = air_quick_save(&ok, &missing);
#endif
	if (!done && !air_save_now(job.channel, 0, &job_ch, &ok))
		ok = codeplug_set_channel(job.channel, &job_ch);
	if (!ok) {
		save_failed(missing ? TRN(STORE_ERR_TARGET_NOT_STORED, "Not a stored contact: for now only") :
			TRN(STORE_ERR_CODEPLUG_WRITE, "Couldn't write the codeplug: not saved"));
		return;
	}
	if (job.temp & RADIO_TEMP_SQUELCH) {
		settings_t *st = settings_begin();
		st->squelch = job.squelch;
		settings_end(hal_millis());
	}
	radio_req_clear_temporary();
}

// Whether the radio is on a stored channel (its view in ui_svc_view)
static bool take_channel(void)
{
	if (job_busy()) {
		return false;	// the last write is still going on
	}
	radio_get_view(&ui_svc_view);
	if (ui_svc_view.vfo || ui_svc_view.channel_number == 0 || ui_svc_view.hotspot) {
		return false;
	}
	job.channel = ui_svc_view.channel_number;
	job.temp = ui_svc_view.temp;
#if CONFIG_P25 || CONFIG_NXDN
	job.air_quick_mask = 0;
	if (job.temp & RADIO_TEMP_AIR) {
#if CONFIG_P25
		if (ui_svc_view.ch.mode == RADIO_MODE_P25)
			job.air_quick_mask = radio_p25_quick_settings(&job.air_quick.p25);
#endif
#if CONFIG_NXDN
		if (ui_svc_view.ch.mode == RADIO_MODE_NXDN)
			job.air_quick_mask = radio_nxdn_quick_settings(&job.air_quick.nxdn);
#endif
	}
#endif
	job.power = ui_svc_view.power;
	job.squelch = ui_svc_view.squelch;
	job.now = ui_svc_view.ch;
	return true;
}

bool ui_svc_save_channel(void)
{
	return take_channel() && cp_post(save_channel_job);
}

#if CONFIG_P25 || CONFIG_NXDN || CONFIG_DSTAR
// The channel editor's P25 or NXDN channel with its block: a plain one in that mode becomes a stored one as in
// air_save_now; one of the kind is written with the block over its tag's, the rest of the tag kept. A copy (from: the
// source, another number) takes the source's tag first, so it keeps the same; where that fails its tag is new. False
// in *ok's place when ch is neither: the caller writes it as usual
static bool air_conv_save(uint16_t number, uint16_t from, const channel_t *ch, const ui_air_conv_t *conv, bool own, bool *ok)
{
	bool plain = ch->kind == CODEPLUG_KIND_NONE;
#if CONFIG_DSTAR
	if (plain ? ch->mode == RADIO_MODE_DSTAR : ch->kind == CODEPLUG_KIND_DSTAR) {
		*ok = dstar_channel_save(number, from, ch, &conv->dstar);
		return true;
	}
#endif
	bool p25 = false, nxdn = false, m17 = false, ysf = false;
#if CONFIG_YSF
	ysf = plain ? ch->mode == RADIO_MODE_YSF : ch->kind == CODEPLUG_KIND_YSF;
#endif
#if CONFIG_M17
	m17 = plain ? ch->mode == RADIO_MODE_M17 : ch->kind == CODEPLUG_KIND_M17;
#endif
#if CONFIG_P25
	p25 = plain ? ch->mode == RADIO_MODE_P25 : ch->kind == CODEPLUG_KIND_P25;
#endif
#if CONFIG_NXDN
	nxdn = plain ? ch->mode == RADIO_MODE_NXDN : nxdn_cp_kind(ch->kind);
#endif
	if (!p25 && !nxdn && !m17 && !ysf)
		return false;
	if (!plain && from != 0 && from != number && codeplug_set_channel(number, ch))
		(void)codeplug_tag_copy(from, number, ch);
#if CONFIG_P25
	if (p25)
		*ok = plain ? p25_save_now(number, ch, &conv->p25, own) : p25_conv_save(number, ch, &conv->p25);
#endif
#if CONFIG_NXDN
	if (nxdn)
		*ok = plain ? nxdn_save_now(number, ch, &conv->nxdn, own) : nxdn_conv_save(number, ch, &conv->nxdn);
#endif
#if CONFIG_M17
	if (m17)
		*ok = plain ? m17_save_now(number, ch, &conv->m17) : m17_conv_save(number, ch, &conv->m17);
#endif
#if CONFIG_YSF
	if (ysf)
		*ok = ysf_chan_save(number, ch, &conv->ysf);
#endif
	(void)own;
	return true;
}
#endif

#if CONFIG_AM_RX
// An AM channel (radio_am.h): the base record in its safe stand-in shape, DMR and receive only, then the tag, which has
// no parameter block (channel-modes.md 2.3, 2.4). Uses job_ch
static bool am_save(uint16_t number, const channel_t *ch, uint16_t from)
{
	job_ch = *ch;
	job_ch.kind = CODEPLUG_KIND_AM;
	job_ch.system = CODEPLUG_SYSTEM_NONE;
	job_ch.mode = RADIO_MODE_DMR;	// the safe stand-in of channel-modes.md 2.3: a reader that knows no tags never transmits
	job_ch.rx_only = true;
	job_ch.tx_hz = job_ch.rx_hz;
	codeplug_tag_t t = { .kind = CODEPLUG_KIND_AM, .system = CODEPLUG_SYSTEM_NONE, .flags = 0 };
	(void)from;
	return codeplug_set_channel(number, &job_ch) &&
	       (codeplug_tag_rewrite(number, job_ch.name, &t, NULL, 0) || codeplug_tag_write(number, job_ch.name, &t, NULL, 0));
}
#endif

// The channel editor's whole channel (ui.md 2.1). Writing the channel in use drops its temporary changes: the radio
// core re-reads it (codeplug_serial), and the edited values are what the user wants now. Whether it is the channel in
// use is decided here on the UI task: the job runs on the housekeeping task, which must not touch ui_svc_view. A copy
// of a channel of a kind takes its source's tag (job.id: the source); a plain channel in P25 or NXDN becomes a stored
// one of that kind
static void write_channel_job(void *ctx)
{
	(void)ctx;
	bool ok = false;
	uint16_t from = (uint16_t)job.id;
	bool done = false;
#if CONFIG_P25 || CONFIG_NXDN || CONFIG_DSTAR
	done = job.air_set && air_conv_save(job.channel, from, &job.now, &job.air, job.air_own, &ok);
#endif
#if CONFIG_AM_RX
	if (!done && job.now.kind == CODEPLUG_KIND_AM) {
		ok = am_save(job.channel, &job.now, from);
		done = true;
	}
#endif
	if (!done && !air_save_now(job.channel, from, &job.now, &ok))
		ok = codeplug_set_channel(job.channel, &job.now) &&
		     (job.now.kind == CODEPLUG_KIND_NONE || from == 0 || from == job.channel ||
		      codeplug_tag_copy(from, job.channel, &job.now));
	if (!ok) {
		save_failed(TRN(STORE_ERR_CODEPLUG_WRITE, "Couldn't write the codeplug: not saved"));
		return;
	}
	if (job.temp != 0) {
		radio_req_clear_temporary();
	}
}

// conv: the block of a P25 or NXDN channel (the channel editor's), NULL: none given
static bool write_channel_post(uint16_t number, const channel_t *ch, uint16_t from, const void *conv, bool own)
{
	if (number == 0 || number > CODEPLUG_CHANNELS_MAX || job_busy()) {
		return false;
	}
	radio_get_view(&ui_svc_view);
	job.channel = number;
	job.temp = !ui_svc_view.vfo && ui_svc_view.channel_number == number && ui_svc_view.temporary;	// here: drop the temporary changes after it
	job.now = *ch;
	job.id = from;
#if CONFIG_P25 || CONFIG_NXDN || CONFIG_DSTAR
	job.air_set = conv != NULL;	// before the post: the job may run at once on its own task
	job.air_own = own;
	if (conv != NULL)
		job.air = *(const ui_air_conv_t *)conv;
#else
	(void)conv;
#endif
	return cp_post(write_channel_job);
}

bool ui_svc_write_channel(uint16_t number, const channel_t *ch, uint16_t from)
{
	return write_channel_post(number, ch, from, NULL, false);
}

#if CONFIG_P25 || CONFIG_NXDN || CONFIG_DSTAR
bool ui_svc_write_channel_air(uint16_t number, const channel_t *ch, uint16_t from, const ui_air_conv_t *conv)
{
	return write_channel_post(number, ch, from, conv, false);
}

bool ui_svc_write_channel_air_own(uint16_t number, const channel_t *ch, uint16_t from, const ui_air_conv_t *conv)
{
	return write_channel_post(number, ch, from, conv, true);
}
#endif

#if CONFIG_SCAN && CONFIG_CHANNEL_EDIT
bool ui_svc_scan_skip_always(uint16_t number, const channel_t *ch)
{
	if (!write_channel_post(number, ch, number, NULL, false))
		return false;
	(void)ui_svc_scan_skip();	// this scan has it still: past it now
	return true;
}
#endif

#if CONFIG_CALL_RECORD
// sm00Z: the contacts whose calls are recorded, or not any more, when Record calls is Manual
static struct { uint16_t n[UI_CHOSEN_SAME]; uint8_t count; bool on; } choose;

static void choose_job(void *ctx)
{
	(void)ctx;
	bool ok = true;
	for (uint8_t i = 0; i < choose.count; i++)
		ok = codeplug_set_contact_record(choose.n[i], choose.on) && ok;
	if (!ok)
		save_failed(TRN(STORE_ERR_CODEPLUG_WRITE, "Couldn't write the codeplug: not saved"));
}

bool ui_svc_choose_contacts(const uint16_t *n, uint8_t count, bool on)
{
	if (count == 0 || count > UI_CHOSEN_SAME || job_busy())
		return false;
	memcpy(choose.n, n, count * sizeof n[0]);
	choose.count = count;
	choose.on = on;
	return cp_post(choose_job);
}
#endif

#if CONFIG_TONE_LEARN
// sm00Z: pager tones learned. A page heard doesn't ask about another program's codeplug: it isn't kept in one
static struct { learned_tone_t t; char name[FIRETONE_NAME_LEN + 1]; bool forget; } learn_op;
static volatile uint8_t learn_n, learn_what;

static void learn_job(void *ctx)
{
	(void)ctx;
	learn_what = (uint8_t)learned_tone_heard(&learn_op.t);
	learn_n++;
}

uint8_t ui_svc_learned_poll(uint8_t *what)
{
	learned_tone_t t;
	if (!job_busy() && !codeplug_foreign() && radio_learned_tone(&t)) {
		learn_op.t = t;
		(void)storage_job_post(learn_job, NULL);
	}
	*what = learn_what;
	return learn_n;
}

static void learn_name_job(void *ctx)
{
	(void)ctx;
	if (!(learn_op.forget ? learned_tone_forget(&learn_op.t) : learned_tone_name(&learn_op.t, learn_op.name)))
		save_failed(TRN(STORE_ERR_CODEPLUG_WRITE, "Couldn't write the codeplug: not saved"));
	learn_what = LEARN_KNOWN;
	learn_n++;
}

bool ui_svc_learned_name(const learned_tone_t *t, const char *text)
{
	if (job_busy() || codeplug_foreign())
		return false;
	learn_op.t = *t;
	learn_op.forget = text == NULL;
	str_copy(learn_op.name, sizeof learn_op.name, text != NULL ? text : "");
	return cp_post(learn_name_job);
}
#endif

#if CONFIG_SCAN_ZONES
static struct { uint32_t zone; uint8_t set; bool in; } scanset;

static void scan_set_job(void *ctx)
{
	(void)ctx;
	bool ok = scanset.zone == 0 || scan_set_put(scanset.set, scanset.zone, scanset.in);
	if (scan_set_used() != scanset.set)
		ok = scan_set_use(scanset.set) && ok;
	if (!ok)
		save_failed(TRN(STORE_ERR_CODEPLUG_WRITE, "Couldn't write the codeplug: not saved"));
}

bool ui_svc_scan_set(uint8_t set, uint32_t zone, bool in)
{
	if (job_busy())
		return false;
	scanset.zone = zone;
	scanset.set = set;
	scanset.in = in;
	return cp_post(scan_set_job);
}
#endif

#if CONFIG_CONTACT_EDIT
// The contact editor's contact (ui.md 2.4). The radio core's name cache follows codeplug_serial()

static void write_contact_job(void *ctx)
{
	(void)ctx;
	if (!codeplug_set_contact(job.channel, &job.contact)) {
		save_failed(TRN(STORE_ERR_CODEPLUG_WRITE, "Couldn't write the codeplug: not saved"));
	}
}

bool ui_svc_write_contact(uint16_t index, const contact_t *c)
{
	if (index == 0 || index > CODEPLUG_CONTACTS_MAX || job_busy()) {
		return false;
	}
	job.channel = index;
	job.contact = *c;
	return cp_post(write_contact_job);
}
#endif

#if CONFIG_ZONE_EDIT
// The zone editor's changes (ui.md 2.2), queued: Move up pressed again while the last move is still being written
// waits its turn instead of being refused. The UI task adds at zq_head, the job takes from zq_tail. A new zone ahead
// of others or a deleted zone moves zone indexes: the radio core and dual watch follow them through zone_edit's log
// when they see the codeplug change, so the job only writes
#define ZONE_QUEUE	4u
static zone_op_t zq[ZONE_QUEUE];
static volatile uint8_t zq_head, zq_tail;

static tr_id_t zone_edit_text(zone_edit_result_t r)
{
	switch (r) {
	case ZONE_EDIT_FULL: return TRN(STORE_ERR_ZONE_FULL, "Zone full: not saved");
	case ZONE_EDIT_ZONES_FULL: return TRN(ZONE_ERR_NO_ROOM, "No room for another zone");
	case ZONE_EDIT_IN_ZONE: return TRN(STORE_ERR_ALREADY_IN_ZONE, "Already in this zone");
	case ZONE_EDIT_NO_FREE: return TRN(TOAST_NO_FREE_CHANNEL, "No free channel");
	case ZONE_EDIT_NO_NAME: return TRN(TOAST_NAME_FIRST, "Give it a name first");
	case ZONE_EDIT_EDGE: return TRN(STORE_ERR_ALREADY_AT_END, "Already at the end");
	case ZONE_EDIT_NO_ZONE: return TRN(STORE_ERR_ZONE_GONE, "That zone is gone");
	case ZONE_EDIT_NO_CHANNEL: return TRN(STORE_ERR_CHANNEL_GONE, "That channel is gone");
	default: return TRN(STORE_ERR_CODEPLUG_WRITE, "Couldn't write the codeplug: not saved");
	}
}

// A refusal drops the changes queued after it: they were made on the zone as the UI saw it with this one done
static void zone_edit_job(void *ctx)
{
	(void)ctx;
	while (zq_tail != zq_head) {
		zone_edit_result_t r = zone_edit_apply(&zq[zq_tail % ZONE_QUEUE], NULL);
		if (r != ZONE_EDIT_OK) {
			save_failed(zone_edit_text(r));
			zq_tail = zq_head;
			break;
		}
		zq_tail = (uint8_t)(zq_tail + 1u);
	}
}

// The job, unless one (this or another write) is running: then ui_svc_zone_poll posts it later
static void zone_kick(void)
{
	if (zq_tail != zq_head && !job_busy()) {
		cp_post(zone_edit_job);
	}
}

// The edits queued, dropped with the held write (cp_drop)
static void zone_drop(void)
{
	zq_tail = zq_head;
}

bool ui_svc_zone_edit(const zone_op_t *op)
{
	if ((uint8_t)(zq_head - zq_tail) >= ZONE_QUEUE) {
		return false;
	}
	zq[zq_head % ZONE_QUEUE] = *op;
	zq_head = (uint8_t)(zq_head + 1u);
	zone_kick();
	return true;
}

void ui_svc_zone_poll(void)
{
	zone_kick();
}

bool ui_svc_zone_pending(void)
{
	return zq_tail != zq_head;
}
#endif

#if CONFIG_DMR
// The first stored contact with this ID and kind becomes the channel's talk target. Searching the contacts reads up
// to 1024 records, so it is part of the job too. Until it is done the target is a temporary one (ui_svc_talk_to)
static void save_target_job(void *ctx)
{
	(void)ctx;
	if (!codeplug_channel(job.channel, &job_ch)) {
		save_failed(TRN(STORE_ERR_TARGET_CHANNEL_READ, "Couldn't read the channel: for now only"));
		return;
	}
	// A contact record that couldn't be read counts as not stored: nothing is written then
	uint16_t found = codeplug_contact_find_index(job.id, !job.private_call, &job.target);
	if (found == 0) {
		save_failed(TRN(STORE_ERR_TARGET_NOT_STORED, "Not a stored contact: for now only"));
		return;
	}
	job_ch.contact = found;
	if (!codeplug_set_channel(job.channel, &job_ch)) {
		save_failed(TRN(STORE_ERR_TARGET_NOT_WRITTEN, "Codeplug not written: for now only"));
		return;
	}
	radio_req_dmr_target_clear();	// the channel's own target is this one now
}

bool ui_svc_save_talk_target(uint32_t id, bool private_call)
{
	if (id == 0)
		return false;
	radio_get_view(&ui_svc_view);
	if (ui_svc_view.vfo) {
		if (!CONFIG_VFO_DMR || ui_svc_view.hotspot)
			return false;
		radio_req_dmr_target(id, private_call);	// the VFO's own target: kept with its settings, nothing to write
		return true;
	}
	if (!take_channel())
		return false;
	job.id = id;
	job.private_call = private_call;
	if (!cp_post(save_target_job))
		return false;
	radio_req_dmr_target(id, private_call);	// in effect at once; the job makes it the channel's
	return true;
}
#endif

// Factory reset: the settings back to the defaults (saved at once), the native area emptied when it holds our data
// or nothing (storage_native_erase leaves another firmware's data alone), then a restart so every task starts from
// the defaults. Never the open-firmware codeplug, the calibration, or the settings ring and journal as raw flash (the
// defaults go in as a new record, through the foreign region guard)
static void factory_reset_job(void *ctx)
{
	(void)ctx;
#if CONFIG_CODEPLUG_LOCK
	// A codeplug under a password goes too, at the next start, before the password (docs/spec/codeplug-lock.md)
	if (settings_wipe_wanted() && board.system != NULL && board.system->reboot != NULL) {
		if (!settings_wipe_ask()) {
			save_failed(TRN(STORE_ERR_RESET_SETTINGS, "Reset: the settings couldn't be saved"));
			return;
		}
		board.system->reboot(HAL_REBOOT_NORMAL);
		return;
	}
#endif
	(void)codeplug_settings_forget();	// (another program's codeplug: nothing of ours there)
	settings_t *st = settings_begin();
	settings_defaults(st);	// cp_flags too: "Use anyway" doesn't outlive a reset
#if CONFIG_RX_OPTIONS
	radio_rx_options(st->cp_flags);
#endif
	board_rx_ext_set((st->cp_flags & SETTINGS_CP_RX_EXT) != 0);
	settings_end(hal_millis());
	codeplug_accept(false);
	bool saved = settings_flush();
	storage_native_t n = storage_native_erase();
	if (!saved && storage_ready()) {
		save_failed(TRN(STORE_ERR_RESET_SETTINGS, "Reset: the settings couldn't be saved"));
		return;
	}
	if (n == STORAGE_NATIVE_FAILED && storage_ready()) {
		save_failed(TRN(STORE_ERR_RESET_ERASE, "Reset: native area couldn't be erased"));
		return;
	}
	if (board.system != NULL && board.system->reboot != NULL) {
		board.system->reboot(HAL_REBOOT_NORMAL);	// does not return when it works
	}
	radio_req_reload();	// no restart: the radio core takes the defaults now
}

bool ui_svc_factory_reset(void)
{
	return storage_job_post(factory_reset_job, NULL);
}

void ui_svc_boot_text(char line1[17], char line2[17])
{
	codeplug_boot_text(line1, line2);
}

void ui_svc_name_get(uint8_t which, char out[17])
{
	char other[CODEPLUG_NAME_LEN + 1];
	if (which == UI_NAME_RADIO)
		codeplug_radio_name(out);
	else if (which == UI_NAME_BOOT1)
		codeplug_boot_text(out, other);
	else if (which == UI_NAME_BOOT2)
		codeplug_boot_text(other, out);
	else
		out[0] = '\0';
}

// The boot lines are one record: the line not changed is read again here, so a CPS write since stays
static void name_job(void *ctx)
{
	(void)ctx;
	char l1[CODEPLUG_NAME_LEN + 1], l2[CODEPLUG_NAME_LEN + 1];
	bool ok;
	if (job.channel == UI_NAME_RADIO) {
		ok = codeplug_set_radio_name(job.name);
	} else {
		codeplug_boot_text(l1, l2);
		ok = codeplug_set_boot_text(job.channel == UI_NAME_BOOT1 ? job.name : l1,
					    job.channel == UI_NAME_BOOT2 ? job.name : l2);
	}
	if (!ok)
		save_failed(TRN(STORE_ERR_CODEPLUG_WRITE, "Couldn't write the codeplug: not saved"));
}

bool ui_svc_name_set(uint8_t which, const char *text)
{
	if (which >= UI_NAME_COUNT || job_busy())
		return false;
	job.channel = which;
	strncpy(job.name, text, CODEPLUG_NAME_LEN);
	job.name[CODEPLUG_NAME_LEN] = '\0';
	return cp_post(name_job);
}

#if CONFIG_KEY_ASSIGN
// --- Side keys (core/input/keyassign.h): the codeplug's quick-key slots, a copy here (UI task only), the key map
// built from them handed to the input task. A codeplug a CPS wrote is read again; a change made in Settings is
// written by a storage job, and until it lands the copy here is the one that counts ---

_Static_assert(UI_KEY_ROLES == KEYASSIGN_ROLES, "a setting pair per role");
static uint16_t key_slots[KEYASSIGN_SLOTS];
static uint16_t key_job_slots[KEYASSIGN_SLOTS];	// what the job writes (filled only while no job is pending)
static uint32_t key_serial;
static bool key_loaded, key_dirty;

static void key_apply(void)
{
	keymap_entry_t map[INPUT_KEYS_MAX];
	uint8_t n = board.keymap_len > INPUT_KEYS_MAX ? INPUT_KEYS_MAX : board.keymap_len;
	keyassign_build(board.keymap, n, board.side_keys, board.side_key_count, key_slots, map);
	keyassign_build_home(map, n, board.home_keys, board.home_key_count, board.side_key_count, key_slots);
	input_set_keymap(map);
}

// W2WFP (docs/spec/w2wfp.md 3): Up / Down on Home and the auto lock from the codeplug's settings area, taken when a
// codeplug lands (as the key slots are). Absent keys leave the radio's own setting; the menu still changes it after
typedef struct {
	uint8_t updown;		// 0xFF: absent
	uint16_t auto_lock_s;	// 0xFFFF: absent
	uint8_t home;		// Home's layout; absent: 0, standard
	uint8_t tg;		// simple mode's talkgroups; absent: 0, number and name
	uint8_t ptt_locked;	// PTT while locked; 0xFF: absent
	uint8_t night_color;	// night mode: 0 red, 1 green
	uint8_t night_level;	// night mode's backlight percent; 0: absent
	uint8_t scan_show;	// the scan display (w2wfp.md 19): 0 static, 1 each channel
#if CONFIG_W2_STYLES
	uint8_t style;		// the display style (w2wfp.md 30); absent: 0, Standard
	uint8_t mode;		// Bright mode / Dark mode; 0xFF: absent
	int8_t utc_off;		// the clock's hours from UTC; absent: UI_UTC_AUTO (scanner fork: the GPS position's zone)
	uint8_t extra;		// the style extras' bits; absent: 0
#endif
	uint8_t audio[5];	// W2WFP audio: mic sensitivity, mic gain, receive sensitivity, EQ speaker, EQ mic; 0xFF absent
	uint8_t vfo_auto;	// scanner fork: the VFO starts in auto-detect; 0xFF absent
} w2_ui_keys_t;
static const codeplug_key_row_t w2_ui_rows[] = {
	CODEPLUG_KEY_ROW(CODEPLUG_KEY_W2_UPDOWN, CODEPLUG_T_ENUM, 1, w2_ui_keys_t, updown, 0, 2),
	CODEPLUG_KEY_ROW(CODEPLUG_KEY_W2_AUTO_LOCK, CODEPLUG_T_UINT, 1, w2_ui_keys_t, auto_lock_s, 0, 3600),
	CODEPLUG_KEY_ROW(CODEPLUG_KEY_W2_HOME, CODEPLUG_T_ENUM, 1, w2_ui_keys_t, home, 0, 1),
	CODEPLUG_KEY_ROW(CODEPLUG_KEY_W2_TG_SHOW, CODEPLUG_T_ENUM, 1, w2_ui_keys_t, tg, 0, 2),
	CODEPLUG_KEY_ROW(CODEPLUG_KEY_W2_PTT_LOCKED, CODEPLUG_T_ENUM, 1, w2_ui_keys_t, ptt_locked, 0, 1),
	CODEPLUG_KEY_ROW(CODEPLUG_KEY_W2_NIGHT_COLOR, CODEPLUG_T_ENUM, 1, w2_ui_keys_t, night_color, 0, 1),
	CODEPLUG_KEY_ROW(CODEPLUG_KEY_W2_NIGHT_LEVEL, CODEPLUG_T_UINT, 1, w2_ui_keys_t, night_level, 1, 100),
	CODEPLUG_KEY_ROW(CODEPLUG_KEY_W2_SCAN_SHOW, CODEPLUG_T_ENUM, 1, w2_ui_keys_t, scan_show, 0, 1),
#if CONFIG_W2_STYLES
	CODEPLUG_KEY_ROW(CODEPLUG_KEY_W2_STYLE, CODEPLUG_T_ENUM, 1, w2_ui_keys_t, style, 0, W2_STYLE_MAX),
	CODEPLUG_KEY_ROW(CODEPLUG_KEY_W2_MODE, CODEPLUG_T_ENUM, 1, w2_ui_keys_t, mode, 0, 1),
	CODEPLUG_KEY_ROW(CODEPLUG_KEY_W2_UTC_OFF, CODEPLUG_T_INT, 1, w2_ui_keys_t, utc_off, -12, 14),
	CODEPLUG_KEY_ROW(CODEPLUG_KEY_W2_STYLE_EXTRA, CODEPLUG_T_ENUM, 1, w2_ui_keys_t, extra, 0, 7),
#endif
	CODEPLUG_KEY_ROW(CODEPLUG_KEY_W2_MIC_SENS, CODEPLUG_T_ENUM, 1, w2_ui_keys_t, audio[0], 0, 2),
	CODEPLUG_KEY_ROW(CODEPLUG_KEY_W2_MIC_GAIN, CODEPLUG_T_UINT, 1, w2_ui_keys_t, audio[1], 0, 10),
	CODEPLUG_KEY_ROW(CODEPLUG_KEY_W2_RX_SENS, CODEPLUG_T_ENUM, 1, w2_ui_keys_t, audio[2], 0, 3),
	CODEPLUG_KEY_ROW(CODEPLUG_KEY_W2_EQ_RX, CODEPLUG_T_ENUM, 1, w2_ui_keys_t, audio[3], 0, 5),
	CODEPLUG_KEY_ROW(CODEPLUG_KEY_W2_EQ_TX, CODEPLUG_T_ENUM, 1, w2_ui_keys_t, audio[4], 0, 5),
#if CONFIG_VFO_AUTO
	CODEPLUG_KEY_ROW(CODEPLUG_KEY_SCAN_VFO_AUTO, CODEPLUG_T_ENUM, 1, w2_ui_keys_t, vfo_auto, 0, 1),
#endif
};
static uint8_t w2_night_color, w2_night_level = 20;	// night mode (w2wfp.md 15), from the codeplug

uint8_t ui_svc_w2_night_color(void)
{
	return (uint8_t)(w2_night_color + 1u);	// gfx_night's: 1 red, 2 green
}

uint8_t ui_svc_w2_night_level(void)
{
	return w2_night_level;
}

static uint8_t w2_scan_show;	// w2wfp.md 19: 0 static, 1 each channel

uint8_t ui_svc_w2_scan_show(void)
{
	return w2_scan_show;
}

#if CONFIG_W2_STYLES
static uint8_t w2_style_extra;	// w2wfp.md 30: the style extras' bits

uint8_t ui_svc_w2_style_extras(void)
{
	return w2_style_extra;
}
#endif

static bool w2_changed;		// a key set one of them: the UI applies it at its next poll (ui_svc_w2_take)

static void w2_put(uint8_t id, int32_t v)
{
	if (ui_svc_setting_get(id) != v) {
		(void)ui_svc_setting_set(id, v);
		w2_changed = true;
	}
}

typedef struct {
	uint8_t splash;
} w2_splash_t;
static const codeplug_key_row_t w2_splash_rows[] = {
	CODEPLUG_KEY_ROW(CODEPLUG_KEY_W2_SPLASH, CODEPLUG_T_ENUM, 1, w2_splash_t, splash, 0, 2),
};

uint8_t ui_svc_w2_splash(void)
{
	w2_splash_t s = { 0 };
	codeplug_keys_apply(w2_splash_rows, 1, &s);
	return s.splash;
}

bool ui_svc_w2_take(void)
{
	bool c = w2_changed;
	w2_changed = false;
	return c;
}

// The channels that hide the talkgroup (CODEPLUG_KEY_W2_HIDE_TG): taken with the other keys when a codeplug lands
static uint8_t w2_hide_tg[(CODEPLUG_CHANNELS_MAX + 7) / 8];

bool ui_svc_w2_hide_tg(uint16_t channel)
{
	return channel >= 1 && channel <= CODEPLUG_CHANNELS_MAX && (w2_hide_tg[(channel - 1u) / 8u] >> ((channel - 1u) % 8u) & 1u) != 0;
}

#if CONFIG_APRS
#include "aprs/aprs.h"
#endif
// Scanner fork (codeplug-settings.md 3.4): the radio's own settings, set from the CPS. Key 0x8101 holds items of a code
// (1 octet, this table's, never renumbered) and a value (2 octets, signed, little endian, the setting's own units as the
// radio's Settings menu shows them). Taken when the record changes from the one last seen: the load at power up only
// notes it, so a setting changed on the radio stays until a codeplug with another value is written
static const struct { uint8_t code, id; } cp_settings[] = {
	{ 1, UI_SET_KEY_TONES }, { 2, UI_SET_TALK_PERMIT }, { 3, UI_SET_SCAN_TONE }, { 4, UI_SET_EMERGENCY_TONE },
	{ 5, UI_SET_VOICE_PROMPTS }, { 6, UI_SET_MESSAGE_TONE }, { 7, UI_SET_VIBRATE }, { 8, UI_SET_PERMIT_STYLE },
	{ 9, UI_SET_DIGITAL_RX_TRIM }, { 10, UI_SET_TONE_VOLUME },
	{ 20, UI_SET_BRIGHTNESS }, { 21, UI_SET_BACKLIGHT_S }, { 22, UI_SET_THEME }, { 23, UI_SET_ACCENT }, { 24, UI_SET_STRIP },
	{ 25, UI_SET_LARGE_TEXT }, { 26, UI_SET_HINTS }, { 27, UI_SET_LABEL_FIRST }, { 28, UI_SET_RADIO_LED_MODE },
	{ 29, UI_SET_HOME_ZONE }, { 30, UI_SET_HOME_TEXT_COLOR }, { 31, UI_SET_HOME_COMPACT_DUAL },
	{ 32, UI_SET_SCAN_CHANNEL_NUMBER }, { 33, UI_SET_LANGUAGE },
#if CONFIG_UNITS
	{ 34, UI_SET_UNITS },
#endif
#if CONFIG_TRACE_LOG
	{ 99, UI_SET_TRACE },
#endif
#if CONFIG_FIRE_TONES
	{ 11, UI_SET_FIRE_QUIET }, { 39, UI_SET_SHOW_PAGE }, { 59, UI_SET_COLOR_PAGE },
#if CONFIG_TONE_LEARN
	{ 38, UI_SET_TONE_LEARN },
#endif
#endif
#if CONFIG_ALERTS
	{ 12, UI_SET_ALERT_PAGE }, { 13, UI_SET_ALERT_EMERGENCY }, { 14, UI_SET_ALERT_WEATHER }, { 15, UI_SET_ALERT_ALL_EMERG }, { 16, UI_SET_WEATHER }, { 17, UI_SET_WEATHER_QUIET },
#if CONFIG_PAGERS
	{ 37, UI_SET_ALERT_PAGER },
#endif
#endif
#if CONFIG_DMR_EMERGENCY
	{ 63, UI_SET_SHOW_EMERGENCY }, { 64, UI_SET_COLOR_EMERGENCY },
#endif
#if CONFIG_WEATHER
	{ 65, UI_SET_SHOW_WEATHER }, { 66, UI_SET_COLOR_WEATHER },
#endif
#if CONFIG_PAGERS
	{ 67, UI_SET_SHOW_PAGER }, { 68, UI_SET_COLOR_PAGER },
#endif
#if CONFIG_SATELLITES
	{ 100, UI_SET_SAT_REMIND }, { 101, UI_SET_SAT_BEFORE }, { 102, UI_SET_SAT_HEIGHT }, { 103, UI_SET_SHOW_SATELLITE },
	{ 104, UI_SET_COLOR_SATELLITE },
#if CONFIG_ALERTS
	{ 105, UI_SET_ALERT_SATELLITE },
#endif
#endif
#if UI_ALERT_SCREENS
	{ 69, UI_SET_ALERT_REMIND },
#endif
#if CONFIG_P25_TRUNK
	{ 70, UI_SET_REPLY_WAIT },
#endif
	{ 40, UI_SET_SQUELCH }, { 41, UI_SET_VFO_STEP }, { 42, UI_SET_BCAST_STEP }, { 43, UI_SET_HEAR_ALL_DEFAULT },
	{ 44, UI_SET_ALIAS_SHOW }, { 45, UI_SET_DUAL_DELAY_MS }, { 46, UI_SET_REPLY_S }, { 47, UI_SET_TOT_S },
#if CONFIG_CALL_RECORD
	{ 48, UI_SET_DMR_REPLAY },	// which calls are recorded (RADIO_REC_*)
#endif
#if CONFIG_FM_RECORD
	{ 49, UI_SET_FM_REC },
#endif
	{ 50, UI_SET_ZONE_SCAN_DWELL }, { 51, UI_SET_SCAN_DELAY_MS },
	{ 60, UI_SET_BATTERY_SAVER }, { 61, UI_SET_AUTO_OFF_MIN }, { 62, UI_SET_LOW_BATTERY },
	{ 71, UI_SET_KNOB_WHEN_LOCKED }, { 72, UI_SET_LONG_PRESS_MS }, { 73, UI_SET_REPEAT_MS },
	{ 80, UI_SET_GPS }, { 81, UI_SET_POS_FORMAT }, { 82, UI_SET_POS_SOURCE },
	{ 90, UI_SET_RX_EXT },
#if CONFIG_KEY_SOUND
	{ 18, UI_SET_KEY_SOUND }, { 19, UI_SET_KEY_PITCH }, { 35, UI_SET_KEY_VOLUME }, { 36, UI_SET_KEY_IN_CALL },
#endif
#if CONFIG_SCAN_P25T
	{ 56, UI_SET_SCAN_P25T },
#endif
#if CONFIG_SCAN_THOROUGH
	{ 57, UI_SET_SCAN_THOROUGH },
#endif
#if CONFIG_MONITOR_DMR
	{ 58, UI_SET_MONITOR_DMR },
#endif
#if CONFIG_WEAK_UHF
	{ 95, UI_SET_WEAK_UHF },
#endif
#if CONFIG_DMR_ROAMING
	{ 91, UI_SET_ROAM_SURVEY }, { 92, UI_SET_ROAM_BEACON_S }, { 93, UI_SET_ROAM_BEACON_LEN },
#endif
#if CONFIG_APRS
#define CP_APRS_REGION	0xFFu
	{ 94, CP_APRS_REGION },
#endif
#if CONFIG_APRS_OWN
#define CP_APRS_MUTE	0xFEu
#define CP_APRS_FREQ	0xFDu
	{ 98, CP_APRS_MUTE },
#endif
};
// sm00Z: the settings of 32 bits, in two items: the high half's code, then the next code with the low half. Taken when
// the record holds both
static const struct { uint8_t code, id; } cp_wide[] = {
	{ 52, UI_SET_VFO_SCAN_LOW }, { 54, UI_SET_VFO_SCAN_HIGH },	// Hz
#if CONFIG_POSITION
	{ 83, UI_SET_POS_FIXED_LAT }, { 85, UI_SET_POS_FIXED_LON },	// 1e-7 degrees
#endif
#if CONFIG_APRS_OWN
	{ 96, CP_APRS_FREQ },	// Hz, 0 the region's
#endif
};
#define CP_WIDE_N (sizeof cp_wide / sizeof cp_wide[0])
#define CP_SETTINGS_N (sizeof cp_settings / sizeof cp_settings[0])
#define CP_SETTINGS_BYTES (3u * (CP_SETTINGS_N + 2u * CP_WIDE_N))
static uint8_t cp_set_ids[CP_SETTINGS_N + CP_WIDE_N], cp_set_n;	// the settings the last record set, for the UI to apply

const uint8_t *ui_svc_cp_setting_ids(uint8_t *n)
{
	*n = cp_set_n;
	return cp_set_ids;
}

static void cp_setting_take(uint8_t id, int32_t value)
{
#if CONFIG_APRS
	if (id == CP_APRS_REGION) {	// not a setting of the store's: APRS keeps its own
		aprs_cfg_t c;
		aprs_get_cfg(&c);
		if (value >= 0 && value < APRS_REGION_COUNT && value != APRS_REGION_CUSTOM && c.region != value) {
			c.region = (uint8_t)value;
			aprs_set_cfg(&c, hal_millis());
		}
		return;
	}
#endif
#if CONFIG_APRS_OWN
	if (id == CP_APRS_MUTE || id == CP_APRS_FREQ) {
		aprs_cfg_t c;
		aprs_get_cfg(&c);
		if (id == CP_APRS_MUTE) {
			c.rx_mute = value != 0;
		} else if (value != 0) {	// (after the region of the same record: cp_settings_keys)
			c.region = APRS_REGION_CUSTOM;
			c.freq_hz = (uint32_t)value;
		} else if (c.region == APRS_REGION_CUSTOM) {
			c.region = APRS_REGION_NA;
		}
		aprs_set_cfg(&c, hal_millis());
		return;
	}
#endif
	w2_put(id, value);
	ui_svc_apply(id, value);
	if (cp_set_n < sizeof cp_set_ids)
		cp_set_ids[cp_set_n++] = id;
}

static void cp_settings_keys(void)
{
	static uint32_t seen;		// the last record's hash, 0 none seen yet (power up)
	static uint8_t v[CP_SETTINGS_BYTES];
	int len = codeplug_kv_get(CODEPLUG_KEY_SCAN_SETTINGS, v, sizeof v);
	if (len < 0)
		len = 0;
	uint32_t h = 2166136261u ^ (uint32_t)len;
	for (int i = 0; i < len; i++)
		h = (h ^ v[i]) * 16777619u;
	h |= 1u;	// never 0
	bool first = seen == 0u;
	if (h == seen)
		return;
	seen = h;
	if (first)
		return;
	cp_set_n = 0;
	for (int o = 0; o + 3 <= len; o += 3) {
		int16_t value = (int16_t)(v[o + 1] | (v[o + 2] << 8));
		for (uint8_t i = 0; i < CP_SETTINGS_N; i++) {
			if (cp_settings[i].code != v[o])
				continue;
			// two letters: a number of 16 bits without a sign
			cp_setting_take(cp_settings[i].id, cp_settings[i].id == UI_SET_LANGUAGE ? (uint16_t)value : value);
			break;
		}
		for (uint8_t i = 0; i < CP_WIDE_N && o + 6 <= len; i++) {
			if (v[o] == cp_wide[i].code && v[o + 3] == v[o] + 1u) {
				cp_setting_take(cp_wide[i].id, (int32_t)((uint32_t)(uint16_t)value << 16 | v[o + 4] |
									 (uint32_t)v[o + 5] << 8));
			}
		}
	}
}

static void w2_ui_keys(void)
{
	memset(w2_hide_tg, 0, sizeof w2_hide_tg);
	(void)codeplug_kv_get(CODEPLUG_KEY_W2_HIDE_TG, w2_hide_tg, sizeof w2_hide_tg);	// shorter: the rest show it
	w2_ui_keys_t k = { 0xFFu, 0xFFFFu, 0, 0, 0xFFu, 0, 0, 0,
#if CONFIG_W2_STYLES
		0, 0xFFu, UI_UTC_AUTO, 0,
#endif
		{ 0xFFu, 0xFFu, 0xFFu, 0xFFu, 0xFFu }, 0xFFu
	};
	codeplug_keys_apply(w2_ui_rows, (uint8_t)(sizeof w2_ui_rows / sizeof w2_ui_rows[0]), &k);
	// Both are set on the radio too: as the audio keys below, the codeplug's value is taken when it changes from the one
	// last seen, and the load at power up only notes it, so a change made on the radio outlives a power cycle
	static uint8_t updown_seen = 0xFEu;	// 0xFE, 0xFFFE: none seen yet (power up)
	static uint16_t lock_seen = 0xFFFEu;
	if (k.updown != updown_seen) {
		if (k.updown != 0xFFu && updown_seen != 0xFEu)
			w2_put(UI_SET_UPDOWN_HOME, k.updown);
		updown_seen = k.updown;
	}
	if (k.auto_lock_s != lock_seen) {
		if (k.auto_lock_s != 0xFFFFu && lock_seen != 0xFFFEu)
			w2_put(UI_SET_AUTO_LOCK_S, k.auto_lock_s);
		lock_seen = k.auto_lock_s;
	}
	w2_put(UI_SET_W2_HOME, k.home);
	w2_put(UI_SET_W2_TG, k.tg);
	if (k.ptt_locked != 0xFFu) {
		w2_put(UI_SET_PTT_LOCKED, k.ptt_locked);
	}
	// W2WFP audio (w2wfp.md 36): set on the radio too, so the codeplug's value is taken only when it changes from the
	// one last seen; the load at power up only notes it, so a change made on the radio outlives a power cycle
	static const uint8_t audio_ids[5] = { UI_SET_W2_MIC_SENS, UI_SET_MIC_GAIN, UI_SET_W2_RX_SENS, UI_SET_W2_EQ_RX,
					      UI_SET_W2_EQ_TX };
	static uint8_t audio_seen[5] = { 0xFEu, 0xFEu, 0xFEu, 0xFEu, 0xFEu };	// 0xFE: none seen yet (power up)
	for (uint8_t i = 0; i < 5; i++) {
		if (k.audio[i] != audio_seen[i]) {
			if (k.audio[i] != 0xFFu && audio_seen[i] != 0xFEu) {
				w2_put(audio_ids[i], k.audio[i]);
				ui_svc_apply(audio_ids[i], k.audio[i]);
			}
			audio_seen[i] = k.audio[i];
		}
	}
#if CONFIG_VFO_AUTO
	// Scanner fork: the VFO in auto-detect from power up, and when a codeplug written turns it on or off
	static uint8_t vfo_auto_seen = 0xFEu;
	if (k.vfo_auto != vfo_auto_seen) {
		if (k.vfo_auto == 1u || (k.vfo_auto != 0xFFu && vfo_auto_seen != 0xFEu))
			ui_svc_vfo_auto(k.vfo_auto == 1u);
		vfo_auto_seen = k.vfo_auto;
	}
#endif
	cp_settings_keys();	// scanner fork
	w2_night_color = k.night_color;
	w2_night_level = k.night_level != 0 ? k.night_level : 20u;
	w2_scan_show = k.scan_show;
#if CONFIG_W2_STYLES
	// Display styles (w2wfp.md 30). The mode is the theme, kept in the settings record, and a key toggles it. The
	// codeplug's mode is taken only when it changes from the one last seen: the load at power up only notes it, so
	// the key's choice outlives a power cycle and a reload of the same codeplug
	static uint8_t w2_mode_seen = 0xFEu;	// 0xFE: none seen yet (power up), 0xFF: absent
	w2_put(UI_SET_W2_STYLE, k.style);
	w2_put(UI_SET_W2_UTC_OFF, k.utc_off);
	w2_style_extra = k.extra;
	if (k.mode != w2_mode_seen) {
		if (k.mode != 0xFFu && w2_mode_seen != 0xFEu)
			w2_put(UI_SET_THEME, k.mode ? 0 : 1);	// the setting's values: UI_THEME_DARK 0, UI_THEME_LIGHT 1
		w2_mode_seen = k.mode;
	}
#endif
}

static void key_load(void)
{
	key_serial = codeplug_serial();
	(void)codeplug_quick_keys(key_slots);	// none stored: all 0, no marker, the board's key map
	key_loaded = true;
	key_apply();
	w2_ui_keys();
}

// The slots read again at the next poll (the UI task's): a held write of them was dropped
static void key_reload(void)
{
	key_loaded = false;
}

static void key_write_job(void *ctx)
{
	(void)ctx;
	if (!codeplug_set_quick_keys(key_job_slots)) {
		save_failed(TRN(STORE_ERR_KEYS_NOT_SAVED, "Couldn't save the keys: for now only"));
	}
}

#if CONFIG_W2_STYLES
static void style_write_job(void *ctx)
{
	(void)ctx;
	uint8_t v = w2_style;	// the latest choice, also when the job waited for the foreign codeplug question
	if (!codeplug_kv_set(CODEPLUG_KEY_W2_STYLE, &v, 1)) {
		save_failed(TRN(STORE_ERR_STYLE_NOT_SAVED, "Couldn't save the style: for now only"));
	}
}
#endif

void ui_svc_keys_poll(void)
{
	if (!key_loaded) {
		key_load();
	}
#if CONFIG_W2_STYLES
	if (w2_style_dirty && !job_busy()) {
		if (cp_post(style_write_job))
			w2_style_dirty = false;
		return;
	}
#endif
	if (key_dirty) {
		if (job_busy()) {
			return;
		}
		memcpy(key_job_slots, key_slots, sizeof(key_job_slots));
		if (cp_post(key_write_job)) {
			key_dirty = false;
		}
		return;
	}
	if (!job_busy() && codeplug_serial() != key_serial) {
		key_load();	// a CPS or TFTP write, or our own job, landed
	}
}

static int32_t key_get(uint8_t id)
{
	if (!key_loaded) {
		key_load();
	}
	uint8_t k = (uint8_t)(id - UI_SET_KEY_FIRST);
	uint8_t fn = keyassign_get(key_slots, k / 2u, (k & 1u) != 0);
	// A home key's slot holding what it can't do (Monitor, Tone burst from a CPS) reads as Default, as it acts
	if (k / 2u >= board.side_key_count && !keyassign_home_allowed(fn, (k & 1u) != 0)) {
		return KEYFN_DEFAULT;
	}
	return fn;
}

uint8_t ui_svc_home_key(uint8_t action, uint8_t gesture, bool home)
{
	if (action < ACT_HOME_KEY_1) {
		return action;
	}
	if (!key_loaded) {
		key_load();
	}
	uint8_t n = board.keymap_len > INPUT_KEYS_MAX ? INPUT_KEYS_MAX : board.keymap_len;
	return keyassign_home_event(action, gesture, home, board.keymap, n, board.home_keys, board.home_key_count,
				    board.side_key_count, key_slots);
}

bool ui_svc_key_offered(uint8_t id, int32_t value)
{
	uint8_t k = (uint8_t)(id - UI_SET_KEY_FIRST);
	if (id < UI_SET_KEY_FIRST || id > UI_SET_KEY_LAST || value < 0 || value >= KEYFN_COUNT) {
		return false;
	}
	if (k / 2u < board.side_key_count) {
		return keyassign_allowed((uint8_t)value, (k & 1u) != 0);
	}
	return k / 2u < board.side_key_count + board.home_key_count &&
	       keyassign_home_allowed((uint8_t)value, (k & 1u) != 0);
}

static bool key_set(uint8_t id, int32_t value)
{
	if (!ui_svc_key_offered(id, value)) {
		return false;
	}
	uint8_t k = (uint8_t)(id - UI_SET_KEY_FIRST);
	if (!key_loaded) {
		key_load();
	}
	keyassign_set(key_slots, k / 2u, (k & 1u) != 0, (uint8_t)value);
	key_apply();
	key_dirty = true;
	return true;
}
#endif

#if CONFIG_P25_TRUNK
// ======================= sm00Z: P25 systems and priorities edited on the radio (ui_svc.h) =======================
// The reads are the codeplug's now; each edit is a storage job (p25_sys_edit.c), then the radio reloads the channel
#include "codeplug/codeplug_tag.h"

static ui_trunk_op_t tr_job;

uint8_t ui_svc_trunk_serial(void) { return codeplug_kv_serial(); }
uint8_t ui_svc_trunk_systems(uint8_t *num, uint8_t max) { return p25_sys_numbers(num, max); }
void ui_svc_trunk_info(ui_trunk_sys_t *io, uint8_t n) { p25_sys_info(io, n); }
uint8_t ui_svc_trunk_ctl(uint8_t sys, uint32_t *hz, uint8_t from, uint8_t max) { return p25_sys_ctl(sys, hz, from, max); }
uint16_t ui_svc_trunk_prios(uint8_t sys, ui_trunk_prio_t *out, uint16_t max) { return p25_sys_prios(sys, out, max); }
void ui_svc_trunk_timing(uint16_t t[3]) { p25_sys_timing(t); }
void ui_svc_trunk_sites(uint8_t v[2]) { p25_sys_sites(v); }
#if CONFIG_P25_SITES
#include "p25/p25_sites.h"
uint16_t ui_svc_trunk_sites_kept(void) { return p25_sites_count(); }
void ui_svc_trunk_sites_forget(void) { p25_sites_forget(); }
#else
uint16_t ui_svc_trunk_sites_kept(void) { return 0; }
void ui_svc_trunk_sites_forget(void) { }
#endif

// A trunked channel of the system at a free number, put last in the zone: the base record the safe stand-in (DMR,
// receive only, on the first control channel), the tag following every talk group of the system
static bool tr_channel(const ui_trunk_op_t *o)
{
	uint32_t hz[1] = { p25_sys_first_ctl(o->sys) };	// the storage task's own read (p25_sys_ctl is the UI's)
	if (hz[0] == 0)
		return false;
	uint16_t num = codeplug_free_channel();
	if (num == 0)
		return false;
	memset(&job_ch, 0, sizeof job_ch);
	str_copy(job_ch.name, sizeof job_ch.name, o->name);
	job_ch.rx_hz = job_ch.tx_hz = hz[0];
	job_ch.mode = RADIO_MODE_DMR;
	job_ch.rx_only = true;
	job_ch.timeslot = 1;
	job_ch.color_code = 1;
	job_ch.power = CODEPLUG_POWER_DEFAULT;
	job_ch.squelch = CODEPLUG_SQUELCH_DEFAULT;
	job_ch.system = CODEPLUG_SYSTEM_NONE;
	if (zone_edit_add_new(o->zone, o->pos, num, &job_ch) != ZONE_EDIT_OK)
		return false;
	codeplug_tag_t t = { .kind = CODEPLUG_KIND_P25_TRUNK, .system = o->sys, .flags = 0 };
	static const uint8_t params[2] = { 0x01, 0x00 };	// every group of the system; no more lists
	return codeplug_tag_write(num, job_ch.name, &t, params, sizeof params);
}

static void trunk_job(void *ctx)
{
	(void)ctx;
	const ui_trunk_op_t *o = &tr_job;
	bool ok = false;
	switch (o->op) {
	case UI_TR_SYS_NEW: ok = p25_sys_new(o->sys, o->name); break;
	case UI_TR_SYS_RENAME: ok = p25_sys_rename(o->sys, o->name); break;
	case UI_TR_SYS_HOLD: ok = p25_sys_hold(o->sys, o->idx); break;
	case UI_TR_SYS_DELETE: ok = p25_sys_delete(o->sys); break;
	case UI_TR_CTL_ADD: ok = p25_sys_ctl_add(o->sys, o->hz); break;
	case UI_TR_CTL_DEL: ok = p25_sys_ctl_del(o->sys, o->idx); break;
	case UI_TR_CTL_TOP: ok = p25_sys_ctl_top(o->sys, o->idx); break;
	case UI_TR_PRIO: ok = p25_sys_prio_set(o->sys, o->tg, o->flags); break;
	case UI_TR_TIMING: ok = p25_sys_timing_set(o->timing); break;
	case UI_TR_SITES: ok = p25_sys_sites_set((const uint8_t[2]){ o->idx, o->flags }); break;
	case UI_TR_CHANNEL: ok = tr_channel(o); break;
	default: break;
	}
	if (!ok) {
		save_failed(TRN(STORE_ERR_CODEPLUG_WRITE, "Couldn't write the codeplug: not saved"));
		return;
	}
	radio_req_reload();	// the channel in use takes the system, its control channels and priorities again
}

bool ui_svc_trunk_edit(const ui_trunk_op_t *op)
{
	if (job_busy())
		return false;
	tr_job = *op;
	return cp_post(trunk_job);
}
#endif
