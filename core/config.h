// SPDX-License-Identifier: MIT
// Copyright (c) 2026 The RadioFoundry Authors
// Copyright (c) 2026 lyra XE1POC (changes)
// Feature switches (config/features.mk sets them for firmware builds; everything defaults on here, e.g. for host
// tests). Always defined to 0 or 1: test with #if CONFIG_X, never #ifdef. See docs/build-config.md.
#ifndef RFOUNDRY_CONFIG_H
#define RFOUNDRY_CONFIG_H

#ifndef CONFIG_FM
#define CONFIG_FM			1
#endif
#ifndef CONFIG_SUBTONE
#define CONFIG_SUBTONE			1
#endif
#ifndef CONFIG_TONE_SCAN
#define CONFIG_TONE_SCAN		CONFIG_SUBTONE
#endif
#ifndef CONFIG_DMR
#define CONFIG_DMR			1
#endif
#ifndef CONFIG_DMR_PRIVACY
#define CONFIG_DMR_PRIVACY		1
#endif
#ifndef CONFIG_DMR_TALKER_ALIAS
#define CONFIG_DMR_TALKER_ALIAS		1
#endif
#ifndef CONFIG_DMR_GPS
#define CONFIG_DMR_GPS			CONFIG_DMR
#endif
#ifndef CONFIG_DMR_SMS
#define CONFIG_DMR_SMS			1
#endif
#ifndef CONFIG_DMR_TMS
#define CONFIG_DMR_TMS			CONFIG_DMR_SMS
#endif
#ifndef CONFIG_DMR_ARS
#define CONFIG_DMR_ARS			1
#endif
#ifndef CONFIG_DMR_LRRP
#define CONFIG_DMR_LRRP			1
#endif
#ifndef CONFIG_DMR_SIGNALING
#define CONFIG_DMR_SIGNALING		1
#endif
#ifndef CONFIG_DMR_EMERGENCY
#define CONFIG_DMR_EMERGENCY		CONFIG_DMR
#endif
#ifndef CONFIG_DMR_ROAMING
#define CONFIG_DMR_ROAMING		CONFIG_DMR
#endif
#ifndef CONFIG_DMR_TRUNK
#define CONFIG_DMR_TRUNK		CONFIG_DMR
#endif
#ifndef CONFIG_DMR_TRUNK_TX
#define CONFIG_DMR_TRUNK_TX		CONFIG_DMR_TRUNK
#endif
#ifndef CONFIG_DMR_TRUNK_SUPL
#define CONFIG_DMR_TRUNK_SUPL		CONFIG_DMR_TRUNK_TX
#endif
#ifndef CONFIG_DMR_TRUNK_GW
#define CONFIG_DMR_TRUNK_GW		CONFIG_DMR_TRUNK_TX
#endif
#ifndef CONFIG_DMR_IP_GATEWAY
#define CONFIG_DMR_IP_GATEWAY		1
#endif
#ifndef CONFIG_DMR_REPLAY
#define CONFIG_DMR_REPLAY		0
#endif

