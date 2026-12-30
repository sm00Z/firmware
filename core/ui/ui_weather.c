// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The sm00Z Authors
// A weather alert on the screens (docs/spec/weather-alerts.md): its name in the radio's language, the banner
#include "config.h"
#if CONFIG_WEATHER
#include <string.h>
#include "ui_app.h"
#include "ui_nav.h"
#include "ui_svc.h"
#include "ui_weather.h"
#include "radio/alert_sound.h"
#include "fmt.h"
#include "font.h"
#include "i18n.h"
#include "weather/weather.h"

static const struct { char code[4]; tr_id_t name; } events[] = {	// the codes of same_events.c
	{ "ADR", TRN(WEATHER_EVENT_ADR, "Administrative Message") },
	{ "AVA", TRN(WEATHER_EVENT_AVA, "Avalanche Watch") },
	{ "AVW", TRN(WEATHER_EVENT_AVW, "Avalanche Warning") },
	{ "BLU", TRN(WEATHER_EVENT_BLU, "Blue Alert") },
	{ "BZW", TRN(WEATHER_EVENT_BZW, "Blizzard Warning") },
	{ "CAE", TRN(WEATHER_EVENT_CAE, "Child Abduction") },
	{ "CDW", TRN(WEATHER_EVENT_CDW, "Civil Danger Warning") },
	{ "CEM", TRN(WEATHER_EVENT_CEM, "Civil Emergency Message") },
	{ "CFA", TRN(WEATHER_EVENT_CFA, "Coastal Flood Watch") },
	{ "CFW", TRN(WEATHER_EVENT_CFW, "Coastal Flood Warning") },
	{ "DMO", TRN(WEATHER_EVENT_DMO, "Practice/Demo Warning") },
	{ "DSW", TRN(WEATHER_EVENT_DSW, "Dust Storm Warning") },
	{ "EAN", TRN(WEATHER_EVENT_EAN, "National Emergency") },
	{ "EQW", TRN(WEATHER_EVENT_EQW, "Earthquake Warning") },
	{ "EVI", TRN(WEATHER_EVENT_EVI, "Evacuation Immediate") },
	{ "EWW", TRN(WEATHER_EVENT_EWW, "Extreme Wind Warning") },
	{ "FFA", TRN(WEATHER_EVENT_FFA, "Flash Flood Watch") },
	{ "FFS", TRN(WEATHER_EVENT_FFS, "Flash Flood Statement") },
	{ "FFW", TRN(WEATHER_EVENT_FFW, "Flash Flood Warning") },
	{ "FLA", TRN(WEATHER_EVENT_FLA, "Flood Watch") },
	{ "FLS", TRN(WEATHER_EVENT_FLS, "Flood Statement") },
	{ "FLW", TRN(WEATHER_EVENT_FLW, "Flood Warning") },
	{ "FRW", TRN(WEATHER_EVENT_FRW, "Fire Warning") },
	{ "HLS", TRN(WEATHER_EVENT_HLS, "Hurricane Statement") },
	{ "HMW", TRN(WEATHER_EVENT_HMW, "Hazmat Warning") },
	{ "HUA", TRN(WEATHER_EVENT_HUA, "Hurricane Watch") },
	{ "HUW", TRN(WEATHER_EVENT_HUW, "Hurricane Warning") },
	{ "HWA", TRN(WEATHER_EVENT_HWA, "High Wind Watch") },
	{ "HWW", TRN(WEATHER_EVENT_HWW, "High Wind Warning") },
	{ "LAE", TRN(WEATHER_EVENT_LAE, "Local Area Emergency") },
	{ "LEW", TRN(WEATHER_EVENT_LEW, "Law Enforcement Warning") },
	{ "MEP", TRN(WEATHER_EVENT_MEP, "Missing/Endangered") },
	{ "NIC", TRN(WEATHER_EVENT_NIC, "National Info Center") },
	{ "NMN", TRN(WEATHER_EVENT_NMN, "Network Message") },
	{ "NPT", TRN(WEATHER_EVENT_NPT, "National Periodic Test") },
	{ "NUW", TRN(WEATHER_EVENT_NUW, "Nuclear Plant Warning") },
	{ "RHW", TRN(WEATHER_EVENT_RHW, "Radiological Warning") },
	{ "RMT", TRN(WEATHER_EVENT_RMT, "Required Monthly Test") },
	{ "RWT", TRN(WEATHER_EVENT_RWT, "Required Weekly Test") },
	{ "SMW", TRN(WEATHER_EVENT_SMW, "Special Marine Warning") },
	{ "SPS", TRN(WEATHER_EVENT_SPS, "Special Weather Notice") },
	{ "SPW", TRN(WEATHER_EVENT_SPW, "Shelter in Place Warning") },
	{ "SQW", TRN(WEATHER_EVENT_SQW, "Snow Squall Warning") },
	{ "SSA", TRN(WEATHER_EVENT_SSA, "Storm Surge Watch") },
	{ "SSW", TRN(WEATHER_EVENT_SSW, "Storm Surge Warning") },
	{ "SVA", TRN(WEATHER_EVENT_SVA, "Severe T-storm Watch") },
	{ "SVR", TRN(WEATHER_EVENT_SVR, "Severe T-storm Warning") },
	{ "SVS", TRN(WEATHER_EVENT_SVS, "Severe Weather Statement") },
	{ "TOA", TRN(WEATHER_EVENT_TOA, "Tornado Watch") },
	{ "TOE", TRN(WEATHER_EVENT_TOE, "911 Outage Emergency") },
	{ "TOR", TRN(WEATHER_EVENT_TOR, "Tornado Warning") },
	{ "TRA", TRN(WEATHER_EVENT_TRA, "Tropical Storm Watch") },
	{ "TRW", TRN(WEATHER_EVENT_TRW, "Tropical Storm Warning") },
	{ "TSA", TRN(WEATHER_EVENT_TSA, "Tsunami Watch") },
	{ "TSW", TRN(WEATHER_EVENT_TSW, "Tsunami Warning") },
	{ "VOW", TRN(WEATHER_EVENT_VOW, "Volcano Warning") },
	{ "WSA", TRN(WEATHER_EVENT_WSA, "Winter Storm Watch") },
	{ "WSW", TRN(WEATHER_EVENT_WSW, "Winter Storm Warning") },
};

const char *ui_weather_event(const char code[4])
{
	for (uint8_t i = 0; i < sizeof events / sizeof events[0]; i++) {
		if (memcmp(events[i].code, code, 3) == 0)
			return tr(events[i].name);
	}
	return code[0] != '\0' ? code : TR(WEATHER_NAME_ALARM_TONE, "Weather alarm tone");
}

void ui_weather_poll(const radio_view_t *v)
{
	static uint8_t seen, kept;
	if (!v->wx.told && v->wx.event[0] == '\0')
		seen = kept = v->wx.seq;	// none yet
	if (v->wx.seq != seen) {
		seen = v->wx.seq;
		if (v->wx.told)
			ui_alerted(ALERT_SND_WEATHER, v->wx.event, v->wx.event[0] ? v->wx.place : 0);
	}
	if (v->wx.seq != kept) {
		alert_t a = { .kind = ALERT_WEATHER, .channel = v->wx.channel, .place = v->wx.place, .minutes = v->wx.minutes };
		memcpy(a.text, v->wx.event, 3);
		if (ui_svc_alert_add(&a))
			kept = v->wx.seq;
	}
}
#endif