#ifndef CONFIG_VOICE_CAPTURE
#define CONFIG_VOICE_CAPTURE		0
#endif
#ifndef CONFIG_ZONE_SHARE
#define CONFIG_ZONE_SHARE		CONFIG_DMR
#endif
#ifndef CONFIG_DMR_UDP_COMPRESS
#define CONFIG_DMR_UDP_COMPRESS		CONFIG_DMR
#endif
#ifndef CONFIG_NET_TCP
#define CONFIG_NET_TCP			CONFIG_DMR_IP_GATEWAY
#endif
#ifndef CONFIG_NET_HTTP
#define CONFIG_NET_HTTP			CONFIG_NET_TCP
#endif
#ifndef CONFIG_NET_HTTP_GZIP
#define CONFIG_NET_HTTP_GZIP		CONFIG_NET_HTTP
#endif
#ifndef CONFIG_NET_WEBCTL
#define CONFIG_NET_WEBCTL		CONFIG_NET_HTTP
#endif
#ifndef CONFIG_NET_RIGCTL
#define CONFIG_NET_RIGCTL		CONFIG_NET_TCP
#endif
#ifndef CONFIG_NET_USRP
#define CONFIG_NET_USRP			CONFIG_DMR_IP_GATEWAY
#endif
#ifndef CONFIG_MDNS
#define CONFIG_MDNS			CONFIG_DMR_IP_GATEWAY
#endif
#ifndef CONFIG_TFTP
#define CONFIG_TFTP			CONFIG_DMR_IP_GATEWAY
#endif
#ifndef CONFIG_TFTP_IDDB
#define CONFIG_TFTP_IDDB		CONFIG_TFTP
#endif
#ifndef CONFIG_IDDB_COMPACT
#define CONFIG_IDDB_COMPACT		CONFIG_DMR
#endif
#ifndef CONFIG_DMR_CONTROL_STATION
#define CONFIG_DMR_CONTROL_STATION	CONFIG_DMR_IP_GATEWAY
#endif
#ifndef CONFIG_SFR
#define CONFIG_SFR			1
#endif
#ifndef CONFIG_SFR_DUALPATH_RX
#define CONFIG_SFR_DUALPATH_RX		CONFIG_SFR
#endif
#ifndef CONFIG_SFR_CWID
#define CONFIG_SFR_CWID			CONFIG_SFR
#endif
#ifndef CONFIG_USB
#define CONFIG_USB			1
#endif
#ifndef CONFIG_HOSTLINK
#define CONFIG_HOSTLINK			CONFIG_USB
#endif
#ifndef CONFIG_SNMP
#define CONFIG_SNMP			CONFIG_DMR_IP_GATEWAY
#endif
#ifndef CONFIG_USB_SERIAL_REQUEST
#define CONFIG_USB_SERIAL_REQUEST	CONFIG_USB_NETWORK
#endif
#ifndef CONFIG_USB_NETWORK
#define CONFIG_USB_NETWORK		1
#endif
#ifndef CONFIG_NET_PPP
#define CONFIG_NET_PPP			0
#endif
#ifndef CONFIG_HOTSPOT
#define CONFIG_HOTSPOT			1
#endif
// The one switch that defaults off here too: it adds members to hal_dmr_modem_t (the split duplex operations), so
// every file of a program must see the same value; host tests that want it pass -DCONFIG_HOTSPOT_SPLIT=1 to all
#ifndef CONFIG_HOTSPOT_SPLIT
#define CONFIG_HOTSPOT_SPLIT		0
#endif
#ifndef CONFIG_DEBUGLINK
#define CONFIG_DEBUGLINK		CONFIG_HOSTLINK
#endif
#ifndef CONFIG_TASK_STACKS
#define CONFIG_TASK_STACKS		CONFIG_DEBUGLINK
#endif
#ifndef CONFIG_RX_ONLY
#define CONFIG_RX_ONLY		0	// scanner fork: never transmit
#endif
// sm00Z: a listen-only build's menus leave out the rows only a transmitter uses. The large screen test shows them
// (uiFlowTestScanner: its flows find the settings by their place); uiFlowTestMenus tests the menus as they ship
#ifndef RX_ONLY_MENUS
#define RX_ONLY_MENUS		CONFIG_RX_ONLY
#endif
#ifndef CONFIG_VFO_AUTO
#define CONFIG_VFO_AUTO		0	// scanner fork: Auto in the VFO's mode cycle
#endif
#ifndef CONFIG_STARTUP_PIN
#define CONFIG_STARTUP_PIN		0
#endif
#ifndef CONFIG_CHANNEL_HEAR_ALL	// a DMR channel that hears everything on its frequency
#define CONFIG_CHANNEL_HEAR_ALL		0
#endif
#ifndef CONFIG_CODEPLUG_LOCK	// a password for reading or writing the codeplug from a computer
#define CONFIG_CODEPLUG_LOCK		0
#endif
#ifndef CONFIG_CPS_OPENFW
#define CONFIG_CPS_OPENFW		CONFIG_HOSTLINK
#endif
#ifndef CONFIG_CPSTORE
#define CONFIG_CPSTORE			0	// sm00Z: the codeplug store (docs/spec/codeplug-store.md)
#endif
#ifndef CONFIG_CALL_RECORD
#define CONFIG_CALL_RECORD	0	// sm00Z: calls recorded on the data flash (docs/spec/call-recording.md)
#endif
#ifndef CONFIG_P25_SITES
#define CONFIG_P25_SITES		0	// sm00Z: site memory (docs/spec/p25-sites.md); needs P25_TRUNK
#endif
#ifndef CONFIG_P25_ZONE_FOLLOW
#define CONFIG_P25_ZONE_FOLLOW		0	// sm00Z: zone following (docs/spec/p25-zone-follow.md); needs P25_TRUNK
#endif
#ifndef CONFIG_CPS_FAST
#define CONFIG_CPS_FAST			(CONFIG_CPS_OPENFW && (CONFIG_DEBUGLINK || CONFIG_STUB_ENTRY))
#endif
#ifndef CONFIG_VFO
#define CONFIG_VFO			1
#endif
#ifndef CONFIG_VFO_FM
#define CONFIG_VFO_FM			(CONFIG_VFO && CONFIG_FM)
#endif
#ifndef CONFIG_VFO_DMR
#define CONFIG_VFO_DMR			(CONFIG_VFO && CONFIG_DMR)
#endif
#ifndef CONFIG_DIAG
#define CONFIG_DIAG			1
#endif
#ifndef CONFIG_BACKLIGHT_TEST
#define CONFIG_BACKLIGHT_TEST		0
#endif
#ifndef CONFIG_KNOB_TEST
#define CONFIG_KNOB_TEST		0	// sm00Z bench build: ADC readings first on the diagnostics page
#endif
#ifndef CONFIG_FONT_XL
#define CONFIG_FONT_XL			1
#endif
#ifndef CONFIG_FONT_AA
#define CONFIG_FONT_AA			1
#endif
#ifndef CONFIG_FONT_BIG
#define CONFIG_FONT_BIG			CONFIG_FONT_AA
#endif
// Languages the radio can show besides English (core/ui/lang/<code>.po, docs/dev/translating.md): one switch each.
// CONFIG_LANG_ANY: at least one is built (the translation lookup, the Latin-1 glyphs); add each new switch to it
#ifndef CONFIG_LANG_ES
#define CONFIG_LANG_ES			1
#endif
#ifndef CONFIG_LANG_IT
#define CONFIG_LANG_IT			0
#endif
#ifndef CONFIG_LANG_FR
#define CONFIG_LANG_FR			0
#endif
// Chinese brings its own 16x16 glyphs (core/ui/cjk_font_data.c) and UTF-8 text the text layer decodes (core/ui/gfx.c)
#ifndef CONFIG_LANG_ZH
#define CONFIG_LANG_ZH			0
#endif
#define CONFIG_LANG_ANY			(CONFIG_LANG_ES || CONFIG_LANG_IT || CONFIG_LANG_FR || CONFIG_LANG_ZH)
// The language the radio starts in until the user picks one (CONFIG_LANG_DEFAULT_<CODE>, needs its CONFIG_LANG_<CODE>):
// all 0 = English
#ifndef CONFIG_LANG_DEFAULT_ES
#define CONFIG_LANG_DEFAULT_ES		0
#endif
#ifndef CONFIG_LANG_DEFAULT_IT
#define CONFIG_LANG_DEFAULT_IT		0
#endif
#ifndef CONFIG_LANG_DEFAULT_FR
#define CONFIG_LANG_DEFAULT_FR		0
#endif
#ifndef CONFIG_LANG_DEFAULT_ZH
#define CONFIG_LANG_DEFAULT_ZH		0
#endif
#ifndef CONFIG_UI_COLOR
#define CONFIG_UI_COLOR			1
#endif
#ifndef CONFIG_UI_SETTINGS
#define CONFIG_UI_SETTINGS		1
#endif
#ifndef CONFIG_SCAN
#define CONFIG_SCAN			1
#endif
#ifndef CONFIG_DUAL_WATCH
#define CONFIG_DUAL_WATCH		CONFIG_SCAN
#endif
#ifndef CONFIG_KEY_ASSIGN
#define CONFIG_KEY_ASSIGN		1
#endif
#ifndef CONFIG_CHANNEL_LIST
#define CONFIG_CHANNEL_LIST		1
#endif
#ifndef CONFIG_CHANNEL_EDIT
#define CONFIG_CHANNEL_EDIT		CONFIG_CHANNEL_LIST
#endif
#ifndef CONFIG_VOLUME_BAR
#define CONFIG_VOLUME_BAR		1
#endif
// W2WFP (docs/spec/w2wfp.md 34): the firmware's name on the radio (About, the start screen), and where to support the
// project (About; empty: no line). The license notice keeps RadioFoundry's copyright, as MIT asks
#if defined(RFOUNDRY_BRAND_SM00Z) && RFOUNDRY_BRAND_SM00Z	// scanner fork (config/variants/scanner.mk): its own name
#define W2_PRODUCT		"sm00Z Firmware"
#define W2_PRODUCT_SHORT	"sm00Z"
#endif
#ifndef W2_PRODUCT
#define W2_PRODUCT		"N2UGS Firmware"
#endif
#ifndef W2_PRODUCT_SHORT
#define W2_PRODUCT_SHORT	"N2UGS"
#endif
#ifndef W2_SUPPORT_URL
#define W2_SUPPORT_URL		""
#endif
// W2WFP display styles Tactical and Modern (docs/spec/w2wfp.md 30): off unless a board's config.mk turns it on
#ifndef CONFIG_W2_STYLES
#define CONFIG_W2_STYLES		0
#endif
// N2UGS: the APRS Map (core/ui/ui_aprs_map.c): off unless the build turns it on (config/features.mk)
#ifndef CONFIG_APRS_MAP
#define CONFIG_APRS_MAP		0
#endif
// W2WFP audio: EQ styles and the receive sensitivity gate (docs/spec/w2wfp.md 36): off unless a board turns it on
#ifndef CONFIG_W2_AUDIO
#define CONFIG_W2_AUDIO		0
#endif
// The caller's position in a P25 call's link control (docs/spec/p25.md 4.1). Receive only
#ifndef CONFIG_P25_GPS
#define CONFIG_P25_GPS			0
#endif
// The caller's name in a P25 call's low speed data (docs/spec/p25.md 4.2). Receive only
#ifndef CONFIG_P25_ALIAS
#define CONFIG_P25_ALIAS		0
#endif
#ifndef CONFIG_DMR_CAPPLUS
#define CONFIG_DMR_CAPPLUS		0
#endif
#ifndef CONFIG_CALLER_FULL
#define CONFIG_CALLER_FULL	0	// sm00Z: the whole text of a caller in the DMR ID database (callsign, name, town) on the screens, in place of its first 16 characters (docs/spec/open-firmware-cps.md 7.5)
#endif
#ifndef CONFIG_GPS_MGRS
#define CONFIG_GPS_MGRS	0	// sm00Z: mGRS beside UTM as a Position format on the GPS Status page (docs/spec/ui.md)
#endif
#ifndef CONFIG_THEME_RED
#define CONFIG_THEME_RED	0	// sm00Z: red on black, a fourth color theme for eyes used to the dark: every screen in shades of red (docs/spec/ui.md)
#endif
#ifndef CONFIG_APRS_OWN
#define CONFIG_APRS_OWN	0	// sm00Z: an APRS frequency typed on the radio or in the CPS beside the regions', and the speaker silent on it while it is decoded (docs/spec/aprs.md)
#endif
#ifndef CONFIG_TRACE_LOG
#define CONFIG_TRACE_LOG	0	// sm00Z: the debugging log on the data flash (docs/spec/debug-log.md)
#endif
#ifndef CONFIG_SPECTRUM
#define CONFIG_SPECTRUM	0	// sm00Z: tools > Spectrum: the signals around a frequency as a moving picture, swept one frequency at a time (docs/spec/spectrum.md)
#endif
#ifndef CONFIG_DTMF_VOICE
#define CONFIG_DTMF_VOICE	0	// sm00Z: pages sent as touch tones in DMR, NXDN and P25 Phase 2 voice (docs/spec/paging.md)
#endif
#ifndef CONFIG_RDS_EXTRA
#define CONFIG_RDS_EXTRA	0	// sm00Z: an FM station's other frequencies and announcements (docs/spec/airband-and-broadcast.md 4.7)
#endif
#ifndef CONFIG_TONE_LEARN
#define CONFIG_TONE_LEARN	0	// sm00Z: pager tones learned from what a channel carries (docs/spec/paging.md 4)
#endif
#ifndef CONFIG_DTMF_PAGES
#define CONFIG_DTMF_PAGES	0	// sm00Z: pages sent as touch tones (docs/spec/paging.md)
#endif
#ifndef CONFIG_AIS
#define CONFIG_AIS		0	// sm00Z: the boats on the marine data channels, in Tools (docs/spec/ais.md)
#endif
#ifndef CONFIG_ACARS
#define CONFIG_ACARS		0	// sm00Z: aircraft's messages, in Tools (docs/spec/acars.md)
#endif
#ifndef CONFIG_SSTV
#define CONFIG_SSTV		0	// sm00Z: SSTV pictures received, in Tools (docs/spec/sstv.md)
#endif
#ifndef CONFIG_SATELLITES
#define CONFIG_SATELLITES	0	// sm00Z: satellite passes, in Tools (docs/spec/satellites.md)
#endif
#ifndef CONFIG_FM_RECORD
#define CONFIG_FM_RECORD	0	// sm00Z: FM and AM channels recorded, through P25's voice encoder (docs/spec/call-recording.md)
#endif
#define CONFIG_HEARD_LISTS	(CONFIG_AIS || CONFIG_ACARS)	// tools that leave the channel to listen, and keep a list
#ifndef CONFIG_PAGERS
#define CONFIG_PAGERS		0	// sm00Z: pager messages (POCSAG), in Tools (docs/spec/pagers.md)
#endif
#ifndef CONFIG_TEN_CODES
#define CONFIG_TEN_CODES		0	// sm00Z: what the 10-codes mean, in Tools (docs/spec/ten-codes.md)
#endif
#ifndef CONFIG_WEATHER
#define CONFIG_WEATHER			0	// sm00Z: weather radio's alerts (docs/spec/weather-alerts.md)
#endif
#ifndef CONFIG_ALERTS
#define CONFIG_ALERTS			0	// sm00Z: the alerts kept in a list, their sounds chosen (docs/spec/alerts.md)
#endif
#ifndef CONFIG_FIRE_VOICE
#define CONFIG_FIRE_VOICE		0
#endif
#ifndef CONFIG_UNITS
#define CONFIG_UNITS			0
#endif
#ifndef CONFIG_ZONE_EDIT
#define CONFIG_ZONE_EDIT		CONFIG_CHANNEL_EDIT
#endif
#ifndef CONFIG_CONTACT_EDIT
#define CONFIG_CONTACT_EDIT		(CONFIG_CHANNEL_EDIT && CONFIG_DMR)
#endif
// Zone writes that move zone indexes (core/codeplug/zone_edit.h): the zone editor's, and zone sharing's import of a
// new zone. Whoever keeps a zone index (the radio core, dual watch, the open zone screens) follows them
#define CONFIG_ZONE_WRITE		(CONFIG_ZONE_EDIT || CONFIG_ZONE_SHARE)
#ifndef CONFIG_BEEP
#define CONFIG_BEEP			1
#endif
#ifndef CONFIG_DIGITAL_RX_TRIM
#define CONFIG_DIGITAL_RX_TRIM		0
#endif
#ifndef CONFIG_DIGITAL_RX_AUTO		// sm00Z: the digital RX level's Auto up and Auto level
#define CONFIG_DIGITAL_RX_AUTO		0
#endif
#if CONFIG_DIGITAL_RX_AUTO && !CONFIG_DIGITAL_RX_TRIM
#error CONFIG_DIGITAL_RX_AUTO needs CONFIG_DIGITAL_RX_TRIM
#endif
#ifndef CONFIG_LATCH_KEYS		// the key functions Scan skip and Monitor toggle
#define CONFIG_LATCH_KEYS		0
#endif
#ifndef CONFIG_WEAK_UHF			// sm00Z, each a setting: more gain for weak 600-900 MHz signals (the board's weak_rx)
#define CONFIG_WEAK_UHF			0
#endif
#ifndef CONFIG_NXDN_RX_FILTER		// NXDN through the standard's receive filter (sets AIR_SOFTMODEM_NXDN_RX)
#define CONFIG_NXDN_RX_FILTER		0
#endif
#ifndef CONFIG_SCAN_P25T		// P25 trunked channels take part in a zone scan
#define CONFIG_SCAN_P25T		0
#endif
#ifndef CONFIG_MONITOR_DMR		// Monitor Scan stops on a DMR control channel
#define CONFIG_MONITOR_DMR		0
#endif
#ifndef CONFIG_SCAN_THOROUGH		// a slower, surer VFO scan
#define CONFIG_SCAN_THOROUGH		0
#endif
#ifndef CONFIG_SCAN_ZONES		// a scan of several zones, named sets of them
#define CONFIG_SCAN_ZONES		0
#endif
#ifndef CONFIG_SIG_TONES
#define CONFIG_SIG_TONES		CONFIG_BEEP
#endif
#ifndef CONFIG_KEY_SOUND		// sm00Z: a key press's own sound, pitch and volume
#define CONFIG_KEY_SOUND		0
#endif
#if CONFIG_KEY_SOUND && !CONFIG_BEEP
#error "CONFIG_KEY_SOUND needs CONFIG_BEEP"
#endif
#if CONFIG_SIG_TONES && !CONFIG_BEEP
#error "CONFIG_SIG_TONES needs CONFIG_BEEP"
#endif
#ifndef CONFIG_FM_TX_TONES
#define CONFIG_FM_TX_TONES		CONFIG_FM
#endif
#ifndef CONFIG_DTMF
#define CONFIG_DTMF			CONFIG_FM
#endif
#ifndef CONFIG_VOX
#define CONFIG_VOX			CONFIG_FM
#endif
#ifndef CONFIG_REF_TRIM
#define CONFIG_REF_TRIM			1
#endif
#ifndef CONFIG_BATTERY_SAVE
#define CONFIG_BATTERY_SAVE		CONFIG_FM
#endif
#ifndef CONFIG_VIBRATE
#define CONFIG_VIBRATE			1
#endif
#ifndef CONFIG_GPS
#define CONFIG_GPS			1
#endif
#ifndef CONFIG_AUDIO_PROBE
#define CONFIG_AUDIO_PROBE		(CONFIG_DEBUGLINK && CONFIG_DMR)
#endif
#ifndef CONFIG_STUB_ENTRY
#define CONFIG_STUB_ENTRY		CONFIG_HOSTLINK
#endif
#ifndef CONFIG_CRASH_LOG
#define CONFIG_CRASH_LOG		1
#endif
#ifndef CONFIG_CRASH_SCREEN
#define CONFIG_CRASH_SCREEN		CONFIG_CRASH_LOG
#endif
#ifndef CONFIG_CRASH_REPORT
#define CONFIG_CRASH_REPORT		(CONFIG_CRASH_SCREEN && CONFIG_DMR)
#endif
#ifndef CONFIG_WATCHDOG
#define CONFIG_WATCHDOG			1
#endif
#ifndef CONFIG_FAULT_TRACE
#define CONFIG_FAULT_TRACE		1
#endif
#ifndef CONFIG_NAND_STORAGE
#define CONFIG_NAND_STORAGE		0
#endif
#ifndef CONFIG_AM_RX
#define CONFIG_AM_RX			CONFIG_FM
#endif
#ifndef CONFIG_BCAST_FM
#define CONFIG_BCAST_FM			1
#endif
#ifndef CONFIG_RX_EXT
#define CONFIG_RX_EXT			1
#endif
#ifndef CONFIG_RX_EXT_ON
#define CONFIG_RX_EXT_ON		CONFIG_RX_EXT
#endif
#ifndef CONFIG_APRS
#define CONFIG_APRS			CONFIG_FM
#endif
// APRS's two ways out (docs/spec/aprs.md 1): AX.25 / AFSK on FM with everything packet (KISS, messages, receive), and
// position reports over DMR. CONFIG_APRS alone is the engine: the beacon triggers, the settings, the page
#ifndef CONFIG_APRS_AFSK
#define CONFIG_APRS_AFSK		(CONFIG_APRS && CONFIG_FM)
#endif
#ifndef CONFIG_APRS_DMR
#define CONFIG_APRS_DMR			(CONFIG_APRS && CONFIG_DMR)
#endif
#ifndef CONFIG_APRS_RX
#define CONFIG_APRS_RX			CONFIG_APRS_AFSK
#endif
#ifndef CONFIG_APRS_IGATE
#define CONFIG_APRS_IGATE		(CONFIG_APRS_RX && CONFIG_HOSTLINK)
#endif
// P25 Phase 1 conventional (core/p25): the one switch. Derived from it (config/features.mk, never set by hand): AIR the
// air interface (core/air, docs/spec/air-interface.md: the framer for digital modes the core frames itself and the
// board's provider behind board.air), IMBE the full-rate voice decoder, MBE the MBE core it sits on (core/mbe).
// AIR_RAW: bench access to raw symbols over the debug link
#ifndef CONFIG_P25
#define CONFIG_P25			0
#endif
#if CONFIG_P25_GPS && !(CONFIG_P25 && CONFIG_DMR_GPS)
#error "CONFIG_P25_GPS needs CONFIG_P25 and CONFIG_DMR_GPS"
#endif
#if CONFIG_DMR_CAPPLUS && !CONFIG_DMR_TRUNK
#error "CONFIG_DMR_CAPPLUS needs CONFIG_DMR_TRUNK"
#endif
#if CONFIG_WEATHER && !(CONFIG_ALERTS && CONFIG_MDC1200 && CONFIG_APRS_RX)
#error "CONFIG_WEATHER needs CONFIG_ALERTS, CONFIG_MDC1200 and CONFIG_APRS_RX"
#endif
#if CONFIG_CALL_RECORD && !(CONFIG_DMR || CONFIG_P25)
#error "CONFIG_CALL_RECORD needs CONFIG_DMR or CONFIG_P25 (the calls it records)"
#endif
#if CONFIG_ALERTS && !(CONFIG_CALL_RECORD && CONFIG_SIG_TONES)
#error "CONFIG_ALERTS needs CONFIG_CALL_RECORD and CONFIG_SIG_TONES"
#endif
#if CONFIG_RDS_EXTRA && !CONFIG_BCAST_FM
#error "CONFIG_RDS_EXTRA needs CONFIG_BCAST_FM"
#endif
#if CONFIG_TONE_LEARN && !CONFIG_FIRE_TONES
#error "CONFIG_TONE_LEARN needs CONFIG_FIRE_TONES"
#endif
#if CONFIG_DTMF_PAGES && !CONFIG_FIRE_TONES
#error "CONFIG_DTMF_PAGES needs CONFIG_FIRE_TONES"
#endif
#if CONFIG_FIRE_VOICE && !(CONFIG_FIRE_TONES && CONFIG_P25 && CONFIG_W2_AUDIO)
#error "CONFIG_FIRE_VOICE needs CONFIG_FIRE_TONES, CONFIG_P25 and CONFIG_W2_AUDIO"
#endif
#if CONFIG_P25_SITES && !CONFIG_P25_TRUNK
#error "CONFIG_P25_SITES needs CONFIG_P25_TRUNK"
#endif
#if CONFIG_P25_ZONE_FOLLOW && !CONFIG_P25_TRUNK
#error "CONFIG_P25_ZONE_FOLLOW needs CONFIG_P25_TRUNK"
#endif
#if CONFIG_P25_PHASE2 && !CONFIG_CALL_RECORD
#error "CONFIG_P25_PHASE2 needs CONFIG_CALL_RECORD (P25's own memory)"
#endif
#if CONFIG_VFO_AUTO && !(CONFIG_VFO && (CONFIG_VFO_DMR || CONFIG_P25 || CONFIG_NXDN || CONFIG_M17 || CONFIG_DSTAR || CONFIG_YSF))
#error "CONFIG_VFO_AUTO needs CONFIG_VFO and a digital mode to find"
#endif
#if CONFIG_AIS && !(CONFIG_MDC1200 && CONFIG_APRS_RX)
#error "CONFIG_AIS needs CONFIG_MDC1200 and CONFIG_APRS_RX"
#endif
#if CONFIG_ACARS && !(CONFIG_MDC1200 && CONFIG_APRS_RX && CONFIG_AM_RX)
#error "CONFIG_ACARS needs CONFIG_MDC1200, CONFIG_APRS_RX and CONFIG_AM_RX"
#endif
#if CONFIG_FM_RECORD && !(CONFIG_MDC1200 && CONFIG_APRS_RX && CONFIG_CALL_RECORD && CONFIG_P25)
#error "CONFIG_FM_RECORD needs CONFIG_MDC1200, CONFIG_APRS_RX, CONFIG_CALL_RECORD and CONFIG_P25"
#endif
#if CONFIG_PAGERS && !(CONFIG_MDC1200 && CONFIG_APRS_RX && CONFIG_VFO)
#error "CONFIG_PAGERS needs CONFIG_MDC1200, CONFIG_APRS_RX and CONFIG_VFO"
#endif
#if CONFIG_APRS_MAP && !CONFIG_APRS_RX
#error "CONFIG_APRS_MAP needs CONFIG_APRS_RX"
#endif
#if CONFIG_P25_ALIAS && !CONFIG_P25
#error "CONFIG_P25_ALIAS needs CONFIG_P25"
#endif
// NXDN conventional voice (core/nxdn, docs/spec/nxdn.md). AIR is on with any air-framed mode
#ifndef CONFIG_NXDN
#define CONFIG_NXDN			0
#endif
#ifndef CONFIG_NXDN_SCRAMBLER
#define CONFIG_NXDN_SCRAMBLER		0
#endif
// M17 stream mode voice and its Codec 2 (core/m17, core/codec2, docs/spec/m17.md); runs on the air interface
#ifndef CONFIG_M17
#define CONFIG_M17			0
#endif
#ifndef CONFIG_DSTAR
#define CONFIG_DSTAR			0
#endif
// System Fusion received (core/ysf, docs/spec/ysf.md), and what its receiver asks of the soft modem: the equalizer and the
// CTCSS and DCS removal
#ifndef CONFIG_YSF
#define CONFIG_YSF			0
#endif
#ifndef CONFIG_AIR_RX_ADAPT
#define CONFIG_AIR_RX_ADAPT		CONFIG_YSF
#endif
#ifndef CONFIG_AIR
#define CONFIG_AIR			(CONFIG_P25 || CONFIG_NXDN)
#endif
// AES-256 voice encryption of the air modes (core/crypto, docs/spec/air-encryption.md)
#ifndef CONFIG_AIR_AES
#define CONFIG_AIR_AES			CONFIG_AIR
#endif
#ifndef CONFIG_P25_DES
#define CONFIG_P25_DES			0
#endif
// P25 trunked: the codec of its systems and channels (docs/spec/p25-codeplug.md 3), the control channel decoded, voice
// channel grants followed and, where the system allows it, registration and transmit on a grant (core/p25/p25_follow.c)
#ifndef CONFIG_P25_TRUNK
#define CONFIG_P25_TRUNK		0
#endif
// sm00Z: any of the receive options set in Settings (radio_rx_options)
#define CONFIG_RX_OPTIONS		(CONFIG_WEAK_UHF || CONFIG_SCAN_P25T || CONFIG_MONITOR_DMR || CONFIG_SCAN_THOROUGH)
#if CONFIG_SCAN_P25T && (!CONFIG_SCAN || !CONFIG_P25_TRUNK)
#error CONFIG_SCAN_P25T needs CONFIG_SCAN and CONFIG_P25_TRUNK
#endif
#if CONFIG_MONITOR_DMR && !(CONFIG_MONITOR_SCAN && CONFIG_DMR)
#error CONFIG_MONITOR_DMR needs CONFIG_MONITOR_SCAN and CONFIG_DMR
#endif
#if CONFIG_CHANNEL_HEAR_ALL && !CONFIG_DMR
#error CONFIG_CHANNEL_HEAR_ALL needs CONFIG_DMR
#endif
#if CONFIG_CODEPLUG_LOCK && !CONFIG_STARTUP_PIN
#error CONFIG_CODEPLUG_LOCK needs CONFIG_STARTUP_PIN
#endif
#if CONFIG_SCAN_ZONES && !CONFIG_SCAN
#error CONFIG_SCAN_ZONES needs CONFIG_SCAN
#endif
#if CONFIG_SCAN_THOROUGH && !CONFIG_SCAN
#error CONFIG_SCAN_THOROUGH needs CONFIG_SCAN
#endif
// P25 Phase 2 (TDMA) receive: one slot of a two-slot voice channel (core/p25/p25p2*.c)
#ifndef CONFIG_P25_PHASE2
#define CONFIG_P25_PHASE2	0
#endif
#ifndef CONFIG_AIR_RAW
#define CONFIG_AIR_RAW			0
#endif
#ifndef CONFIG_IMBE
#define CONFIG_IMBE			CONFIG_P25
#endif
#ifndef CONFIG_MBE
#define CONFIG_MBE			CONFIG_IMBE
#endif
// Derived: zone sharing carries channels of a kind and their systems (docs/spec/zone-share.md 4.2) in a build with a
// mode's codec. Without it a share leaves channels of a kind out and refuses a record that has them
#ifndef CONFIG_ZONE_SHARE_MODES
#define CONFIG_ZONE_SHARE_MODES		(CONFIG_ZONE_SHARE && (CONFIG_P25 || CONFIG_NXDN || CONFIG_DMR_TRUNK))
#endif
// The GPS status screen: the satellites (NMEA GSV / GSA) on a sky plot and signal bars, the fix's quality, the grid
// locator (core/position/nmea_sky.c, core/ui/ui_gps.c). Needs GPS
#ifndef CONFIG_GPS_SKY
#define CONFIG_GPS_SKY			CONFIG_GPS
#endif
#ifndef CONFIG_GPS_UTM
#define CONFIG_GPS_UTM			CONFIG_GPS_SKY
#endif
#ifndef CONFIG_RSSI_GRAPH
#define CONFIG_RSSI_GRAPH		0
#endif
#ifndef CONFIG_NET_KISS
#define CONFIG_NET_KISS			(CONFIG_NET_TCP && CONFIG_APRS_AFSK)
#endif
#ifndef CONFIG_NET_APRSIS
#define CONFIG_NET_APRSIS		(CONFIG_NET_TCP && CONFIG_APRS_AFSK)
#endif
#ifndef CONFIG_MDC1200
#define CONFIG_MDC1200 0
#endif
#ifndef CONFIG_FIRE_TONES
#define CONFIG_FIRE_TONES 0
#endif

// N2UGS: hot code a board runs faster from RAM (a platform whose program flash is slower to execute from names its
// RAM code section in RFOUNDRY_RAMFUNC_SECTION; elsewhere nothing changes)
#ifdef RFOUNDRY_RAMFUNC_SECTION
#define RFOUNDRY_FAST_CODE		__attribute__((section(RFOUNDRY_RAMFUNC_SECTION), noinline))
#else
#define RFOUNDRY_FAST_CODE
#endif

// Large state that only the CPU touches (never a DMA buffer) can go in RAM the board keeps for that, the STM32F4's
// CCM: faster, and off the bus the DMA uses. RFOUNDRY_CPU_RAM is zeroed at start-up like .bss; RFOUNDRY_CPU_RAM_NOINIT isn't
// (for state written before it's read). Without the board's sections both are ordinary RAM
#ifdef RFOUNDRY_CPU_RAM_SECTION
#define RFOUNDRY_CPU_RAM		__attribute__((section(RFOUNDRY_CPU_RAM_SECTION)))
#else
#define RFOUNDRY_CPU_RAM
#endif
#ifdef RFOUNDRY_CPU_RAM_NOINIT_SECTION
#define RFOUNDRY_CPU_RAM_NOINIT	__attribute__((section(RFOUNDRY_CPU_RAM_NOINIT_SECTION)))
#else
#define RFOUNDRY_CPU_RAM_NOINIT
#endif

// Derived: the shared packet data / CSBK code
// Any of the radio's own services on the USB network link (core/net/net.c starts and polls them)
#define CONFIG_NET_LOCAL		(CONFIG_NET_TCP || CONFIG_MDNS || CONFIG_TFTP || CONFIG_NET_USRP)
#ifndef CONFIG_DMR_DATA_CORE
#define CONFIG_DMR_DATA_CORE		(CONFIG_DMR_SMS || CONFIG_DMR_ARS || CONFIG_DMR_LRRP || CONFIG_DMR_SIGNALING || \
					 CONFIG_DMR_EMERGENCY || CONFIG_DMR_IP_GATEWAY || CONFIG_ZONE_SHARE || CONFIG_CRASH_REPORT || \
					 CONFIG_APRS_DMR)
#endif
// The position service (core/position): the board GPS, a host's NMEA, the fixed position. Built for the GPS and for
// everything that reports our position (DMR GPS Info, LRRP, APRS), so each works without the others
#ifndef CONFIG_POSITION
#define CONFIG_POSITION			(CONFIG_GPS || CONFIG_APRS || CONFIG_DMR_LRRP || CONFIG_DMR_GPS)
#endif
// ... and its host source: NMEA from a computer comes in through APRS's host link and debug link command only
#define CONFIG_POSITION_HOST		CONFIG_APRS
// The air queue (core/dmr/dmrAirQueue.c): what the IP gateway and zone sharing send, in order with the guard
#define CONFIG_DMR_AIR_QUEUE		(CONFIG_DMR_IP_GATEWAY || CONFIG_ZONE_SHARE)

// Numeric build values
#ifndef CONFIG_DMR_AIR_QUEUE_BYTES
#define CONFIG_DMR_AIR_QUEUE_BYTES	2048
#endif
#ifndef CONFIG_DMR_DATA_TX_GUARD_MS
#define CONFIG_DMR_DATA_TX_GUARD_MS	250
#endif
#ifndef CONFIG_DISPLAY_INSET_TOP
#define CONFIG_DISPLAY_INSET_TOP	0
#endif
#ifndef CONFIG_DISPLAY_INSET_BOTTOM
#define CONFIG_DISPLAY_INSET_BOTTOM	0
#endif
#ifndef CONFIG_DISPLAY_INSET_LEFT
#define CONFIG_DISPLAY_INSET_LEFT	0
#endif
#ifndef CONFIG_DISPLAY_INSET_RIGHT
#define CONFIG_DISPLAY_INSET_RIGHT	0
#endif

#if CONFIG_TONE_SCAN && !CONFIG_SUBTONE
#error "CONFIG_TONE_SCAN needs CONFIG_SUBTONE"
#endif
#if CONFIG_SUBTONE && !CONFIG_FM
#error "CONFIG_SUBTONE needs CONFIG_FM"
#endif
#if (CONFIG_DMR_PRIVACY || CONFIG_DMR_TALKER_ALIAS || CONFIG_DMR_GPS || CONFIG_DMR_DATA_CORE || CONFIG_DMR_ROAMING || CONFIG_DMR_TRUNK || CONFIG_SFR || \
     CONFIG_HOTSPOT || CONFIG_DMR_UDP_COMPRESS || CONFIG_ZONE_SHARE) && !CONFIG_DMR
#error "a DMR feature is on without CONFIG_DMR"
#endif
#if CONFIG_DMR_TRUNK_TX && !CONFIG_DMR_TRUNK
#error "CONFIG_DMR_TRUNK_TX needs CONFIG_DMR_TRUNK"
#endif
#if CONFIG_DMR_TRUNK_SUPL && !CONFIG_DMR_TRUNK_TX
#error "CONFIG_DMR_TRUNK_SUPL needs CONFIG_DMR_TRUNK_TX"
#endif
#if CONFIG_DMR_TRUNK_GW && !CONFIG_DMR_TRUNK_TX
#error "CONFIG_DMR_TRUNK_GW needs CONFIG_DMR_TRUNK_TX"
#endif
#if CONFIG_DMR_REPLAY && !CONFIG_DMR
#error "CONFIG_DMR_REPLAY needs CONFIG_DMR"
#endif

#if CONFIG_VOICE_CAPTURE && !CONFIG_DMR
#error "CONFIG_VOICE_CAPTURE needs CONFIG_DMR"
#endif
#if CONFIG_HOTSPOT && !CONFIG_HOSTLINK
#error "CONFIG_HOTSPOT needs CONFIG_HOSTLINK"
#endif
#if (CONFIG_SFR_DUALPATH_RX || CONFIG_SFR_CWID) && !CONFIG_SFR
#error "CONFIG_SFR_DUALPATH_RX and CONFIG_SFR_CWID need CONFIG_SFR"
#endif
#if CONFIG_HOTSPOT_SPLIT && !CONFIG_HOTSPOT
#error "CONFIG_HOTSPOT_SPLIT needs CONFIG_HOTSPOT"
#endif
#if CONFIG_DEBUGLINK && !CONFIG_HOSTLINK
#error "CONFIG_DEBUGLINK needs CONFIG_HOSTLINK"
#endif
#if CONFIG_TASK_STACKS && !CONFIG_DEBUGLINK
#error "CONFIG_TASK_STACKS needs CONFIG_DEBUGLINK"
#endif
#if CONFIG_CPS_OPENFW && !CONFIG_HOSTLINK
#error "CONFIG_CPS_OPENFW needs CONFIG_HOSTLINK"
#endif
#if CONFIG_CPS_FAST && !(CONFIG_CPS_OPENFW && (CONFIG_DEBUGLINK || CONFIG_STUB_ENTRY))
#error "CONFIG_CPS_FAST needs CONFIG_CPS_OPENFW, and CONFIG_DEBUGLINK or CONFIG_STUB_ENTRY"
#endif
#if CONFIG_DMR_EMERGENCY && !CONFIG_DMR_DATA_CORE
#error "CONFIG_DMR_EMERGENCY needs CONFIG_DMR_DATA_CORE (the alarm is a CSBK)"
#endif
#if CONFIG_DMR_IP_GATEWAY && !(CONFIG_USB_NETWORK || CONFIG_NET_PPP)
#error "CONFIG_DMR_IP_GATEWAY needs CONFIG_USB_NETWORK or CONFIG_NET_PPP (a link to the host)"
#endif
#if CONFIG_NET_PPP && !(CONFIG_HOSTLINK && CONFIG_DMR_IP_GATEWAY)
#error "CONFIG_NET_PPP needs CONFIG_HOSTLINK and CONFIG_DMR_IP_GATEWAY"
#endif
#if CONFIG_AIR_RAW && !CONFIG_AIR
#error "CONFIG_AIR_RAW needs CONFIG_P25 or CONFIG_NXDN (an air-framed mode)"
#endif
#if CONFIG_P25_DES && (!CONFIG_P25 || !CONFIG_AIR_AES)
#error "CONFIG_P25_DES needs CONFIG_P25 and CONFIG_AIR_AES"
#endif
#if CONFIG_AIR_AES && !CONFIG_AIR
#error "CONFIG_AIR_AES needs CONFIG_P25 or CONFIG_NXDN (an air-framed mode)"
#endif
#if CONFIG_AIR_RAW && !CONFIG_DEBUGLINK
#error "CONFIG_AIR_RAW needs CONFIG_DEBUGLINK"
#endif
#if CONFIG_NET_TCP && !CONFIG_DMR_IP_GATEWAY
#error "CONFIG_NET_TCP needs CONFIG_DMR_IP_GATEWAY"
#endif
#if (CONFIG_NET_HTTP || CONFIG_NET_RIGCTL) && !CONFIG_NET_TCP
#error "CONFIG_NET_HTTP and CONFIG_NET_RIGCTL need CONFIG_NET_TCP"
#endif
#if (CONFIG_NET_KISS || CONFIG_NET_APRSIS) && !(CONFIG_NET_TCP && CONFIG_APRS_AFSK)
#error "CONFIG_NET_KISS and CONFIG_NET_APRSIS need CONFIG_NET_TCP and CONFIG_APRS_AFSK"
#endif
#if (CONFIG_MDNS || CONFIG_TFTP) && !CONFIG_DMR_IP_GATEWAY
#error "CONFIG_MDNS and CONFIG_TFTP need CONFIG_DMR_IP_GATEWAY (the IP stack they run on)"
#endif
#if CONFIG_IDDB_COMPACT && !CONFIG_DMR
#error "CONFIG_IDDB_COMPACT needs CONFIG_DMR"
#endif
#if CONFIG_TFTP_IDDB && !CONFIG_TFTP
#error "CONFIG_TFTP_IDDB needs CONFIG_TFTP"
#endif
#if CONFIG_DMR_TMS && !CONFIG_DMR_SMS
#error "CONFIG_DMR_TMS needs CONFIG_DMR_SMS"
#endif
#if CONFIG_DMR_CONTROL_STATION && !CONFIG_DMR_IP_GATEWAY
#error "CONFIG_DMR_CONTROL_STATION needs CONFIG_DMR_IP_GATEWAY"
#endif
#if CONFIG_SNMP && !CONFIG_DMR_IP_GATEWAY
#error "CONFIG_SNMP needs CONFIG_DMR_IP_GATEWAY"
#endif
#if CONFIG_USB_SERIAL_REQUEST && !CONFIG_USB_NETWORK
#error "CONFIG_USB_SERIAL_REQUEST needs CONFIG_USB_NETWORK"
#endif
#if CONFIG_USB_NETWORK && !CONFIG_USB
#error "CONFIG_USB_NETWORK needs CONFIG_USB"
#endif
#if (CONFIG_VFO_FM && !(CONFIG_VFO && CONFIG_FM)) || (CONFIG_VFO_DMR && !(CONFIG_VFO && CONFIG_DMR))
#error "a VFO kind is on without CONFIG_VFO or its mode"
#endif
#if (CONFIG_FM_TX_TONES || CONFIG_DTMF || CONFIG_VOX || CONFIG_BATTERY_SAVE || CONFIG_AM_RX) && !CONFIG_FM
#error "an FM feature is on without CONFIG_FM"
#endif
#if CONFIG_AUDIO_PROBE && !(CONFIG_DEBUGLINK && CONFIG_DMR)
#error "CONFIG_AUDIO_PROBE needs CONFIG_DEBUGLINK and CONFIG_DMR"
#endif
#if CONFIG_CRASH_SCREEN && !CONFIG_CRASH_LOG
#error "CONFIG_CRASH_SCREEN needs CONFIG_CRASH_LOG"
#endif
#if CONFIG_CRASH_REPORT && !(CONFIG_CRASH_SCREEN && CONFIG_DMR)
#error "CONFIG_CRASH_REPORT needs CONFIG_CRASH_SCREEN and CONFIG_DMR"
#endif
#if CONFIG_STUB_ENTRY && !CONFIG_HOSTLINK
#error "CONFIG_STUB_ENTRY needs CONFIG_HOSTLINK"
#endif
#if (CONFIG_APRS_AFSK && !(CONFIG_APRS && CONFIG_FM)) || (CONFIG_APRS_DMR && !(CONFIG_APRS && CONFIG_DMR))
#error "an APRS backend is on without its parents (APRS_AFSK needs APRS and FM; APRS_DMR needs APRS and DMR)"
#endif
#if CONFIG_APRS && !CONFIG_APRS_AFSK && !CONFIG_APRS_DMR
#error "CONFIG_APRS needs a backend: CONFIG_APRS_AFSK or CONFIG_APRS_DMR"
#endif
#if CONFIG_SSTV && !(CONFIG_MDC1200 && CONFIG_APRS_RX && CONFIG_CPSTORE)
#error "CONFIG_SSTV needs CONFIG_MDC1200, CONFIG_APRS_RX and CONFIG_CPSTORE"
#endif
#if CONFIG_SATELLITES && !CONFIG_GPS_SKY
#error "CONFIG_SATELLITES needs CONFIG_GPS_SKY"
#endif
#if CONFIG_GPS_SKY && !CONFIG_GPS
#error "CONFIG_GPS_SKY needs CONFIG_GPS"
#endif
#if CONFIG_CALLER_FULL && !(CONFIG_DMR)
#error "CONFIG_CALLER_FULL needs CONFIG_DMR"
#endif
#if CONFIG_GPS_MGRS && !(CONFIG_GPS_UTM)
#error "CONFIG_GPS_MGRS needs CONFIG_GPS_UTM"
#endif
#if CONFIG_THEME_RED && !(CONFIG_UI_COLOR)
#error "CONFIG_THEME_RED needs CONFIG_UI_COLOR"
#endif
#if CONFIG_APRS_OWN && !(CONFIG_APRS_RX)
#error "CONFIG_APRS_OWN needs CONFIG_APRS_RX"
#endif
#if CONFIG_SPECTRUM && !(CONFIG_MONITOR_SCAN)
#error "CONFIG_SPECTRUM needs CONFIG_MONITOR_SCAN"
#endif
#if CONFIG_DTMF_VOICE && !(CONFIG_DTMF_PAGES && CONFIG_DMR && CONFIG_W2_AUDIO)
#error "CONFIG_DTMF_VOICE needs CONFIG_DTMF_PAGES, CONFIG_DMR and CONFIG_W2_AUDIO"
#endif
#if CONFIG_GPS_UTM && !CONFIG_GPS_SKY
#error "CONFIG_GPS_UTM needs CONFIG_GPS_SKY"
#endif
#if CONFIG_P25_TRUNK && !CONFIG_P25
#error "CONFIG_P25_TRUNK needs CONFIG_P25"
#endif
#if CONFIG_NXDN && !CONFIG_DMR
#error "CONFIG_NXDN needs CONFIG_DMR (its voice is the DMR vocoder's)"
#endif
#if CONFIG_M17 && !CONFIG_AIR
#error "CONFIG_M17 needs CONFIG_P25 or CONFIG_NXDN (the air interface it runs on)"
#endif
#if CONFIG_YSF && !(CONFIG_P25 && CONFIG_DMR && CONFIG_SUBTONE)
#error "CONFIG_YSF needs CONFIG_P25 and CONFIG_DMR (its two voices are theirs) and CONFIG_SUBTONE (the tone tables)"
#endif
#if CONFIG_AIR_RX_ADAPT && !(CONFIG_AIR && CONFIG_SUBTONE)
#error "CONFIG_AIR_RX_ADAPT needs an air-framed mode and CONFIG_SUBTONE (the tone tables)"
#endif
#if (CONFIG_APRS_RX && !CONFIG_APRS_AFSK) || (CONFIG_APRS_IGATE && !(CONFIG_APRS_RX && CONFIG_HOSTLINK))
#error "an APRS sub-feature is on without its parent (APRS_RX needs APRS_AFSK; APRS_IGATE needs APRS_RX and HOSTLINK)"
#endif
#if !CONFIG_FM && !CONFIG_DMR
#error "at least one of CONFIG_FM and CONFIG_DMR"
#endif

// sm00Z: the screens of alerts (docs/spec/alerts.md 5), with any feature that has some
#define UI_ALERT_SCREENS	(CONFIG_FIRE_TONES || CONFIG_DMR_EMERGENCY || CONFIG_WEATHER || CONFIG_PAGERS || CONFIG_SATELLITES)

#endif
