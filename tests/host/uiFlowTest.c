// SPDX-License-Identifier: MIT
// Copyright (c) 2026 The RadioFoundry Authors
// Copyright (c) 2026 lyra XE1POC (changes)
// The automated UI checks of docs/ux/usability-tests.md 2, in the host simulator:
// - press budgets: each task flow of docs/ux/task-flows.md as a script on the reference key maps, at most its budget
//   (impossible on a key map that should have it = failure);
// - operate only: flows that only operate the radio never write the codeplug (P7);
// - crawler: every screen reachable from Home is left by BACK, long BACK reaches Home, field-use screens are at most
//   3 levels deep, the status strip (or the title row that carries the state pill) is drawn, PTT shows TX (P2, P4);
// - long presses keep their one meaning on every screen: long BACK Home, long QUICK lock, long CONTEXT the talk target picker on DMR (P3);
// - the Transmitting screen names a private call's contact and tells it apart from a group call (P2).
#include <stdio.h>
#include <string.h>
#include "config.h"
#if CONFIG_TONE_LEARN
#include "codeplug/learned_tones.h"
#endif
#include "sim/ui_sim.h"
#include "ui/ui_app.h"
#include "ui/ui_nav.h"
#include "ui/ui_svc.h"
#include "ui/ui_screens.h"
#include "ui/i18n.h"
#include "config.h"

// Settings > Advanced: Backlight tests (CONFIG_BACKLIGHT_TEST) sits under Diagnostics and moves the rows below it
// (Factory reset, Crash log) down one, so the flows that reach them press Down once more. Not ideal: hardcoded row
// positions should go once flows can find a row by its name
#if CONFIG_BACKLIGHT_TEST
#define ADV_BELOW_DIAG		"down "
#define ADV_BELOW_DIAG_N	1
#else
#define ADV_BELOW_DIAG		""
#define ADV_BELOW_DIAG_N	0
#endif

// The last of the tools these flows know: past the ones after it (RSSI graph; N2UGS: APRS Map, the last row)
#if CONFIG_APRS_MAP
#define TOOLS_UP_MAP " up"
#else
#define TOOLS_UP_MAP ""
#endif
#if CONFIG_SCAN_ZONES	// Scan settings begins with Zones to Scan
#define SCAN_FIRST "down "
#else
#define SCAN_FIRST ""
#endif
#if CONFIG_CHANNEL_HEAR_ALL	// a DMR channel's settings have Hear everything after the RX group list
#define PAST_HEAR "down "
#else
#define PAST_HEAR ""
#endif
#if CONFIG_RSSI_GRAPH
#define TOOLS_LAST_EXISTING "ok 6 up up" TOOLS_UP_MAP
#else
#define TOOLS_LAST_EXISTING "ok 6 up" TOOLS_UP_MAP
#endif

static int fails, flows_run;

typedef struct {
	const char *name;
	const char *setup;	// not counted
	const char *script;	// counted
	const char *expect;	// checks after the script (expect: tokens)
	int budget;
	bool writes;		// the flow saves on purpose (else: zero codeplug writes)
} flow_t;

#define CALLER	"call:9991234,91,g wait:11000 "
// 143 characters (UI_MSG_TEXT_MAX), the last word LAST
#define LONG_TEXT	"Your_Special_Configuration_is:_Active_SMS:_LONG_SMS_Delay:_2.5_s_Retries:_3_Language:_English_" \
	"Time_zone:_UTC_Units:_metric_Echo:_off_End_LAST"
// A text the message screen shortens: Full message first, a page that scrolls to its end. For the displays that
// shorten it (240x320 shows all 143 characters, and so no Full message)
#define LONG_MESSAGE_FLOWS \
	{ "7 long message offers Full message", "msg:9991234," LONG_TEXT " wait:9000 ok 2 ok", "", \
	  "screen=message focus=Full_message", 0, false }, \
	{ "7 Full message scrolls to the end", "msg:9991234," LONG_TEXT " wait:9000 ok 2 ok", \
	  "ok down down down down down down down down down down", "screen=message-read shows=LAST", 11, false }, \
	{ "7 Full message goes back to the replies", "msg:9991234," LONG_TEXT " wait:9000 ok 2 ok ok", "back", \
	  "screen=message focus=Full_message", 1, false }, \
	{ "7 PTT in Full message calls the sender", "msg:9991234," LONG_TEXT " wait:9000 ok 2 ok ok", "ptt", \
	  "txid=9991234 txpriv=1", 1, false },
#if UI_ALERT_SCREENS
#define FKEYS_UP	"up "	// Settings > Alerts is between Key lock and the end
#else
#define FKEYS_UP	""
#endif
#define TALK_BACK	"ok 7 3 down down down down down down ok long:back quick 7 ctx 3 5 ok "	// on, and A 3 / B 5
#define BCAST_881	"bcast ok 4 up ok 0 8 8 1 ok"

// Find's rows after a number typed: the talk group, a private call (not on a radio that only listens), Create contact
#if CONFIG_RX_ONLY
#define FIND_TO_NEW	"down"
#else
#define FIND_TO_NEW	"down down"
#endif

#if CONFIG_ALERTS	// sm00Z: Emergency tone is on Settings > Alerts
#define EMERG_ROW ""
#else
#define EMERG_ROW "down "
#endif
#if CONFIG_KEY_SOUND
#define KEY_ROWS	"down down down down "	// Key sound, Key pitch, Key volume and Keys in calls, under Key tones
#else
#define KEY_ROWS	""
#endif
static const flow_t flows[] = {
	{ "menu entry keeps an available first row", "", "ok", "screen=hub focus=Contacts", 1, false },
	{ "menu disabled row still explains why", "ok 7 5", "up ok", "focus=Send_position toast=No_GPS_on_this_radio", 2, false },
	{ "menu return preserves focus", "ok 7 down down ok", "back", "screen=settings focus=Talk_&_listen", 1, false },
	{ "menu entry skips unavailable GPS", "", "ok 7 5", "screen=group focus=Answer_GPS_requests", 3, false },
	{ "1 next channel", "", "up", "pos=4", 1, false },
	{ "1 channel 12 by number", "", "1 2 ok", "pos=12 screen=home", 3, false },
	// A P25 channel (the debug link's mode): named P25 in the strip; FM's tiles say why they are off
	{ "P25 channel shows its mode", "dlmode:p25", "", "mode=p25 screen=home shows=P25 hides=No_tone hides=12.5k hides=25k hides=SQ5", 0, false },
#if CONFIG_NXDN
	// NXDN the same way: the power, the RAN sent and the rate in the chips, the group PTT calls on the talk line
	{ "NXDN channel shows its mode", "dlmode:nxdn", "", "mode=nxdn screen=home shows=NXDN shows=RAN_1_9600 shows=TG_1 hides=No_tone hides=SQ5", 0, false },
	{ "NXDN channel: bandwidth is FM only", "dlmode:nxdn", "quick 3", "mode=nxdn toast=FM_only:_this_is_NXDN", 2, false },
	{ "NXDN Quick: RAN", "dlmode:nxdn", "quick 2 4 2 ok", "screen=quick shows=RAN aircode=42 temporary=1", 5, false },
	{ "NXDN Quick: TG", "dlmode:nxdn", "quick 8 2 0 ok", "screen=quick shows=TG airtalk=20 temporary=1", 5, false },
#endif
	{ "P25 channel: bandwidth is FM only", "dlmode:p25", "quick 3", "mode=p25 toast=FM_only:_this_is_a_P25_channel",
	  2, false },
#if CONFIG_P25
	{ "P25 Quick: hexadecimal NAC", "dlmode:p25", "quick 2 1 9 up 5 ok", "screen=quick shows=NAC aircode=1A5 temporary=1", 7, false },
	{ "P25 Quick: TG", "dlmode:p25", "quick 8 3 1 0 0 ok", "screen=quick shows=TG airtalk=3100 temporary=1", 7, false },
	{ "P25 VFO Quick: TG", "p25 vfokey dlmode:p25", "quick 8 3 1 0 0 ok",
	  "screen=quick shows=TG airtalk=3100 vfo=1 temporary=0", 7, false },
	{ "P25 Quick: repeater NAC refused", "dlmode:p25",
	  "quick 2 7 up up up up up up up up 7 7 up up up up up up up up ok",
	  "screen=quick toast=F7F_is_for_repeaters shows=F7F_", 22, false },
	{ "P25 VFO Quick: RAM, not temporary", "p25 vfokey dlmode:p25", "quick 2 1 2 3 ok",
	  "screen=quick aircode=123 temporary=0 vfo=1", 6, false },
	// P25 on Home: what PTT calls on the talk line, the NAC in the chips, the caller while a call comes in
	{ "P25 home: talk group and NAC", "dlmode:p25", "", "screen=home shows=TG_1 shows=NAC_293", 0, false },
	{ "P25 home: the caller", "dlmode:p25", "p25rx:3101234,7", "screen=home shows=ID_3101234 shows=TG_7", 0, false },
	{ "P25 home: a unit call", "dlmode:p25", "p25rx:3101234,3105555,u", "shows=Private_to_3105555", 0, false },
	{ "P25 home: encrypted", "dlmode:p25", "p25rx:3101234,7,e", "shows=Encrypted:_not_played hides=ID_3101234", 0,
	  false },
	{ "P25 home: lock with decrypted voice", "dlmode:p25", "p25rx:3101234,7,a", "markbefore=AES hides=Encrypted:", 0, false },
	{ "P25 home: another talk group", "dlmode:p25", "p25rx:3101234,7,o", "shows=Other_TG:_not_played", 0, false },
	{ "P25 home: the call ends", "dlmode:p25 p25rx:3101234,7", "p25rxend", "screen=home hides=ID_3101234", 0, false },
	// Dual watch with A on P25: the pane names the mode, no tone or bandwidth for it
	{ "P25 dual watch: A in P25", "dlmode:p25", "quick 7", "dual=1 sel=A shows=P25 shows=NAC_293 hides=No_tone hides=12.5k", 2, false },
#if CONFIG_P25_TRUNK
	// A trunked channel: the talk line says what the follower does, never what PTT calls (it is receive only)
	{ "P25 trunked home: finding the system", "dlmode:p25", "p25t:1", "screen=home shows=Finding_system hides=TG_1",
	  0, false },
	{ "P25 trunked home: control channel", "dlmode:p25", "p25t:2", "screen=home shows=Control_channel hides=RX_only",
	  0, false },
	{ "P25 trunked home: following a call", "dlmode:p25", "p25t:3,201", "screen=home shows=Following_TG_201", 0,
	  false },
#if CONFIG_P25_ZONE_FOLLOW
	// sm00Z: zone following (docs/spec/p25-zone-follow.md); the simulator's site n of RFSS 9 is zone n's
	{ "P25 zone follow: to the site's zone", "dlmode:p25", "p25t:2,0,9,2 wait:7000", "screen=home zone=2", 0, false },
	{ "P25 zone follow: not in the first seconds", "dlmode:p25", "p25t:2,0,9,2 wait:3000", "screen=home zone=0", 0, false },
	{ "P25 zone follow: a site without a zone", "dlmode:p25", "p25t:2,0,1,2 wait:9000", "screen=home zone=0", 0, false },
	{ "P25 zone follow: no change under another screen", "dlmode:p25 p25t:2,0,9,2", "ok 7 wait:9000", "zone=0", 2, false },
	{ "P25 zone follow: a zone by hand, then its row in Zones", "ok 4 down ok", "ok 4", "screen=zones", 2, false },
	{ "P25 zone follow: Resume is the first row", "ok 4 down ok ok 4 up up up", "ok",
	  "screen=home toast=Following_the_zones_again", 1, false },
	{ "P25 zone follow: no such row while following", "ok 4", "up up up", "screen=zones", 3, false },
	{ "P25 zone follow: the key resumes", "ok 4 down ok", "followkey", "screen=home toast=Following_the_zones_again", 1, false },
	// The rows after the systems
	{ "P25 Systems: zone follow", "ok up up ok down down", "", "screen=systems focus=Zone_follow shows=Power-on", 0, false },
	{ "P25 Systems: zone follow changes", "ok up up ok down down", "ok wait:300", "screen=systems shows=Driving", 1, false },
	{ "P25 Systems: remember sites", "ok up up ok down down down", "ok wait:300", "screen=systems focus=Remember_sites shows=Off", 1, false },
	{ "P25 Systems: forget needs a long press", "ok up up ok down down down down", "ok",
	  "screen=systems toast=Hold_OK_to_forget_every_site_heard", 1, false },
	{ "P25 Systems: forget", "ok up up ok down down down down", "long:ok", "screen=systems toast=Sites_forgotten", 1, false },
#endif
	// sm00Z: a channel set to any NAC (F7E) shows the NAC heard, here the control channel's
	{ "P25 trunked home: F7E shows the NAC heard", "dlmode:p25 p25ch:F7E,1", "p25t:2,0,1,7,0,0,293",
	  "screen=home shows=NAC_293 hides=NAC_F7E", 0, false },
#if CONFIG_RX_ONLY
	// sm00Z: the standard Home's chip row: the frequency in use in place of the power word (nothing is sent)
	{ "P25 trunked home: control channel frequency", "dlmode:p25", "p25t:2", "screen=home shows=CC_155.4750", 0, false },
	{ "P25 trunked home: voice channel frequency", "dlmode:p25", "p25t:3,201", "screen=home shows=VC_154.7850", 0,
	  false },
#endif
#endif
#if CONFIG_CHANNEL_EDIT
	// A channel saved from P25 (New from current): P25 and its NAC, no FM or DMR-only rows, talkaround automatic
	{ "P25 new from current: its rows", "dlmode:p25", "ok 5 up up up ok down down down",
	  "screen=channel shows=P25 focus=NAC shows=293", 9, false },
	{ "P25 new from current: talkaround", "dlmode:p25 ok 5 up up up ok",
	  "to:Talkaround",
	  "focus=Talkaround shows=Auto hides=Bandwidth hides=Color_code hides=Timeslot", 10, false },
	// The NAC typed in hex: digits, and Up steps the last one past 9
	{ "P25 NAC: typed, A by Up", "dlmode:p25 ok 5 up up up ok down down down", "ok 1 9 up 5",
	  "focus=NAC shows=1A5", 5, false },
	{ "P25 NAC: set", "dlmode:p25 ok 5 up up up ok down down down", "ok 1 9 up 5 ok", "focus=NAC shows=1A5", 6,
	  false },
	{ "P25 NAC: saved with the channel", "dlmode:p25 ok 5 up up up ok down down down ok 1 9 up 5 ok", "long:ok",
	  "writes=1 toast=Saved_as_channel_41", 1, true },
	{ "P25 new from current, saved", "dlmode:p25", "ok 5 up up up ok long:ok", "writes=1 toast=Saved_as_channel_41",
	  7, true },
	// Mode steps on through NXDN at both rates to FM, a plain FM channel with no NAC
	{ "P25 channel's mode to NXDN 4800", "p25 nxdn dlmode:p25 ok 5 up up up ok down down", "ok",
	  "focus=Mode shows=NXDN_4800 shows=RAN hides=NAC", 1, false },
	{ "P25 channel's mode to NXDN 9600", "p25 nxdn dlmode:p25 ok 5 up up up ok down down", "ok ok",
	  "focus=Mode shows=NXDN_9600", 2, false },
	{ "P25 channel's mode to FM", "p25 nxdn dlmode:p25 ok 5 up up up ok down down", "ok ok ok", "shows=FM hides=NAC", 3,
	  false },
	// A slip on Mode is taken back by stepping on: NXDN twice, FM, DMR, then P25 again with its NAC
	{ "P25 channel's mode: back to P25", "p25 nxdn dlmode:p25 ok 5 up up up ok down down", "ok ok ok ok ok",
	  "focus=Mode shows=P25 shows=NAC shows=293", 5, false },
	// A stored P25 channel: stepping all the way round (NXDN twice, FM, DMR) is back to it, nothing to save
	{ "P25 edit: pick and save talkgroup", "chkind:3,p25 ok 5 ok to:Talkgroup_/_unit",
	  "expect:focus=Talkgroup_/_unit expect:shows=TG_3100 ok expect:screen=chpick down ok long:ok",
	  "screen=channel shows=TG_91 writes=1", 4, true },
	{ "stored P25 channel: Mode steps back to P25", "p25 nxdn chkind:3,p25 ok 5 ok down down", "ok ok ok ok ok long:ok",
	  "focus=Mode shows=P25 shows=NAC toast=No_changes_to_save", 6, false },
	{ "stored P25 channel made DMR: a change", "chkind:3,p25 ok 5 ok down down ok ok", "back",
	  "screen=discard shows=Discard_the_changes", 1, false },
	// Saving it as FM takes its P25 settings away: asked first, keep editing the default
	{ "stored P25 channel as FM: Save asks", "chkind:3,p25 ok 5 ok down down ok", "long:ok",
	  "screen=discard shows=Save_as_FM? shows=P25_settings_will_be shows=removed shows=Yes,_save focus=No,_keep_editing writes=0", 1, false },
	{ "stored P25 channel as FM: keep editing", "chkind:3,p25 ok 5 ok down down ok long:ok", "ok",
	  "screen=channel focus=Mode shows=FM", 1, false },
	{ "stored P25 channel as FM: Back keeps editing", "chkind:3,p25 ok 5 ok down down ok long:ok", "back",
	  "screen=channel focus=Mode shows=FM", 1, false },
	{ "stored P25 channel as FM: yes saves", "chkind:3,p25 ok 5 ok down down ok long:ok", "down ok",
	  "screen=channel writes=1 toast=Saved_channel_3 shows=FM hides=NAC", 2, true },
	// Save as new channel takes nothing from the stored one: not asked
	{ "stored P25 channel as FM: a new channel isn't asked", "chkind:3,p25 ok 5 ok down down ok", "up up up ok",
	  "screen=channel writes=1 toast=Saved_as_channel_41", 4, true },
#if CONFIG_NXDN
	// The same from NXDN: its RAN and rate, no color code or timeslot; an ID past NXDN's range is refused
	{ "NXDN new from current: RAN", "dlmode:nxdn", "ok 5 up up up ok down down down",
	  "screen=channel shows=NXDN focus=RAN hides=Color_code hides=Timeslot", 9, false },
	{ "NXDN RAN: typed", "dlmode:nxdn ok 5 up up up ok down down down", "ok 1 7 ok", "focus=RAN shows=17", 4, false },
	{ "NXDN rate: 4800", "dlmode:nxdn ok 5 up up up ok down down down down", "ok", "focus=Rate shows=4800_bit/s", 1,
	  false },
	{ "NXDN ID: past 65519 refused", "dlmode:nxdn ok 5 up up up ok to:Own_ID",
	  "ok 7 0 0 0 0 ok", "toast=NXDN_IDs_go_up_to_65519", 7, false },
	// Type-C trunking (nxdn-trunking.md): the row under Rate cycles off, our group, every group
	{ "NXDN trunk: off", "dlmode:nxdn ok 5 up up up ok down down down down down", "",
	  "focus=Trunk shows=Off", 0, false },
	{ "NXDN trunk: group", "dlmode:nxdn ok 5 up up up ok down down down down down", "ok",
	  "focus=Trunk shows=Group", 1, false },
	{ "NXDN trunk: every group", "dlmode:nxdn ok 5 up up up ok down down down down down", "ok ok",
	  "focus=Trunk shows=All_groups", 2, false },
#if CONFIG_NXDN_SCRAMBLER
	{ "NXDN scrambler installed key", "scrambler-key dlmode:nxdn ok 5 up up up ok up up", "ok up ok long:ok",
	  "writes=1 saved_scrambler_id=7 toast=Saved_as_channel_41", 4, true },
#endif
	{ "NXDN RAN: saved with the channel", "dlmode:nxdn ok 5 up up up ok down down down ok 1 7 ok", "long:ok",
	  "writes=1 toast=Saved_as_channel_41", 1, true },
	// From NXDN 9600 the row goes to FM, then round through DMR and P25 to NXDN at 4800 and back to 9600
	{ "NXDN channel's mode to FM", "p25 nxdn dlmode:nxdn ok 5 up up up ok down down", "ok", "shows=FM hides=RAN", 1, false },
	{ "NXDN channel's mode: 4800", "p25 nxdn dlmode:nxdn ok 5 up up up ok down down", "ok ok ok ok",
	  "focus=Mode shows=NXDN_4800 shows=RAN", 4, false },
	{ "NXDN channel's mode: back to NXDN", "p25 nxdn dlmode:nxdn ok 5 up up up ok down down", "ok ok ok ok ok",
	  "focus=Mode shows=NXDN_9600 shows=RAN", 5, false },
	{ "stored NXDN channel as FM: Save asks", "chkind:3,nxdn ok 5 ok down down ok", "long:ok",
	  "screen=discard shows=Save_as_FM? shows=NXDN_settings_will_be shows=removed writes=0", 1, false },
#endif
#endif
#endif
	// The status strip's USB word (#58): IP as a network adapter, with the link arrows once the computer has it up,
	// none on serial
	{ "1 USB network: IP on the strip, no link arrows", "usbnet:on", "", "shows=IP nomarkafter=IP", 0, false },
	{ "1 USB network brought up by the PC: the link arrows", "usbnet:up", "", "shows=IP markafter=IP", 0, false },
	{ "1 USB serial again: no word", "usbnet:on", "usbnet:off", "hides=IP", 0, false },
	{ "1 USB network: the PC brings the link up, the arrows appear", "usbnet:on", "usbnet:up", "markafter=IP", 0, false },
	{ "1 USB network: the link goes down, the arrows go", "usbnet:up", "usbnet:on", "shows=IP nomarkafter=IP", 0, false },
	{ "1 USB network: SCAN wins the strip's word", "usbnet:on", "ok 6 1", "scanning=1 shows=SCAN hides=IP", 3, false },
	{ "Tools omits Hotspot, USB network and Single-freq repeater", "", "ok 6",
	  "screen=tools hides=Hotspot hides=USB_network hides=Single-freq_repeater", 2, false },
#if CONFIG_RSSI_GRAPH
	{ "RSSI graph from Tools", "", "ok 6 up ok rssi:-113 expect:screen=rssi-graph expect:shows=-113 up ok rssi:-72",
	  "screen=rssi-graph shows=-72 shows=10_s shows=Auto", 6, false },
	{ "RSSI graph shows a gap for unavailable measurements", "ok 6 up ok rssi:-113", "rssi:0",
	  "screen=rssi-graph shows=--_dBm", 0, false },
	{ "RSSI graph exits with Back", "ok 6 up ok", "back", "screen=tools", 1, false },
#endif
#if CONFIG_CALL_RECORD
	{ "Tools shortcut 3 opens Recordings", "ok 6", "3", "screen=recordings", 1, false },
#else
	{ "Tools shortcut 3 is reserved", "ok 6", "3", "screen=tools toast=No_item", 1, false },
#endif
#if !CONFIG_ALERTS
	{ "Tools shortcut 4 is reserved", "ok 6", "4", "screen=tools toast=No_item usbnet=0", 1, false },
#endif
#if CONFIG_TEN_CODES
	{ "Tools shortcut 5 is 10-codes", "ok 6", "5", "screen=ten-codes", 1, false },
#else
	{ "Tools shortcut 5 is reserved", "ok 6", "5", "screen=tools toast=No_item", 1, false },
#endif
	{ "2 zone 2 positions away", "", "ok 4 down down ok", "zone=2 screen=home", 5, false },
	{ "3 one-shot TG, 2nd in picker", "", "tt down ptt", "txid=91 txpriv=0", 3, false },
	{ "3 one-shot typed TG 3100", "", "3 1 0 0 ptt", "txid=3100 txpriv=0", 5, false },
	{ "3 permanent TG", "", "tt down long:ok", "talk=91 writes=1", 4, true },
	{ "4 reply in the window", "call:9991234,91,g", "ptt", "txid=91", 1, false },
	{ "4 call back after the window", CALLER, "ctx ptt", "txid=91", 2, false },
	{ "4 3rd station in Recent", "call:9991234,91,g call:9995678,3100,g call:9992222,93,g wait:11000",
	  "ok 3 down down ptt", "txid=91", 5, false },
	{ "5 private call by name", "", "5 6 3 ptt", "txid=9991234 txpriv=1", 4, false },
	{ "5 private call by ID", "", "9 9 9 9 9 9 9 down ptt", "txid=9999999 txpriv=1", 9, false },
	{ "6 canned reply to last caller", CALLER, "ctx 3 ok", "sent=1 text=OK", 4, false },
	{ "6 canned to contact by name", "", "5 6 3 ctx 3 ok", "sent=1 text=OK", 6, false },
	{ "6 custom message opens editor", "", "5 6 3 ctx 3 down down down down ok",
	  "screen=message-text", 10, false },
	{ "6 custom message sends typed text", "", "5 6 3 ctx 3 down down down down ok 4 4 wait:1100 4 4 4 ok",
	  "sent=1 text=HI screen=home", 16, false },
#if CONFIG_LANG_ES
	{ "6 preset sends in selected language", "ok 7 2 up ok down ok long:back", "5 6 3 ctx 3 down ok",
	  "sent=1 text=En_camino", 7, false },
#endif
	{ "7 read message, banner up", "msg:9991234,Meet_at_the_north_lot", "ctx", "screen=message", 1, false },
	{ "7 read message later", "msg:9991234,Meet_at_the_north_lot wait:9000", "ok 2 ok", "screen=message", 3, false },
	{ "7 short message has no Full message", "msg:9991234,Meet_at_the_north_lot wait:9000 ok 2 ok", "",
	  "focus=Reply hides=Full_message", 0, false },
#if CONFIG_ZONE_SHARE
	// An offer's banner has no timer: it waits for #, BACK or the offer's end (zone-share.md 5.2)
	{ "zone offer banner still up a minute later", "zoneoffer:9991234", "wait:60000", "shows=Zone_from", 0, false },
	{ "zone offer banner opens a minute later", "zoneoffer:9991234 wait:60000", "ctx", "shows=Import", 1, false },
	{ "zone offer banner hidden with Back", "zoneoffer:9991234", "back", "banner=none screen=home", 1, false },
	{ "zone offer banner goes with the offer", "zoneoffer:9991234 wait:5000", "zoneexpire", "banner=none", 0, false },
	{ "zone offer banner hidden with Back on a menu", "zoneoffer:9991234 ok", "back", "banner=none screen=hub", 1, false },
	{ "zone offer banner goes when Tools opens the offer", "zoneoffer:9991234", "ok 6 0", "banner=none shows=Import", 3,
	  false },
	// Trunked channels whose system isn't set up here: dimmed in the preview, said after the import (and in the offer's
	// text, where the screen has room for it)
	{ "zone offer preview marks a trunked channel", "zoneoffer:9991234 ctx 2", "up", "shows=ystem", 1, false },
	{ "zone import result names trunked channels", "zoneoffer:9991234 ctx", "1", "shows=trunked", 1, false },
#endif
	{ "8 radio check last caller", CALLER, "ctx 4", "checks=1", 2, false },
	{ "8 radio check by name", "", "5 6 3 ctx 4", "checks=1", 5, false },
	{ "9 power one step", "", "quick 1 back", "power=8 screen=home", 3, false },
	{ "9 squelch 2 steps (FM)", "down", "quick 2 up up back", "sq=7 screen=home", 5, false },
	{ "10 privacy", "", "quick 6 back", "privacy=1 screen=home", 3, false },
	{ "Clear DMR voice is marked on Home", "", "", "markafter=DMR", 0, false },
	{ "Voice lock on Home with a cipher key", "cipher:ready", "", "markafter=DMR", 0, false },
	{ "No voice lock with a missing cipher key", "cipher:missing", "", "nomarkafter=DMR hides=Priv", 0, false },
	{ "Voice lock and ENC during a DMR over", "cipher:ready", "pttdown", "shows=ENC markbefore=TS1", 1, false },
	{ "Basic privacy shows its lock on Home", "", "quick 6 back", "shows=Priv markafter=DMR", 3, false },
	{ "Basic privacy shows the TX lock", "quick 6 back", "pttdown", "shows=ENC markbefore=TS1", 1, false },
	{ "Digi voice sent in the clear has no TX lock", "", "pttdown", "hides=ENC nomarkbefore=TS1", 1, false },
	{ "DMR decrypted RX marks the caller", "", "rx:9991234,201,a", "markbefore=Joe hides=Encrypted:", 0, false },
	{ "Encrypted DMR RX does not inherit the channel clear marker", "", "rx:9991234,201,e", "nomarkbefore=Joe shows=Encrypted:", 0, false },
	{ "DMR encrypted RX without a usable cipher warns", "cipher:ready", "rx:9991234,201,e", "nomarkbefore=Joe shows=Encrypted:", 0, false },
	{ "DMR clear RX ignores the transmit key", "cipher:ready", "rx:9991234,201,g", "nomarkbefore=Joe hides=Encrypted:", 0, false },
	{ "DMR RX with the talker not read yet names the talk group", "", "rx:0,201,g", "shows=TG_201 hides=Encrypted:", 0, false },
#if CONFIG_TONE_SCAN
	{ "11 tone search opens on FM", "down tone-search", TOOLS_LAST_EXISTING " ok", "screen=tonescan shows=Search_CTCSS", 4 + CONFIG_RSSI_GRAPH + CONFIG_APRS_MAP, false },
	{ "11 tone search shows the detected DCS code", "down tone-search " TOOLS_LAST_EXISTING " ok", "down ok",
	  "screen=tonescan shows=D023I", 2, false },
#endif
	{ "11 scan start (Tools > Scan)", "", "ok 6 1", "scanning=1", 3, false },
	{ "11 extended RX appears in Tools", "extended-bands " TOOLS_LAST_EXISTING, "",
	  "screen=tools shows=RX_past_bands shows=On", 3, false },
	{ "11 extended RX turns off in Tools", "extended-bands " TOOLS_LAST_EXISTING, "ok",
	  "screen=tools shows=RX_past_bands shows=Off", 4, false },
	{ "11 extended RX Tools choice survives restart", "extended-bands " TOOLS_LAST_EXISTING " ok reboot " TOOLS_LAST_EXISTING, "",
	  "screen=tools shows=RX_past_bands shows=Off", 6, false },
	{ "11 extended RX turns back on in Tools", "extended-bands " TOOLS_LAST_EXISTING " ok", "ok",
	  "screen=tools toast=Receive_only._Sensitivity_not_rated", 5, false },
	{ "11 extended RX On choice survives restart", "extended-bands " TOOLS_LAST_EXISTING " ok ok reboot " TOOLS_LAST_EXISTING, "",
	  "screen=tools shows=RX_past_bands shows=On", 7, false },
	{ "11 scan settings opens from Tools", "", TOOLS_LAST_EXISTING " ok",
	  "screen=group shows=Scan_settings shows=Empty-channel_dwell shows=25_ms shows=Resume_after_call", 4 + CONFIG_RSSI_GRAPH + CONFIG_APRS_MAP, false },
	{ "11 scan settings survives a restart", TOOLS_LAST_EXISTING " ok " SCAN_FIRST "ok", "reboot " TOOLS_LAST_EXISTING,
	  "screen=tools shows=Scan_settings shows=50_ms", 3 + CONFIG_RSSI_GRAPH + CONFIG_APRS_MAP, false },
	{ "11 scan resume delay is saved", TOOLS_LAST_EXISTING " ok " SCAN_FIRST "down ok",
	  "reboot " TOOLS_LAST_EXISTING " ok", "screen=group shows=Resume_after_call shows=3_s",
	  4 + CONFIG_RSSI_GRAPH + CONFIG_APRS_MAP, false },
#if CONFIG_SCAN_THOROUGH && !CONFIG_SCAN_P25T
	{ "11 sm00Z frequency scan is fast at first, thorough when changed", TOOLS_LAST_EXISTING " ok " SCAN_FIRST "down down", "ok",
	  "screen=group focus=Frequency_scan shows=Thorough", 1, false },
#endif
#if CONFIG_VFO && CONFIG_SCAN
	{ "11 VFO scan low uses the tuned frequency", "ok 4 up ok " TOOLS_LAST_EXISTING " up", "ok",
	  "screen=tools focus=Scan_low shows=146.520", 1, false },
	{ "11 VFO scan high uses the tuned frequency", "ok 4 up ok " TOOLS_LAST_EXISTING, "ok",
	  "screen=tools focus=Scan_high shows=146.520", 1, false },
	{ "11 VFO scan high can be cleared", "ok 4 up ok " TOOLS_LAST_EXISTING " ok", "long:ok",
	  "screen=tools focus=Scan_high shows=Auto hides=146.520", 1, false },
#endif
	{ "11 nuisance skip", "ok 6 1", "ctx 1", "pos=4 scanning=1", 2, false },
	{ "11 scan stop", "ok 6 1", "back", "scanning=0", 1, false },
	// W2WFP (docs/spec/w2wfp.md 18.6): a zone set to a scan list scans it, and the strip names it, P on a priority stop
	{ "W scan of a zone set to a list", "scanlist:County", "ok 6 1", "scanning=1 scanlist=County scanpri=0", 3, false },
	{ "W scan: a priority stop", "scanlist:County,P", "ok 6 1", "scanning=1 scanlist=County scanpri=1", 3, false },
	// Dual watch (docs/ux/dual-watch.md): on in a few presses, PTT on the selected channel, the other one press away
#if CONFIG_DSTAR
	{ "D-STAR receive and activity history in Dual Watch", "dstar chkind:3,dstar quick 7 dlmode:dstar",
	  "fmrx expect:livecaller=D-STAR fmrxend", "dual=1 calls=1 histcaller=D-STAR", 0, false },
#endif
	{ "11 dual watch: start, B the next channel", "", "quick 7", "dual=1 sel=A pos=3 bpos=4 screen=home", 2, false },
	{ "Dual watch: retain A transmit privacy while tuned to B", "quick 7 ctx 3 5 ok tune:a cipher:ready",
	  "tune:b cipher:missing", "dual=1 sel=A dualtxlock=10", 0, false },
	{ "Dual watch: mark the decrypted caller on A", "quick 7 tune:a", "rx:9991234,201,a",
	  "dualrxlock=10 hides=Encrypted:", 0, false },
	{ "Dual watch: warn encrypted receive without a key", "quick 7 tune:a cipher:ready", "rx:9991234,201,e",
	  "dualrxlock=00 dualrxblocked=10 hides=Joe", 0, false },
	{ "11 dual watch: start, then B by number", "", "quick 7 ctx 3 5 ok", "dual=1 sel=A pos=3 bpos=5 screen=home", 6, false },
	{ "11 dual watch: again with the last B", "quick 7 ctx 3 5 ok back back", "quick 7", "dual=1 sel=A", 2, false },
	{ "11 dual watch: B in another zone", "", "quick 7 ctx 1 zone+", "dual=1 sel=B bzone=1 screen=home", 5, false },
	{ "11 dual watch: B on the VFO", "", "quick 7 ctx 1 vfokey", "dual=1 bvfo=1 sel=B", 5, false },
#if CONFIG_NXDN
	{ "11 dual watch: the NXDN VFO keeps its mode label", "nxdn vfokey dlmode:nxdn vfokey quick 7 ctx 1 vfokey",
	  "wait:1000", "dual=1 bvfo=1 sel=B shows=VFO_NXDN hides=VFO_FM", 0, false },
#endif
	{ "11 dual watch: talk on B from #", "quick 7 ctx 3 5 ok", "ctx 1", "dual=1 sel=B uipos=5", 2, false },
	{ "11 dual watch: the A/B key", "quick 7 ctx 3 5 ok", "abkey", "dual=1 sel=B", 1, false },
	{ "11 dual watch: PTT keeps it on", "quick 7 ctx 3 5 ok ctx 1", "pttdown wait:1000 pttup wait:1000", "dual=1 sel=B pos=5", 2, false },
	{ "11 dual watch: Up moves the selected", "quick 7 ctx 3 5 ok", "up", "dual=1 sel=A pos=4", 1, false },
	{ "11 dual watch: stop stays on B", "quick 7 ctx 3 5 ok ctx 1", "back back", "dual=0 pos=5", 2, false },
	// One Back press says how to stop it; it goes on. A second one later is a first press again
	{ "11 dual watch: one Back keeps it", "quick 7 ctx 3 5 ok", "back", "dual=1 toast=Press_Back_again", 1, false },
	{ "11 dual watch: Back, later Back", "quick 7 ctx 3 5 ok", "back wait:2500 back", "dual=1 toast=Press_Back_again", 2,
	  false },
	// Back clears the selected channel's changes first, then asks
	{ "11 dual watch: Back undoes changes first", "quick 7 ctx 3 5 ok quick 2 back", "back", "dual=1 temporary=0 toast=Changes_undone",
	  1, false },
	{ "11 dual watch: quick 7 stops it", "quick 7 ctx 3 5 ok", "quick 7", "dual=0 pos=3", 2, false },
	{ "11 dual watch: a quick setting keeps it on", "down quick 7 ctx 3 5 ok", "quick 8 back", "dual=1 sel=A", 3, false },
	{ "11 dual watch, two receivers: a call on each", "receivers:2 quick 7 ctx 3 5 ok",
	  "rxa:9991234,91,g wait:300 rxb:9997777,3100,g wait:300", "dual=1 sel=A rx=A calls=0", 0, false },
	{ "11 dual watch, two receivers: A's call ends", "receivers:2 quick 7 ctx 3 5 ok",
	  "rxa:9991234,91,g wait:300 rxb:9997777,3100,g wait:300 rxaend wait:300", "dual=1 rx=B calls=1 last=A", 0, false },
	{ "11 dual watch, two receivers: talk on B", "receivers:2 quick 7 ctx 3 5 ok rxb:9997777,3100,g wait:300 rxbend",
	  "ctx 1", "dual=1 sel=B last=B uipos=5", 2, false },
	{ "11 dual watch: long SK2", "quick 7 ctx 3 5 ok back back", "long:user2", "dual=1 sel=A bpos=5", 1, false },
	{ "11 dual watch: Tools > Scan, a zone scan instead", "quick 7 ctx 3 5 ok", "ok 6 1", "dual=0 scanning=1", 3, false },
	{ "11 dual watch: the last B after power off", "quick 7 ctx 3 5 ok back back reboot", "quick 7", "dual=1 sel=A bpos=5",
	  2, false },
	// Settings > Advanced > Hardware (last row): OK steps a choice without storing ("*"), holding OK stores it
	{ "S hardware options open", "hwopt", "ok 7 up ok up ok", "screen=hwopt shows=Not_set", 6, false },
	{ "S hardware option stepped, not stored", "hwopt ok 7 up ok up ok", "ok ok", "shows=V2*", 2, false },
	{ "S hardware option stored on hold", "hwopt ok 7 up ok up ok", "ok long:ok", "toast=Stored:_restart hides=V1*", 2, false },
	{ "S stepping another row drops the first", "hwopt ok 7 up ok up ok ok", "down ok", "shows=Not_set shows=On*", 2, false },
	// An option the radio still needs (board_hwopt_pending): the home screen says what and where, until it is stored
	{ "S unset hardware option on the home screen", "hwopt", "wait:1000", "screen=home shows=Set:_Board_revision", 0, false },
	{ "S stored hardware option leaves the home screen", "hwopt ok 7 up ok up ok ok long:ok", "long:back",
	  "screen=home hides=Set:_Board_revision", 1, false },
	{ "S freq trim opens its page", "trim", "ok 7 up ok up ok", "screen=freq-trim shows=440_MHz shows=144_MHz", 9, false },
	{ "S freq trim: Down steps 0.1 ppm at once", "trim ok 7 up ok up ok", "down down",
	  "set77=-200 shows=-0.2 shows=-88_Hz", 2, false },
	{ "S freq trim: # 4 5 OK types -4.5 ppm", "trim ok 7 up ok up ok", "ctx 4 5 ok",
	  "set77=-4500 shows=-1980_Hz screen=freq-trim", 4, false },
	{ "S freq trim: # flips the sign", "trim ok 7 up ok up ok up up", "ctx", "set77=-200", 1, false },
	{ "S freq trim: BACK takes a digit back", "trim ok 7 up ok up ok 1 2", "back ok", "set77=100", 2, false },
	{ "S freq trim: past 10.0 ppm is refused", "trim ok 7 up ok up ok 1 0", "1", "toast=Up_to_10.0", 1, false },
	{ "S freq trim: OK leaves", "trim ok 7 up ok up ok", "ok", "screen=group shows=Freq_trim", 1, false },
	{ "S no freq trim without the hook", "", "ok 7 up ok", "hides=Freq_trim", 4, false },
#if CONFIG_BACKLIGHT_TEST
	// Settings > Advanced > Backlight tests, under Diagnostics. The sim's display has the raw hooks (4096 counts, three
	// rates, 7324 Hz standard), so the compare value page comes first
	{ "S backlight tests", "", "ok 7 up ok down down down ok", "screen=bltest shows=CV", 8, false },
	{ "S backlight tests: digits set the value", "ok 7 up ok down down down ok", "2 1 3 7", "shows=CV_2137", 4, false },
	{ "S backlight tests: # applies fewer digits", "ok 7 up ok down down down ok", "5 0 ctx", "shows=CV_50", 3, false },
	{ "S backlight tests: Up steps 50", "ok 7 up ok down down down ok 2 1 3 7", "up", "shows=CV_2187", 1, false },
	{ "S backlight tests: OK to brightness", "ok 7 up ok down down down ok", "ok", "shows=Brightness", 1, false },
	{ "S backlight tests: OK to the rate", "ok 7 up ok down down down ok", "ok ok", "shows=PWM_rate", 2, false },
	{ "S backlight tests: BACK leaves", "ok 7 up ok down down down ok", "back", "screen=group", 1, false },
#endif
	// Settings > Display > Language, the last row (i18n.h; set78 = UI_SET_LANGUAGE, 'e' << 8 | 's' = 25971 Spanish,
	// 'e' << 8 | 'n' = 25966 English picked; 0 never picked)
	{ "S language list", "", "ok 7 2 up ok", "screen=language shows=English", 5, false },
#if CONFIG_LANG_ES
	{ "S language: Spanish", "", "ok 7 2 up ok down ok", "set78=25971 screen=group shows=Idioma", 7, false },
	// A long banner title breaks before the station's name, also at a name that holds the word (" de ")
	{ "S language: a banner keeps the name whole", "ok 7 2 up ok down ok back back back", "privcall:9991500,Maria_de_la_Cruz",
	  "shows=Llamada_privada shows=Maria_de_la_Cruz", 0, false },
	{ "S language: back to English", "ok 7 2 up ok down ok", "ok up ok", "set78=25966 shows=Language", 3, false },
#else
	{ "S language not in this build: dimmed", "", "ok 7 2 up ok down ok",
	  "set78=0 toast=Not_in_this_build screen=language", 7, false },
#endif
#if CONFIG_CALLER_FULL
	// A caller's whole text from the DMR ID database (CALLER_FULL): the callsign large, the name and the town under it
	{ "Full caller: a call", "iddb:3101234,QD9XYZ_Robert_Longname_Springfield rx:3101234,91", "",
	  "shows=QD9XYZ shows=Robert shows=Springfield", 0, false },
	{ "Full caller: a short name stays on its line", "iddb:3101234,QD9XYZ_Bob rx:3101234,91", "", "shows=QD9XYZ_Bob", 0, false },
	{ "Full caller: another caller's text isn't shown", "iddb:3101234,QD9XYZ_Robert_Longname_Springfield rx:3101235,91", "",
	  "shows=3101235 hides=Springfield", 0, false },
#endif
#if CONFIG_BCAST_FM
	// The FM radio (airband-and-broadcast.md 4.6): the menu's last entry on a radio with the band
	{ "FM radio from the menu", "bcast", "ok up ok", "screen=fmradio shows=FM_radio shows=88.1 shows=MHz hides=Paused", 3, false },
	{ "FM radio: a station typed", "bcast", "ok up ok 9 8 1 ok", "screen=fmradio shows=98.1", 7, false },
	{ "FM radio: not a broadcast frequency", "bcast", "ok up ok 1 4 6 ok",
	  "screen=fmradio toast=Not_an_FM_broadcast_frequency", 7, false },
	{ "FM radio: up steps to the next station", "bcast", "ok up ok up", "screen=fmradio shows=88.3", 4, false },
	{ "FM radio: down wraps at the end of the band", "bcast", "ok up ok down down down down", "screen=fmradio shows=107.9", 7, false },
	{ "FM radio: presets", "bcast", "ok up ok ok", "screen=fmpresets shows=Save_station", 4, true },
	{ "FM radio: a station saved", "bcast", "ok up ok ok ok", "screen=fmpresets toast=Station_saved shows=88.1_MHz", 5, true },
	{ "FM radio: a long OK saves too, once", "bcast", "ok up ok long:ok long:ok",
	  "screen=fmradio toast=Already_a_preset", 5, true },
	{ "FM radio: a long OK on a preset removes it", "bcast", "ok up ok long:ok ok down long:ok",
	  "screen=fmpresets toast=Preset_removed hides=88.1_MHz", 7, true },
	{ "FM radio: Back ends it", "bcast", "ok up ok back", "screen=hub", 4, false },
	{ "FM radio: the last station and the presets stay", "bcast ok up ok up long:ok back back", "ok up ok",
	  "screen=fmradio shows=88.3 shows=Preset_1", 3, false },
	{ "FM radio: the station's name and text", "bcast ok up ok rds:VALLEY,Evening_news_at_six", "",
	  "screen=fmradio shows=VALLEY", 0, false },
#if CONFIG_RDS_EXTRA
	{ "FM radio: traffic news in place of the text", "bcast ok up ok rds:VALLEY,Evening_news_at_six rdsnow:1", "",
	  "screen=fmradio shows=Traffic_news hides=Evening", 0, false },
	{ "FM radio: an emergency message lights the screen", "bcast ok up ok rds:VALLEY,Evening_news_at_six rdsnow:2", "",
	  "screen=fmradio shows=Emergency_message wake=1", 0, false },
	{ "FM radio: ... after the presets, played", "bcast ok up ok rds:VALLEY rdsaf:983,1015 ok expect:shows=Same_station", "down down ok",
	  "screen=fmradio shows=101.5", 3, false },
	{ "FM radio: ... and saved", "bcast ok up ok rds:VALLEY rdsaf:983,1015 ok", "down long:ok",
	  "screen=fmpresets toast=Station_saved", 2, false },
#endif
	{ "FM radio: ended by something else, a step brings it back", "bcast ok up ok fmrlost wait:1600 expect:shows=Paused", "up",
	  "screen=fmradio shows=88.3 hides=Paused", 1, false },
	{ "FM radio: not in the menu without the band", "", "ok up", "screen=hub hides=FM_radio", 2, false },
	// The low battery warning (batt_pct_alert): at the owner's level (15 here), once more at each lower one
	{ "Battery: no warning above the level", "battery:16 wait:500", "", "banner=none", 0, false },
	{ "Battery: a warning at the level", "battery:15 wait:500", "", "shows=charge_soon", 0, false },
	{ "Battery: silent until the next level", "battery:15 wait:500 back battery:12 wait:400000", "", "banner=none", 0, false },
	{ "Battery: again at the next level", "battery:15 wait:500 back battery:10 wait:500", "", "shows=10%:_charge_soon", 0, false },
	{ "S FM broadcast step on a radio with the receiver", "bcast", "ok 7 3 down down down down", "shows=FM_broadcast_step",
	  7, false },
	{ "Broadcast FM with RX past bands off", "bcast " TOOLS_LAST_EXISTING, "", "shows=RX_past_bands shows=Off", 0, false },
	{ "Broadcast FM tunes with RX past bands off", "bcast ok 4 up ok", "1 0 5 7 ok",
	  "screen=home freq=105700000 mode=fm shows=Broadcast_FM", 5, false },
	{ "Broadcast FM needs a receiver", "ok 4 up ok", "0 8 8 1 ok", "freq=146520000 hides=Broadcast_FM", 5, false },
	{ "Broadcast FM does not enable unrelated bands", "bcast ok 4 up ok", "2 2 2 ok", "freq=146520000", 4, false },
	{ "Broadcast FM tunes with RX past bands on", "bcast " TOOLS_LAST_EXISTING " ok long:back ok 4 up ok", "0 8 8 1 ok",
	  "screen=home freq=88100000 mode=fm shows=Broadcast_FM", 5, false },
	{ "Broadcast FM steps to the next station", BCAST_881, "up", "freq=88300000", 1, false },
	{ "Broadcast FM can use a 100 kHz step", BCAST_881 " ok 7 3 down down down down ok long:back", "up",
	  "freq=88200000", 1, false },
	{ "Broadcast FM denies PTT", BCAST_881, "pttdown", "shows=Broadcast:_receive_only tx=0", 1, false },
	{ "Broadcast FM scan uses the VFO", BCAST_881, "ok 6 1", "scanning=1", 3, false },
#if CONFIG_CHANNEL_EDIT
	{ "Broadcast FM saves a receive-only station", BCAST_881, "ok 5 ok long:ok",
	  "writes=1 saved_rxonly_hz=88100000 toast=Saved_as_channel_41", 4, true },
#endif
#endif
	{ "11 dual watch talk back on", "", "ok 7 3 down down down down down down ok", "shows=Dual_watch_talk_back", 13,
	  false },
	{ "11 dual watch: anonymous DMR sync does not become a call", TALK_BACK, "tune:b rx:0,0,g rxend wait:300",
	  "dual=1 sel=A calls=0 hides=DMR_call", 0, false },
	{ "11 dual watch talk back: a call on B", TALK_BACK, "tune:b call:9991234,91,g wait:4000", "dual=1 sel=B", 0,
	  false },
	{ "11 dual watch talk back: then back on A", TALK_BACK, "tune:b call:9991234,91,g wait:4000 wait:11000",
	  "dual=1 sel=A", 0, false },
	{ "11 dual watch talk back: # 1 goes back at once", TALK_BACK "tune:b call:9991234,91,g wait:4000", "ctx 1",
	  "dual=1 sel=A", 2, false },
	// A reply target lapses with its window: B's pane shows B's own talk group once the receiver has gone back to A
	{ "11 dual watch: no stale reply target on B", "quick 7 ctx 3 5 ok wait:3000",
	  "tune:b call:9991234,91,g tune:a call:9997777,3100,g wait:4000", "dual=1 sel=A hides=World", 0, false },
	// B on the VFO, selected before the receiver has been there (a new selection doesn't retune): digits are a frequency
	{ "11 dual watch: digits on B the VFO, receiver on A", "quick 7 ctx 1 vfokey wait:3000 tune:a", "1 4",
	  "dual=1 sel=B bvfo=1 entry=14", 2, false },
	// Stopped with B selected, the radio stays on B: the next start keeps the pair (A the channel it is on)
	{ "11 dual watch: again after a stop on B", "quick 7 ctx 1 back back", "quick 7", "dual=1 sel=A apos=4 bpos=3", 2,
	  false },
	{ "11 dual watch: again after a stop on B and power off", "quick 7 ctx 1 back back reboot", "quick 7",
	  "dual=1 sel=A apos=4 bpos=3", 2, false },
	{ "11 dual watch: again on the last B's channel", "quick 7 back back up", "quick 7", "dual=1 sel=A apos=4 bpos=3", 2,
	  false },
	{ "11 dual watch key on and off", "quick 7 ctx 3 5 ok back back", "dualkey", "dual=1", 1, false },
	// Changes and requests act on the selected channel wherever the receiver is, and stay with it over hops
	{ "11 dual watch: power goes to the selected", "quick 7 ctx 3 5 ok tune:b", "quick 2 back", "dual=1 sel=A pos=3 temporary=1",
	  3, false },
	{ "11 dual watch: the screens show the selected", "quick 7 ctx 3 5 ok quick 2 back tune:b", "",
	  "dual=1 pos=5 temporary=0 uipos=3 uitemp=1", 0, false },
	{ "11 dual watch: changes kept over hops", "quick 7 ctx 3 5 ok quick 2 back", "tune:b tune:a", "pos=3 temporary=1", 0,
	  false },
	{ "11 dual watch: talk target for the selected", "quick 7 tune:b", "tt", "dual=1 screen=picker", 1, false },
	// the receiver hops to A's channel between the UI's passes, just before a digit: the digit still goes to
	// B's VFO entry, not to Find
	{ "11 dual watch: a digit just after a hop to the channel", "quick 7 ctx 1 vfokey tune:b", "hop:a 1",
	  "dual=1 sel=B bvfo=1 screen=home entry=1", 1, false },
	{ "11 dual watch: digits across hops to the channel", "quick 7 ctx 1 vfokey tune:b", "hop:a 1 hop:b 4 hop:a 6",
	  "dual=1 sel=B bvfo=1 screen=home entry=146", 3, false },
	{ "11 dual watch: VFO entry over a hop", "quick 7 ctx 1 vfokey", "1 4 6 tune:a 5", "dual=1 sel=B bvfo=1 entry=1465",
	  4, false },
	{ "11 dual watch: set B VFO frequency while A is tuned", "quick 7 ctx 1 vfokey tune:a", "1 4 6 5 5 0 0 ok wait:1000",
	  "dual=1 sel=B bvfo=1 bfreq=146550000 screen=home", 8, false },
	{ "11 dual watch: # sets B VFO frequency", "quick 7 ctx 1 vfokey tune:a expect:sel=B expect:screen=home expect:bvfo=1", "1 4 6 5 5 0 0 expect:entry=1465500 ctx wait:1000",
	  "dual=1 sel=B bvfo=1 bfreq=146550000 screen=home entry=none", 8, false },
	{ "11 dual watch: B VFO shows typed frequency", "quick 7 ctx 1 vfokey tune:a", "1 4 6 5",
	  "dual=1 sel=B entry=1465 showsraw=146.5__", 4, false },
	{ "11 dual watch: B VFO shows a deleted digit", "quick 7 ctx 1 vfokey tune:a", "1 4 6 5 back",
	  "dual=1 sel=B entry=146 showsraw=146.___", 5, false },
	{ "11 dual watch: Large text shows typed B VFO frequency", "ok 7 2 down down down down down ok long:back quick 7 ctx 1 vfokey",
	  "1 4 6 5", "dual=1 sel=B entry=1465 showsraw=146.5__", 4, false },
	// Up / Down with nothing to step to says why
	{ "11 dual watch: one channel in the zone", "zonesize:1,1 quick 7 ctx 1 zone+", "up",
	  "dual=1 sel=B toast=Only_one_channel", 1, false },
	{ "11 dual watch: the zone's other channel is A", "zonesize:0,2 quick 7 ctx 1", "up",
	  "dual=1 sel=B apos=1 bpos=2 toast=No_other_channel_here", 1, false },
	// Nothing ends it but the user: a channel change from elsewhere becomes the selected channel or selects the other
	{ "11 dual watch: a channel from elsewhere", "quick 7 ctx 3 5 ok", "dlpos:7 wait:1000", "dual=1 sel=A apos=7 bpos=5",
	  0, false },
	{ "11 dual watch: the other channel from elsewhere", "quick 7 ctx 3 5 ok", "dlpos:5 wait:1000",
	  "dual=1 sel=B apos=3 bpos=5 toast=Talking_on_B", 0, false },
	// The debug link: its stop is the user's (the watch stays off); A or B selected there is followed, and a channel it
	// sets after that goes to that one
	{ "11 dual watch: started by the debug link", "", "dldual:5 wait:1000", "dual=1 sel=A bpos=5 toast=Dual_watch_on", 0,
	  false },
	{ "11 dual watch: started by the debug link, a channel for B", "dldual:5 wait:1000", "dlsel:b wait:200 dlpos:7 wait:1000",
	  "dual=1 sel=B bpos=7", 0, false },
	{ "11 dual watch: started by the debug link, then its stop", "dldual:5 wait:1000", "dlstop wait:1500", "dual=0", 0,
	  false },
	// Started again right after its stop (before START_GRACE_MS): the UI takes it on, so the B change goes on watching
	{ "11 dual watch: the debug link's stop, then its start", "dldual:5 wait:1000 dlstop wait:100",
	  "dldual:5 dlsel:b wait:100 dlpos:7 wait:1000", "dual=1 sel=B bpos=7", 0, false },
	{ "11 dual watch: stopped by the debug link", "quick 7 ctx 3 5 ok", "dlstop wait:1500",
	  "dual=0 pos=3 toast=Dual_watch_off:_on_A", 0, false },
	{ "11 dual watch: stopped by the debug link on B", "quick 7 ctx 3 5 ok ctx 1", "dlstop wait:1500",
	  "dual=0 pos=5 toast=Dual_watch_off:_on_B", 0, false },
	{ "11 dual watch: B selected by the debug link", "quick 7 ctx 3 5 ok", "dlsel:b wait:500",
	  "dual=1 sel=B toast=Talking_on_B", 0, false },
	{ "11 dual watch: B selected and a channel at once", "quick 7 ctx 3 5 ok", "dlsel:b dlpos:7 wait:1000",
	  "dual=1 sel=B apos=3 bpos=7", 0, false },
	{ "11 dual watch: a channel for B from the debug link", "quick 7 ctx 3 5 ok", "dlsel:b wait:200 dlpos:7 wait:1000",
	  "dual=1 sel=B apos=3 bpos=7", 0, false },
	{ "11 dual watch: Zones menu sets the selected", "quick 7 ctx 3 5 ok", "ok 4 down ok wait:1000",
	  "dual=1 sel=A azone=1 apos=1 bzone=0 bpos=5", 4, false },
	{ "11 dual watch: after hotspot mode", "quick 7 ctx 3 5 ok", "hotspot:on wait:1000 hotspot:off wait:1000",
	  "dual=1 sel=A apos=3 bpos=5", 0, false },
	{ "11 dual watch: a codeplug write", "quick 7 ctx 3 5 ok", "cpwrite wait:1000", "dual=1 sel=A apos=4 bpos=6 pos=4", 0,
	  false },
	{ "11 dual watch: B deleted", "quick 7 ctx 3 5 ok", "cpdel:5 wait:1000", "dual=0 pos=3 toast=Dual_watch_off:_on_COUNTY",
	  0, false },
	// It comes back at power on, as it was
	{ "11 dual watch: back after power off", "quick 7 ctx 3 5 ok reboot wait:1000", "", "dual=1 sel=A apos=3 bpos=5", 0,
	  false },
	{ "11 dual watch: back with B selected", "quick 7 ctx 3 5 ok ctx 1 reboot wait:1000", "", "dual=1 sel=B apos=3 bpos=5",
	  0, false },
	{ "11 dual watch: off stays off", "quick 7 ctx 3 5 ok back back reboot wait:1000", "", "dual=0", 0, false },
	// The VFO key and Copy to VFO act on the selected channel
	{ "11 dual watch: VFO key", "quick 7 ctx 3 5 ok", "vfokey", "dual=1 sel=A avfo=1 bpos=5", 1, false },
	{ "11 dual watch: VFO key back", "quick 7 ctx 3 5 ok vfokey", "vfokey", "dual=1 sel=A avfo=0 apos=3 bpos=5", 1, false },
	// Each channel has its own VFO: with B on one, the VFO key takes A to the other (apos / bpos: which VFO, 1 or 2)
	{ "11 dual watch: VFO key, B the VFO", "quick 7 ctx 1 vfokey ctx 1", "vfokey",
	  "dual=1 sel=A avfo=1 apos=2 bvfo=1 bpos=1", 1, false },
	{ "11 dual watch: VFO key, B the VFO, and back", "quick 7 ctx 1 vfokey ctx 1 vfokey", "vfokey",
	  "dual=1 sel=A avfo=0 apos=3 bvfo=1 bpos=1", 1, false },
	{ "11 dual watch: Copy to VFO", "quick 7 ctx 3 5 ok", "quick 4 wait:1000", "dual=1 sel=A avfo=1 bpos=5", 2, false },
	{ "11 dual watch: Copy to VFO, B the VFO", "quick 7 ctx 1 vfokey ctx 1", "quick 4 wait:1000",
	  "dual=1 sel=A avfo=1 apos=2 bvfo=1 bpos=1", 2, false },
	// The A/B key only switches; off, it says how to start
	{ "11 dual watch: A/B with the watch off", "", "abkey", "dual=0 pos=3 toast=Turn_on_dual_watch_first", 1, false },
	// The zone keys move the selected channel to another zone; the watch goes on
	{ "11 dual watch: next zone moves A", "quick 7 ctx 3 5 ok", "zone+", "dual=1 sel=A azone=1 apos=1 bzone=0 bpos=5 toast=A_zone:_Simplex", 1, false },
	{ "11 dual watch: previous zone moves B", "quick 7 ctx 3 5 ok ctx 1", "zone-", "dual=1 sel=B bzone=2 bpos=1 azone=0 apos=3", 1, false },
	{ "11 dual watch: home zone", "quick 7 ctx 3 5 ok zone+ zone+", "homekey", "dual=1 azone=0 apos=1 bzone=0 bpos=5", 1, false },
	// The first channel of the zone is the other pane's: the next one
	{ "11 dual watch: the zone's first channel is A", "down down quick 7 ctx 3 5 ok ctx 1 zone+", "homekey",
	  "dual=1 sel=B azone=0 apos=1 bzone=0 bpos=2", 1, false },
	// picking a zone in the Zones list moves B there too, past A's channel, and leaves A as it is; a move
	// to A's own channel made elsewhere (debug link) still selects A
	{ "11 dual watch: Zones list, the zone's first channel is A", "down down quick 7 ctx 3 5 ok ctx 1 zone+",
	  "ok 4 up ok wait:1000", "dual=1 sel=B azone=0 apos=1 bzone=0 bpos=2", 4, false },
	// A zone whose only channel is A's: B stays where it is
	{ "11 dual watch: Zones list, the zone has only A's channel", "down down quick 7 ctx 3 5 ok ctx 1 zone+ zonesize:0,1",
	  "ok 4 up ok wait:1000", "dual=1 sel=B azone=0 apos=1 bzone=1 toast=No_other_channel_here:_A_has_it", 4, false },
	{ "11 dual watch: Zones list, an empty zone", "zone+ quick 7 ctx 1 zonesize:0,1 cpdel:1", "ok 4 up ok wait:1000",
	  "dual=1 sel=B azone=1 apos=1 bzone=1 bpos=2 toast=Empty_zone", 4, false },
	{ "11 dual watch: Find, a zone whose first channel is A", "down down quick 7 ctx 3 5 ok ctx 1 zone+",
	  "5 6 2 2 5 down ok wait:1000", "dual=1 sel=B azone=0 apos=1 bzone=0 bpos=2", 7, false },
	{ "11 dual watch: A's channel tuned elsewhere selects A", "dlpos:1 wait:1000 quick 7 ctx 1 zone+ zone-",
	  "dlpos:1 wait:1000", "dual=1 sel=A apos=1 bzone=0 bpos=2", 0, false },
	{ "11 dual watch: the zone key on the VFO", "quick 7 ctx 1 vfokey ctx 1 ctx 1", "zone+", "dual=1 sel=B bvfo=0 bzone=0 bpos=1", 1, false },
	{ "11 dual watch: Up/Down on zone moves the selected", "ok 7 8 down down ok long:back quick 7 ctx 3 5 ok", "up",
	  "dual=1 azone=1 bzone=0", 1, false },
#if CONFIG_CHANNEL_LIST
	// task-flows.md 12 says 3: the VFO row is first but Channels opens on the current zone (flow 2), so one Up
	{ "C channels: every channel", "", "ok 5", "screen=channels focus=3_", 2, false },
	{ "C a channel's settings", "", "ok 5 ok", "screen=channel", 3, false },
	// The channel's last rows are Tune to this ch, Share channel to... (with zone sharing) and Save as new channel: Ups from
	// the first row (lists wrap)
#if CONFIG_ZONE_SHARE
#define CE_SHARE_UP	" up"
#define CE_SHARE_PRESS	1
#else
#define CE_SHARE_UP	""
#define CE_SHARE_PRESS	0
#endif
	{ "C go to it from its settings", "ok 5 down down ok", "up up" CE_SHARE_UP " ok", "screen=home pos=5",
	  3 + CE_SHARE_PRESS, false },
#if CONFIG_ZONE_SHARE
	// Share channel to... sends the channel by its number, then the editor stays (zone-share.md 7)
	{ "C share channel to... from its settings", "ok 5 down down ok", "up up ok", "shows=Share_To zs_sends=0", 3,
	  false },
	{ "C the channel goes, back in its settings", "ok 5 down down ok up up ok", "ok",
	  "screen=channel zs_sends=1 zs_one=1 zs_zone=65535 zs_pos=5", 1, false },
#endif
#endif
#if CONFIG_CHANNEL_EDIT
	// task-flows.md 21 and 22 (ui.md 2.1). On channel 3 (DMR) the timeslot is the ninth row, the TX contact the tenth
	{ "21 timeslot of the channel in use, saved", "", "ok 5 ok to:Timeslot ok long:ok", "writes=1 toast=Saved_channel_3",
	  13, true },
	{ "21 TX contact opens the picker", "ok 5 ok to:TX_contact", "ok", "screen=chpick shows=TX_Contact", 1, false },
	{ "21 a change asks before discarding", "ok 5 ok to:Timeslot ok", "back", "screen=discard shows=Unsaved_Changes", 1, false },
	{ "21 keep editing", "ok 5 ok down down down down down down down down ok back", "ok", "screen=channel", 1, false },
	{ "21 discard goes back to Channels", "ok 5 ok to:Timeslot ok back", "down ok", "screen=channels", 2, false },
	{ "21 the name opens text entry", "ok 5 ok", "ok", "screen=text", 1, false },
	// Back deletes in text entry, and leaves once the field is empty (principles 4's one exception)
	{ "21 Back deletes in text entry", "ok 5 ok ok 4 6", "back", "screen=text focus=COUNTY_DMRG", 1, false },
	{ "21 Back on an empty name leaves", "ok 5 ok ok", "back back back back back back back back back back back",
	  "screen=channel", 11, false },
	// Text entry (ui.md 2.1): * deletes, multi-tap letters move on with another key, # cycles ABC -> 123 -> abc
	{ "21 * deletes the name", "ok 5 ok ok", "quick quick quick quick quick quick quick quick quick quick long:7", "focus=7 screen=text", 11, false },
	{ "21 a name by multi-tap", "ok 5 ok ok quick quick quick quick quick quick quick quick quick quick", "9 2 2 2 7 7 7 2", "focus=WCRA", 8, false },
	{ "21 # to digits", "ok 5 ok ok quick quick quick quick quick quick quick quick quick quick", "ctx 3 1 3", "focus=313", 4, false },
	{ "21 # twice to lower case", "ok 5 ok ok quick quick quick quick quick quick quick quick quick quick", "ctx ctx 4 4 4", "focus=i", 5, false },
	{ "21 more presses: digit, then lower case", "ok 5 ok ok quick quick quick quick quick quick quick quick quick quick", "2 2 2 2 2", "focus=a", 5, false },
	{ "21 1 cycles punctuation", "ok 5 ok ok quick quick quick quick quick quick quick quick quick quick", "1 1 1 1", "focus=,", 4, false },
	{ "21 a slow * deletes, no key lock", "ok 5 ok ok 4 6", "long:quick", "focus=COUNTY_DMRG locked=0", 1, false },
	{ "21 a held digit types itself", "ok 5 ok ok quick quick quick quick quick quick quick quick quick quick", "long:7", "focus=7", 1, false },
	{ "22 new from current settings, saved", "", "ok 5 up up up ok long:ok",
	  "writes=1 toast=Saved_as_channel_41", 7, true },
	// The channel editor's rules (ui.md 2.1). Channel 1 is an FM repeater (146.940, TX 600 kHz below), channel 3 DMR
	// simplex; on channel 3 the own ID is row 12 and the TX time-out row 17
#if !CONFIG_RX_ONLY	// sm00Z: a transmit row, hidden in the listen-only build
	{ "E new RX keeps the repeater offset", "ok 5 up up ok down down down", "ok 1 4 7 0 0 ok",
	  "shows=147.000 shows=146.4 shows=600_kHz", 7, false },
#endif
	{ "E new RX in another band: simplex", "ok 5 up up ok down down down", "ok 4 4 6 0 0 0 ok",
	  "shows=446.000 hides=445.4 hides=-600", 8, false },
	{ "E new RX: an offset off the bands makes it simplex", "ok 5 up up ok down down down", "ok 1 3 6 0 0 ok",
	  "shows=136.000 hides=135.4 hides=-600", 7, false },
	{ "E RX in a receive-only band: RX only, saved", "ok 5 up up ok down down down", "ok 1 2 1 5 0 0 ok long:ok",
	  "writes=1", 9, true },
#if !CONFIG_RX_ONLY	// sm00Z: a transmit row, hidden in the listen-only build
	{ "E RX in a receive-only band: RX only and FM before the save", "ok 5 up up ok down down down", "ok 1 2 1 5 0 0 ok down down down",
	  "shows=FM shows=RX_only shows=Yes", 11, false },
#endif
	// DMR goes wherever FM goes but a listen band (ui.md 2.1). Without AM receive the air band is a receive-only band
	// like any other: a DMR channel there stays DMR, RX only. With AM it is a listen band: AM, never DMR
	{ "E a DMR channel's RX in a receive-only band: DMR, RX only, saved", "ok 5 ok down down down",
	  "ok 1 2 1 5 0 0 ok long:ok", "shows=121.500 hides=FM toast=Saved_channel_3 writes=1", 9, true },
	{ "E on a radio with AM: a DMR channel's air band RX makes it AM", "am ok 5 ok down down down", "ok 1 2 1 5 0 0 ok",
	  "shows=121.500 shows=AM hides=Color_code", 8, false },
	{ "E on a radio with AM: an air band RX makes the Mode AM", "am ok 5 up up ok down down down", "ok 1 2 1 5 0 0 ok",
	  "shows=121.500 shows=AM hides=FM", 8, false },
	{ "E on a radio with AM: OK on the Mode row keeps it AM", "am ok 5 up up ok down down down ok 1 2 1 5 0 0 ok up",
	  "ok", "toast=Air_band:_receive_only shows=AM hides=FM hides=Color_code hides=RX_CTCSS", 1, false },
#if CONFIG_DSTAR
	{ "D-STAR stored channel shows fixed width in Quick", "dstar dlmode:dstar",
	  "quick 8 expect:toast=D-STAR_bandwidth_is_fixed wait:4000", "mode=dstar vfo=0 screen=quick shows=6.25k hides=12.5k", 2, false },
	{ "D-STAR VFO shows fixed width in Quick", "dstar vfokey dlmode:dstar",
	  "quick 8 expect:toast=D-STAR_bandwidth_is_fixed wait:4000", "mode=dstar vfo=1 screen=quick shows=6.25k hides=12.5k", 2, false },
	{ "D-STAR is selectable in a stored channel", "dstar ok 5 ok down down", "ok",
	  "focus=Mode shows=D-STAR hides=Color_code hides=RX_CTCSS", 1, false },
	{ "D-STAR can save a stored channel", "dstar ok 5 ok down down ok", "long:ok",
	  "writes=1 toast=Saved_channel_3 shows=D-STAR", 1, true },
	{ "D-STAR channel editor offers hotspot routing", "dstar ok 5 ok down down ok", "down down down",
	  "focus=RPT2 shows=URCALL shows=RPT1 shows=CQCQCQ shows=DIRECT", 3, false },
	{ "D-STAR channel editor refuses only one repeater field", "dstar ok 5 ok down down ok down down",
	  "ok 2 long:1 3 0 2 2 ok long:ok", "writes=0 toast=Check_URCALL,_RPT1_and_RPT2", 9, true },
	{ "D-STAR channel editor saves and reloads hotspot routing", "dstar ok 5 ok down down ok down",
	  "ok 3 3 ok down ok 2 long:1 3 0 2 2 ok down ok 2 long:1 3 0 4 ok long:ok back ok down down down down down",
	  "writes=1 focus=RPT2 shows=A1D", 30, true },
#endif
	// The Mode row steps FM, AM (where the radio receives it), DMR, P25, NXDN 4800, NXDN 9600. A DMR channel (3) goes on
	// to P25 and NXDN; each keeps its own rows; saved, it is the stored channel in that mode
#if CONFIG_P25 && CONFIG_NXDN
	{ "M DMR channel's mode to P25", "p25 nxdn ok 5 ok down down", "ok", "focus=Mode shows=P25 shows=NAC hides=Color_code", 1,
	  false },
	{ "M DMR channel's mode to NXDN 4800", "p25 nxdn ok 5 ok down down", "ok ok",
	  "focus=Mode shows=NXDN_4800 shows=RAN hides=Timeslot", 2, false },
	{ "M DMR channel's mode to NXDN 9600", "p25 nxdn ok 5 ok down down", "ok ok ok", "shows=NXDN_9600", 3, false },
	{ "M DMR channel's mode to FM", "p25 nxdn ok 5 ok down down", "ok ok ok ok", "shows=FM hides=Color_code hides=NAC", 4,
	  false },
	{ "M DMR channel made P25: saved", "p25 nxdn ok 5 ok down down ok", "long:ok", "writes=1 toast=Saved_channel_3 shows=P25", 1,
	  true },
	{ "M DMR channel made NXDN 9600: saved", "p25 nxdn ok 5 ok down down ok ok ok", "long:ok",
	  "writes=1 toast=Saved_channel_3 shows=NXDN_9600", 1, true },
#endif
	// An FM channel (1): DMR next; with AM receive, AM first, a receive-only channel with no TX or tones
	{ "M FM channel's mode to DMR", "ok 5 up up ok down down", "ok", "focus=Mode shows=DMR hides=Bandwidth", 1,
	  false },
	{ "M on a radio with AM: an FM channel's mode to AM", "am ok 5 up up ok down down", "ok",
	  "focus=Mode shows=AM hides=RX_CTCSS hides=Power hides=Color_code", 1, false },
	{ "M on a radio with AM: AM then DMR", "am ok 5 up up ok down down ok", "ok", "focus=Mode shows=DMR hides=AM", 1,
	  false },
	{ "M on a radio with AM: an FM channel made AM, saved", "am ok 5 up up ok down down ok", "long:ok",
	  "writes=1 toast=Saved_channel_1 shows=AM", 1, true },
	// sm00Z: an AM channel as the CPS stores it (the AM tag on a DMR stand-in, air band) saves after an edit; it said
	// "Receive only band: set FM"
	{ "M a stored air band AM channel saves", "am amstored:1 ok 5 up up ok", "ok back 1 ok long:ok",
	  "writes=1 toast=Saved_channel_1", 5, true },
#if CONFIG_P25 && CONFIG_NXDN
	{ "M on a radio with AM: a DMR channel's mode round to AM", "am p25 nxdn ok 5 ok down down", "ok ok ok ok ok",
	  "focus=Mode shows=AM hides=Color_code", 5, false },
#endif
	// With no P25 or NXDN radio the row goes FM, AM, DMR
	{ "M on a radio with AM: a DMR channel goes to FM then AM", "am ok 5 ok down down", "ok ok",
	  "focus=Mode shows=AM hides=Color_code", 2, false },
	{ "E RX refuses a digit no band starts with", "ok 5 up up ok down down down", "ok 2", "toast=Bands:", 2, false },
	{ "E RX needs the MHz digits", "ok 5 up up ok down down down", "ok 1 4 ok", "toast=Type_at_least screen=channel",
	  4, false },
	{ "E own ID refuses a digit past 16777215", "ok 5 ok to:Own_ID",
	  "ok 1 6 7 7 7 2 1 6", "toast=IDs_go_up shows=1677721", 9, false },
	{ "E own ID: Back takes back a digit", "ok 5 ok to:Own_ID",
	  "ok 5 5 5 1 back ok", "shows=555 hides=5551", 7, false },
	{ "E own ID: at most 8 digits", "ok 5 ok to:Own_ID",
	  "ok 0 0 0 0 0 0 0 0 0 0", "shows=00000000 hides=000000000", 11, false },
#if CONFIG_MDC1200
	// An FM channel's signaling ID (radio-features.md 3.8): channel 1, the ID type on row 13. MDC-1200 brings the rows
	// for when it is sent and the ID, typed in hex as a P25 NAC (the knob steps the last digit through 0-F)
#define CE_FM_ID	"ok 5 up up ok down down down down down down down down down down down down"
	{ "E FM ID type: off, no rows for it", CE_FM_ID, "", "shows=ID_type hides=Send_ID hides=Own_ID hides=MDC-1200", 0, false },
	{ "E FM ID type MDC-1200: its rows appear", CE_FM_ID, "ok down down",
	  "shows=MDC-1200 shows=Send_ID shows=Own_ID shows=None", 3, false },
	{ "E FM ID type off again: the rows go", CE_FM_ID, "ok ok", "hides=MDC-1200 hides=Send_ID", 2, false },
	{ "E FM send ID: at start", CE_FM_ID " ok down", "ok", "shows=At_start", 1, false },
	{ "E FM send ID: at end", CE_FM_ID " ok down", "ok ok", "shows=At_end", 2, false },
	{ "E FM send ID: both, then off", CE_FM_ID " ok down", "ok ok ok", "shows=Start_and_end", 3, false },
	{ "E MDC ID typed, the knob steps a letter", CE_FM_ID " ok down down", "ok 1 0 down 2 3 ok", "shows=1F23", 7, false },
	{ "E MDC ID: Back takes back a hex digit", CE_FM_ID " ok down down", "ok 1 0 down back 2 ok", "shows=0012", 7, false },
	{ "E MDC ID: at most 4 digits", CE_FM_ID " ok down down", "ok 1 2 3 4 5", "shows=1234 hides=12345", 6, false },
	{ "E MDC ID, sent at start and end, saved", CE_FM_ID " ok down ok ok ok down", "ok 1 2 3 4 ok long:ok",
	  "toast=Saved_channel shows=1234 shows=Start_and_end writes=1", 7, true },
	{ "E a DMR channel has no FM ID rows", "ok 5 ok", "", "hides=ID_type hides=Send_ID", 0, false },
	{ "E FM decode IDs: off, then on", CE_FM_ID " ok down down down", "ok", "shows=Decode_IDs shows=On", 1, false },
	// The ID heard on an FM channel that decodes MDC-1200, as a P25 channel's last caller
	{ "1 MDC-1200: the last ID heard and how long ago", "mdc:idle", "", "shows=Last_ID_0644 shows=s_ago", 0, false },
	// (under the meter where the activity area has two lines; the smallest displays show the meter alone)
	{ "1 MDC-1200: receiving, the last ID line gives way", "mdc:rx", "", "shows=-82_dBm hides=Last_ID", 0, false },
	{ "1 MDC-1200: nothing heard yet", "mdc:quiet", "", "hides=Last_ID hides=0644", 0, false },
#endif
#if CONFIG_CHANNEL_HEAR_ALL
	{ "E a DMR channel that hears everything, saved", "ok 5 ok to:Hear_everything", "ok long:ok", "toast=Saved_channel shows=Hear_everything writes=1", 2, true },
	{ "E an FM channel has no Hear everything", "ok 5 up up ok", "", "hides=Hear_everything", 0, false },
#endif
#if CONFIG_FM_RECORD
	{ "E an FM channel recorded, saved; it has no space yet", "ok 5 up up ok to:Record_its_calls", "ok expect:toast=Counts_when long:ok",
	  "toast=Saved_channel shows=Record_its_calls writes=1", 2, true },
	{ "E a DMR channel has no Record its calls", "ok 5 ok", "", "hides=Record_its_calls", 0, false },
#endif
#if !CONFIG_RX_ONLY	// sm00Z: a transmit row, hidden in the listen-only build
	{ "E time-out in steps of 15", "ok 5 ok " PAST_HEAR "down down down down down down down down down down down down down down down "
	  "down", "ok 7 ok", "toast=Not_changed", 3, false },
#endif
#if !CONFIG_RX_ONLY	// sm00Z: a transmit row, hidden in the listen-only build
	{ "E time-out spinner", "ok 5 ok " PAST_HEAR "down down down down down down down down down down down down down down down down",
	  "ok up up ok", "shows=30_s", 4, false },
#endif
#if CONFIG_SUBTONE
	// Channel 1's RX tone is row 9 (none), its TX tone row 10 (100.0): the spinner walks the standard tone list
	{ "E RX tone spinner from none", "ok 5 up up ok to:RX_CTCSS/DCS", "ok up ok",
	  "shows=67.0", 3, false },
#if !CONFIG_RX_ONLY	// sm00Z: a transmit row, hidden in the listen-only build
	{ "E TX tone spinner, Up", "ok 5 up up ok down down down down down down down down down", "ok up ok",
	  "shows=103.5 hides=100.0", 3, false },
#endif
#if !CONFIG_RX_ONLY	// sm00Z: a transmit row, hidden in the listen-only build
	{ "E TX tone spinner, Down", "ok 5 up up ok down down down down down down down down down", "ok down ok",
	  "shows=97.4", 3, false },
#endif
	// Digits type the tone: CTCSS with the last digit the tenths, whole Hz under 60; a leading 0 types a DCS code
	{ "E RX tone typed, tenths", "ok 5 up up ok to:RX_CTCSS/DCS", "ok 8 8 5 ok", "shows=88.5 writes=0", 5, false },
	{ "E RX tone typed, whole Hz", "ok 5 up up ok to:RX_CTCSS/DCS", "ok 6 7 ok", "shows=67.0", 4, false },
	{ "E TX tone typed over the stored one", "ok 5 up up ok down down down down down down down down down", "ok 1 3 1 8 ok", "shows=131.8 hides=100.0", 6, false },
#if !CONFIG_RX_ONLY	// sm00Z: a transmit row, hidden in the listen-only build
	{ "E TX tone shows the digits as typed", "ok 5 up up ok down down down down down down down down down", "ok 8 8", "shows=88.0", 3, false },
#endif
	{ "E RX tone typed DCS", "ok 5 up up ok to:RX_CTCSS/DCS", "ok 0 2 3 ok", "shows=D023N", 5, false },
	{ "E DCS refuses digits past 7", "ok 5 up up ok to:RX_CTCSS/DCS", "ok 0 2 8", "toast=DCS_codes_use shows=D2", 4, false },
	{ "E DCS not on the list is refused", "ok 5 up up ok to:RX_CTCSS/DCS", "ok 0 7 7 7 ok", "toast=Not_a_DCS_code", 6, false },
	{ "E CTCSS out of range is refused", "ok 5 up up ok to:RX_CTCSS/DCS", "ok 9 9 9 9 ok", "toast=CTCSS_goes", 6, false },
	{ "E BACK takes a tone digit back", "ok 5 up up ok to:RX_CTCSS/DCS", "ok 8 8 5 back ok", "shows=88.0", 6, false },
	{ "E the knob steps on from a typed tone", "ok 5 up up ok to:RX_CTCSS/DCS", "ok 8 8 5 up ok", "shows=91.5", 6, false },
#endif
#if CONFIG_DSTAR
	{ "E stored D-STAR saves without a TX contact", "dstar chkind:3,dstar ok 5 ok", "ok long:7 ok long:ok",
	  "toast=Saved_channel_3 writes=1 shows=D-STAR", 4, true },
#endif
#if CONFIG_YSF
	{ "E stored System Fusion: its DG-ID typed and saved", "ysf chkind:3,ysf ok 5 ok to:DG-ID expect:shows=All", "ok 4 2 ok long:ok",
	  "toast=Saved_channel_3 writes=1 shows=YSF shows=42 hides=Color_code hides=RX_CTCSS hides=TX_contact", 5, true },
	{ "E System Fusion: a DG-ID ends at 99, and knob down from All is 99", "ysf chkind:3,ysf ok 5 ok to:DG-ID ok 9 9 9 expect:shows=9 back",
	  "ok down ok", "shows=99", 3, false },
#endif
#if CONFIG_M17
	{ "E stored M17 saves without a TX contact", "chkind:3,m17 ok 5 ok", "ok long:7 ok long:ok",
	  "toast=Saved_channel_3 writes=1 shows=M17", 4, true },
#endif
#if !CONFIG_RX_ONLY	// sm00Z: a transmit row, hidden in the listen-only build
	{ "E DMR needs a TX contact to save", "ok 5 ok down down down down down down down down down", "ok up ok long:ok",
	  "toast=Pick_a_TX writes=0", 4, false },
#endif
	// The contact is whom PTT calls: an RX only channel saves without one (row 6 is RX only, the contact row stays 9)
	{ "E DMR RX only saves without a TX contact", "ok 5 ok down down down down down down", "ok down down down ok up ok long:ok",
	  "toast=Saved_channel_3 writes=1", 8, true },
	// A radio with no transmit band ("rxonly") keeps a DMR channel that is RX only, as any radio does in a receive-only
	// band. Channel 3 is DMR on 453.625, its RX only row is 6
#if !CONFIG_RX_ONLY	// sm00Z: a transmit row, hidden in the listen-only build
	{ "E no transmit band: DMR needs RX only", "rxonly ok 5 ok", "long:ok down down down down down down",
	  "toast=TX_can't_transmit writes=0 focus=RX_only", 7, false },
#endif
#if !CONFIG_RX_ONLY	// sm00Z: a transmit row, hidden in the listen-only build
	{ "E no transmit band: DMR RX only, saved", "rxonly ok 5 ok down down down down down down", "ok long:ok",
	  "toast=Saved_channel_3 writes=1", 2, true },
#endif
	{ "E no transmit band: new RX keeps DMR, RX only", "rxonly ok 5 ok down down down", "ok 4 4 6 0 0 0 ok long:ok",
	  "toast=Saved_channel_3 writes=1 hides=FM shows=446.000", 9, true },
	{ "E no transmit band: DMR after the new RX", "rxonly ok 5 ok down down ok down", "ok 1 4 6 5 2 0 ok up ok long:ok",
	  "toast=Saved_channel_3 writes=1 hides=FM shows=146.520", 11, true },
	{ "E a name to save", "ok 5 ok ok quick quick quick quick quick quick quick quick quick quick", "ok long:ok",
	  "toast=Give_it_a_name writes=0", 2, false },
	{ "E nothing changed to save", "ok 5 ok", "long:ok", "toast=No_changes writes=0", 1, false },
	{ "E go to it asks for a save first", "ok 5 ok down down ok", "up up up up up" CE_SHARE_UP " ok",
	  "toast=Save_first screen=channel",
	  6 + CE_SHARE_PRESS, false },
#if CONFIG_ZONE_SHARE
	{ "E share asks for a save first", "ok 5 ok down down ok", "up up up up up ok",
	  "toast=Save_first screen=channel zs_sends=0", 6, false },
#endif
	{ "E saved: Back leaves without asking", "ok 5 ok down down ok", "long:ok back", "screen=channels writes=1", 2,
	  true },
	{ "E save as new takes the next free number", "ok 5 ok up ok", "ok", "toast=Saved_as_channel_42 writes=2", 1, true },
	{ "E the new channel is in the list", "ok 5 up up up ok long:ok", "back up", "focus=41_COUNTY_DMR_2", 2, true },
	{ "E new from the VFO is named by its frequency", "ok 4 up ok", "ok 5 ok", "shows=146.520 shows=41", 3, false },
#endif
#if CONFIG_CHANNEL_LIST
	{ "C go to it from the list", "ok 5 down", "ctx", "screen=home pos=4", 1, false },
#endif
	{ "12 into the VFO", "", "ok 4 up ok", "vfo=1 screen=home", 4, false },
	{ "12 VFO keypad accepts 50 MHz", "extended-bands ok 4 up ok", "0 5 0 0 0 0 ok",
	  "freq=50000000 vfo=1", 7, false },
	{ "12 VFO keypad keeps eight-digit 112 MHz", "extended-bands ok 4 up ok", "1 1 2 0 0 0 0 0 ok",
	  "freq=112000000 vfo=1", 9, false },
	{ "12 VFO keypad accepts 1120 MHz with nine digits", "extended-bands ok 4 up ok", "1 1 2 0 0 0 0 0 0 ok",
	  "freq=1120000000 vfo=1 shows=1120.000", 10, false },
	{ "12 VFO GHz entry draws four MHz digits", "extended-bands ok 4 up ok", "1 1 2 0 0 0 0 0 0",
	  "entry=112000000 shows=1120.00000", 9, false },
	{ "12 VFO rejects a GHz frequency past 1120 MHz", "extended-bands ok 4 up ok", "1 1 2 0 0 0 0 0 1",
	  "toast=Bands:_16-1120 entry=11200000", 9, false },
	{ "12 446.000 in the VFO", "ok 4 up ok", "4 4 6 0 0 0 ok", "freq=446000000", 7, false },
	{ "13 lock", "", "long:quick", "locked=1", 1, false },
	{ "13 unlock", "long:quick", "long:quick", "locked=0", 1, false },
	{ "14 GPS details", "", "ok 6 2", "screen=gps", 3, false },
	{ "15 stop hotspot", "hotspot:on", "ok", "hotspot=0", 2, false },
	// Tile 4 on a channel copies it to the VFO (docs/spec/dmr-voice.md 2.2); the VFO's own tile 4 stays Mode
	// The VFO's TX freq tile (5 on FM, 6 on DMR, where a channel has Monitor / Privacy): Up / Down walk the band's
	// usual offsets out from Off; digits a TX frequency; a new RX in the same band keeps the offset
	{ "18 VFO split: Up adds the repeater offset", "ok 4 up ok", "quick 5 up ok",
	  "freq=146520000 txfreq=147120000 shows=+600k", 4, false },
	{ "18 VFO split: Down from Off subtracts it", "ok 4 up ok", "quick 5 down ok", "txfreq=145920000", 4, false },
	{ "18 VFO split: back to Off", "ok 4 up ok quick 5 up ok", "5 down ok", "txfreq=146520000 shows=Off", 3, false },
	{ "18 VFO split: a typed TX frequency", "ok 4 up ok", "quick 5 1 4 7 0 0 ok", "freq=146520000 txfreq=147000000",
	  8, false },
	{ "18 VFO split: BACK takes a digit back", "ok 4 up ok quick 5 1 4 7", "back", "screen=quick shows=14", 1, false },
	{ "18 VFO split: too few digits keep the editor", "ok 4 up ok quick 5 1 4", "ok",
	  "screen=quick toast=Type_at_least txfreq=146520000", 1, false },
	{ "18 VFO split: a new RX keeps the offset", "ok 4 up ok quick 5 up ok back", "1 4 6 0 0 0 ok",
	  "freq=146000000 txfreq=146600000", 7, false },
	{ "18 VFO split on 2 m: Up again 1 MHz", "ok 4 up ok", "quick 5 up up ok", "txfreq=147520000 shows=+1M", 5,
	  false },
	{ "18 VFO split: the hint says Up/Dn and the digits", "ok 4 up ok", "quick 5", "shows=Up/Dn shows=0-9", 2,
	  false },
	{ "18 VFO split: the typed TX frequency whole in the hint", "ok 4 up ok", "quick 5 1 4 7 0 2",
	  "shows=TX_147.02 shows=<TX>", 7, false },
	{ "18 VFO split on 70 cm: Up 5 MHz first", "ok 4 up ok 4 4 6 0 0 0 0 ok", "quick 5 up ok", "txfreq=451000000 shows=+5M", 4, false },
	{ "18 VFO split on 70 cm: Up again 7.6 MHz", "ok 4 up ok 4 4 6 0 0 0 0 ok", "quick 5 up up ok", "txfreq=453600000 shows=+7.6M", 5, false },
	{ "18 VFO split on 70 cm: Down twice -7.6 MHz", "ok 4 up ok 4 4 6 0 0 0 0 ok", "quick 5 down down ok", "txfreq=438400000", 5, false },
	{ "18 VFO split on 70 cm: the line stops at 1.6 MHz", "ok 4 up ok 4 4 6 0 0 0 0 ok", "quick 5 up up up up up ok",
	  "txfreq=447600000 shows=+1.6M", 8, false },
	{ "18 VFO split: a typed TX goes to the usual offset its way", "ok 4 up ok 4 4 6 0 0 0 0 ok quick 5 4 4 7 0 0 0 0 ok", "5 down ok",
	  "txfreq=441000000", 3, false },
	{ "18 VFO split: a new RX in another band is simplex", "ok 4 up ok quick 5 up ok back", "4 4 6 0 0 0 0 ok",
	  "freq=446000000 txfreq=446000000", 8, false },
	{ "18 VFO split: Home digits start fresh after Split", "ok 4 up ok quick 5 1 4 7 long:back", "1 4 6 0 0 0 ok",
	  "freq=146000000", 7, false },
	{ "18 VFO split on DMR: tile 6", "ok 4 up ok quick 4", "6 up ok", "mode=dmr txfreq=147120000", 3, false },
	{ "18 VFO split: transmitting shows the TX frequency", "ok 4 up ok quick 5 up ok back", "pttdown",
	  "shows=147.120", 1, false },
	{ "18 a channel keeps Monitor", "down", "quick 5", "hides=TX_freq hides=TXFreq txfreq=147660000", 2, false },
	{ "18 Copy to VFO from a DMR channel", "", "quick 4", "vfo=1 mode=dmr screen=home toast=Copied_to_VFO temporary=0",
	  2, false },
	{ "18 Copy to VFO from an FM channel", "down", "quick 4", "vfo=1 mode=fm freq=147060000 toast=Copied_to_VFO", 2,
	  false },
	{ "18 Copy to VFO: a temporary color code goes along", "quick 3 7 ok back", "quick 4", "vfo=1 cc=7 temporary=0",
	  2, false },
	{ "18 Copy to VFO: the talk target goes along", "tt down ok", "quick 4", "vfo=1 talk=91 temporary=0", 2,
	  false },
	{ "18 Copy to VFO: the channel is unchanged", "quick 3 7 ok back quick 4", "ok 4 ok", "vfo=0 cc=1 temporary=0",
	  3, false },
	{ "18 Copy to VFO writes no codeplug", "quick 3 7 ok back", "quick 4", "writes=0", 2, false },
	{ "19 hear all latched", "", "quick 5", "hearall=1", 2, false },
	{ "19 hear all off on BACK", "quick 5 back", "back", "hearall=0", 1, false },
	{ "19 hear all ends with the channel", "quick 5 back", "up", "hearall=0", 1, false },
	{ "21 VOX on (FM)", "down", "quick 6", "vox=1", 2, false },
	{ "21 VOX off again", "down quick 6", "6", "vox=0", 1, false },
	{ "21 monitor latch (FM)", "down", "quick 5", "monitor=1", 2, false },
	{ "3 focus follows the row", "", "tt down", "focusid=91", 2, false },
	{ "3 focus cleared on Home", "tt down", "long:back", "focusid=0", 1, false },
	{ "20 timeslot", "", "quick 2 back", "ts=2 screen=home", 3, false },
	{ "20 color code 7", "", "quick 3 7 ok", "cc=7", 4, false },
	{ "20 save to channel", "quick 2", "long:ok", "writes=1", 1, true },
	// Another firmware's codeplug: the first write asks first, Cancel the default (codeplug-native.md 2)
	{ "20 save over another firmware's codeplug asks", "foreign quick 2", "long:ok",
	  "screen=codeplug-foreign shows=Start_new writes=0", 1, false },
	{ "20 foreign codeplug: Cancel saves nothing", "foreign quick 2 long:ok", "ok", "writes=0 toast=Not_saved", 1, false },
	{ "20 foreign codeplug: Back cancels", "foreign quick 2 long:ok", "back", "writes=0 toast=Not_saved", 1, false },
	{ "20 foreign codeplug: Start new saves", "foreign quick 2 long:ok", "down ok", "writes=1 toast=New_codeplug", 2,
	  true },
	{ "20 foreign codeplug: Use anyway keeps it", "foreign quick 2 long:ok", "down down ok",
	  "writes=0 toast=Old_codeplug_kept", 3, false },
	{ "20 foreign codeplug: after Use anyway a save writes", "foreign quick 2 long:ok down down ok", "long:ok",
	  "writes=1", 1, true },
	{ "20 VFO Quick save explains itself", "ok 4 up ok", "quick 1 long:ok",
	  "vfo=1 toast=VFO_settings_save_automatically writes=0", 3, false },
	// Settings the radio core acts on reach it (ui_svc_apply), key presses ask for a key beep
	{ "S TX timeout to the radio", "", "ok 7 3 down ok", "radio_tot=300", 5, false },
	{ "S backlight time to the radio", "", "ok 7 2 down ok", "radio_backlight=60", 5, false },
	{ "S backlight dim only to the radio", "", "ok 7 2 down ok ok ok ok", "radio_backlight=-30", 8, false },
	{ "S key beep", "", "up", "beeps=1", 1, false },
	{ "S long press time to input", "", "ok 7 8 ok up ok", "longpress=700", 6, false },
	{ "S auto lock after 30 s", "ok 7 9 ok long:back", "wait:31000", "locked=1", 0, false },
	{ "S auto lock waits for keys", "ok 7 4 down down ok long:back", "wait:20000 up wait:20000", "locked=0", 1, false },
	// DMR repeater roaming (docs/spec/dmr-roaming.md 6.2): Tools 8
	{ "R roaming on for this zone", "", "ok 6 6 1", "roamzone=1 roam=1 toast=Roaming_on_for", 4, false },
	{ "R roaming off again", "ok 6 6 1", "1", "roamzone=0 roam=0 toast=Roaming_off", 1, false },
	{ "R roam now", "ok 6 6 1 long:back", "ok 6 6 2", "roams=1 screen=home toast=Moved_to", 4, false },
	{ "R lock to this site", "ok 6 6 1", "3", "roam=3 toast=Locked_to", 1, false },
	{ "R roam now ends the lock", "ok 6 6 1 3", "2", "roam=1 roams=1", 1, false },
	{ "R not on the VFO", "ok 4 up ok", "ok 6 6 1", "roamzone=0 toast=Roaming_works", 4, false },
	// The survey and beacon rows (set33 survey, set34 beacon interval, set36 wake probe): radio-wide, OK cycles
	{ "R site survey per site", "", "ok 6 6 4", "set33=2", 4, false },
	{ "R beacon interval", "", "ok 6 6 5", "set34=120 toast=Must_match", 4, false },
	{ "R wake probe on", "", "ok 6 6 7", "set36=1 toast=Wake_probe_on", 4, false },
	{ "T22 Home and undo", "quick 2 back ok 6", "long:back back", "screen=home temporary=0", 2, false },
	// Settings that act now (uifix). set<N> = ui_setting_t N: 7 theme, 31 privacy key type, 32 privacy key
	{ "S PTT on when locked (default)", "long:quick", "ptt", "tx=1 pttblock=0", 1, false },
	{ "S PTT off when locked", "ok 7 9 down ok long:back long:quick", "ptt",
	  "tx=0 pttblock=1 toast=PTT_is_off", 1, false },
	{ "S PTT back with the unlock", "ok 7 4 down down down ok long:back long:quick", "long:quick ptt",
	  "tx=1 pttblock=0", 2, false },
	{ "S Up/Down on Home: zone", "ok 7 8 down down ok long:back", "up", "zone=1 screen=home", 1, false },
	{ "S Up/Down on Home: talk target", "ok 7 8 down down ok ok long:back", "up", "talk=91 toast=Talking_to", 1,
	  false },
	{ "S Up/Down: back to the default", "ok 7 8 down down ok ok long:back up", "down", "talk=3100", 1, false },
	{ "S hear all by default", "ok 7 3 down down down down ok long:back", "up up", "hearall=1 pos=5", 2, false },
	{ "S hear all by default: BACK", "ok 7 3 down down down down ok long:back up up", "back", "hearall=0", 1, false },
	{ "S mic noise reduction off", "", "ok 7 up up ok down down down ok", "set70=0", 9, false },
	// Mic AGC on: Mic gain (the row above) shows "AGC", is dimmed and says why
	{ "S mic AGC on", "", "ok 7 up up ok down down ok", "set71=1 shows=AGC", 8, false },
	{ "S mic gain while AGC is on", "ok 7 up up ok down down ok", "up ok", "toast=Mic_AGC_sets set13=5", 2, false },
	// W2WFP (w2wfp.md 36): Settings > Audio, the group before Advanced: the microphone rows, then EQ and sensitivity
	{ "S audio group opens", "", "ok 7 up up ok", "screen=group shows=Mic_sensitivity shows=Medium", 5, false },
#if CONFIG_W2_AUDIO
	{ "S audio: EQ and receive sensitivity rows", "", "ok 7 up up ok down down down down down down",
	  "screen=group focus=Receive_sensitivity", 11, false },
#endif
	{ "S message tone", "", "msg:9991234,Hi", "beep=2", 0, false },
	// The own DMR ID (Settings > My radio, set76, the codeplug's): digits type it, OK saves, BACK takes the last digit
	// back and with none typed leaves it; 0 is refused
	{ "S DMR ID opens", "", "ok 7 0 ok", "screen=dmr-id shows=DMR_ID", 4, false },
	{ "S About from My radio", "", "ok 7 0 down ok", "screen=about shows=Build:", 5, false },
	{ "S DMR ID typed and saved", "ok 7 0 ok", "9 9 9 9 9 9 9 ok", "set76=9999999 toast=DMR_ID_saved", 8, false },
	{ "S DMR ID: BACK takes a digit back", "ok 7 0 ok", "3 1 back ok", "set76=3 toast=DMR_ID_saved", 4, false },
	{ "S DMR ID: BACK with none typed leaves it", "ok 7 0 ok 9 9 9 9 9 9 9 ok", "3 1 back back back",
	  "set76=9999999 screen=dmr-id shows=9999999", 5, false },
	{ "S DMR ID: OK with none typed leaves it", "ok 7 0 ok 9 9 9 9 9 9 9 ok", "ok ok", "set76=9999999 shows=9999999", 2,
	  false },
	{ "S DMR ID: the last own ID", "ok 7 0 ok", "1 6 7 7 6 4 1 5 ok", "set76=16776415 toast=DMR_ID_saved", 9, false },
	// Above 16776415 are the network's IDs: the digit that would go past it is refused, as the channel editor's Own ID
	{ "S DMR ID: past the last is refused", "ok 7 0 ok", "1 6 7 7 6 4 1 6", "toast=IDs_go_up", 8, false },
	{ "S DMR ID: the refused digit isn't kept", "ok 7 0 ok", "1 6 7 7 6 4 1 6 ok", "set76=1677641", 9, false },
	{ "S DMR ID 0 is refused", "ok 7 0 ok 3 1 ok", "0 ok", "set76=31 toast=IDs_start screen=dmr-id", 2, false },
	// Data services (Settings > Connections, the last row; set86 ARS server, set87 IP gateway, the codeplug's settings
	// area): typed as the DMR ID, 0 turns the service off
	{ "S data services opens", "", "ok 7 6 up ok", "screen=data-services shows=ARS_server shows=IP_gateway shows=Off", 5,
	  false },
	{ "S ARS server typed and saved", "ok 7 6 up ok", "3 1 0 0 9 9 9 ok", "set86=3100999 toast=Saved shows=3100999", 8,
	  false },
	{ "S IP gateway typed and saved", "ok 7 6 up ok", "down 3 1 0 0 5 0 0 ok", "set87=3100500 set86=0 toast=Saved", 9,
	  false },
	{ "S ARS server 0 turns it off", "ok 7 6 up ok 3 1 ok", "0 ok", "set86=0 shows=Off", 2, false },
	{ "S ARS server: BACK with none typed leaves it", "ok 7 6 up ok 3 1 ok", "3 back back", "set86=31 screen=data-services",
	  3, false },
	{ "S ARS server: past the last ID is refused", "ok 7 6 up ok", "1 6 7 7 6 4 1 6", "toast=IDs_go_up", 8, false },
	// My radio's names (the codeplug's radio name and boot lines): OK types the row's text, OK saves it
	{ "S radio name opens text entry", "ok 7 0 ok", "down ok", "screen=text", 2, false },
	{ "S radio name typed and saved", "ok 7 0 ok down ok", "2 ok", "screen=dmr-id toast=Saved writes=1 shows=Q0TESTA", 2, true },
	{ "S boot line 2 typed and saved", "ok 7 0 ok down down down ok", "2 ok", "screen=dmr-id toast=Saved writes=1 shows=Jamie_ThompsonA", 2,
	  true },
	{ "S preview the edited boot text", "ok 7 0 ok down down down ok 2 ok", "down ok",
	  "screen=splash-preview shows=Q0TEST shows=Jamie_ThompsonA writes=1", 2, true },
	{ "S leave the boot preview", "ok 7 0 ok down down down down ok", "back", "screen=dmr-id", 1, false },
	{ "S the boot splash uses the saved text", "ok 7 0 ok down down down ok 2 ok", "reboot splash",
	  "shows=Q0TEST shows=Jamie_ThompsonA", 0, true },
	{ "S digits on a name row type no ID", "ok 7 0 ok down", "3 1",
	  "screen=dmr-id focus=Radio_name toast=No_item_with_that_number", 2, false },
	// Vibrate (Settings > Sound, radio-features.md 4.1): ui_vibe_t 0 message, 1 call, 2 emergency
	{ "S vibrate on a message", "", "msg:9991234,Hi", "vibes=1 vibe=0", 0, false },
	{ "S ring and vibrate on a call alert", "", "alert:91", "beeps=1 beep=4 vibes=1 vibe=1", 0, false },
	{ "S vibrate on a private call", "", "privcall:91", "vibes=1 vibe=1", 0, false },
	{ "S vibrate on an emergency", "", "emergency:91", "vibes=1 vibe=2", 0, false },
	{ "S vibrate off", "ok 7 1 " KEY_ROWS EMERG_ROW "down down down down down down down down down down ok long:back", "msg:9991234,Hi", "vibes=0 beep=2", 0,
	  false },
	{ "S low battery warning", "", "battery:14", "banner=Battery_14%", 0, false },
	// What reaches the user lights the screen; the radio's own traffic doesn't (radio_view_wakes covers the radio side)
	{ "S a message lights the screen", "", "msg:9991234,Hi", "wake=1", 0, false },
	{ "S a private call lights the screen", "", "privcall:91", "wake=1", 0, false },
	{ "S an emergency lights the screen", "", "emergency:91", "wake=1", 0, false },
	{ "S nothing new, no wake", "", "wait:1000", "wake=0", 0, false },
	{ "S privacy key typed", "", "ok 7 4 ok down ok 1 2 3 ok", "set31=1 set32=123", 10, false },
	{ "S privacy key out of range", "ok 7 4 ok down", "ok 3 0 0 ok", "toast=Not_changed set32=0", 5, false },
	{ "S privacy key needs a type", "ok 7 4 down", "ok", "toast=Pick_a_key", 1, false },
	{ "S number typed", "", "ok 7 3 down down ok 3 ok", "sq=5 set12=3", 8, false },
	{ "S voice prompts not built", "ok 7 1 " KEY_ROWS EMERG_ROW "down down down down down down down down", "ok", "toast=Voice_prompts", 1, false },
	{ "S mode tile in the VFO", "ok 4 up ok", "quick 4", "toast=VFO:_DMR mode=dmr temporary=0 vfo=1", 2, false },
	{ "S VFO manual AM uses quick tile 4", "amvfo vfokey", "quick 4 4",
	  "toast=VFO:_AM_RX shows=AM_RX mode=fm vfo=1", 3, false },
	{ "S VFO manual AM cycles back to FM", "amvfo vfokey quick 4 4", "4",
	  "toast=VFO:_FM mode=fm vfo=1", 1, false },
	{ "S Copy to VFO key", "", "copykey", "vfo=1 screen=home toast=Copied_to_VFO", 1, false },
	{ "S Copy to VFO key, long press", "", "long:copykey", "vfo=1 toast=Copied_to_VFO", 1, false },
	{ "S Copy to VFO key in the VFO", "ok 4 up ok", "copykey", "vfo=1 toast=Already_in_VFO", 1, false },
	{ "S Copy to VFO: tile 4 in the VFO is Mode", "copykey", "quick 4", "toast=VFO:_FM mode=fm vfo=1", 2, false },
	{ "S VFO/MR key: channel to VFO and back", "", "vfokey vfokey", "vfo=0 toast=Back_to_channels", 2, false },
	{ "S VFO/MR key: into the VFO", "", "vfokey", "vfo=1", 1, false },
	// The VFO's step: Auto follows the width (12.5 kHz narrow, 25 kHz wide); one set in Settings > Talk stays
	{ "S VFO entry: OK tunes the typed frequency", "vfokey", "1 4 6 5 2 ok", "freq=146520000", 6, false },
	{ "S VFO entry: # tunes it too", "vfokey", "1 4 6 5 2 ctx", "freq=146520000", 6, false },
	{ "S VFO entry: # tunes it with a banner up", "vfokey msg:9991234,Meet_at_the_north_lot", "1 4 6 5 2 ctx",
	  "freq=146520000 screen=home", 6, false },
	{ "S VFO step: auto, wide", "vfokey", "up", "freq=146545000", 1, false },
	{ "S VFO step: auto, narrow", "vfokey quick 8 back", "up", "freq=146532500", 1, false },
	{ "S VFO step: 2.5 kHz", "ok 7 3 down down down ok long:back vfokey", "up", "freq=146522500", 1, false },
	// Page titles are in Title Case; the row that opens the page keeps its sentence case (ui.md 1)
	{ "S a group's title in Title Case", "", "ok 7 3", "screen=group shows=Talk_&_Listen hides=Talk_&_listen", 3, false },
	{ "S the group's row as it was", "", "ok 7", "screen=settings shows=Talk_&_listen", 2, false },
	// Quick settings in the FM VFO: tile 8 is Width, as on a channel
	{ "Q FM VFO: Width on 8", "vfokey", "quick 8", "toast=Bandwidth", 2, false },
	{ "S VFO mode back to FM", "ok 4 up ok quick 4 back", "quick 4", "toast=VFO:_FM mode=fm temporary=0", 2, false },
	// Digital modes appear before wrapping back to FM.
	{ "S VFO mode: DMR to P25", "p25 ok 4 up ok quick 4 back", "quick 4", "toast=VFO:_P25 mode=p25 temporary=0 vfo=1",
	  2, false },
	{ "S VFO mode: P25 back to FM", "p25 ok 4 up ok quick 4 back quick 4 back", "quick 4",
	  "toast=VFO:_FM mode=fm temporary=0", 2, false },
	{ "S VFO mode: DMR to NXDN", "nxdn ok 4 up ok quick 4 back", "quick 4", "toast=VFO:_NXDN48 mode=nxdn temporary=0 vfo=1",
	  2, false },
	{ "S VFO mode: P25 to NXDN", "p25 nxdn ok 4 up ok quick 4 back quick 4 back", "quick 4", "toast=VFO:_NXDN48 mode=nxdn",
	  2, false },
	{ "S VFO mode: NXDN48 to NXDN96", "nxdn ok 4 up ok quick 4 4 back", "quick 4", "toast=VFO:_NXDN96 mode=nxdn", 2, false },
#if CONFIG_AIR_AES	// the AES tile needs an air-framed mode (config/features.mk)
	{ "S VFO P25: select a CPS AES key", "p25 vfokey quick 4 4 back", "quick 3 up ok", "vfoaes=4660", 4, false },
	{ "S VFO NXDN96: select KID zero", "nxdn vfokey quick 4 4 4 back", "quick 3 up ok", "vfoaes=0", 4, false },
	{ "S VFO DMR: select a CPS AES key", "vfokey quick 4 back", "quick 5 up up ok", "vfoaes=7", 5, false },
	{ "S VFO DMR: select a CPS AES-128 key", "vfokey quick 4 back", "quick 5 up up up ok", "vfoaes=354", 6, false },
	{ "S VFO DMR: AES-128 is distinct in Quick", "vfokey quick 4 back", "quick 5 up up up", "screen=quick shows=128 shows=98", 5, false },
#endif
	{ "S VFO mode: NXDN back to FM", "nxdn ok 4 up ok quick 4 back quick 4 back", "quick 4 4", "toast=VFO:_FM mode=fm",
	  3, false },
	{ "S VFO mode: P25 shows on the strip", "p25 ok 4 up ok quick 4 back quick 4 back", "", "mode=p25 screen=home shows=P25",
	  0, false },
	{ "S VFO DMR: color code 7", "ok 4 up ok quick 4 back", "quick 3 7 ok", "cc=7 temporary=0", 4, false },
	{ "S VFO DMR: timeslot 2", "ok 4 up ok quick 4 back", "quick 2 back", "ts=2 temporary=0", 3, false },
	{ "S VFO DMR: talk to a typed TG", "ok 4 up ok quick 4 back", "quick 8 down ok 3 1 0 0 ok", "talk=3100 temporary=0",
	  9, false },
	{ "S VFO DMR: the mode stays across a channel", "ok 4 up ok quick 4 back ok 4 ok", "ok 4 up ok", "mode=dmr vfo=1", 4,
	  false },
#if CONFIG_UNITS
	// Settings > Display > Units (fmt_imperial): metric or imperial for every distance, speed and altitude
	{ "S units: Imperial", "ok 7 2 up up up", "ok", "focus=Units shows=Imperial", 1, false },
	{ "S units: back to Metric", "ok 7 2 up up up ok", "ok", "focus=Units shows=Metric", 1, false },
#endif
	{ "S scan in the VFO: the band", "ok 4 up ok", "ok 6 1", "toast=Scanning_the_band scanning=1", 3, false },
	{ "S scan on a channel: the zone", "", "ok 6 1", "toast=Scanning_Local_repeaters scanning=1", 3, false },
	{ "S message failed text", "", "", "screen=home", 0, false },
	// APRS (docs/spec/aprs.md 10): Tools 9, one row each
	{ "A APRS page", "", "ok 6 8", "screen=aprs", 3, false },
#if CONFIG_DMR_TRUNK
	// Trunked channels (dmr-trunking.md 12.4): "t3" makes channel 3 a channel of "County" and 5 one of "Metro", not set up
	{ "T a trunked channel names its system in the zone", "t3", "ok 4 ctx", "screen=zone shows=County", 3, false },
	{ "T a channel without its system is locked out", "t3 ok 4 ctx", "down down ok",
	  "screen=zone focus=05_Metro_DMR toast=System_not_set_up", 3, false },
	{ "T Home on a trunked channel: the system and Ready", "t3 dlpos:3", "", "screen=home shows=County shows=Ready hides=CC",
	  0, false },
	{ "T Home while hunting", "t3 dlpos:3 t3state:hunt", "", "screen=home shows=Searching", 0, false },
	{ "T Home on the fallback channel", "t3 dlpos:3 t3state:fallback", "", "screen=home shows=Fallback", 0, false },
	{ "T back on the system", "t3 dlpos:3 t3state:fallback", "t3state:back", "screen=home toast=Back_on_County", 0, false },
	{ "T Home on a channel without its system", "t3 dlpos:5", "", "screen=home shows=System_not_set_up", 0, false },
	// N2UGS: Up / Down on a listen-only trunked channel: all talkgroups, then each of its RX list alone
	{ "T Up/Down opens the talkgroups monitored", "t3 dlpos:3 t3solo", "down",
	  "screen=talkgroups shows=All_talkgroups shows=TG_3100_USA", 1, false },
	{ "T talkgroup list: the channel's own first, once", "t3 dlpos:3 t3solo", "down down ok",
	  "screen=home toast=Only:_TG_3100_USA", 3, false },
	{ "T talkgroup list: pick one to hear", "t3 dlpos:3 t3solo", "up up ok", "screen=home toast=Only:_TG_310_TAC_310",
	  3, false },
	{ "T talkgroup list: the one in use marked", "t3 dlpos:3 t3solo up up ok", "down", "screen=talkgroups shows=Now",
	  1, false },
	{ "T talkgroup list: back to all talkgroups", "t3 dlpos:3 t3solo up up ok", "down down ok",
	  "screen=home toast=All_talkgroups", 3, false },
	{ "T talkgroup list: Back changes nothing", "t3 dlpos:3 t3solo", "down up back", "screen=home toast=", 3, false },
#if CONFIG_P25_TRUNK
	// sm00Z (N2UGS request #1): a P25 trunked channel's list ends with Every talk group, on and off from the radio
	{ "T P25 talkgroup list: Every talk group, last, off", "t3 dlpos:3 t3solo p25t:2", "down up",
	  "screen=talkgroups focus=Every_talk_group shows=Off", 2, false },
	{ "T P25 talkgroup list: Every talk group on", "t3 dlpos:3 t3solo p25t:2", "down up ok",
	  "screen=talkgroups toast=Following_every_talk_group focus=Every_talk_group", 3, false },
	{ "T P25 talkgroup list: Every talk group shows On", "t3 dlpos:3 t3solo p25t:2 down up ok wait:4000", "",
	  "screen=talkgroups focus=Every_talk_group shows=On", 0, false },
	{ "T P25 talkgroup list: Every talk group off again", "t3 dlpos:3 t3solo p25t:2 down up ok wait:4000", "ok wait:4000",
	  "screen=talkgroups focus=Every_talk_group shows=Off", 1, false },
#endif
	// Short data polling (dmr-trunking.md 7.6): an action on a person while on a trunked system, not elsewhere
	{ "T the actions on a person offer a poll, last", "t3 dlpos:3 9 9 9 1 2 3 4 ctx", "up",
	  "screen=actions shows=Poll_short_data", 1, false },
	{ "T no poll on a conventional channel", "9 9 9 1 2 3 4 ctx", "up", "screen=actions hides=Poll_short_data", 1, false },
	{ "T a poll sent", "t3 dlpos:3 9 9 9 1 2 3 4 ctx", "9", "screen=home toast=Polling_Q1ABC_Joe", 1, false },
	{ "T a poll with no answer", "t3 dlpos:3", "t3state:pollfail", "toast=Poll:_no_short_data", 0, false },
#if CONFIG_DMR_TRUNK_GW
	// Telephone calls through the PSTN gateway (dmr-trunking.md 7.6): a typed number on a trunked system, last in Find
	{ "T Find offers a phone call on a trunked system", "t3 dlpos:3", "5 5 5 1 2 3 4",
	  "screen=find shows=Phone_call_5551234 dial=", 7, false },	// typed, not chosen: the dial stays
	{ "T no phone call on a conventional channel", "", "5 5 5 1 2 3 4", "screen=find hides=Phone_call dial=", 7, false },
	{ "T PTT on the phone call row calls the gateway", "t3 dlpos:3 5 5 5 1 2 3 4", "up",
	  "focus=Phone_call focusid=16776896 dial=5551234", 1, false },
	{ "T OK on it talks to the gateway", "t3 dlpos:3 5 5 5 1 2 3 4", "up ok",
	  "screen=home talk=16776896 toast=Talking_to_5551234", 2, false },
	{ "T no actions on a phone call", "t3 dlpos:3 5 5 5 1 2 3 4 up", "ctx", "screen=find toast=No_actions", 1, false },
	{ "T a gateway call shows the caller's number", "t3 dlpos:3 t3state:follow t3cli:8005551212", "rx:16776896,1,p",
	  "shows=8005551212 hides=16776896", 0, false },
	{ "T a gateway call without a number", "t3 dlpos:3 t3state:follow", "rx:16776896,1,p",
	  "shows=Phone_line hides=16776896", 0, false },
#endif
#endif
	{ "A APRS RF keeps Home with a TX APRS pill", "", "aprstx",
	  "screen=home shows=TX_APRS shows=SENDING hides=144.390 hides=0:00 hides=left_of", 0, false },
	{ "A APRS RF returns to the channel", "aprstx", "aprsend",
	  "screen=home hides=TX_APRS hides=SENDING", 0, false },
	{ "A send position now", "", "ok 6 8 1", "aprs_sent=1 toast=Sending_position", 4, false },
	{ "A send without a callsign", "aprs:nocall", "ok 6 8 1", "aprs_sent=0 toast=Set_your_callsign", 4, false },
	{ "A beacons on", "", "ok 6 8 2", "aprs_auto=1 toast=Beacons_on", 4, false },
	{ "A beacons off again", "ok 6 8 2", "2", "aprs_auto=0 toast=Beacons_off", 1, false },
	{ "A next region", "", "ok 6 8 3", "aprs_region=1", 4, false },
	{ "A Brazil with an unset custom frequency", "ok 6 8 3 3 3 3 3", "3",
	  "aprs_region=7 shows=Brazil shows=145.57", 1, false },
	{ "A regions wrap after Brazil", "ok 6 8 3 3 3 3 3 3", "3", "aprs_region=0 shows=144.39", 1, false },
	{ "A regions with a custom frequency", "aprs:custom ok 6 8 3 3 3 3 3", "3", "aprs_region=6", 1, false },
	{ "A Brazil after a configured custom frequency", "aprs:custom ok 6 8 3 3 3 3 3 3", "3",
	  "aprs_region=7 shows=Brazil shows=145.57", 1, false },
#if CONFIG_APRS_OWN
	{ "A frequency typed", "ok 6 8 down down long:ok", "1 4 5 8 2 5", "aprs_region=0 shows=145.825", 6, false },
	{ "A frequency taken", "ok 6 8 down down long:ok 1 4 5 8 2 5", "ok", "aprs_region=6 shows=145.825", 1, false },
	{ "A frequency: Back takes a digit, then leaves", "ok 6 8 down down long:ok 1 4 back back", "back",
	  "screen=aprs aprs_region=0 shows=N_America", 1, false },
	{ "A frequency out of every band", "ok 6 8 down down long:ok 1", "9", "aprs_region=0 toast=Bands", 1, false },
	{ "A frequency too short", "ok 6 8 down down long:ok 1 4", "ok", "aprs_region=0 toast=Type_at_least", 1, false },
	{ "A frequency: another key leaves it", "ok 6 8 down down long:ok 1 4", "down", "aprs_region=0 focus=Power shows=N_America", 1, false },
	{ "A sound off", "ok 6 8 up up up up", "ok", "focus=Mute_APRS_sound aprs_mute=1", 1, false },
#endif
	{ "A power as the channel", "ok 6 8", "down down down", "shows=As_channel aprs_power=0", 3, false },
	{ "A power of its own", "", "ok 6 8 4", "aprs_power=1", 4, false },
	{ "A path shows the default", "ok 6 8", "down down down down", "shows=WIDE1-1,WIDE2-1 aprs_path=2", 4, false },
	{ "A path: the next choice", "", "ok 6 8 5", "aprs_path=3 shows=WIDE2-1", 4, false },
	{ "A path: WIDE2-2 then none", "ok 6 8 5 5", "5", "aprs_path=0 shows=None", 1, false },
	{ "A path wraps to WIDE1-1", "ok 6 8 5 5 5", "5", "aprs_path=1", 1, false },
	{ "A interval", "", "ok 6 8 6", "aprs_interval=60", 4, false },
	{ "A SmartBeaconing", "", "ok 6 8 7", "aprs_smart=1", 4, false },
	{ "A send via DMR", "", "ok 6 8 8", "aprs_via=1", 4, false },
	// Settings > Location: what every position report sends (the position service; ui_position.c). The page opens on
	// Answer GPS requests (no GPS here: the rows above are dimmed); the position rows follow it
	{ "L position source", "ok 7 5 down", "ok", "pos_source=1 shows=GPS", 1, false },
	{ "L position source wraps to auto", "ok 7 5 down ok ok ok", "ok", "pos_source=0 shows=Auto", 1, false },
	{ "L position in DMR calls", "ok 7 5 down down down", "ok", "pos_dmrgps=1 focus=Send_in_DMR_calls", 1, false },
	{ "L fixed position page", "ok 7 5 down down", "ok", "screen=fixed-pos", 1, false },
	{ "L no fixed position yet", "ok 7 5 down down", "ok", "shows=Not_set", 1, false },
	{ "L fixed position found by latitude", "", "5 2 8 4 8 8 3 3", "shows=Fixed_position", 8, false },
	{ "L latitude while typed", "ok 7 5 down down ok", "1 3 3 7 4", "shows=33.74 pos_lat=0", 5, false },
	{ "L fixed latitude", "ok 7 5 down down ok", "1 3 3 7 4 9 0 ok", "pos_lat=337490000", 8, false },
	{ "L fixed longitude west", "ok 7 5 down down ok", "2 0 8 4 3 8 8 0 down ok", "pos_lon=-843880000", 10, false },
	{ "L longitude's leading zero by itself", "ok 7 5 down down ok", "2 8 4 3 8 8 0 down ok", "pos_lon=-843880000", 9, false },
	{ "L longitude of 100 or more", "ok 7 5 down down ok", "2 1 2 2 5 ok", "pos_lon=1225000000", 6, false },
	{ "L latitude digits not typed are zeros", "ok 7 5 down down ok", "1 4 5 ok", "pos_lat=450000000", 4, false },
	{ "L latitude past 90 refused", "ok 7 5 down down ok", "1 9 5", "toast=Up_to_90", 3, false },
	{ "L latitude after a refused digit", "ok 7 5 down down ok", "1 9 5 ok", "pos_lat=900000000", 4, false },
	{ "L latitude BACK takes a digit back", "ok 7 5 down down ok", "1 3 9 back 3 ok", "pos_lat=330000000", 6, false },
	{ "L latitude BACK leaves unchanged", "ok 7 5 down down ok", "1 1 back back", "pos_lat=0 screen=fixed-pos", 4, false },
	// Tools > Position's pages (CONFIG_GPS_SKY, ui_gps.c): Up / Down or the digits turn them
	{ "G GPS status page", "", "ok 6 2", "shows=3D_Fix", 3, false },
	{ "G GPS sky page", "ok 6 2", "down", "screen=gps shows=Sky", 1, false },
	{ "G GPS signal page", "ok 6 2", "3", "shows=9_of_14_in_the_fix", 1, false },
	{ "G GPS clock page", "ok 6 2", "up", "shows=2026-11-23", 1, false },
	{ "G GPS grid page", "ok 6 2", "4", "shows=FN42li", 1, false },
	{ "G GPS pages wrap", "ok 6 2", "up down", "shows=Status", 2, false },
	{ "A KISS on USB", "ok 6 8", "up up up ok", "aprs_kiss=1", 4, false },
	// SSID: the last row (set once); OK steps up and wraps, a long OK steps back
	{ "A SSID shows the default", "ok 6 8", "up", "focus=SSID shows=7 aprs_ssid=7", 1, false },
	{ "A SSID: the next one", "ok 6 8 up", "ok ok", "aprs_ssid=9 shows=9", 2, false },
	{ "A SSID: long OK steps back", "ok 6 8 up", "long:ok", "aprs_ssid=6", 1, false },
	{ "A SSID wraps 15 to 0", "ok 6 8 up ok ok ok ok ok ok ok ok", "ok", "aprs_ssid=0", 1, false },
	{ "A stations heard", "", "ok 6 8 up up ok", "screen=aprs-heard count=2", 6, false },
	{ "A station message survives a newer packet", "ok 6 8 up up ok ok aprs:reorder", "ok",
	  "screen=compose shows=Q4WABC-15", 1, false },
	{ "A station opens its Message action", "ok 6 8 up up ok", "ok", "screen=aprs-station shows=Message", 1, false },
	{ "A station Message fills its callsign", "ok 6 8 up up ok ok", "ok", "screen=compose shows=Q4WABC-15", 1, false },
	{ "A new APRS message appears independently of DMR format", "", "ok 2", "shows=New_APRS_message", 2, false },
	{ "A new APRS message opens its composer", "ok 2", "ok", "screen=compose shows=To_callsign", 1, false },
	{ "A new APRS message needs our callsign", "aprs:nocall ok 2", "", "hides=New_APRS_message", 0, false },
	{ "A received APRS message opens in Messages", "aprs:message ok 2", "ok", "screen=message shows=Hello_APRS", 1, false },
	{ "A received APRS message replies over APRS", "aprs:message ok 2 ok", "ok", "sent=1 aprs_to=Q4WAB-9 text=OK", 1, false },
	{ "A received APRS message opens a typed reply", "aprs:message ok 2 ok", "ctx",
	  "screen=compose shows=Q4WAB-9", 1, false },
	{ "A DMR message context uses its sender", "msg:9991234,Hi wait:9000 ok 2 ok", "ctx 3 ok",
	  "sent=1 txid=9991234 text=OK", 3, false },
	{ "A newer APRS message sorts before DMR", "msg:9991234,Older wait:9000 aprs:message ok 2", "ok",
	  "screen=message shows=Hello_APRS", 1, false },
	{ "A newer DMR message sorts before APRS", "aprs:message wait:1100 msg:9991234,Newer wait:9000 ok 2", "ok",
	  "screen=message shows=Newer", 1, false },
	{ "A new DMR message does not change an open APRS reply", "aprs:message ok 2 ok msg:9991234,Newer wait:9000", "ok",
	  "sent=1 aprs_to=Q4WAB-9 text=OK", 1, false },
	{ "A not in this build", "aprs:off", "ok 6 8 2", "toast=APRS:_not aprs_auto=0", 4, false },
	// The crash log and its report (docs/spec/crash-log.md): Settings > Advanced > Crash log, after the restart
	{ "C crash log from Advanced", "crash:on", "ok 7 up ok down down down " ADV_BELOW_DIAG "down ok", "screen=crash shows=Fault_3 shows=Crash_Log crash_seen=1",
	  9 + ADV_BELOW_DIAG_N, false },
	{ "C crash: Off neither asks nor sends", "crash:on wait:2500", "", "screen=home crash_sends=0 crash_seen=0", 0, false },
#if CONFIG_CRASH_REPORT	// sm00Z: the scanner build has no report to send (config/variants/scanner.mk)
	{ "C crash: Ask prompts after the restart", "crash:ask wait:2500", "", "screen=crash shows=USA?",
	  0, false },
	{ "C crash: send from the prompt", "crash:ask wait:2500", "ok", "screen=home crash_sends=1", 1, false },
	{ "C crash: not now from the prompt", "crash:ask wait:2500", "down ok", "screen=home crash_sends=0 crash_seen=1", 2,
	  false },
	{ "C crash: Auto sends without a prompt", "crash:auto wait:2500", "", "screen=home crash_sends=1 crash_seen=1", 0,
	  false },
	{ "C crash: send needs a target", "crash:on ok 7 up ok down down down " ADV_BELOW_DIAG "down ok", "1", "crash_sends=0 toast=Pick_Send_to",
	  1, false },
	{ "C crash: Send to picks a contact", "crash:on ok 7 up ok down down down " ADV_BELOW_DIAG "down ok", "2 ok", "screen=crash shows=USA", 2,
	  false },
	{ "C crash: send from the menu", "crash:on ok 7 up ok down down down " ADV_BELOW_DIAG "down ok 2 ok", "1", "crash_sends=1", 1, false },
	{ "C crash: After a crash cycles", "crash:on ok 7 up ok down down down " ADV_BELOW_DIAG "down ok", "3", "shows=Ask", 1, false },
	{ "C crash: cleared", "crash:on ok 7 up ok down down down " ADV_BELOW_DIAG "down ok", "4", "crash_have=0 shows=No_crash_recorded", 1, false },
	{ "C crash: nothing to clear", "ok 7 up ok down down down " ADV_BELOW_DIAG "down ok", "4", "toast=none shows=No_crash_recorded", 1, false },
	{ "C crash: nothing to send", "ok 7 up ok down down down " ADV_BELOW_DIAG "down ok", "1", "toast=No_crash crash_sends=0", 1, false },
	{ "C crash: a send that can't start says so", "crash:on crashtx:refuse ok 7 up ok down down down " ADV_BELOW_DIAG "down ok 2 ok", "1",
	  "toast=Can't_send crash_sends=0", 1, false },
	{ "C crash: Ask without a target asks for one", "crash:on ok 7 up ok down down down " ADV_BELOW_DIAG "down ok", "3",
	  "shows=Ask toast=Pick_Send_to_as_well", 1, false },
	{ "C crash: Auto says when the report is out", "crash:auto wait:2500", "", "toast=Crash_report_sent", 0, false },
	{ "C crash: Auto says when the report failed", "crash:auto crashtx:fail wait:2500", "",
	  "toast=Crash_report_not_sent crash_sends=1", 0, false },
	{ "C crash: Auto that can't start stays quiet", "crash:auto crashtx:refuse wait:2500", "",
	  "screen=home crash_sends=0 crash_seen=0 toast=none", 0, false },
#else
	{ "C crash: cleared (no report)", "crash:on ok 7 up ok down down down " ADV_BELOW_DIAG "down ok", "1", "crash_have=0 shows=No_crash_recorded", 1, false },
	{ "C crash: nothing to clear (no report)", "ok 7 up ok down down down " ADV_BELOW_DIAG "down ok", "1", "toast=none shows=No_crash_recorded", 1, false },
	{ "C crash: no report, no prompt after the restart", "crash:ask wait:2500", "", "screen=home crash_sends=0", 0, false },
#endif
	{ "C crash: no prompt off Home", "crash:ask ok wait:2500", "", "screen=hub crash_seen=0", 0, false },
#if CONFIG_CRASH_REPORT
	{ "C crash: the prompt once back on Home", "crash:ask ok wait:2500 back wait:100", "", "screen=crash shows=USA?", 0,
	  false },
#endif
	{ "C crash: a seen record isn't asked about", "crash:ask ok 7 up ok down down down " ADV_BELOW_DIAG "down ok long:back wait:2500", "",
	  "screen=home crash_sends=0", 0, false },
	// Digit keys while transmitting (#37)
	{ "T FM transmitting: a digit does nothing (#37)", "down pttdown", "5", "screen=home toast=none", 1, false },
	{ "T FM transmitting: a held digit does nothing (#37)", "down pttdown", "long:5", "screen=home toast=none", 1, false },
	{ "T DMR transmitting: a digit does nothing (#37)", "pttdown", "5", "screen=home toast=none", 1, false },
	// DMR data without PTT (#148): Home stays, the activity line says SENDING, a call's screen is for voice
	{ "T DMR data on the air: Home says SENDING", "", "datatx", "screen=home shows=SENDING hides=TALKING", 0, false },
	{ "T DMR data done: Home goes back", "datatx", "dataend", "screen=home hides=SENDING", 0, false },
	{ "T DMR voice: still TALKING", "", "pttdown", "shows=TALKING hides=SENDING", 1, false },
	{ "T after the transmission a digit opens Find again", "down pttdown pttup", "5", "screen=find", 1, false },
	{ "T a transmission without PTT (beacon) leaves the digits alone", "down autotx", "5", "screen=find", 1, false },
	{ "T a refused transmission (RX only) leaves the digits alone", "ok 4 down ok up up up up up up up up pttdown", "5", "zone=1 pos=9 screen=find", 1, false },
#if CONFIG_ZONE_EDIT
	// The zone editor (task-flows.md 23-26, ui.md 2.2). The radio is on channel 3, position 3 of zone 0 "Local
	// repeaters" (channels 1-16); a zone's list is "Add channel", the channels, "Zone options"
	// With zone sharing, Channel actions has Share channel to... before Remove and Zone options Share zone to... before
	// Delete zone (zone-share.md 7)
#if CONFIG_ZONE_SHARE
#define ZC_REMOVE_KEY	"6"
#define ZO_DELETE_KEY	"4"
	{ "Z share channel to... from Channel actions", "ok 4 ctx ctx", "5", "shows=Share_To zs_sends=0", 1, false },
	{ "Z the channel goes, back on the zone's list", "ok 4 ctx ctx 5", "ok",
	  "screen=zone zs_sends=1 zs_one=1 zs_zone=0 zs_pos=2", 1, false },
	{ "Z share zone to... from Zone options", "ok 4 ctx up up up up ok", "3 ok",
	  "screen=zone zs_sends=1 zs_one=0 zs_zone=0", 2, false },
#else
#define ZC_REMOVE_KEY	"5"
#define ZO_DELETE_KEY	"3"
#endif
	{ "23 move the channel in use down", "", "ok 4 ctx ctx 2", "pos=4 writes=1 toast=Position_4_of_16 screen=zchannel",
	  5, true },
	{ "23 the menu stays: the digit again moves it on", "ok 4 ctx ctx 2", "2 2", "pos=6 writes=3 toast=Position_6_of_16",
	  2, true },
	{ "23 back on the list, on the moved channel", "ok 4 ctx ctx 2", "back", "screen=zone focus=04_COUNTY_DMR", 1,
	  true },
	{ "23 move up", "ok 4 ctx", "ctx 1", "pos=2 writes=1 toast=Position_2_of_16", 2, true },
	{ "23 the first can't move up", "ok 4 ctx up up", "ctx 1", "writes=0 toast=Already_first", 2, false },
	{ "24 copy here, saved unchanged", "", "ok 4 ctx ctx 3 long:ok", "writes=2 toast=Saved_as_channel_41", 6, true },
	{ "24 the copy follows its source", "ok 4 ctx ctx 3 long:ok", "back", "screen=zone focus=04_COUNTY_DMR_2", 1,
	  true },
	{ "24 copy here opens an unsaved copy", "ok 4 ctx ctx 3", "", "screen=channel shows=COUNTY_DMR_2 writes=0", 0,
	  false },
	{ "24 copy here asks before discarding", "ok 4 ctx ctx 3", "back", "screen=discard writes=0", 1, false },
	{ "24 edit channel opens the editor", "ok 4 ctx ctx", "4", "screen=channel shows=COUNTY_DMR depth=4", 1, false },
	{ "25 add channel 20 after the channel in use", "", "ok 4 ctx 2 ok 2 0 ok",
	  "screen=zone writes=1 toast=Added_to focus=04_", 8, true },
	{ "25 add channel offers only what the zone doesn't hold", "ok 4 ctx 2", "ok", "screen=zpick count=24", 1, false },
	{ "25 remove from zone", "ok 4 ctx ctx", ZC_REMOVE_KEY, "screen=zone writes=1 toast=Removed_from_Local", 1, true },
	{ "26 copy the zone in use", "", "ok 4 ctx up up up up ok 2",
	  "screen=zones count=6 writes=1 toast=Copied_as_Local_repeater_2", 9, true },
	{ "26 rename a zone", "ok 4 ctx up up up up ok 1", "back 2 ok", "screen=zoneedit writes=1 toast=Renamed shows=repeaterA",
	  3, true },
	{ "26 delete asks first, No focused", "ok 4 ctx up up up up ok", ZO_DELETE_KEY, "screen=zonedel focus=No writes=0", 1, false },
	{ "26 delete: No keeps it", "ok 4 ctx up up up up ok " ZO_DELETE_KEY, "ok", "screen=zoneedit writes=0", 1, false },
	{ "26 delete a zone ahead of the zone in use: the radio follows", "ok 4 down down ok",
	  "ok 4 up ctx up ok " ZO_DELETE_KEY " down ok",
#if CONFIG_P25_ZONE_FOLLOW
	  "screen=zones count=5 zone=1 writes=1 toast=Deleted_Simplex",	// and the row that resumes zone following
#else
	  "screen=zones count=4 zone=1 writes=1 toast=Deleted_Simplex",
#endif
	  9, true },
	// The channel editor's Zones row: every zone, OK puts the channel in or takes it out
	{ "26 channel editor: Zones opens every zone", "ok 5 ok up up up up", "ok", "screen=chzones count=3 shows=In", 1,
	  false },
	{ "26 channel editor: Zones adds it to a zone", "", "ok 5 ok up up up up ok down ok",
	  "screen=chzones writes=1 toast=Added_to_Simplex", 10, true },
	{ "26 channel editor: Zones takes it out of one", "ok 5 ok up up up up ok", "ok",
	  "screen=chzones writes=1 toast=Removed_from_Local_repeaters", 1, true },
	{ "26 channel editor: back on the Zones row", "ok 5 ok up up up up ok down ok", "back", "screen=channel focus=Zones",
	  1, false },
	// Zones > Create New Zone (the last row): named, written empty, then focused on Zones; OK opens it
	{ "26 new zone: the last row of Zones", "ok 4", "down down down", "screen=zones focus=Create_New_Zone", 3, false },
	{ "26 new zone: named, then focused on Zones", "", "ok 4 down down down ok 2 ok",
	  "screen=zones writes=1 toast=Added_A focus=A count=6", 8, true },
	{ "26 new zone: an empty name makes none", "ok 4 down down down ok", "back", "screen=zones writes=0", 1, false },
	{ "26 new zone: its list adds channels", "ok 4 down down down ok 2 ok", "ctx", "screen=zone shows=A count=2 focus=Add_channel", 1, false },
	// Another task's zone delete (an import, through the same storage job) with a zone's screens open
	{ "26 another task deletes the open zone: its screens close", "ok 4 down ctx", "zonejob:1",
	  "screen=zones toast=That_zone_was_deleted", 0, true },
	{ "26 another task deletes the open zone: from Zone options too", "ok 4 down ctx up ok", "zonejob:1",
	  "screen=zones toast=That_zone_was_deleted", 0, true },
	{ "26 another task deletes a zone ahead: the open one stays", "ok 4 down down ctx", "zonejob:0",
	  "screen=zone toast=none shows=Hotspots", 0, true },
	{ "26 delete a zone ahead of dual watch's B: B follows its zone", "quick 7 ctx 1 zone+ zone+",
	  "ok 4 up ctx up ok " ZO_DELETE_KEY " down ok back wait:500", "dual=1 azone=0 bzone=1 writes=1", 11, true },
	{ "26 delete dual watch's B zone: B's channel is in no other zone, the watch ends", "quick 7 ctx 1 zone+",
	  "ok 4 ctx up up ok " ZO_DELETE_KEY " down ok back wait:500", "dual=0 zone=1 writes=1 toast=Dual_watch_off", 11, true },
#endif
#if CONFIG_VFO_FM || CONFIG_VFO_DMR
	// Find's Tune VFO row (#275): the digits as VFO entry reads them, inside a band only, first after a channel number
	{ "12 a frequency typed on Home tunes the VFO", "", "4 6 3 2 5 0 ok", "vfo=1 freq=463250000 screen=home", 7, false },
	{ "F the Tune VFO row", "", "1 4 6 5 2", "screen=find focus=Tune_VFO_to_146.520", 5, false },
	{ "F no Tune VFO row outside the bands", "", "5 2 3 4 5 6", "screen=find hides=Tune_VFO", 6, false },
	{ "F no Tune VFO row for too few digits", "", "4 4", "screen=find hides=Tune_VFO", 2, false },
	{ "F a channel number still comes first", "", "1 2", "screen=find focus=Ch_12 hides=Tune_VFO", 2, false },
#endif
#if CONFIG_CONTACT_EDIT
	// The contact editor (ui.md 2.4). 9999876 is no contact: Find lists the talkgroup, the private call, then Create
	// contact; 7 digits start it on a person
	{ "C create a contact from Find", "", "9 9 9 9 8 7 6 " FIND_TO_NEW " ok",
	  "screen=contactedit shows=New_Contact shows=Private shows=9999876", 10, false },
	{ "C a contact's ID in Find: no create row", "", "9 9 9 1 2 3 4", "screen=find hides=Create_contact", 7, false },
	{ "27 a typed ID saved as a contact", "", "9 9 9 9 8 7 6 " FIND_TO_NEW " ok long:ok",
	  "screen=home writes=1 toast=Saved_contact_9999876", 11, true },
	{ "27 the last caller saved as a contact", "call:9991999,91,g wait:11000", "ctx 7 long:ok",
	  "screen=actions writes=1 toast=Saved_contact_9991999", 3, true },
#if CONFIG_RX_ONLY
	// sm00Z: the same in the listen-only build, whose actions list has no send rows: the row by its name
	// sm00Z: what the texts and keys that spoke of talking do now
	{ "listen-only: Find offers the talk group and a new contact", "", "9 9 9 9 8 7 6", "shows=Listen_to_TG hides=Private_call hides=PTT", 7, false },
	{ "listen-only: the Pick talk group key on a trunked channel", "p25t:2 wait:100", "tt", "screen=talkgroups", 1, false },
	{ "listen-only: hold # on a trunked channel", "p25t:2 wait:100", "long:ctx", "screen=talkgroups", 1, false },
	{ "listen-only: no Power or VOX tile, and their keys do nothing", "", "quick 1 6", "screen=quick toast=none hides=Power hides=VOX", 3, false },
	{ "27 listen-only: the last caller saved as a contact", "call:9991999,91,g wait:11000", "ctx to:Save_as_contact ok long:ok",
	  "writes=1 toast=Saved_contact_9991999", 3, true },
#endif
	{ "C the saved contact is found", "9 9 9 9 8 7 6 " FIND_TO_NEW " ok long:ok", "9 9 9 9 8 7 6",
	  "screen=find focus=9999876_9999876 hides=Create_contact", 7, true },
	{ "C the type flips", "9 9 9 9 8 7 6 " FIND_TO_NEW " ok", "down down ok", "shows=Talkgroup hides=Private", 3, false },
	{ "C a short number starts as a talkgroup", "", "8 8 8 8 " FIND_TO_NEW " ok", "screen=contactedit shows=TG_8888 shows=Talkgroup",
	  7, false },
	{ "C the timeslot steps", "9 9 9 9 8 7 6 " FIND_TO_NEW " ok", "up up ok", "shows=TS_1", 3, false },
	{ "C an ID typed in", "9 9 9 9 8 7 6 " FIND_TO_NEW " ok", "down ok 5 5 5 ok", "shows=555 hides=9999876_", 6, false },
	{ "C a contact twice is refused", "9 9 9 9 8 7 6 " FIND_TO_NEW " ok", "down ok 9 9 9 1 2 3 4 ok long:ok",
	  "toast=Already_a_contact:_Q1ABC_Joe writes=0", 11, false },
	{ "C Back asks before discarding", "9 9 9 9 8 7 6 " FIND_TO_NEW " ok", "back", "screen=discard shows=new_contact", 1, false },
	{ "C discard goes back to Find", "9 9 9 9 8 7 6 " FIND_TO_NEW " ok back", "down ok", "screen=find writes=0", 2, false },
	{ "C the name by text entry", "9 9 9 9 8 7 6 " FIND_TO_NEW " ok", "ok", "screen=text", 1, false },
	// Contacts' first row is New contact: the editor starts empty, on a talkgroup, and a save goes back to Contacts
	{ "C New contact in Contacts", "", "ok 1 ok", "screen=contactedit shows=New_Contact shows=Talkgroup", 3, false },
	{ "C a new contact needs a name", "ok 1 ok", "down ok 9 9 9 ok long:ok", "toast=Give_it_a_name_first writes=0", 7,
	  false },
	{ "27 a contact made in Contacts", "", "ok 1 ok ok 2 ok down ok 9 9 9 ok long:ok",
	  "screen=contacts writes=1 toast=Saved_contact_A", 13, true },
	{ "C Contacts lists the new contact", "ok 1 ok ok 2 ok down ok 9 9 9 ok long:ok", "9 9 9",
	  "screen=contacts shows=TG_999", 3, true },
	// A caller who isn't a contact: Save as contact is item 7 of the actions, and they show In contacts after
	{ "C save a caller as a contact", "call:9991999,91,g wait:11000 ctx", "7", "screen=contactedit shows=9991999", 1,
	  false },
	{ "C saved from the actions, back on them", "call:9991999,91,g wait:11000 ctx 7", "long:ok",
	  "screen=actions shows=In_contacts writes=1", 1, true },
	// A talkgroup not saved: Save as contact is item 4
	{ "C save a talkgroup as a contact", "9 9 9 9 8 7 6 ctx", "4", "screen=contactedit shows=TG_9999876 shows=Talkgroup",
	  1, false },
#endif
#if CONFIG_ZONE_EDIT && CONFIG_ZONE_SHARE
	// Share To a station that isn't a contact: the digits typed as an ID, private first (zone-share.md 7)
	{ "Z share to a typed ID", "ok 4 ctx ctx 5", "9 9 9 9 8 7 6", "shows=Private_ID_9999876 shows=TG_9999876", 7, false },
	{ "Z the channel goes to the typed ID, via the channel's frequency", "ok 4 ctx ctx 5 9 9 9 9 8 7 6", "ok",
	  "screen=zone zs_sends=1 toast=Sending_to_9999876_via_453.625", 1, false },
	{ "Z after a send by name the zone's list isn't filtered", "ok 4 ctx ctx 5 2 2 5 4", "ok",
	  "screen=zone zs_sends=1 hides=Find:_2254", 1, false },
	{ "Z a share from an FM channel is refused", "up ok 4 ctx ctx 5", "ok", "zs_sends=0 toast=Go_to_a_DMR", 1, false },
#endif
};

// GD-77 key map on its 128x64 monochrome screen only (it has the Left / Right arrow keys)
static const flow_t flows_mono[] = {
	LONG_MESSAGE_FLOWS
	{ "2 Right steps to the next zone on Home", "", "right", "zone=1 screen=home", 1, false },
	{ "2 Left steps back a zone", "right", "left", "zone=0 screen=home", 1, false },
	// The talk line on the smallest display (#336): an icon, not "PTT->" or "Reply->", so the label keeps its room
	{ "2 the talk line: an arrow, no PTT word", "", "", "screen=home shows=TG_3100_USA hides=PTT", 0, false },
	{ "4 reply window: a long label is cut, not dropped", "call:3101234,201,g", "", "shows=TG_201_Main_O hides=Reply", 0, false },
	// The side key's TG name / number (Settings > Display > Talkgroup name first): the name leads. The choice is saved:
	// the next flow restarts the radio with it and turns it back off
	{ "4 a side key puts the TG name first", "call:3101234,201,g", "labelkey",
	  "shows=Main_Ops hides=TG_201_Main toast=Talkgroup_name_first", 1, false },
	{ "4 kept, and pressed again: the number first", "labelkey reboot call:3101234,201,g", "labelkey",
	  "shows=TG_201_Main toast=Talkgroup_number_first", 1, false },
#if CONFIG_UI_COLOR
	{ "S theme on a monochrome screen: dimmed", "", "ok 7 2 down down ok", "toast=Colors_are_for set7=0", 6, false },
	{ "S highlight color on a monochrome screen: dimmed", "", "ok 7 2 down down down ok",
	  "toast=Colors_are_for set61=0", 7, false },
	{ "S filled status bar on a monochrome screen: dimmed", "", "ok 7 2 down down down down ok",
	  "toast=Colors_are_for set62=1", 8, false },	// unchanged: on by default
#else
	{ "S no color rows on a monochrome screen", "", "ok 7 2", "hides=Theme hides=Highlight hides=Filled", 3, false },
#endif
};

// The ends of the longest lists (sm00Z: a codeplug store's are longer), and the last row before a gap
#if CONFIG_CPSTORE
#define LAST_CONTACT	"10000"
#define LAST_CONTACT_2	"9998"
#define LAST_CHANNEL	"4000"
#define LAST_CHANNEL_2	"3998"
#else
#define LAST_CONTACT	"1024"
#define LAST_CONTACT_2	"1022"
#define LAST_CHANNEL	"1024"
#define LAST_CHANNEL_2	"1022"
#endif

// DM-1701 key map only: the top side key, long waits
static const flow_t flows_k[] = {
	LONG_MESSAGE_FLOWS
	// Dual watch on the side keys: SK2 is A/B pressed, Dual watch held; P1 / P2 (zones) and the knob act on the
	// selected channel
	{ "11 dual watch: SK2 pressed is A/B", "quick 7 ctx 3 5 ok", "sk2", "dual=1 sel=B", 1, false },
		{ "11 dual watch: SK2 pressed with the watch off", "", "sk2", "dual=0 toast=Turn_on_dual_watch_first", 1, false },
		{ "11 dual watch: SK2 held starts it", "quick 7 ctx 3 5 ok back back", "long:sk2", "dual=1 sel=A bpos=5", 1, false },
		{ "11 dual watch: SK2 held stops it", "quick 7 ctx 3 5 ok", "long:sk2", "dual=0", 1, false },
		{ "11 dual watch: P2 moves the selected", "quick 7 ctx 3 5 ok", "user4", "dual=1 azone=1", 1, false },
		{ "11 dual watch: P1 moves the selected", "quick 7 ctx 3 5 ok", "user1", "dual=1 azone=2", 1, false },
		{ "11 dual watch: Up/Down on zone, the knob still steps", "ok 7 8 down down ok long:back quick 7 ctx 3 5 ok", "enc+",
	  "dual=1 azone=0 apos=4", 1, false },
#if CONFIG_UI_COLOR
	{ "S theme light (color screens)", "", "ok 7 2 down down ok", "set7=1", 6, false },
	{ "S highlight color red (the first after Default)", "", "ok 7 2 down down down ok", "set61=1", 7, false },
	{ "S filled status bar off (on by default)", "", "ok 7 2 down down down down ok", "set62=0", 8, false },
#else
	// Built without CONFIG_UI_COLOR: Display has no color rows; the third row is Large text
	{ "S no color rows in this build", "", "ok 7 2", "hides=Theme hides=Highlight hides=Filled", 3, false },
	{ "S large text is the third row", "", "ok 7 2 down down ok", "set8=1", 6, false },
#endif
#if CONFIG_SUBTONE && CONFIG_CHANNEL_EDIT
#if !CONFIG_RX_ONLY	// sm00Z: a transmit row, hidden in the listen-only build
	{ "E TX tone spinner, the knob", "ok 5 up up ok down down down down down down down down down", "ok enc+ enc+ ok",
	  "shows=107.2", 4, false },
#endif
#endif
	{ "E emergency: hold the top key", "", "long:emerg", "toast=EMERGENCY_sent", 1, false },
	{ "E emergency: hold again cancels", "long:emerg", "long:emerg", "toast=Emergency_canceled", 1, false },
	{ "E top key short: power", "", "user3", "power=5", 1, false },
	// Side keys (Settings > Keys rows 4-9, core/input/keyassign.h; set42 = side key 1 ... set47 = top key hold)
	{ "K side key 1: the next choice", "ok 7 8", "down down down ok", "set42=1 shows=Nothing", 4, false },
#if CONFIG_FM_TX_TONES
	{ "K side key 1: tone burst", "ok 7 8 down down down ok ok ok ok ok ok ok ok ok", "ok",
	  "set42=18 shows=Tone_burst", 1, false },
#endif
	{ "K side key 1: monitor", "ok 7 8 down down down ok", "ok", "set42=2", 1, false },
	{ "K side key 1 hold while it monitors (DMR)", "ok 7 8", "down down down down ok", "set43=1", 5, false },
	{ "K side key 1 hold once it doesn't", "ok 7 8 down down down ok down", "ok", "set43=1", 1, false },
	{ "K side key 2 hold", "ok 7 8", "down down down down down down ok", "set45=1", 7, false },
	{ "K top key hold: emergency after scan", "ok 7 8 up ok ok ok ok ok ok", "ok", "set47=8 shows=Emergency", 1,
	  false },
	{ "K top key hold: copy to VFO", "ok 7 8 up ok ok ok ok ok ok ok ok ok", "ok", "set47=14 shows=Copy_to_VFO", 1,
	  false },
	{ "K top key hold: VFO/Channel after copy to VFO", "ok 7 8 up ok ok ok ok ok ok ok ok ok ok", "ok",
	  "set47=17 shows=VFO/Channel", 1, false },
	{ "K top key hold: call back last", "ok 7 8 up ok ok ok ok ok ok ok ok ok ok ok", "ok", "set47=12 shows=Call_back",
	  1, false },
	{ "K top key hold wraps to default", "ok 7 8 up ok ok ok ok ok ok ok ok ok ok ok ok ok ok ok"
#if CONFIG_DMR_REPLAY || CONFIG_CALL_RECORD
	  " ok"
#endif
	  " ok ok"	/* W2WFP's night mode and scan list / zone, then Bright / Dark mode with the styles */
#if CONFIG_W2_STYLES
	  " ok"
#endif
#if CONFIG_APRS_MAP
	  " ok"	/* N2UGS: APRS Map */
#endif
#if CONFIG_P25_ZONE_FOLLOW
	  " ok"	/* sm00Z: Resume zone follow */
#endif
#if CONFIG_P25_TRUNK
	  " ok"	/* sm00Z: Hold talk group */
#endif
#if CONFIG_LATCH_KEYS
	  " ok ok"	/* sm00Z: Scan skip, Monitor toggle */
#endif
	  , "ok", "set47=0", 1,
	  false },
	{ "K top key hold: TG name / number after call back", "ok 7 8 up ok ok ok ok ok ok ok ok ok ok ok ok", "ok",
	  "set47=19 shows=TG_name", 1, false },
	{ "K W2WFP night mode key", "", "nightkey", "shows=Night_mode_on", 1, false },
	{ "K W2WFP night mode works locked", "long:quick", "nightkey", "shows=Night_mode_on", 1, false },
	{ "K a key set to power", "", "powerkey", "power=5", 1, false },
	{ "K a key set to power, long", "", "long:powerkey", "power=5", 1, false },
	{ "K a key set to the next zone", "", "zone+", "zone=1", 1, false },
	{ "K a key set to the previous zone", "", "zone-", "zone=2", 1, false },
	{ "K a key set to scan, from a menu", "ok 7", "scankey", "scanning=1", 1, false },
	// VFO/Channel (KEYFN_VFO_TOGGLE) sends what a VFO/MR key does, on a press or a long press, on any screen
	{ "K a key set to VFO/Channel", "", "vfokey", "vfo=1 toast=VFO", 1, false },
	{ "K a key set to VFO/Channel, back", "vfokey", "vfokey", "vfo=0 toast=Back_to_channels", 1, false },
	{ "K a key set to VFO/Channel, long", "", "long:vfokey", "vfo=1 toast=VFO", 1, false },
	{ "K a key set to VFO/Channel, long, back", "vfokey", "long:vfokey", "vfo=0 toast=Back_to_channels", 1, false },
	{ "K a key set to VFO/Channel, from a menu", "ok 7", "vfokey", "vfo=1", 1, false },
	{ "K talk target on a long press", "", "long:tt", "screen=picker", 1, false },
	// The picker's last row, Select contact..., opens Contacts: every contact, PTT, OK and hold OK as in the picker
	{ "C Select contact in the picker", "", "tt up", "screen=picker focus=Select_contact", 2, false },
	{ "C Select contact opens Contacts", "tt up", "ok", "screen=contacts", 1, false },
#if CONFIG_RX_ONLY	// sm00Z: a receive-only radio's OK on a contact opens its actions (priority, lock out)
	{ "C a contact picked from there", "tt up ok", "9 6 7 5 3 ok", "screen=actions", 6, false },
#else
	{ "C a contact picked from there", "tt up ok", "9 6 7 5 3 ok", "screen=home talk=91 toast=Talking_to", 6, false },
#endif
	// An untyped list goes past the filter's 128 kept rows to its end (693 contacts, with gaps), and back up
	{ "C a long list reaches its end", "contacts:full ok 1", "up", "screen=contacts focus=Long_" LAST_CONTACT, 1, false },
	{ "C a long list steps back past a gap", "contacts:full ok 1 up", "up", "focus=Long_" LAST_CONTACT_2, 1, false },
	{ "C a long list wraps through its top", "contacts:full ok 1 up", "down up", "focus=Long_" LAST_CONTACT, 2, false },
	// Past the 127 rows the filter keeps, one slot is a cursor stepped over the raw rows: back into the kept rows and
	// out again, and a codeplug write (the list rebuilt) under a focus past them
#define UP40	"up up up up up up up up up up up up up up up up up up up up up up up up up up up up up up up up up up up up up up up up"
#define DOWN40	"down down down down down down down down down down down down down down down down down down down down down down down down down down down down down down down down down down down down down down down down"
	{ "C a long list steps back into the kept rows", "contacts:220 ok 1 up", UP40, "focus=Long_160", 40, false },
	{ "C and out of them to its end", "contacts:220 ok 1 up " UP40, DOWN40, "focus=Long_220", 40, false },
	// A further key looks only at the rows found so far and past the last of them; a codeplug write looks at them all
	{ "C keys narrow a long list, its first", "contacts:full ok 1", "1 6 0", "focus=Long_160", 3, false },
	{ "C keys narrow a long list, its last", "contacts:full ok 1", "5 6 6 4 up", "focus=Long_221", 5, false },
	{ "C the same rows after a write", "contacts:full ok 1 5 6 6 4 up", "cpwrite wait:1000", "focus=Long_221", 0, false },
	{ "C a key taken back", "contacts:full ok 1 1 6 0", "back back 7 3", "focus=Long_173", 4, false },
	{ "C a long list rebuilt past the kept rows", "contacts:full ok 1 up", "cpwrite wait:1000",
	  "screen=contacts focus=Long_" LAST_CONTACT, 0, false },
	// The same for channels (696 with gaps), whose list reads the names a block at a time and steps over the in-use map
	{ "C a long channel list reaches its end", "channels:full ok 5", "up up up up", "screen=channels focus=" LAST_CHANNEL "_Far_" LAST_CHANNEL,
	  4, false },
	{ "C a long channel list steps back past a gap", "channels:full ok 5 up up up up", "up", "focus=" LAST_CHANNEL_2 "_Far_" LAST_CHANNEL_2, 1,
	  false },
	{ "C a long channel list finds one far down", "channels:full ok 5", "1 0 0 0", "screen=channels count=1", 4, false },
	{ "C a long channel list keeps the first matches", "channels:full ok 5", "3 2 7",
	  "screen=channels count=128 focus=41_Far_41", 3, false },
	{ "25 add channel: a long list to its end", "channels:full ok 4 ctx 2", "ok up", "screen=zpick focus=" LAST_CHANNEL "_Far_" LAST_CHANNEL, 2,
	  false },
	{ "K monitor key on DMR: digital monitor", "", "mon", "hearall=1 toast=Digital_monitor_on", 1, false },
	{ "K DMR monitor shows received slot and color code", "mon wait:4000 rx:9991234,3100,g",
	  "rxmeta:2,7", "shows=TS2_CC7 shows=TG_3100", 0, false },
	{ "K monitor key on DMR, again: off", "mon", "mon", "hearall=0 toast=Digital_monitor_off", 1, false },
#if CONFIG_P25
	// P25 and NXDN have digital monitor too (every NAC or RAN, every call): the same key, toast, chip and quick tile
	{ "K monitor key on P25: digital monitor", "p25 dlmode:p25", "mon", "hearall=1 toast=Digital_monitor_on", 1, false },
	// (on a small panel the toast covers the chips for a moment)
	{ "K P25 digital monitor: the DMon chip", "p25 dlmode:p25 mon wait:4000", "", "hearall=1 shows=DMon", 0, false },
	{ "K monitor key on P25, again: off", "p25 dlmode:p25 mon wait:4000", "mon wait:4000", "hearall=0 hides=DMon", 1,
	  false },
	{ "K P25 monitor shows received NAC and TG", "p25 dlmode:p25 mon wait:4000",
	  "p25rx:3101234,3100,e", "shows=NAC_2A7_TG_3100", 0, false },
	{ "K P25 quick tile 5 is digital monitor", "p25 dlmode:p25", "quick 5", "hearall=1 toast=Digital_monitor_on", 2,
	  false },
#endif
#if CONFIG_NXDN
	{ "K monitor key on NXDN: digital monitor", "nxdn dlmode:nxdn", "mon", "hearall=1 toast=Digital_monitor_on", 1, false },
	{ "K NXDN digital monitor: the DMon chip", "nxdn dlmode:nxdn mon wait:4000", "", "hearall=1 shows=DMon", 0, false },
	{ "K NXDN monitor shows the received RAN and TG", "nxdn dlmode:nxdn mon wait:4000",
	  "nxdnrx:22,3100", "shows=RAN_22_TG_3100", 0, false },
#endif
	{ "K a key set to key lock", "", "lockkey", "locked=1", 1, false },
	{ "K key lock unlocks too", "lockkey", "lockkey", "locked=0", 1, false },
	{ "K call back: the last talkgroup", CALLER, "cbkey ptt", "txid=91 txpriv=0", 2, false },
	{ "K call back: nothing heard", "", "cbkey", "toast=No_calls", 1, false },
	// The volume key of a radio without a knob (UI_FEAT_VOLUME, "softvol"): the editor, the encoder / Up / Down, the ends
	{ "V volume key opens the editor", "softvol", "volkey", "screen=volume vol=8", 1, false },
	{ "V volume up and down", "softvol volkey", "up up down", "vol=9 screen=volume", 3, false },
	{ "V volume stops at the top", "softvol volkey", "up up up up up up up up up up", "vol=16", 10, false },
	{ "V volume down to mute", "softvol volkey", "down down down down down down down down", "vol=0", 8, false },
	{ "V volume stops at mute", "softvol volkey", "down down down down down down down down down down", "vol=0", 10, false },
	{ "V volume OK closes it", "softvol volkey up", "ok", "screen=home vol=9", 1, false },
	{ "V volume BACK closes it", "softvol volkey up", "back", "screen=home vol=9", 1, false },
	{ "V volume key again closes it", "softvol volkey up", "volkey", "screen=home vol=9", 1, false },
	{ "V volume closes after a pause", "softvol volkey", "up wait:3500", "screen=home vol=9", 1, false },
	{ "V volume stays while keys come", "softvol volkey", "up wait:2000 up wait:2000", "screen=volume vol=10", 2, false },
	{ "V volume from a menu, back returns to it", "softvol ok", "volkey back", "screen=hub", 2, false },
	{ "V a knob radio: no editor", "", "volkey", "screen=home toast=Volume:_use", 1, false },
	{ "V volume is in Settings > Sound", "softvol ok 7", "ok", "shows=Volume", 1, false },
	// A volume knob the MCU reads ("knob:<percent>"): Settings > Key lock > Knob when locked, on by default
	{ "V knob: the option is in Settings > Key lock", "knob:50 ok 7 9", "down down", "focus=Knob_when_locked", 2, false },
	{ "V knob: no option without a knob", "ok 7 9", "down down", "focus=Auto_lock", 2, false },
	{ "V knob: on, locking holds nothing", "knob:50", "long:lockkey", "locked=1 volhold=0", 1, false },
	{ "V knob: on, a turn while locked sets the level and shows the bar", "knob:50 long:lockkey wait:3000", "knob:75",
	  "toast=none volhold=0 volbar=12", 0, false },
	{ "V knob: off, locking holds the level", "knob:50 ok 7 9 down down ok long:back", "long:lockkey",
	  "locked=1 volhold=1", 1, false },
	{ "V knob: off, a turn while locked gives the unlock hint and no bar",
	  "knob:50 ok 7 9 down down ok long:back long:lockkey wait:3000", "knob:75",
	  "toast=Keys_locked volhold=1 volbar=-1", 0, false },
	{ "V knob: off, unlocking lets go", "knob:50 ok 7 9 down down ok long:back long:lockkey", "long:lockkey",
	  "locked=0 volhold=0", 1, false },
	{ "V knob: off, unlocked, a turn shows no hint", "knob:50 ok 7 9 down down ok long:back", "knob:70",
	  "toast=none volhold=0", 0, false },
	{ "K locked: the channel knob does nothing", "lockkey", "enc+", "pos=3 screen=home toast=Keys_locked", 1, false },
	{ "K locked: call back is ignored", CALLER "lockkey", "cbkey", "talk=3100 toast=Keys_locked", 1, false },
	{ "K unlocked again: call back works", CALLER "lockkey lockkey", "cbkey", "talk=91 toast=Talking_to", 1, false },
	{ "K call back: a private call talks to the caller", "call:9991234,1,p wait:11000", "cbkey ptt",
	  "txid=9991234 txpriv=1", 2, false },
	{ "K call back: a caller in Contacts by its saved name", "call:9991234,1,p wait:11000", "cbkey",
	  "talk=9991234 toast=Talking_to_Q1ABC_Joe", 1, false },
	{ "K call back: a caller not in Contacts by its ID", "call:9999999,1,p wait:11000", "cbkey ptt",
	  "txid=9999999 txpriv=1", 2, false },
	{ "K call back: a group call names its talkgroup", CALLER, "cbkey", "talk=91 toast=Talking_to", 1, false },
	{ "K call back on FM: DMR only, nothing changes", CALLER "down", "cbkey", "talk=3100 toast=Call_back:_DMR", 1,
	  false },
	{ "K call back skips what we sent", CALLER "ptt wait:3000", "cbkey", "talk=91 toast=Talking_to", 1, false },
	{ "K call back: only our own call so far", "ptt wait:3000", "cbkey", "toast=No_calls", 1, false },
	{ "H hold # opens the talk target picker", "", "long:ctx", "screen=picker", 1, false },
	{ "H DMR dial bypasses Find's channel matches", "", "long:ctx 2",
	  "screen=dmr-dial query=2 shows=Talk_to_TG_2 shows=Private_call_2 hides=Ch_2", 2, false },
	{ "H DMR dial: one-shot unsaved group", "", "long:ctx 2 ptt", "txid=2 txpriv=0 writes=0", 3, false },
	{ "H DMR dial: named group", "", "long:ctx 9 1", "screen=dmr-dial shows=World", 3, false },
	{ "H DMR dial: named private contact", "", "long:ctx 9 9 9 1 2 3 4 down",
	  "screen=dmr-dial focus=Private_call_9991234 shows=Q1ABC", 9, false },
	{ "H DMR dial: one-shot private reflector ID", "", "long:ctx 4 0 0 1 down ptt",
	  "txid=4001 txpriv=1 writes=0", 7, false },
	{ "H DMR dial: long OK is temporary", "", "long:ctx 9 1 long:ok",
	  "screen=home talk=91 writes=0", 4, false },
	{ "H DMR dial: Back restores the channel default", "long:ctx 9 ok", "back",
	  "screen=home talk=3100 temporary=0 writes=0", 1, false },
	{ "H DMR dial: invalid number and correction", "", "long:ctx 1 6 7 7 7 2 1 5 expect:hides=Talk_to_TG back",
	  "screen=dmr-dial query=1677721 shows=Talk_to_TG", 10, false },
	{ "H DMR dial: picker row opens dial without digits", "", "tt up up ok",
	  "screen=dmr-dial count=0 shows=Enter_1", 4, false },
	{ "H DMR dial: returning to Find keeps its query", "", "2 long:ctx 9 back back",
	  "screen=find query=2", 5, false },
	{ "H hold # on FM: DMR only", "down", "long:ctx", "screen=home toast=Talk_target:_DMR", 1, false },
	{ "H FM monitor held: the pill says RX, MON stays", "down", "mondown", "shows=RX shows=MON", 1, false },
	{ "H FM monitor released: IDLE again", "down mondown", "monup", "shows=IDLE hides=MON", 0, false },
	{ "H DMR monitor: digital monitor, the pill stays IDLE", "", "mon", "shows=IDLE", 1, false },
	// The encoder: forward = the next channel on Home, the next row down a list, the next quick tile; back = up
	{ "N encoder: next channel", "", "enc+", "pos=4 screen=home", 1, false },
	{ "N encoder: previous channel", "", "enc-", "pos=2 screen=home", 1, false },
	{ "N Up/Down on zone: the knob still steps the channel", "ok 7 8 down down ok long:back", "enc+",
	  "zone=0 pos=4 screen=home", 1, false },
	{ "N Up/Down on zone: Up steps the zone", "ok 7 8 down down ok long:back", "up", "zone=1 screen=home", 1, false },
	{ "N Up/Down on talk target: the knob still steps the channel", "ok 7 8 down down ok ok long:back", "enc+",
	  "talk=3100 pos=4 screen=home", 1, false },
	{ "N encoder: down a list", "ok", "enc+ enc+", "focus=Recent", 2, false },
	{ "N encoder: back up a list", "ok enc+ enc+", "enc-", "focus=Messages", 1, false },
#if CONFIG_P25_TRUNK
	{ "N encoder: wraps up to the last row", "ok", "enc-", "focus=Priority", 1, false },	// sm00Z: Systems, Priority last
#else
	{ "N encoder: wraps up to the last row", "ok", "enc-", "focus=Settings", 1, false },
#endif
	{ "N encoder: a number goes up", "ok 7 2 ok", "enc+", "focus=Brightness", 1, false },
	{ "P auto power off warns", "ok 7 7 down ok long:back", "wait:1741000", "banner=Switching_off poweroff=0", 0,
	  false },
	{ "P auto power off", "ok 7 7 down ok long:back", "wait:1801000", "poweroff=1", 0, false },
	{ "P a key keeps it on", "ok 7 7 down ok long:back wait:1700000", "up wait:200000", "poweroff=0", 1, false },
	{ "P the knob holds it", "ok 7 7 down ok long:back wait:1801000", "offfailed", "poweroff=0 softoff=1", 0,
	  false },
	{ "P soft off wakes on a key", "ok 7 7 down ok long:back wait:1801000", "offfailed up", "softoff=0 poweroff=0", 1,
	  false },
};

// Few-key radios (7.5): fallbacks
static const flow_t flows_f[] = {
	{ "F next channel", "", "up", "pos=4", 1, false },
	{ "F quick settings (long OK)", "", "long:ok", "screen=quick", 1, false },
	{ "F last caller (Hub item 0)", CALLER, "ok ok ptt", "txid=91", 3, false },
	{ "F zone", "", "ok down down down down ok down ok", "zone=1", 8, false },
	// A key set to key lock on a key map with no QUICK: long Back still unlocks as well
	{ "F a key set to key lock", "", "lockkey", "locked=1 toast=Keys_locked", 1, false },
	{ "F a key set to key lock, long", "", "long:lockkey", "locked=1", 1, false },
	{ "F key lock unlocks", "lockkey", "lockkey", "locked=0 toast=Keys_unlocked", 1, false },
	{ "F key lock unlocks on a long press", "lockkey", "long:lockkey", "locked=0", 1, false },
	{ "F locked: long Back unlocks", "lockkey", "long:back", "locked=0", 1, false },
	{ "F locked: call back is ignored", CALLER "lockkey", "cbkey", "talk=3100 toast=Keys_locked", 1, false },
#if CONFIG_CHANNEL_EDIT
	// Text entry without a keypad (ui.md 2.1): Down steps the last character, OK adds one, long OK keeps; long OK on
	// the channel saves
	{ "F text entry by Up / Down", "ok down down down down down ok ok ok", "down ok long:ok",
	  "screen=channel shows=COUNTY_DMQQ", 3, false },
	{ "F long OK saves the channel", "ok down down down down down ok ok ok down ok long:ok", "long:ok",
	  "writes=1 toast=Saved_channel_3", 1, true },
#endif
	// No programmable keys: the Keys group ends at its three general rows (ui.md 3.1)
#if CONFIG_P25_TRUNK
	{ "F no key rows without keys", "ok up up up ok " FKEYS_UP "up up up up up ok", "down down down", "focus=Long hides=Key_1", 3, false },
#else
	{ "F no key rows without keys", "ok up ok " FKEYS_UP "up up up up up ok", "down down down", "focus=Long hides=Key_1", 3, false },
#endif
#if CONFIG_ZONE_EDIT
	// No CONTEXT: long OK opens a zone's list in Zones and Channel actions in the list (information-architecture 7.5)
	{ "F 23 move the channel in use down", "", "ok down down down down ok long:ok long:ok down ok",
	  "pos=4 writes=1 toast=Position_4_of_16", 10, true },
#endif
};

// The MD-9600's front panel alone on its 128x64 screen (information-architecture.md 7.4): no digits, P1 / P2 as QUICK /
// CONTEXT and named so in the hints, the encoder, P3 / P4 / the orange key as side keys
static const flow_t flows_p[] = {
	{ "P next channel", "", "up", "pos=4", 1, false },
	{ "P next channel by the knob", "", "enc+", "pos=4", 1, false },
	{ "P hints name P1, not *", "", "", "shows=P1_Quick", 0, false },
	{ "P quick settings on P1", "", "quick", "screen=quick", 1, false },
	{ "P key lock on a long P1", "", "long:quick", "locked=1", 1, false },
	{ "P key unlock on a long P1", "long:quick", "long:quick", "locked=0", 1, false },
	{ "P call back on P2", CALLER, "ctx ptt", "txid=91", 2, false },
	{ "P radio check last caller", CALLER, "ctx down down down ok", "checks=1", 5, false },
	{ "P one-shot talk group on P4", "", "tt down ptt", "txid=91 txpriv=0", 3, false },
};
// Side keys only (no QUICK, no Back): no key can unlock, so auto lock never locks; a side key set to key lock still
// locks and unlocks
static const flow_t flows_s[] = {
	{ "S auto lock without an unlock key", "autolock:30", "wait:31000", "locked=0", 0, false },
	{ "S a side key set to key lock", "autolock:30", "lockkey", "locked=1", 1, false },
	{ "S the side key unlocks", "lockkey", "lockkey", "locked=0", 1, false },
};

#if CONFIG_W2_STYLES
// W2WFP display styles (w2wfp.md 30), on the 16-color 240x320 panel: each style's Home, its call states, the received
// emergency, the fallback to the standard Home in the themes a style doesn't take, and the Bright / Dark mode key
#define W2_P25	"p25 chkind:3,p25,OPS_1 dlpos:3 dlmode:p25 wait:300 "
#define W2_DARK	"theme:dark "
static const flow_t flows_w2[] = {
	{ "W2 Tactical Home: preset, protocol, NAC and TG", W2_DARK "style:tactical " W2_P25, "",
	  "screen=home shows=PRESET_03 shows=P25 shows=NAC_293 shows=TG_1", 0, false },
	{ "W2 Tactical Home: a call", W2_DARK "style:tactical " W2_P25, "p25rx:3101234,101",
	  "screen=home shows=RX shows=ID_3101234 shows=TG_101", 0, false },
	{ "W2 Tactical simple: no preset, protocol or TG", W2_DARK "w2home style:tactical " W2_P25, "p25rx:3101234,101",
	  "screen=home shows=ID_3101234 hides=PRESET hides=TG_101 hides=NAC", 0, false },
	{ "W2 Tactical Home: transmitting", W2_DARK "style:tactical " W2_P25, "pttdown", "screen=home shows=TX", 1, false },
	{ "W2 Tactical simple: the last caller", W2_DARK "w2home style:tactical w2opt:4 " W2_P25 "w2name:3101234,Engine_4 p25rx:3101234,101 wait:500 p25rxend",
	  "wait:300", "screen=home shows=LAST:_ENGINE_4", 0, false },
	{ "W2 Modern Home: channel and zone centered", W2_DARK "style:modern " W2_P25, "",
	  "screen=home centered=OPS_1 hides=PRESET", 0, false },
	{ "W2 Tactical menus: the main menu in the style", W2_DARK "style:tactical " W2_P25, "ok",
	  "screen=hub shows=Contacts", 1, false },
	{ "W2 Tactical menus: Settings in the style", W2_DARK "style:tactical " W2_P25, "ok 7",
	  "screen=*", 2, false },
	{ "W2 Modern menus: the main menu in the style", W2_DARK "style:modern " W2_P25, "ok",
	  "screen=hub shows=Contacts", 1, false },
	{ "W2 Modern menus: Bright mode's contacts", "theme:light style:modern " W2_P25, "ok 1",
	  "screen=*", 2, false },
	// W2WFP (w2wfp.md 33): the menus' status strip and soft keys in the style, and the style set from the radio
	{ "W2 Tactical menus: the style's status strip", W2_DARK "style:tactical " W2_P25, "ok",
	  "screen=hub shows=PT shows=BAT_84% hides=IDLE", 1, false },
	{ "W2 Modern menus: a call's chip in the strip", "theme:light style:modern " W2_P25, "p25rx:3101234,101 ok",
	  "screen=hub shows=RX hides=IDLE", 1, false },
	{ "W2 menus: Display style set on the radio", "theme:light style:modern " W2_P25, "ok 7 2 up up ok ok",	// Modern, WaveX, Standard
	  "shows=Display_style shows=Standard shows=IDLE", 7, false },
	{ "W2 Modern Home: the mode beside the power", W2_DARK "style:modern " W2_P25, "",
	  "screen=home shows=P25", 0, false },
	{ "W2 Modern Home: a long name scaled whole", W2_DARK "style:modern p25 chkind:3,p25,NC_LE_Dispatch_2 dlpos:3 dlmode:p25 wait:300 ", "",
	  "screen=home shows=NC_LE_Dispatch_2", 0, false },
	{ "W2 Tactical Home: a long name whole", W2_DARK "style:tactical p25 chkind:3,p25,NC_LE_Dispatch_2 dlpos:3 dlmode:p25 wait:300 ", "",
	  "screen=home shows=H", 0, false },	// (drawn a letter at a time: the 14th, past where it was cut)
	{ "W2 Modern Home: a call's banner and caller", W2_DARK "style:modern " W2_P25, "p25rx:3101234,101",
	  "screen=home shows=RX centered=ID_3101234 shows=TG_101", 0, false },
	{ "W2 Modern simple: no TG under the caller", W2_DARK "w2home style:modern " W2_P25, "p25rx:3101234,101",
	  "screen=home centered=ID_3101234 hides=TG_101", 0, false },
	{ "W2 Modern Home: transmitting", W2_DARK "style:modern " W2_P25, "pttdown", "screen=home shows=TX", 1, false },
	{ "W2 Modern Home: scanning names the list", W2_DARK "style:modern scanlist:County " W2_P25, "ok 6 1",
	  "scanning=1 shows=County", 3, false },
	{ "W2 Modern Home: the protocol line", W2_DARK "style:modern w2opt:2 " W2_P25, "wait:300",
	  "shows=P25__TG_1__NAC_293", 0, false },
#if 0	// this fork's simulator has no gps: state yet (upstream's came after its base): the clock is checked on the radio
	{ "W2 Modern Home: the clock from GPS time and the offset", W2_DARK "style:modern gps:fix utcoff:-5 " W2_P25, "wait:300",
	  "shows=07:35", 0, false },
#endif
	{ "W2 Modern Home: no GPS time, no clock", W2_DARK "style:modern utcoff:-5 " W2_P25, "wait:300", "hides=07:35 hides=12:35",
	  0, false },
	{ "W2 Modern received emergency", W2_DARK "style:modern " W2_P25, "emergency:3101234,ENGINE_4",
	  "screen=emergency shows=EMERGENCY centered=ENGINE_4", 0, false },
	{ "W2 Tactical received emergency", W2_DARK "style:tactical " W2_P25, "emergency:3101234,ENGINE_4",
	  "screen=emergency shows=EMER shows=ENGINE_4", 0, false },
	{ "W2 a style in high contrast: the standard Home", "style:modern theme:high_contrast " W2_P25, "wait:300",
	  "screen=home shows=Local_repeaters shows=NAC_293", 0, false },
	{ "W2 Bright / Dark mode key: to Bright mode", W2_DARK "style:modern " W2_P25, "brightdarkkey",
	  "toast=Bright_mode set7=1", 1, false },
	{ "W2 Bright / Dark mode key: back to Dark mode", W2_DARK "style:modern " W2_P25 "brightdarkkey wait:3000", "brightdarkkey",
	  "toast=Dark_mode set7=0", 1, false },
	{ "W2 Bright / Dark mode key works locked", W2_DARK "long:quick " W2_P25, "brightdarkkey", "toast=Bright_mode set7=1", 1,
	  false },
	// N2UGS: WaveX's menus: Hub an app grid (its captions in capitals, the digit keys still open), lists in a card
	{ "W2 WaveX: a message too long for its card takes two lines", "theme:light style:wavex", "lockkey",
	  "locked=1 shows=Keys_locked:_hold_* shows=to_unlock", 1, false },
	{ "W2 Modern: ... and its message bar", "theme:light style:modern", "lockkey",
	  "locked=1 shows=Keys_locked:_hold_* shows=to_unlock", 1, false },
	{ "W2 WaveX menus: Hub is an app grid", "theme:light style:wavex", "ok", "screen=hub shows=CONTACTS shows=SETTINGS",
	  1, false },
	{ "W2 WaveX menus: a digit opens a tile", "theme:light style:wavex", "ok 6", "screen=tools shows=Tools", 2, false },
	{ "W2 WaveX menus: Down moves through the tiles", "theme:dark style:wavex", "ok down ok", "screen=messages", 3,
	  false },
	{ "W2 WaveX menus: a list's rows and values", "theme:light style:wavex", "ok 6", "shows=Scan shows=Off", 2,
	  false },
#if CONFIG_APRS_MAP
	// N2UGS: the APRS Map (Tools, last row): the mode first, then the map, or radar rings with no map loaded
#define MAP_AT "theme:light style:wavex pos:429597000,-787000000 "
#define MAP_TOWN MAP_AT "mapfile:data/aprsmap_town.n2map "
	{ "APRS Map: Tools opens the mode", MAP_AT, "ok 6 up ok", "screen=aprs-map-mode shows=Tracking shows=tunes_APRS shows=My_position",
	  4, false },
	{ "APRS Map: no map loaded shows radar", MAP_AT, "ok 6 up ok 2", "screen=aprs-map shows=APRS_Radar hides=Test_Town",
	  5, false },
#if CONFIG_UNITS	// the Units setting decides, whatever the APRS region (here North America)
	{ "APRS Map: kilometers with metric units", MAP_AT "units:metric ", "ok 6 up ok 2", "screen=aprs-map shows=APRS_Radar shows=_km hides=_mi", 5, false },
	{ "APRS Map: miles with imperial units", MAP_AT "units:imperial ", "ok 6 up ok 2", "screen=aprs-map shows=APRS_Radar shows=_mi hides=_km", 5, false },
#else
	{ "APRS Map: miles in North America", MAP_AT, "ok 6 up ok 2", "screen=aprs-map shows=APRS_Radar shows=_mi hides=_km", 5, false },
#endif
	{ "APRS Map: a loaded map is checked, then drawn", MAP_TOWN, "ok 6 up ok 2 wait:3000",
	  "screen=aprs-map shows=APRS_Map shows=Test_Town hides=damaged", 6, false },
	{ "APRS Map: a damaged map falls back to radar", MAP_AT "mapfile:data/aprsmap_town_bad.n2map ", "ok 6 up ok 2 wait:3000",
	  "screen=aprs-map shows=Map_damaged", 6, false },
	{ "APRS Map: heard stations are drawn with their calls", MAP_TOWN "aprsst:N2XYZ-9,429650000,-786900000,/> ",
	  "ok 6 up ok 2 wait:3000", "screen=aprs-map shows=N2XYZ-9", 6, false },
	{ "APRS Map: no GPS fix is said", "theme:dark style:wavex pos:nofix ", "ok 6 up ok 2", "screen=aprs-map shows=No_GPS_fix",
	  5, false },
	{ "APRS Map: zoom keys work", MAP_TOWN, "ok 6 up ok 2 up up down 3 1 5", "screen=aprs-map shows=APRS_Map", 11,
	  false },
	{ "APRS Map: tracking tunes the APRS frequency", MAP_TOWN, "ok 6 up ok 1", "screen=aprs-map shows=APRS_Track "
	  "freq=144390000 mode=fm", 5, false },
	{ "APRS Map: leaving tracking gives the channel back", MAP_TOWN, "ok 6 up ok 1 back", "screen=tools vfo=0 pos=3", 6,
	  false },
	{ "APRS Map: leaving tracking gives dual watch back", MAP_TOWN "quick 7 expect:dual=1 expect:bpos=4 ", "ok 6 up ok 1 back",
	  "screen=tools vfo=0 dual=1 apos=3 bpos=4", 6, false },
	{ "APRS Map: leaving tracking goes on with the scan", MAP_TOWN "ok 6 1 expect:scanning=1 ", "ok 6 up ok 1 back",
	  "screen=tools vfo=0 scanning=1", 6, false },
	{ "APRS Map: My position leaves the radio alone", MAP_TOWN, "ok 6 up ok 2", "screen=aprs-map vfo=0 pos=3", 5,
	  false },
#endif
	// N2UGS: the WaveX Home's status card on a trunked channel: the talkgroup monitored, or the one a call lands on
	{ "W2 WaveX card: an RX group list before any call: GPS", "theme:light style:wavex t3 dlpos:3 t3solo", "",
	  "screen=home hides=MONITORING hides=County hides=ON_TG hides=LAST", 0, false },
	{ "W2 WaveX card: the talkgroup a call lands on", "theme:light style:wavex t3 dlpos:3 t3solo t3call:310", "",
	  "screen=home shows=ON_TG_310 shows=TAC_310 hides=MONITORING", 0, false },
	{ "W2 WaveX card: the last talkgroup landed on", "theme:light style:wavex t3 dlpos:3 t3solo t3call:310 t3call:0",
	  "", "screen=home shows=LAST_TG_310 shows=TAC_310 hides=MONITORING hides=GPS", 0, false },
	{ "W2 WaveX card: a channel with one talkgroup", "theme:light style:wavex t3 dlpos:3 t3solo t3one", "",
	  "screen=home shows=MONITORING_TG_3100 shows=USA hides=County", 0, false },
	{ "W2 WaveX card: a talkgroup picked alone", "theme:light style:wavex t3 dlpos:3 t3solo t3alone t3call:3100", "",
	  "screen=home shows=MONITORING_TG_3100 shows=USA hides=ON_TG hides=County", 0, false },
	{ "W2 WaveX card: names only", "theme:light style:wavex w2tg:2 t3 dlpos:3 t3solo t3call:310", "",
	  "screen=home shows=ON shows=TAC_310 hides=ON_TG", 0, false },
	{ "W2 WaveX card: IDs only", "theme:light style:wavex w2tg:1 t3 dlpos:3 t3solo t3call:310", "",
	  "screen=home shows=ON shows=TG_310 hides=TAC_310", 0, false },
	// The card as it was wherever there is no talkgroup to show: the last caller (MDC-1200 unit, fire tone, DMR)
#if CONFIG_MDC1200
	{ "W2 WaveX card: an analog channel's last MDC-1200 unit", "theme:light style:wavex mdc:idle", "",
	  "screen=home shows=Last_MDC hides=MONITORING", 0, false },
#endif
#if CONFIG_FIRE_TONES
	{ "W2 WaveX card: an analog channel's last fire tone", "theme:light style:wavex fire:idle", "",
	  "screen=home shows=Tone_ENGINE_1 hides=MONITORING", 0, false },
#endif
	{ "W2 WaveX card: a DMR channel's last caller", "theme:light style:wavex " CALLER, "",
	  "screen=home shows=Last_ hides=MONITORING", 0, false },
	{ "W2 WaveX card: a trunked channel's last caller before a talkgroup", "theme:light style:wavex t3 dlpos:3 t3solo "
	  CALLER, "", "screen=home shows=Last_ hides=ON_TG hides=LAST_TG", 0, false },
	{ "W2 WaveX card: a conventional channel keeps GPS", "theme:light style:wavex t3 dlpos:1", "",
	  "screen=home shows=GPS_off hides=MONITORING hides=ON_TG", 0, false },
	// GPS on, nothing heard: "GPS fix" on every kind of channel, a trunked one with no talkgroup to show too
	{ "W2 WaveX card: GPS fix on an FM channel", "theme:light style:wavex gpson dlpos:1 wait:1500", "",
	  "screen=home shows=GPS_fix", 0, false },
	{ "W2 WaveX card: GPS fix on a DMR channel", "theme:light style:wavex gpson dlpos:3 wait:1500", "",
	  "screen=home shows=GPS_fix", 0, false },
	{ "W2 WaveX card: GPS fix on a P25 channel", "theme:light style:wavex gpson " W2_P25 "wait:1500", "",
	  "screen=home shows=GPS_fix", 0, false },
	{ "W2 WaveX card: GPS fix on a trunked channel before a call", "theme:light style:wavex gpson t3 dlpos:3 t3solo "
	  "wait:1500", "", "screen=home shows=GPS_fix hides=MONITORING", 0, false },
	{ "W2 WaveX card: a talkgroup in place of GPS once a call lands", "theme:light style:wavex gpson t3 dlpos:3 t3solo "
	  "wait:1500 t3call:310", "", "screen=home shows=ON_TG_310 hides=GPS_fix", 0, false },
	{ "W2 Bright / Dark mode from high contrast goes dark", "theme:high_contrast " W2_P25, "brightdarkkey",
	  "toast=Dark_mode set7=0", 1, false },
#if CONFIG_P25_TRUNK
	// sm00Z: WaveX shows the frequency in use: the control channel's (CC), in a call the voice channel's (VC)
	{ "P25 trunked WaveX: control channel frequency", "dlmode:p25 style:wavex", "p25t:2",
	  "screen=home shows=155.4750 shows=CC", 0, false },
	{ "P25 trunked WaveX: voice channel frequency", "dlmode:p25 style:wavex", "p25t:3,201",
	  "screen=home shows=154.7850 shows=VC hides=155.4750", 0, false },
	// sm00Z (RadioFoundry d290b8a5): a patch's call: its talk group's name, a PATCH marker and the patch's ID
	{ "P25 trunked WaveX: a patch's call", "dlmode:p25 style:wavex", "p25t:3,201,1,3,1,1234567,1a4,6001",
	  "screen=home shows=PATCH shows=PATCH_6001 shows=TG_201 shows=P1", 0, false },
	{ "P25 trunked WaveX: no patch, no marker", "dlmode:p25 style:wavex", "p25t:3,201,1,3,1,1234567",
	  "screen=home hides=PATCH shows=ID_1234567", 0, false },
	{ "P25 trunked home: a patch's call", "dlmode:p25", "p25t:3,201,1,3,1,1234567,1a4,6001",
	  "screen=home shows=Patch_6001_TG_201 hides=Following_TG_201", 0, false },
	{ "P25 trunked WaveX: F7E shows the NAC heard", "dlmode:p25 style:wavex p25ch:F7E,1", "p25t:2,0,1,7,0,0,293",
	  "screen=home shows=NAC_293 hides=NAC_F7E", 0, false },
#endif
};
#endif

#if CONFIG_P25_TRUNK
// The radio refuses to watch a trunked channel or one that can't be read, so a start never offers one as B: not
// the next channel, not the last B, not the last A. Each setup checks where it leaves the radio
#define TRUNKED_B_PICKED	"chkind:5,p25tr quick 7 ctx 1 expect:sel=B ok 5 5 ctx wait:1000 expect:dual=0 expect:pos=5 " \
	"ok 5 up up up ctx wait:1000 expect:dual=0 expect:pos=2 expect:screen=home "
#define B_IS_5	"quick 7 ctx 3 5 ok expect:bpos=5 back back expect:dual=0 expect:pos=3 "
static const flow_t trunked_dual_flows[] = {
	{ "11 dual watch: the next channel is trunked", "chkind:4,p25tr expect:pos=3", "quick 7", "dual=1 sel=A apos=3 bpos=5",
	  2, false },
	{ "11 dual watch: the next channel is conventional P25", "chkind:4,p25 expect:pos=3", "quick 7",
	  "dual=1 sel=A apos=3 bpos=4", 2, false },
	{ "11 dual watch: after a trunked channel picked for B", TRUNKED_B_PICKED, "quick 7", "dual=1 sel=A apos=2 bpos=3", 2,
	  false },
	{ "11 dual watch: after a trunked channel picked for B and power off", TRUNKED_B_PICKED "reboot expect:pos=2", "quick 7",
	  "dual=1 sel=A apos=2 bpos=3", 2, false },
	{ "11 dual watch: the last B made trunked", B_IS_5 "chkind:5,p25tr", "quick 7", "dual=1 sel=A apos=3 bpos=4", 2, false },
	{ "11 dual watch: the last B can't be read", B_IS_5 "chbad:5", "quick 7", "dual=1 sel=A apos=3 bpos=4", 2, false },
	{ "11 dual watch: the last B made conventional P25", B_IS_5 "chkind:5,p25", "quick 7", "dual=1 sel=A apos=3 bpos=5", 2,
	  false },
	{ "11 dual watch: on the last B, the last A trunked",
	  "chkind:5,p25tr quick 7 expect:bpos=4 dlpos:5 wait:1000 expect:dual=0 dlpos:4 wait:1000 expect:dual=0 expect:pos=4",
	  "quick 7", "dual=1 sel=A apos=4 bpos=6", 2, false },
};
#endif

static void run_flow(const flow_t *f, const sim_geom_t *g, sim_map_t map, const char *mapname)
{
	if (strcmp(f->name, "G GPS grid page") == 0 && g->h - 2 * g->inset_tb >= UI_TALL_PX)
		return; // On a tall panel the locator already appears on Status.

	char err[300];
	char exp[300];
	sim_reset(g, map);
	flows_run++;
	if (!sim_run(f->setup, err, sizeof err)) {
		printf("FAIL %s [%s] setup: %s\n", f->name, mapname, err);
		fails++;
		return;
	}
	uint32_t writes0 = sim_rec.codeplug_writes;
	sim_count_reset();
	if (!sim_run(f->script, err, sizeof err)) {
		printf("FAIL %s [%s]: %s\n", f->name, mapname, err);
		fails++;
		return;
	}
	int n = sim_presses();
	// expect tokens: "a=b c=d" -> "expect:a=b expect:c=d"
	char *o = exp;
	const char *p = f->expect;
	while (*p && o < exp + sizeof exp - 16) {
		while (*p == ' ')
			p++;
		if (!*p)
			break;
		memcpy(o, "expect:", 7);
		o += 7;
		while (*p && *p != ' ' && o < exp + sizeof exp - 2)
			*o++ = *p++;
		*o++ = ' ';
	}
	*o = 0;
	if (!sim_run(exp, err, sizeof err)) {
		printf("FAIL %s [%s]: %s\n", f->name, mapname, err);
		fails++;
	}
	if (n > f->budget) {
		printf("FAIL %s [%s]: %d presses, budget %d\n", f->name, mapname, n, f->budget);
		fails++;
	}
	if (!f->writes && sim_rec.codeplug_writes != writes0) {
		printf("FAIL %s [%s]: wrote the codeplug while only operating (P7)\n", f->name, mapname);
		fails++;
	}
}

// ---- crawler ----

#define CRAWL_MAX	400
static const char *const crawl_keys[] = { "ok", "down", "up", "ctx", "quick", "1", "2", "3", "4", "5", "6", "7", "0" };
#define NKEYS	(sizeof crawl_keys / sizeof crawl_keys[0])

typedef struct {
	char path[96];
	char sig[40];
} node_t;
static node_t nodes[CRAWL_MAX];
static int n_nodes;

#define WORLD	"msg:9991234,Meet_at_the_north_lot call:9995678,3100,g wait:11000 "

static bool replay(const sim_geom_t *g, sim_map_t map, const char *path, ui_app_status_t *st)
{
	char err[300], buf[200];
	sim_reset(g, map);
	snprintf(buf, sizeof buf, WORLD "%s", path);
	if (!sim_run(buf, err, sizeof err))
		return false;
	ui_app_status(st);
	return true;
}

static void signature(const ui_app_status_t *st, char *sig, size_t len)
{
	snprintf(sig, len, "%s/%u/%s", st->screen, st->depth, st->locked ? "L" : "");
}

static void crawl(const sim_geom_t *g, sim_map_t map, const char *mapname)
{
	ui_app_status_t st;
	n_nodes = 0;
	if (!replay(g, map, "", &st))
		return;
	snprintf(nodes[0].path, sizeof nodes[0].path, "%s", "");
	signature(&st, nodes[0].sig, sizeof nodes[0].sig);
	n_nodes = 1;
	for (int i = 0; i < n_nodes; i++) {
		if (strlen(nodes[i].path) > 60)
			continue;
		for (size_t k = 0; k < NKEYS && n_nodes < CRAWL_MAX; k++) {
			char path[96];
			snprintf(path, sizeof path, "%s%s%s", nodes[i].path, nodes[i].path[0] ? " " : "", crawl_keys[k]);
			if (!replay(g, map, path, &st))
				continue;	// a key this map doesn't have
			if (strcmp(st.screen, "confirm") == 0 && strstr(path, "ok ok"))
				continue;
			char sig[40];
			signature(&st, sig, sizeof sig);
			bool seen = false;
			for (int j = 0; j < n_nodes && !seen; j++)
				seen = strcmp(nodes[j].sig, sig) == 0;
			if (seen)
				continue;
			snprintf(nodes[n_nodes].path, sizeof nodes[n_nodes].path, "%s", path);
			snprintf(nodes[n_nodes].sig, sizeof nodes[n_nodes].sig, "%s", sig);
			n_nodes++;
		}
	}
	// Field-use screens: the shortest way there is at most 3 levels (P4; quick settings and actions also open on
	// top of deeper screens, which is fine)
	for (int i = 0; i < n_nodes; i++) {
		char name[sizeof nodes[i].sig];
		snprintf(name, sizeof name, "%s", nodes[i].sig);
		char *slash = strchr(name, '/');
		if (slash != NULL)
			*slash = 0;
		int best = 99;
		bool field = false;
		for (int j = 0; j < n_nodes; j++) {
			ui_app_status_t s;
			if (strncmp(nodes[j].sig, name, strlen(name)) != 0 || nodes[j].sig[strlen(name)] != '/')
				continue;
			unsigned d = 0;
			sscanf(nodes[j].sig + strlen(name) + 1, "%u", &d);
			if ((int)d < best)
				best = (int)d;
			if (j == i && replay(g, map, nodes[j].path, &s))
				field = s.field_use;
		}
		if (field && best > 3) {
			printf("FAIL crawl [%s] %s: field-use screen %d levels deep at best (P4)\n", mapname, name, best);
			fails++;
		}
	}
	// Check each screen found
	int screens = 0;
	for (int i = 0; i < n_nodes; i++) {
		ui_app_status_t s0, s1;
		char path[160], err[300];
		if (!replay(g, map, nodes[i].path, &s0) || s0.locked)
			continue;
		screens++;
#if CONFIG_RX_ONLY
		// sm00Z: nothing on a listen-only radio's screens speaks of talking. PTT when locked is a setting's name
		static const char *const words[] = { "PTT", "Talk_to_", "Talking", "TX_freq" };
		for (size_t w = 0; w < sizeof words / sizeof words[0]; w++) {
			char run[260];
			snprintf(run, sizeof run, WORLD "%s expect:hides=%s", nodes[i].path, words[w]);
			sim_reset(g, map);
			if (!sim_run(run, err, sizeof err) && strstr(err, "PTT_when_locked") == NULL) {
				printf("FAIL crawl [%s] %s: speaks of transmitting (%s) via '%s'\n", mapname, s0.screen, words[w],
				       nodes[i].path);
				fails++;
			}
		}
#endif
		// About has no strip while idle (the owner's call); it comes back with RX / TX (checked below with PTT)
		if (!s0.strip_drawn && strcmp(s0.screen, "diag") != 0 && strcmp(s0.screen, "about") != 0) {
			printf("FAIL crawl [%s] %s: no status strip (P2)\n", mapname, s0.screen);
			fails++;
		}
		// Text entry is the one exception to P4 (principles 4): BACK deletes, and leaves once the field is empty
		if (s0.depth > 0 && strcmp(s0.screen, "text") != 0) {
			snprintf(path, sizeof path, "%s back", nodes[i].path);
			if (replay(g, map, path, &s1) && s1.depth >= s0.depth && strcmp(s1.screen, s0.screen) == 0) {
				printf("FAIL crawl [%s] %s: BACK doesn't leave it (P4) via '%s'\n", mapname, s0.screen,
				       nodes[i].path);
				fails++;
			}
		}
		snprintf(path, sizeof path, "%s long:back", nodes[i].path);
		if (replay(g, map, path, &s1) && (s1.depth != 0 || strcmp(s1.screen, "home") != 0) &&
				strcmp(s0.screen, "hotspot") != 0) {
			printf("FAIL crawl [%s] %s: long BACK doesn't reach Home (P4)\n", mapname, s0.screen);
			fails++;
		}
		if (map != SIM_MAP_F) {
			// Long QUICK locks from Home only; in a menu it must not lock mid-task (P3)
			snprintf(path, sizeof path, "%s long:quick", nodes[i].path);
			bool home = s0.depth == 0 && strcmp(s0.screen, "home") == 0;
			if (replay(g, map, path, &s1) && s1.locked != home) {
				printf("FAIL crawl [%s] %s: long QUICK %s (P3)\n", mapname, s0.screen,
				       home ? "doesn't lock on Home" : "locks in a menu");
				fails++;
			}
			snprintf(path, sizeof path, "%s long:ctx", nodes[i].path);
			if (replay(g, map, path, &s1) && sim_view()->ch.mode == RADIO_MODE_DMR &&
					strcmp(s1.screen, "picker") != 0 && strcmp(s0.screen, "hotspot") != 0) {
				printf("FAIL crawl [%s] %s: long CONTEXT isn't the talk target picker (P3)\n", mapname,
				       s0.screen);
				fails++;
			}
		}
		// PTT from any screen: the strip shows TX
		snprintf(path, sizeof path, "%s pttdown", nodes[i].path);
		if (replay(g, map, path, &s1)) {
			if (sim_view()->state != RS_TX && sim_view()->state != RS_TX_DENIED) {
				printf("FAIL crawl [%s] %s: PTT didn't transmit\n", mapname, s0.screen);
				fails++;
			} else if (!s1.strip_drawn && strcmp(s1.screen, "diag") != 0) {
				printf("FAIL crawl [%s] %s: no TX pill while transmitting (P2)\n", mapname, s0.screen);
				fails++;
			}
		}
		(void)err;
	}
	printf("# crawl [%s]: %d screens and states checked\n", mapname, screens);
}

// About (Settings > Advanced): every word readable at every display class (nothing shortened with an ellipsis, all
// the way to the end), no status strip while idle, the strip back while transmitting
static void about_checks(void)
{
	char err[300];
	for (int g = 0; g < sim_geom_count; g++) {
		const char *gn = sim_geoms[g].name;
		ui_app_status_t st;
		sim_reset(&sim_geoms[g], SIM_MAP_K);
		if (!sim_run("ok 7 up ok ok", err, sizeof err)) {
			printf("FAIL about [%s]: %s\n", gn, err);
			fails++;
			continue;
		}
		sim_rec.shortened = 0;
		sim_run("wait:200 down down down down down down down down down down down down down down down down down down down "
			"down down down", err, sizeof err);
		ui_app_status(&st);
		if (strcmp(st.screen, "about") != 0 || sim_rec.shortened != 0) {
			printf("FAIL about [%s]: on %s, %u texts shortened\n", gn, st.screen, (unsigned)sim_rec.shortened);
			fails++;
		}
		if (st.strip_drawn) {
			printf("FAIL about [%s]: the status strip is drawn while idle\n", gn);
			fails++;
		}
		sim_run("pttdown wait:200", err, sizeof err);
		ui_app_status(&st);
		if (!st.strip_drawn) {
			printf("FAIL about [%s]: no strip while transmitting (P2)\n", gn);
			fails++;
		}
		sim_run("pttup", err, sizeof err);
		// In every language built, the whole text fits its buffer: scrolling a line at a time passes where the
		// contributors are listed and ends on the last line (the codec's)
		for (uint8_t l = 0; l < lang_count(); l++) {
			if (!lang_built(l))
				continue;
			bool where = false, last = false;
			sim_reset(&sim_geoms[g], SIM_MAP_K);
			lang_set(l);
			if (sim_run("ok 7 up ok ok wait:200", err, sizeof err)) {
				for (int i = 0; i < 40 && !last; i++) {
					where = where || sim_run("expect:shows=github.com/radiofoundry", err, sizeof err);
					last = sim_run("expect:shows=DVSI", err, sizeof err);
					sim_run("down", err, sizeof err);
				}
			}
			if (!where || !last) {
				printf("FAIL about [%s %s]: %s not shown\n", gn, lang_code(l), !where ? "the contributors line" :
					"the last line");
				fails++;
			}
		}
		lang_set(LANG_ENGLISH);
	}
}

#if CONFIG_W2_STYLES && CONFIG_P25_TRUNK && CONFIG_NXDN
// sm00Z: every display style shows what belongs to what is received and nothing of another mode: its name (P25 with its
// phase while a call is on), no squelch or tone on digital channels, nothing of a call left on the channel after it. A
// listen-only radio shows no transmit power or PT anywhere. A new style or mode gets its line here
static void modes_styles_checks(void)
{
#define DIGITAL	" expect:hides=SQ expect:hides=CSQ expect:hides=PL_ expect:hides=No_tone"
#define NOT_P25	" expect:hides=PHASE expect:hides=NAC expect:hides=SITE"
	static const char *const styles[] = { "wavex", "tactical", "modern", "standard" };
	static const struct { const char *what, *run; } modes[] = {
		{ "P25 Phase 1 call", "p25t:3,1001,1,1,0,1234567 expect:shows=PHASE_1 expect:shows=1001 expect:hides=PHASE_2" DIGITAL },
		{ "P25 Phase 2 call", "p25t:3,1001,1,1,0,1234567 p25phase:2,4 expect:shows=PHASE_2 expect:hides=PHASE_1" DIGITAL },
		{ "P25 Phase 2, priority call", "p25t:3,1001,1,1,1,1234567 p25phase:2,4 expect:shows=PHASE_2" DIGITAL },
		{ "P25 Phase 2 encrypted", "p25t:3,1001,1,1,0,1234567 p25phase:2,5,0,enc expect:shows=PHASE_2 expect:shows=ENC|Enc" DIGITAL },
		{ "P25 Phase 2 weak", "p25t:3,1001,1,1,0,1234567 p25phase:2,6 expect:shows=PHASE_2 expect:shows=eak|WEAK" DIGITAL },
		{ "P25 encrypted call skipped", "p25t:2,0,1,1 p25phase:0,0,1 expect:shows=ENC_call_skipped|ENC_CALL_SKIPPED expect:hides=PHASE" DIGITAL },
		{ "P25 Phase 2 call skipped", "p25t:2,0,1,1 p25phase:0,0,2 expect:shows=Phase_2:_skipped|PHASE_2:_SKIPPED" DIGITAL },
		{ "P25 trunked, no call", "p25t:2,0,1,1 expect:shows=P25|NAC expect:hides=PHASE" DIGITAL },
		{ "P25 conventional call", "chmode:p25 p25rx:1234567,1001 expect:shows=PHASE_1 expect:hides=SITE" DIGITAL },
		{ "DMR", "chmode:dmr expect:shows=DMR|TS1" NOT_P25 DIGITAL },
		{ "NXDN call", "chmode:nxdn nxdnrx:1,101 expect:shows=NXDN" NOT_P25 DIGITAL },
#if CONFIG_M17
		{ "M17 call", "chmode:m17 m17rx:0,W1ABC,ALL expect:shows=M17 expect:shows=W1ABC expect:shows=ALL" NOT_P25 DIGITAL },
		{ "M17 encrypted", "chmode:m17 m17rx:0,W1ABC,ALL,enc expect:shows=Encrypted|ENCRYPTED" NOT_P25 DIGITAL },
		{ "M17, another CAN's call", "chmode:m17 m17rx:5,W1ABC,ALL expect:shows=Other_CAN|OTHER_CAN" NOT_P25 DIGITAL },
		{ "M17 heard, idle again", "chmode:m17 m17rx:0,W1ABC,ALL m17rxend expect:shows=M17 expect:hides=Encrypted" NOT_P25 DIGITAL },
#endif
#if CONFIG_DSTAR
		{ "D-STAR call", "dstar chmode:dstar dstarrx:W1ABC expect:shows=D-STAR expect:shows=W1ABC" NOT_P25 DIGITAL },
		{ "FM after a D-STAR call", "dstar chmode:dstar dstarrx:W1ABC dstarrxend chmode:fm fmrx expect:hides=W1ABC" NOT_P25 },
#endif
#if CONFIG_YSF
		{ "System Fusion DN call", "ysf chmode:ysf ysfrx:12,W1ABC expect:shows=YSF expect:shows=W1ABC expect:shows=DG-ID_12_DN" NOT_P25 DIGITAL },
		{ "System Fusion VW call", "ysf chmode:ysf ysfrx:0,W1ABC,vw expect:shows=W1ABC expect:shows=DG-ID_0_VW" NOT_P25 DIGITAL },
		{ "System Fusion, the caller's distance", "ysf chmode:ysf ysfrx:12,W1ABC,pos expect:shows=W1ABC expect:shows=12.3_km_NE|12.3_KM_NE" NOT_P25 DIGITAL },
		{ "System Fusion, another DG-ID's call", "ysf chmode:ysf ysfdgid:44 ysfrx:12,W1ABC expect:shows=Other_DG-ID|OTHER_DG-ID" NOT_P25 DIGITAL },
		{ "System Fusion data", "ysf chmode:ysf ysfrx:12,W1ABC,data expect:shows=Data_call|DATA_CALL" NOT_P25 DIGITAL },
		{ "System Fusion heard, idle again", "ysf chmode:ysf ysfdgid:44 ysfrx:44,W1ABC ysfrxend expect:shows=YSF expect:shows=DG-ID_44|YSF expect:hides=DN" NOT_P25 DIGITAL },
		{ "FM after a System Fusion call", "ysf chmode:ysf ysfrx:12,W1ABC,vw ysfrxend chmode:fm fmrx expect:hides=W1ABC expect:hides=DG-ID" NOT_P25 },
#endif
		{ "a mode this firmware lacks", "chmode:none expect:shows=Mode_not_in_firmware|MODE_NOT_IN_FIRMWARE expect:hides=tuning expect:hides=FM expect:hides=CC expect:hides=TS" NOT_P25 DIGITAL },
		{ "FM heard", "chmode:fm fmrx expect:shows=FM expect:hides=AM_" NOT_P25 },
		{ "AM heard", "chmode:am fmrx expect:shows=AM expect:hides=FM expect:hides=CSQ expect:hides=PL_ expect:hides=No_tone" NOT_P25 },
		{ "FM broadcast station with a name", BCAST_881 " rds:VALLEY,Evening_news back expect:shows=VALLEY expect:hides=CSQ "
		  "expect:hides=PL_ expect:hides=No_tone" NOT_P25 },
		{ "FM after a P25 call", "p25t:3,1001,1,1,0,1234567 p25phase:2,4 p25rxend chmode:fm fmrx expect:hides=1001 expect:hides=1234567 "
		  "expect:hides=VC" NOT_P25 },
#if CONFIG_FIRE_TONES
		{ "P25 quiet until paged, no call", "p25t:2,0,1,1 firemute:1 expect:shows=Quiet_until_paged|QUIET_UNTIL_PAGED expect:hides=LAST: expect:hides=LAST:_QUIET expect:hides=MDC" DIGITAL },
		{ "P25 quiet until paged, a call", "p25t:3,1001,1,1,0,1234567 firemute:1 expect:shows=Quiet_until_paged|QUIET_UNTIL_PAGED expect:shows=PHASE_1" DIGITAL },
		{ "P25 paged", "p25t:3,1001,1,1,0,1234567 firemute:2 expect:hides=Quiet expect:hides=QUIET expect:shows=PHASE_1" DIGITAL },
		{ "P25, another talk group's call", "p25t:3,1001,1,1,1,1234567 firemute:4 expect:hides=Quiet expect:hides=QUIET" DIGITAL },
		{ "FM quiet until paged", "fire:quiet firemute:1 expect:shows=Quiet_until_paged|QUIET_UNTIL_PAGED expect:hides=LAST expect:hides=MDC" NOT_P25 },
#if CONFIG_WEATHER
		{ "a weather channel quiet until an alert", "wx:RWT,0,60,0 wxquiet fmrx expect:shows=Quiet_until_alert|QUIET_UNTIL_ALERT expect:hides=paged" NOT_P25 },
#endif
		{ "FM quiet until paged, a call", "fire:quiet firemute:1 fmrx expect:shows=Quiet_until_paged|QUIET_UNTIL_PAGED expect:hides=LAST expect:hides=MDC" NOT_P25 },
		{ "DMR quiet until paged", "chmode:dmr firemute:1 expect:shows=Quiet_until_paged|QUIET_UNTIL_PAGED" },
		{ "DMR quiet until paged, a call", "chmode:dmr firemute:1 rx:3101234,201 expect:shows=Quiet_until_paged|QUIET_UNTIL_PAGED" },
		{ "DMR, a call heard all the same", "chmode:dmr firemute:4 rx:3101234,201 expect:hides=Quiet expect:hides=QUIET" },
#if CONFIG_YSF
		{ "System Fusion quiet until paged, a call", "ysf chmode:ysf firemute:1 ysfrx:12,W1ABC expect:shows=Quiet_until_paged|QUIET_UNTIL_PAGED" },
#endif
		{ "NXDN quiet until paged", "chmode:nxdn firemute:1 expect:shows=Quiet_until_paged|QUIET_UNTIL_PAGED" },
		{ "NXDN quiet until paged, a call", "chmode:nxdn firemute:1 nxdnrx:1,101 expect:shows=Quiet_until_paged|QUIET_UNTIL_PAGED" },
		{ "FM paged, open until a key", "fire:page firemute:3 expect:shows=ENGINE_1 back expect:hides=Quiet expect:hides=QUIET" NOT_P25 },
#endif
	};
	static char err[600], buf[700];	// an expect with | is run once with each side: one of them must hold

	for (size_t i = 0; i < sizeof styles / sizeof styles[0]; i++) {
		for (size_t m = 0; m < sizeof modes / sizeof modes[0]; m++) {
			bool ok = false;
			for (int alt = 0; alt < 2 && !ok; alt++) {
				size_t n = (size_t)snprintf(buf, sizeof buf, "style:%s p25 nxdn am ", styles[i]);
				// each word with a | gives its first or its second half
				const char *q = modes[m].run;
				while (*q && n + 1 < sizeof buf) {
					size_t w = strcspn(q, " ");
					const char *bar = memchr(q, '|', w);
					if (bar == NULL) {
						n += (size_t)snprintf(buf + n, sizeof buf - n, "%.*s ", (int)w, q);
					} else if (alt == 0) {
						n += (size_t)snprintf(buf + n, sizeof buf - n, "%.*s ", (int)(bar - q), q);
					} else {
						n += (size_t)snprintf(buf + n, sizeof buf - n, "expect:shows=%.*s ",
								      (int)(w - (size_t)(bar + 1 - q)), bar + 1);
					}
					q += w + (q[w] == ' ');
				}
#if CONFIG_RX_ONLY
				n += (size_t)snprintf(buf + n, sizeof buf - n, "expect:hides=PT expect:hides=1W");
#endif
				if (n >= sizeof buf) {
					printf("FAIL modes in styles: %s is too long for its buffer\n", modes[m].what);
					fails++;
					return;
				}
				sim_reset(sim_geom_find("240x320i10x5"), SIM_MAP_K);
				ok = sim_run(buf, err, sizeof err);
			}
			flows_run++;
			if (!ok) {
				printf("FAIL %s style, %s: %s\n", styles[i], modes[m].what, err);
				fails++;
			}
		}
	}
	// The Hold talk group key: the call's group alone, again all of them; nothing to hold between calls
	static const char *const hold[] = {
		"p25 p25t:3,1001,1,1,0,1234567 holdtg expect:toast=Only:_TG_1001",
		"p25 p25t:2,0,1,1 holdtg expect:toast=No_call_to_hold",
		"chmode:fm holdtg expect:toast=Not_a_trunked_channel",
#if CONFIG_RX_ONLY
		"style:tactical p25 p25t:2,0,1,1 expect:hides=TG_1",	// (what PTT would call)
#endif
	};
	for (size_t i = 0; i < sizeof hold / sizeof hold[0]; i++) {
		sim_reset(sim_geom_find("240x320i10x5"), SIM_MAP_K);
		flows_run++;
		if (!sim_run(hold[i], err, sizeof err)) {
			printf("FAIL trunked channel, line %u: %s\n", (unsigned)i, err);
			fails++;
		}
	}
#undef DIGITAL
#undef NOT_P25
}
#endif

// Transmitting, at every display class: a private call shows the contact's name, even a 16-character one (the ID
// gives way first), and its title says "Private" where a group call's has "TG"; a group call never says "Private"
#if CONFIG_P25_TRUNK
// sm00Z: the call log names each entry's talk group and caller from the contacts once, not at every draw of every row
// (on the radio each lookup can read every contact in flash). Scrolling and waiting look up nothing; a codeplug
// write looks the names up again
static void call_log_checks(void)
{
	char err[300], buf[300];
	sim_reset(&sim_geoms[0], SIM_MAP_K);
	snprintf(buf, sizeof buf, "p25tcall:201,9991234 p25tcall:3100,9995678 p25tcall:4444,0 p25tcall:9,1234567 calllog "
		 "expect:shows=Local expect:shows=1234567 expect:shows=TG_4444 expect:shows=USA");
	if (!sim_run(buf, err, sizeof err)) {
		printf("FAIL call log names: %s\n", err);
		fails++;
		return;
	}
	uint32_t before = sim_contact_finds();
	snprintf(buf, sizeof buf, "down down up wait:3000 down down wait:3000 expect:shows=Q1XYZ_Jodi expect:shows=Ops "
		 "expect:shows=Q1ABC_Joe");
	if (!sim_run(buf, err, sizeof err)) {
		printf("FAIL call log scroll: %s\n", err);
		fails++;
	}
	if (sim_contact_finds() != before) {
		printf("FAIL call log: %u contact lookups while scrolling (want 0)\n", (unsigned)(sim_contact_finds() - before));
		fails++;
	}
	before = sim_contact_finds();
	snprintf(buf, sizeof buf, "cpwrite wait:500 expect:shows=Ops expect:shows=Q1ABC_Joe");
	if (!sim_run(buf, err, sizeof err)) {
		printf("FAIL call log after a codeplug write: %s\n", err);
		fails++;
	}
	if (sim_contact_finds() == before) {
		printf("FAIL call log: no lookups after a codeplug write (names not refreshed)\n");
		fails++;
	}
	// Two talkers on a channel the radio stays on are two calls; the first one again right after is a third
	sim_reset(&sim_geoms[0], SIM_MAP_K);
	snprintf(buf, sizeof buf, "p25tcall:201,1111 p25treply:2222 p25treply:0 p25treply:3333 calllog expect:shows=3333 "
		 "expect:shows=2222 expect:shows=1111");
	if (!sim_run(buf, err, sizeof err)) {
		printf("FAIL call log, replies on one channel: %s\n", err);
		fails++;
	}
}
#endif

#if CONFIG_RX_ONLY
// sm00Z: the listen-only build's channel editor: no row only transmitting uses, on an FM channel or a DMR one, the
// receive rows kept; a channel the radio can't transmit on saves without an RX only row to set
static void ced_rx_only_checks(void)
{
	static const char *const banned[] = { "TX", "Power", "RX only", "TX CTCSS/DCS", "VOX", "Tone burst", "Send ID",
					      "TX time-out" };
	static const struct { const char *name, *open, *must; } chans[] = {
		{ "FM", "ok 5 up up ok", "RX CTCSS/DCS" },
		{ "DMR", "ok 5 ok", "Timeslot" },
	};
	char err[300], buf[128], first[48];
	for (size_t c = 0; c < sizeof chans / sizeof chans[0]; c++) {
		sim_reset(&sim_geoms[0], SIM_MAP_K);
		snprintf(buf, sizeof buf, "%s", chans[c].open);
		if (!sim_run(buf, err, sizeof err)) {
			printf("FAIL listen-only editor %s: %s\n", chans[c].name, err);
			fails++;
			continue;
		}
		snprintf(first, sizeof first, "%s", ui_app_focus_label());
		bool must = false;
		for (int i = 0; i < 60; i++) {
			const char *l = ui_app_focus_label();
			for (size_t b = 0; b < sizeof banned / sizeof banned[0]; b++) {
				if (strcmp(l, banned[b]) == 0) {
					printf("FAIL listen-only editor %s: a transmit row (%s)\n", chans[c].name, l);
					fails++;
				}
			}
			must |= strcmp(l, chans[c].must) == 0;
			snprintf(buf, sizeof buf, "down");
			if (!sim_run(buf, err, sizeof err) || (i > 0 && strcmp(ui_app_focus_label(), first) == 0))
				break;
		}
		if (!must) {
			printf("FAIL listen-only editor %s: no %s row\n", chans[c].name, chans[c].must);
			fails++;
		}
	}
	sim_reset(&sim_geoms[0], SIM_MAP_K);
	snprintf(buf, sizeof buf, "rxonly ok 5 ok to:Timeslot ok long:ok expect:toast=Saved_channel_3");
	if (!sim_run(buf, err, sizeof err)) {
		printf("FAIL listen-only editor: a no-transmit channel's save: %s\n", err);
		fails++;
	}
}
#endif

static void call_screen_checks(void)
{
	static const struct { const char *name, *script, *expect; } cases[] = {
		{ "private to a contact", "9 9 9 1 2 3 4 ok wait:5000 pttdown", "txpriv=1 shows=Q1ABC_Joe shows=Private_999" },
		{ "private, long name", "worst 9 9 9 9 9 9 9 ok wait:5000 pttdown",
		  "txpriv=1 shows=Christo shows=Wood shows=Private_999" },
		{ "private, no contact", "9 9 9 5 5 5 5 down ok wait:5000 pttdown", "txpriv=1 shows=9995555 shows=Private_999" },
		{ "group", "3 1 0 0 ok wait:5000 pttdown", "txpriv=0 shows=TG_3100 hides=Private" },
		{ "FM", "down pttdown wait:1000", "shows=TALKING shows=0:02/3:00 shows=147.660" },
#if CONFIG_P25
		{ "P25", "dlmode:p25 pttdown", "shows=TALKING shows=NAC_293 shows=TG_1" },
#endif
#if CONFIG_NXDN
		{ "NXDN96", "dlmode:nxdn pttdown", "shows=TALKING shows=RAN_1_9600 shows=TG_1" },
		{ "NXDN48", "nxdn ok 4 up ok quick 4 back quick 4 back wait:4000 pttdown",
		  "mode=nxdn shows=TALKING shows=RAN_1_4800 shows=TG_1" },
#endif
	};
	char err[300], buf[200];
	for (int g = 0; g < sim_geom_count; g++) {
		for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
			sim_reset(&sim_geoms[g], SIM_MAP_K);
			snprintf(buf, sizeof buf, "%s", cases[i].script);
			bool ok = sim_run(buf, err, sizeof err);
			char *o = buf;	// "a=b c=d" -> "expect:a=b expect:c=d"
			for (const char *p = cases[i].expect; ok && *p && o < buf + sizeof buf - 16;) {
				while (*p == ' ')
					p++;
				memcpy(o, "expect:", 7);
				o += 7;
				while (*p && *p != ' ' && o < buf + sizeof buf - 2)
					*o++ = *p++;
				*o++ = ' ';
			}
			*o = 0;
			if (ok)
				ok = sim_run(buf, err, sizeof err);
			if (!ok) {
				printf("FAIL call screen %s [%s]: %s\n", cases[i].name, sim_geoms[g].name, err);
				fails++;
			}
		}
	}
}

// Tools > APRS > Stations heard, at every display class: a station with a position shows how far and which way it is
// from ours, beside the longest call there is, kept whole. No position of ours, or none of the station's: the row is
// the call and its age, as before.
// EP: our position none / fixed x the station's none / valid (QJ4XYZ has none)
static void heard_checks(void)
{
	static const struct { const char *name, *setup; bool range; } cases[] = {
		{ "both positions", "", true },
		{ "no position of ours", "aprs:nopos ", false },
	};
	char err[300], buf[200];
	for (int g = 0; g < sim_geom_count; g++) {
		for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
			sim_reset(&sim_geoms[g], SIM_MAP_K);
			snprintf(buf, sizeof buf, "%sok 6 8 up up ok expect:screen=aprs-heard expect:shows=Q4WABC-15 "
				 "expect:shows=QJ4XYZ expect:%s=14.5_km_NE", cases[i].setup,
				 cases[i].range ? "shows" : "hides");
			if (!sim_run(buf, err, sizeof err)) {
				printf("FAIL stations heard %s [%s]: %s\n", cases[i].name, sim_geoms[g].name, err);
				fails++;
			}
		}
	}
	// Packets without a position since the last one: the row's age is the position's (10 min), not the last
	// packet's (1 min), so it says how old the range is
	sim_reset(&sim_geoms[0], SIM_MAP_K);
	if (!sim_run("wait:600000 ok 6 8 up up ok expect:shows=14.5_km_NE expect:shows=10m expect:hides=1m", err,
		     sizeof err)) {
		printf("FAIL stations heard position age [%s]: %s\n", sim_geoms[0].name, err);
		fails++;
	}
	// BVA on the row's width: a display too narrow for the call, the range and the age gives up the range, never
	// the call (96 px: under 20 cells, the call and the range alone are 20)
	sim_reset(sim_geom_find("96x64m"), SIM_MAP_K);
	if (!sim_run("ok 6 8 up up ok expect:screen=aprs-heard expect:shows=Q4WABC-15 expect:hides=km", err, sizeof err)) {
		printf("FAIL stations heard narrow [96x64m]: %s\n", err);
		fails++;
	}
}

// Detail rows remain reachable on the smallest panel; only Message opens another screen.
static void station_checks(void)
{
	static const struct { const char *name, *script; } cases[] = {
		{ "position", "wait:600000 ok 6 8 up up ok ok expect:screen=aprs-station expect:count=10 "
		  "down expect:shows=14.5_km_NE down expect:shows=1m down expect:shows=Direct "
		  "down expect:shows=10m down expect:shows=19_km/h down expect:shows=40 "
		  "down expect:shows=/> down expect:shows=On_the_road down expect:focus=Packets expect:shows=3 "
		  "ok expect:screen=aprs-station" },
		{ "no local position", "aprs:nopos ok 6 8 up up ok ok expect:count=8 down expect:shows=Heard" },
		{ "no speed", "aprs:nospeed ok 6 8 up up ok ok expect:count=7 down down down down expect:shows=/>" },
		{ "no station position", "ok 6 8 up up ok down ok expect:count=5 down down "
		  "expect:shows=Via_digipeater down expect:shows=At_home down expect:shows=Packets" },
		{ "speed unknown", "aprs:speedunknown ok 6 8 up up ok ok expect:count=8 "
		  "down down down down expect:focus=Course expect:shows=40 expect:hides=Speed" },
		{ "course unknown", "aprs:courseunknown ok 6 8 up up ok ok expect:count=8 "
		  "down down down down expect:focus=Speed expect:shows=19_km/h down expect:focus=Symbol" },
		{ "known zero motion", "aprs:zero ok 6 8 up up ok ok expect:count=9 "
		  "down down down down expect:focus=Speed expect:shows=0_km/h down expect:focus=Course expect:shows=0" },
		{ "equal ages", "wait:600000 aprs:sameage ok 6 8 up up ok ok expect:count=9 "
		  "down down expect:focus=Heard expect:shows=1m down expect:focus=Direct down expect:focus=Speed" },
		{ "position lost while open", "wait:600000 ok 6 8 up up ok ok aprs:stationnopos down "
		  "expect:count=6 expect:shows=Q4WABC-15 expect:focus=Heard expect:hides=km "
		  "down expect:focus=Direct down expect:focus=Symbol" },
		{ "empty text and symbol", "aprs:emptytext ok 6 8 up up ok ok expect:count=7 "
		  "up expect:focus=Packets up expect:focus=Course" },
		{ "retained text", "aprs:longtext ok 6 8 up up ok ok up up "
		  "expect:focus=12345678901234567890123" },
		{ "reordered detail", "ok 6 8 up up ok ok aprs:reorder down expect:count=9 "
		  "expect:shows=Q4WABC-15 expect:shows=14.5_km_NE up ok expect:screen=compose expect:shows=Q4WABC-15" },
		{ "evicted", "ok 6 8 up up ok ok aprs:evict down expect:count=2 expect:shows=No_longer_in_list "
		  "up ok expect:screen=compose expect:shows=Q4WABC-15" },
	};
	char err[300];
	for (int g = 0; g < sim_geom_count; g++) {
		for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
			sim_reset(&sim_geoms[g], SIM_MAP_K);
			if (!sim_run(cases[i].script, err, sizeof err)) {
				printf("FAIL station detail %s [%s]: %s\n", cases[i].name, sim_geoms[g].name, err);
				fails++;
			}
		}
	}
}

// A radio without a battery (CAP_NO_BATTERY), at every display class: no percentage in the status strip, no battery
// warning, and no Battery page, Battery saver or Low battery warning in the lists (Tools keep their numbers, Battery
// is the last one; in Settings the other rows move up). With a
// battery they are all there
// A split DMR VFO on Home, at every display class: the whole TX frequency in the top row, or the whole offset among
// the chips where there is no top row; never shortened (the step gives way first)
static void vfo_split_dmr_checks(void)
{
	char err[300];
	for (int g = 0; g < sim_geom_count; g++) {
		sim_reset(&sim_geoms[g], SIM_MAP_K);
		bool ok = sim_run("ok 4 up ok quick 4 6 1 4 7 0 1 2 5 0 ok back", err, sizeof err);
		if (ok)
			ok = sim_run(ui_layout.zone_y >= 0 ? "expect:txfreq=147012500 expect:shows=VFO__TX_147.0125" :
				     "expect:txfreq=147012500 expect:shows=+492.5k", err, sizeof err);
		if (!ok) {
			printf("FAIL VFO split on DMR [%s]: %s\n", sim_geoms[g].name, err);
			fails++;
		}
	}
}

#if CONFIG_GPS_SKY
static void gps_format_checks(void)
{
	static const struct { uint8_t format; const char *expect; } cases[] = {
		{ UI_POS_DEGREES, "expect:shows=42.360100_N" },
		{ UI_POS_DMS, "expect:shows=42_21'36.3\"N expect:hides=42.360100_N" },
		{ UI_POS_GRID, "expect:shows=FN42li expect:hides=42.360100_N" },
#if CONFIG_GPS_UTM
		// Boston (42.3601 N, 71.0589 W), independently projected with PROJ EPSG:32619.
		{ UI_POS_UTM, "expect:shows=19N_330448E expect:shows=4691812N expect:hides=42.360100_N" },
#endif
#if CONFIG_GPS_MGRS
		// ... and as MGRS, by NGA GEOTRANS and by Krueger's series
		{ UI_POS_MGRS, "expect:shows=19T_CG expect:shows=30448_91812 expect:hides=330448E" },
#endif
	};
	char err[300];
	for (int g = 0; g < sim_geom_count; g++) {
		for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
			sim_reset(&sim_geoms[g], SIM_MAP_K);
			ui_svc_setting_set(UI_SET_POS_FORMAT, cases[i].format);
			if (!sim_run("ok 6 2 expect:screen=gps expect:shows=4_km/h", err, sizeof err) ||
			    !sim_run(cases[i].expect, err, sizeof err)) {
				printf("FAIL GPS format %u [%s]: %s\n", cases[i].format, sim_geoms[g].name, err);
				fails++;
			}
		}
	}
#if CONFIG_GPS_MGRS
	// Elsewhere (Krueger's series, 4 terms): the equator from the south, Norway's and Svalbard's wide zones, the last band
	static const struct { int32_t lat, lon; const char *expect; } mgrs[] = {
		{ 488582000, 22945000, "expect:shows=31U_DQ expect:shows=48251_11932" },
		{ -338568000, 1512153000, "expect:shows=56H_LH expect:shows=34900_52288" },
		{ 603913000, 53221000, "expect:shows=32V_KN expect:shows=97353_00648" },
		{ -1800000, -784700000, "expect:shows=17M_QV expect:shows=81616_80085" },
		{ 782232000, 156267000, "expect:shows=33X_WG expect:shows=14278_83355" },
		{ 850000000, 0, "expect:shows=MGRS expect:hides=31X" },
	};
	for (size_t i = 0; i < sizeof mgrs / sizeof mgrs[0]; i++) {
		char script[48];
		sim_reset(sim_geom_find("240x320"), SIM_MAP_K);
		ui_svc_setting_set(UI_SET_POS_FORMAT, UI_POS_MGRS);
		snprintf(script, sizeof script, "pos:%d,%d ok 6 2", (int)mgrs[i].lat, (int)mgrs[i].lon);
		if (!sim_run(script, err, sizeof err) || !sim_run(mgrs[i].expect, err, sizeof err)) {
			printf("FAIL MGRS %u: %s\n", (unsigned)i, err);
			fails++;
		}
	}
#endif
#if CONFIG_APRS_OWN
	// How to type an APRS frequency, in the line below the list
	static const char *const own[] = { "ok 6 8 down down expect:shows=Hold_OK:_type",
		"ok 6 8 down down long:ok 1 4 5 8 expect:shows=OK_set expect:shows=145.8", "ok 6 8 down expect:hides=Hold_OK" };
	for (size_t i = 0; i < sizeof own / sizeof own[0]; i++) {
		sim_reset(sim_geom_find("240x320i10x5"), SIM_MAP_K);
		if (!sim_run(own[i], err, sizeof err)) {
			printf("FAIL APRS frequency %u: %s\n", (unsigned)i, err);
			fails++;
		}
	}
#endif
#if CONFIG_THEME_RED
	// Red on black: no highlight color to choose; an alert's words aren't the color under them (an issue of the sim's own)
	static const char *const red[] = {
		"theme:red ok 7 2 down down down ok expect:toast=This_theme expect:set7=3",
		"theme:red emergency:91,HARBOR expect:shows=EMERGENCY expect:shows=HARBOR",
		"theme:red style:wavex emergency:91,HARBOR expect:shows=EMERGENCY expect:shows=HARBOR",
		"theme:red style:modern emergency:91,HARBOR expect:shows=EMERGENCY", "theme:red style:tactical rx:91,91 expect:shows=RX",
	};
	for (size_t i = 0; i < sizeof red / sizeof red[0]; i++) {
		sim_reset(sim_geom_find("240x320i10x5"), SIM_MAP_K);
		if (!sim_run(red[i], err, sizeof err)) {
			printf("FAIL red theme %u: %s\n", (unsigned)i, err);
			fails++;
		}
	}
#endif
	// An FM station's text, in pages of whole words, without a key pressed
	sim_reset(sim_geom_find("240x320i10x5"), SIM_MAP_K);
	if (!sim_run("bcast ok up ok rds:VALLEY,Evening_news_at_six_with_the_weather_for_Harbor_and_Cedar "
		     "wait:1100", err, sizeof err)) {
		printf("FAIL FM station text: %s\n", err); fails++;
	}
#if CONFIG_RDS_EXTRA
	if (!sim_run("rdsaf:983,1015 expect:shows=Also_on expect:shows=98.3 expect:shows=101.5 rdsaf:983", err, sizeof err)) {
		printf("FAIL FM station's other frequencies: %s\n", err); fails++;
	}
#endif
	bool first = false, last = false;
	for (int i = 0; i < 8; i++) {
		first = first || sim_run("expect:shows=Evening_news", err, sizeof err);
		last = last || sim_run("expect:shows=Cedar", err, sizeof err);
		sim_run("wait:1000", err, sizeof err);
	}
	if (!first || !last) {
		printf("FAIL FM station text: %s\n", !first ? "its first page never showed" : "its last page never showed"); fails++;
	}
#if CONFIG_UNITS
	sim_reset(sim_geom_find("240x320"), SIM_MAP_K);
	if (!sim_run("units:imperial ok 6 2 expect:screen=gps expect:shows=2_mph expect:hides=km/h", err, sizeof err)) {
		printf("FAIL GPS speed in mph: %s\n", err); fails++;
	}
#endif
}
#endif

// #1198: a diagnostics line wider than the screen goes on in the next row, and paging shows every line once
static void diag_wrap_checks(void)
{
	char err[300], script[40], issues[SIM_LAYOUT_MAX][160];
	for (int g = 0; g < sim_geom_count; g++) {
#if CONFIG_P25_TRUNK
		// the trunked channel's own lines too: every word of them on the screen, none past its edge
		sim_reset(&sim_geoms[g], SIM_MAP_K);
		if (sim_geoms[g].h < 120)
			;	// too low for all of them: no radio with P25 has that screen
		else if (!sim_run("p25tbusy ok 6 7 expect:shows=RFSS expect:shows=ADJ expect:shows=ID", err, sizeof err)) {
			printf("FAIL diagnostics P25 [%s]: %s\n", sim_geoms[g].name, err);
			fails++;
		} else if (sim_layout_issues(issues, SIM_LAYOUT_MAX) > 0) {
			printf("FAIL diagnostics P25 [%s]: %s\n", sim_geoms[g].name, issues[0]);
			fails++;
		}
#endif
		sim_reset(&sim_geoms[g], SIM_MAP_K);
		snprintf(script, sizeof script, "diaglines ok 6 7");
		bool ok = sim_run(script, err, sizeof err);
		int line = 0;
		for (int page = 0; ok && line < SIM_DIAG_LINES && page < SIM_DIAG_LINES; page++) {
			if (line > 0) {		// the page before ended with it
				snprintf(script, sizeof script, "expect:hides=L%02d", line - 1);
				if (!sim_run(script, err, sizeof err)) {
					printf("FAIL diagnostics lines [%s]: L%02d twice\n", sim_geoms[g].name, line - 1);
					fails++;
				}
			}
			for (; line < SIM_DIAG_LINES; line++) {
				snprintf(script, sizeof script, "expect:shows=L%02d", line);
				if (!sim_run(script, err, sizeof err))
					break;
			}
			if (sim_layout_issues(issues, SIM_LAYOUT_MAX) > 0) {
				printf("FAIL diagnostics lines [%s]: %s\n", sim_geoms[g].name, issues[0]);
				fails++;
				break;
			}
			snprintf(script, sizeof script, "quick");
			ok = sim_run(script, err, sizeof err);
		}
		if (line != SIM_DIAG_LINES) {
			printf("FAIL diagnostics lines [%s]: L%02d not shown\n", sim_geoms[g].name, line);
			fails++;
		}
	}
}

static void no_battery_checks(void)
{
	static const struct { const char *name, *script, *expect; } cases[] = {
		{ "strip with a battery", "", "shows=84%" },
		{ "strip", "nobattery", "hides=%" },
		{ "no warning", "nobattery battery:14", "banner=none" },
		{ "Tools with a battery", "ok 6 9", "screen=info shows=Battery" },
		{ "Battery voltage", "battery-mv:7600 ok 6 9", "screen=info shows=7.6_V" },
		{ "Tools", "nobattery ok 6", "hides=Battery" },
		{ "Tools keep their numbers", "nobattery ok 6 7", "screen=diag" },
		{ "Tools: Roaming is 6", "nobattery ok 6 6", "screen=roaming" },
		{ "Tools: no Battery to open", "nobattery ok 6 9", "toast=No_item" },
		{ "Power settings with a battery", "ok 7 7", "shows=Battery_saver shows=Low_battery" },
		{ "Power settings", "nobattery ok 7 7", "hides=Battery_saver hides=Low_battery shows=Auto_power_off" },
		// a radio that measures its DC input: the last tool is Supply with the reading, nothing battery-only
		{ "Tools: Supply", "supply:13800 " TOOLS_LAST_EXISTING, "shows=Supply shows=13.8_V hides=Battery" },
		{ "Supply page", "supply:13800 ok 6 9", "screen=info shows=13.8_V hides=%" },
		{ "Supply: no warning", "supply:9000 battery:14", "banner=none hides=%" },
		{ "Supply: no battery settings", "supply:13800 ok 7 7", "hides=Battery_saver hides=Low_battery" },
	};
	char err[300], buf[200];
	for (int g = 0; g < sim_geom_count; g++) {
		for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
			sim_reset(&sim_geoms[g], SIM_MAP_K);
			snprintf(buf, sizeof buf, "%s", cases[i].script);
			bool ok = sim_run(buf, err, sizeof err);
			char *o = buf;	// "a=b c=d" -> "expect:a=b expect:c=d"
			for (const char *p = cases[i].expect; ok && *p && o < buf + sizeof buf - 16;) {
				while (*p == ' ')
					p++;
				memcpy(o, "expect:", 7);
				o += 7;
				while (*p && *p != ' ' && o < buf + sizeof buf - 2)
					*o++ = *p++;
				*o++ = ' ';
			}
			*o = 0;
			if (ok)
				ok = sim_run(buf, err, sizeof err);
			if (!ok) {
				printf("FAIL no battery %s [%s]: %s\n", cases[i].name, sim_geoms[g].name, err);
				fails++;
			}
		}
	}
}

// The volume bar when the knob turns (#354): over whatever screen is open, 3 s after the last change; never at
// power-up, for an unchanged level, a radio without a knob or the debug link taking over. EP and BVA cases, then a
// seeded property run: the bar shows exactly when the knob's level changed in the last 3 s, at that level
#if CONFIG_VOLUME_BAR
static bool vol_run(const sim_geom_t *g, const char *script, const char *expect, char *err, size_t len)
{
	char buf[600];
	sim_reset(g, SIM_MAP_K);
	snprintf(buf, sizeof buf, "%s", script);
	if (!sim_run(buf, err, len))
		return false;
	char *o = buf;
	for (const char *p = expect; *p && o < buf + sizeof buf - 16;) {
		while (*p == ' ')
			p++;
		memcpy(o, "expect:", 7);
		o += 7;
		while (*p && *p != ' ' && o < buf + sizeof buf - 2)
			*o++ = *p++;
		*o++ = ' ';
	}
	*o = 0;
	return sim_run(buf, err, len);
}

static void volume_bar_checks(void)
{
	static const struct { const char *name, *script, *expect; } cases[] = {
		{ "a turn shows the level", "knob:50 knob:75", "volbar=12 shows=Vol wake=1 screen=home" },
		{ "power-up: none", "knob:50", "volbar=-1" },
		{ "the same level: none", "knob:50 wait:4000 knob:50", "volbar=-1" },
		{ "down to silent", "knob:50 knob:0", "volbar=0" },
		{ "a whisper is not silent", "knob:50 knob:1", "volbar=1" },
		{ "full", "knob:50 knob:100", "volbar=16" },
		{ "still there at 2.9 s", "knob:50 knob:60 wait:2900", "volbar=10" },
		{ "gone at 3 s", "knob:50 knob:60 wait:3000", "volbar=-1 hides=Vol" },
		{ "a turn at 2 s keeps it", "knob:50 knob:60 wait:2000 knob:70 wait:2900", "volbar=11" },
		{ "over a menu, which stays", "ok knob:50 knob:60", "volbar=10 screen=hub" },
		{ "no knob: none", "softvol knob:50 knob:75", "volbar=-1" },
		{ "the debug link takes over: none", "knob:50 override:80", "volbar=-1" },
		{ "and gives it back: none", "knob:50 override:80 knob:30", "volbar=-1" },
		{ "a turn after it gave back", "knob:50 override:80 knob:30 knob:40", "volbar=6" },
		{ "the debug link takes over while it shows: gone", "knob:50 knob:75 override:0", "volbar=-1 hides=Vol" },
		{ "Home: in the hint row", "knob:50 knob:60", "volbar_at=bottom" },
		{ "over Quick", "quick knob:50 knob:60", "volbar=10 screen=quick" },
		{ "hints off: in the strip", "hints:off knob:50 knob:60", "volbar=10 volbar_at=top" },
	};
	char err[300];
	for (int g = 0; g < sim_geom_count; g++) {
		for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
			if (!vol_run(&sim_geoms[g], cases[i].script, cases[i].expect, err, sizeof err)) {
				printf("FAIL volume bar %s [%s]: %s\n", cases[i].name, sim_geoms[g].name, err);
				fails++;
			}
		}
	}
	// Where Quick's tiles fill the bottom row (160x128) the bar goes to the strip and cuts no tile
	if (!vol_run(sim_geom_find("160x128"), "quick knob:50 knob:60", "volbar_at=top", err, sizeof err)) {
		printf("FAIL volume bar Quick 160x128 in the strip: %s\n", err);
		fails++;
	}
	// Property: random turns and pauses against a model of the rule
	uint32_t seed = 0x354u;
	const sim_geom_t *g = sim_geom_find("160x128");
	for (int it = 0; it < 200; it++) {
		char script[500] = "knob:50", expect[40], err2[300];
		int level = 50, since = 1 << 20;	// ms since the last change
		size_t n = strlen(script);
		for (int k = 0; k < 6; k++) {
			seed = seed * 1103515245u + 12345u;
			int pct = (int)((seed >> 8) % 101u), wait = (int)((seed >> 20) % 5u) * 1000;
			if ((seed >> 4) % 3u == 0)
				pct = level;		// the same level again
			int w = snprintf(script + n, sizeof script - n, " knob:%d wait:%d", pct, wait);
			if (w < 0 || (size_t)w >= sizeof script - n) {
				script[n] = 0;	// the buffer is full: drop the cut step, the steps so far make the case
				break;
			}
			n += (size_t)w;
			since = pct != level ? wait : since + wait;
			level = pct;
		}
		int step = level == 0 ? 0 : (level * RADIO_VOLUME_MAX + 50) / 100;
		step = level != 0 && step < 1 ? 1 : step;
		snprintf(expect, sizeof expect, "volbar=%d", since < 3000 ? step : -1);
		if (!vol_run(g, script, expect, err2, sizeof err2)) {
			printf("FAIL volume bar property [%s]: %s\n", script, err2);
			fails++;
			break;
		}
	}
}
#endif

// A page's title is centered on every display class. Where it shares the status strip (displays under UI_TALL_PX)
// the battery gives way to it; on tall displays the strip above the title row keeps the battery
static void title_row_checks(void)
{
	char err[300], buf[200];
	for (int g = 0; g < sim_geom_count; g++) {
		bool merged = sim_geoms[g].h - 2 * sim_geoms[g].inset_tb < UI_TALL_PX;	// as ui_draw_top's gfx_height()
		sim_reset(&sim_geoms[g], SIM_MAP_K);
		snprintf(buf, sizeof buf, "ok 7 expect:screen=settings expect:centered=Settings expect:%s=%%", merged ? "hides" : "shows");
		bool ok = sim_run(buf, err, sizeof err);
		if (ok) {	// a group page, opened from its sentence case row
			sim_reset(&sim_geoms[g], SIM_MAP_K);
			snprintf(buf, sizeof buf, "ok 7 3 expect:centered=Talk_&_Listen");
			ok = sim_run(buf, err, sizeof err);
		}
		if (!ok) {
			printf("FAIL title row [%s]: %s\n", sim_geoms[g].name, err);
			fails++;
		}
	}
}

// Home's talk target line drops a contact name that only repeats the ID ("TG 201 TG 201" on the DB25-D, 2026-10-17)
#if CONFIG_CALL_RECORD
// sm00Z: the recordings (Tools > Recordings), the call log from the data flash and the Replay call key (ui_calls.c)
static void calls_checks(void)
{
	static const struct { const char *what, *script; } t[] = {
		{ "none", "recordings expect:screen=recordings expect:shows=Nothing back calllog expect:screen=call-log "
			  "expect:shows=No_calls back replaykey wait:200 expect:toast=No_recording" },
		{ "play and stop", "calls:40 recordings expect:shows=Ops expect:shows=0:08 ok wait:1200 expect:shows=0:01/0:08 ok wait:300 "
				   "expect:hides=/0:08" },
		{ "lock", "ctx expect:screen=recording expect:shows=Talk_group down ok wait:300 expect:shows=On ok wait:300 "
			  "expect:shows=Off ok wait:300 back wait:200 expect:screen=recordings expect:shows=Locked_18:48" },
		{ "delete", "ctx down down ok expect:shows=OK_again expect:screen=recording ok wait:300 expect:toast=Deleted "
			    "expect:screen=recordings expect:hides=18:48" },
		{ "priority", "ok wait:500 recprio expect:toast=Stopped wait:4000 expect:hides=0:00/" },
		{ "manual", "back calllog wait:200 ok expect:screen=actions expect:shows=Record_its_calls up ok wait:300 "
			    "expect:shows=On expect:toast=Counts_when wait:4000 ok wait:300 expect:hides=Counts back back recordings wait:200" },
		{ "key", "back back wait:3000 replaykey wait:300 expect:toast=Replay replaykey" },
#if CONFIG_FM_RECORD
		{ "AM, a frequency", "wait:4000 amcall recordings expect:shows=118.3 expect:shows=0:12 ctx expect:screen=recording "
				     "expect:shows=Channel expect:shows=Frequency expect:hides=Talk_group back back" },
		{ "FM, the channel's name", "fmcall recordings ctx expect:screen=recording expect:shows=Channel "
					    "expect:hides=Talk_group back back wait:3000 replaykey wait:300 expect:toast=Replay replaykey" },
#endif
	};
	char err[300];
	for (int g = 0; g < sim_geom_count; g++) {
		sim_reset(&sim_geoms[g], SIM_MAP_K);
		for (unsigned i = 0; i < sizeof t / sizeof t[0]; i++) {
			if (!sim_run(t[i].script, err, sizeof err)) {
				printf("FAIL calls, %s, %s: %s\n", sim_geoms[g].name, t[i].what, err);
				fails++;
				break;
			}
		}
	}
#if CONFIG_TEN_CODES
	// Tools > 10-codes: the common list, digits, the owner's list before it and in it, one not in order
	static const char *const ten[] = {
		"tencodes expect:screen=ten-codes expect:shows=10-0:_Deceased,_or 5 0 wait:100 expect:shows=10-50_Traffic_accident expect:shows=10-50:_Traffic_accident "
		"9 9 wait:100 expect:shows=10-99_Wanted 7 wait:100 expect:shows=10-7_Out_of up 3 wait:100 expect:shows=10-3_Stop back",
		"tencodes:1 expect:shows=Code_3_Lights expect:shows=Code_3:_Lights 5 0 wait:100 expect:shows=10-50_Crash "
		"expect:hides=10-50_Traffic expect:shows=10-50:_Crash,_no expect:shows=Elsewhere: up 9 wait:100 expect:shows=10-9_Need_help "
		"9 wait:100 expect:shows=10-99_Done up 8 wait:100 expect:shows=10-8_In_service back",
		"tencodes:2 expect:shows=10-50_Crash down wait:100 expect:shows=10-9:_Need_help 7 wait:100 expect:shows=10-7:_Out_of_service back",
		// "Code 3": response codes, the common ones and the owner's; places, the owner's alone; none at all
		"localcodes expect:screen=local-codes expect:shows=Response_codes expect:shows=Code_1:_Routine 3 wait:100 expect:shows=Code_3:_Lights back",
		"localcodes:2 expect:shows=Code_1:_Station expect:shows=Elsewhere: 3 wait:100 expect:shows=Code_3:_Harbor up 7 wait:100 expect:shows=Code_7:_Meal back",
		"localcodes:13 expect:shows=Location_codes expect:shows=Code_1:_Station expect:hides=Elsewhere: 1 2 wait:100 expect:shows=Loc_12:_Mesa up 7 wait:100 expect:hides=Meal back",
		"localcodes:10 expect:shows=Location_codes expect:shows=Add_yours expect:hides=Routine 3 expect:hides=Routine back expect:screen=home",
		"ok 6 5 expect:screen=ten-codes back down expect:focus=Location_codes ok expect:screen=local-codes back back back expect:screen=home "
		"localcodes:20 back ok 6 5 back down expect:focus=Pagers back back expect:screen=home localcodes back",
	};
	for (int g = 0; g < sim_geom_count; g++) {
		sim_reset(&sim_geoms[g], SIM_MAP_K);
		for (unsigned i = 0; i < sizeof ten / sizeof ten[0]; i++) {
			if (!sim_run(ten[i], err, sizeof err)) {
				printf("FAIL 10-codes %u, %s: %s\n", i, sim_geoms[g].name, err);
				fails++;
			}
		}
	}
#endif
#if CONFIG_SCAN_ZONES
	// Zones to Scan: a zone picked puts the first set in use, the first row goes through the sets, and a scan is named by it
	static const char *const zs[] = {
		"scanzones wait:200 expect:screen=scanzones expect:shows=This_zone expect:hides=In ok expect:shows=Set_1 ok expect:shows=This_zone",
		"down ok expect:shows=Set_1 expect:shows=In up ok expect:shows=Set_2 expect:hides=In ok expect:shows=This_zone",
		"scanset:3,Weekend ok ok expect:shows=Set_2 ok expect:shows=Weekend down ok up expect:shows=In back",
		"ok 6 1 expect:toast=Scanning_Weekend expect:scanning=1 ok 6 1",
	};
	for (int g = 0; g < sim_geom_count; g++) {
		sim_reset(&sim_geoms[g], SIM_MAP_K);
		for (unsigned i = 0; i < sizeof zs / sizeof zs[0]; i++) {
			if (!sim_run(zs[i], err, sizeof err)) {
				printf("FAIL scan zones %s step %u: %s\n", sim_geoms[g].name, i, err);
				fails++;
			}
		}
	}
#endif
#if CONFIG_AIS
	// Boats: from any channel; the list, one of them, the radar with and without our position; cleared; refused
	static const char *const bt[] = {
		"noboats:0 pos:nofix boatspage expect:screen=boats expect:shows=161.975 expect:shows=No_boats boats:3 wait:300 expect:shows=MESA_TUG "
		"expect:hides=No_boats 1 expect:screen=boats-radar expect:shows=No_GPS wait:300 up up down back expect:screen=boats back expect:screen=home",
		"pos:fix pos:390000000,-940000000 boatspage boats:5 wait:300 expect:shows=km_ down down down ok expect:screen=boat expect:shows=Distance "
		"back back",
		"pos:390000000,-940000000 boatspage boats:1 wait:300 ok expect:screen=boat expect:shows=CEDAR_STAR expect:shows=Cargo expect:shows=Under_way "
		"expect:shows=11.4_kn expect:shows=245_SW down down down down down down down down down down down expect:shows=366000001 "
		"back expect:screen=boats ctx expect:shows=again boats:1 1 expect:screen=boats-radar expect:shows=CEDAR_STAR back expect:screen=boats "
		"ctx expect:shows=again ctx wait:300 expect:shows=No_boats back",
		"noboats boatspage expect:shows=Not_possible noboats:0 ok wait:300 expect:shows=161.975 back expect:screen=home",
	};
	for (int g = 0; g < sim_geom_count; g++) {
		sim_reset(&sim_geoms[g], SIM_MAP_K);
		for (unsigned i = 0; i < sizeof bt / sizeof bt[0]; i++) {
			if (!sim_run(bt[i], err, sizeof err)) {
				printf("FAIL boats %u, %s: %s\n", i, sim_geoms[g].name, err);
				fails++;
			}
		}
	}
#endif
#if CONFIG_ACARS
	// Aircraft: the messages, one read whole while others come in, another channel, cleared, refused
	static const char *const pl[] = {
		"noboats:0 planespage expect:screen=aircraft expect:shows=131.550 expect:shows=experimental expect:shows=No_messages planes:5 wait:300 "
		"expect:shows=XC0789:_ETA expect:hides=No_messages ok expect:screen=aircraft-text expect:shows=N9012C expect:shows=flight_XC0789 "
		"expect:shows=5Z expect:shows=ETA_1432 planes:3 wait:100 expect:shows=ETA_1432 back expect:screen=aircraft expect:shows=N5678B:_GATE",
		"1 wait:300 expect:shows=130.025 ctx expect:shows=again 1 wait:300 expect:shows=129.125 expect:shows=N5678B ctx ctx wait:300 "
		"expect:shows=No_messages expect:shows=129.125 back expect:screen=home",
		"planespage planes:2 wait:300 expect:shows=XB0456:_Link ok expect:shows=Q0 expect:shows=XB0456 back back",
		"planespage planes:6 wait:300 ok expect:shows=ENGINE down down down down down down down down down down down down expect:shows=LAST back back",
		"noboats planespage expect:shows=Not_possible noboats:0 ok wait:300 expect:shows=131.550 back expect:screen=home",
	};
	for (int g = 0; g < sim_geom_count; g++) {
		sim_reset(&sim_geoms[g], SIM_MAP_K);
		for (unsigned i = 0; i < sizeof pl / sizeof pl[0]; i++) {
			if (!sim_run(pl[i], err, sizeof err)) {
				printf("FAIL aircraft %u, %s: %s\n", i, sim_geoms[g].name, err);
				fails++;
			}
		}
	}
#endif
#if CONFIG_SATELLITES
	// Satellites: the passes, one of them looked at, followed as it rises, its other frequencies, the end; the reminder
	static const char *const sp[] = {
		"satpage expect:screen=satellites expect:shows=No_satellites back expect:screen=home sats:4 satpage expect:shows=Orbit_data_2_days "
		"expect:shows=ISS expect:shows=SO-50 expect:hides=No_satellites back",
		"satpage satnotime wait:300 expect:shows=Waiting_for_the_time expect:hides=ISS satnotime:0 wait:9000 expect:shows=ISS back "
		"sats:4,15 satpage expect:shows=Orbit_data_17_days expect:shows=Get_it_new back sats:4,40 satpage expect:shows=orbit_data_is back "
		"sats:4,-1 satpage expect:shows=1_day_old back sats:0 satpage expect:shows=No_satellites back",
		// Before the pass, armed, up, the frequencies in turn, stopped and on again, over: the channel is back
		"sats:4 satpage ok expect:screen=satellite expect:shows=Rises_in expect:shows=437.800_MHz expect:shows=voice expect:shows=OK_follow "
		"expect:freq=453625000 ok expect:toast=Followed_when wait:4000 expect:shows=OK_stop expect:freq=453625000 satrise:0,3 wait:1500 expect:shows=Sets_in "
		"expect:shows=rising expect:shows=437.8 expect:shows=voice expect:shows=+",
		"ctx wait:1200 expect:shows=145.80 expect:shows=pictures ctx wait:1200 expect:shows=145.82 expect:shows=data ctx wait:1200 expect:shows=437.8 "
		"ok wait:300 expect:shows=OK_follow expect:freq=453625000 ok wait:1500 expect:shows=OK_stop satrise:0,3000 expect:toast=It_has_set wait:1500 "
		"expect:shows=Rose expect:freq=453625000 ok expect:freq=453625000 back expect:screen=satellites back expect:screen=home expect:freq=453625000",
		// Left while it is followed: over too. One without a frequency
		"sats:4 satpage ok satrise:0,60 ok wait:1500 expect:shows=OK_stop back expect:screen=satellites back expect:screen=home expect:freq=453625000",
		// The reminder's settings: from the list, and from the alerts
		"sats:7 satpage ctx expect:screen=group expect:shows=Pass_reminder expect:shows=Off ok wait:300 expect:shows=On down down down expect:shows=7/7 ok "
		"expect:screen=satellite-pick expect:shows=PO-101 ok wait:300 expect:shows=Off back expect:shows=6/7 back back expect:screen=home",
		// Told once, five minutes before, on its screen; the low ones and the one turned off never; opened from there
		"sats:4 satpage remind:0 back expect:screen=home satrise:3,-310 wait:2000 expect:screen=home expect:again=0 wait:11000 expect:screen=alerted "
		"expect:shows=SATELLITE expect:shows=SO-50 expect:shows=Rises_in_5_min expect:shows=49 expect:again=1 wait:5000 expect:again=1 "
		"ctx expect:screen=satellite expect:shows=Rises_in expect:shows=SO-50 back expect:screen=home wait:5000 expect:screen=home expect:again=1 "
		"satrise:0,-290 wait:3000 expect:screen=home expect:again=1",
		"remind:0 satpage ctx ok expect:shows=Off back back wait:300 expect:screen=home",
	};
	for (int g = 0; g < sim_geom_count; g++) {
		sim_reset(&sim_geoms[g], SIM_MAP_K);
		for (unsigned i = 0; i < sizeof sp / sizeof sp[0]; i++) {
			if (!sim_run(sp[i], err, sizeof err)) {
				printf("FAIL satellites %u, %s: %s\n", i, sim_geoms[g].name, err);
				fails++;
			}
		}
	}
#endif
#if CONFIG_SSTV
	// SSTV pictures: listening, one that comes in line by line and is kept, too little of one; the saved ones, one of them and through
	// them, deleted by # twice; on the space station's frequency from a channel that isn't FM, and back
	static const char *const tv[] = {
		"sstvpage expect:screen=sstv expect:shows=experimental expect:shows=Listening_for expect:shows=Saved_pictures:_0 1 expect:screen=sstv-list "
		"expect:shows=No_pictures_yet ok expect:screen=sstv-list ctx expect:screen=sstv-list back expect:screen=sstv sstvrx:10 expect:shows=PD120 expect:shows=4% "
		"expect:shows=s_left expect:hides=Listening_for sstvrx:124 expect:shows=50%,_62_s_left sstvrx:248 expect:shows=100% sstvrx:0 expect:toast=Picture_saved "
		"wait:4000 expect:shows=Listening_for expect:shows=Saved_pictures:_1",
		"1 expect:shows=PD120 ok expect:screen=sstv-picture expect:shows=100%,_ISS expect:shows=437.550_MHz expect:shows=#_delete expect:hides=Up/Dn ctx "
		"expect:toast=#_again:_delete_it down ctx expect:toast=#_again:_delete_it expect:screen=sstv-picture ctx expect:toast=Picture_deleted expect:screen=sstv-list expect:shows=No_pictures_yet back back expect:screen=home",
		// Too little of one isn't kept; begun late there is no time left; stopped, its picture is kept as it is
		"sstvpage sstvrx:20,5 expect:shows=Martin_1 sstvrx:0 wait:300 expect:shows=Saved_pictures:_0 sstvrx:100,2,late expect:shows=PD180 expect:shows=40% "
		"expect:hides=s_left ok wait:300 expect:toast=Picture_saved wait:4000 expect:shows=Stopped expect:shows=Saved_pictures:_1 ok wait:300 expect:shows=Listening_for back expect:screen=home",
		"nosstv sstvpage expect:shows=Not_possible nosstv:0 ok wait:300 expect:shows=Listening_for back expect:screen=home",
		// Through them and around, one deleted from the list, one from its page, the oldest, while another comes in
		"sstvpics:10 sstvpage expect:shows=Saved_pictures:_10 1 expect:shows=PD180 expect:shows=62% ctx expect:toast=#_again:_delete_it up down "
		"ctx expect:toast=#_again:_delete_it ctx expect:toast=Picture_deleted ok expect:screen=sstv-picture expect:shows=62%,_ISS up up up up up up up up up expect:shows=62%,_ISS",
		"up expect:shows=Picture_1 ctx expect:toast=#_again:_delete_it ctx expect:toast=Picture_deleted expect:screen=sstv-picture expect:hides=Picture_1 sstvrx:248 sstvrx:0 "
		"expect:screen=sstv-picture sstvbusy ctx ctx expect:toast=Busy:_try_again expect:screen=sstv-picture sstvbusy:0 back back expect:shows=Saved_pictures:_9 back expect:screen=home",
		// A new picture takes the open one's place in the list: the page stays with it
		"sstvpics:10 sstvpage 1 ok expect:screen=sstv-picture sstvrx:248 sstvrx:0 up expect:shows=PD120 down down expect:screen=sstv-picture back back back expect:screen=home",
		// Its frequencies with #, only away from the channel: on an FM channel and stopped it does nothing
		"chmode:p25 sstvpage expect:shows=437.550 expect:shows=#_MHz ctx wait:300 expect:shows=437.545 ctx wait:300 expect:shows=437.540 sstvrx:60,0 expect:shows=#_MHz "
		"ctx wait:300 expect:shows=145.800 sstvrx:0 ctx wait:300 ctx wait:300 ctx wait:300 wait:4000 expect:shows=437.550 ok wait:300 expect:hides=#_MHz ctx wait:300 "
		"expect:shows=Stopped back expect:screen=home chmode:fm sstvpage expect:hides=437.550 expect:hides=#_MHz ctx wait:300 expect:shows=Listening_for back expect:screen=home",
	};
	for (int g = 0; g < sim_geom_count; g++) {
		sim_reset(&sim_geoms[g], SIM_MAP_K);
		for (unsigned i = 0; i < sizeof tv / sizeof tv[0]; i++) {
			if (!sim_run(tv[i], err, sizeof err)) {
				printf("FAIL sstv %u, %s: %s\n", i, sim_geoms[g].name, err);
				fails++;
			}
		}
	}
#if CONFIG_SATELLITES
	// From a satellite that is followed: it still is, and back there
	for (int g = 0; g < sim_geom_count; g++) {
		sim_reset(&sim_geoms[g], SIM_MAP_K);
		if (!sim_run("sats:4 satpage ok 1 expect:screen=satellite satrise:0,60 ok wait:1500 1 expect:screen=sstv expect:shows=437.8 expect:shows=Listening_for "
			     "sstvrx:200 expect:shows=PD120 back expect:screen=satellite expect:shows=Sets_in expect:shows=437.8 back back expect:freq=453625000", err, sizeof err)) {
			printf("FAIL sstv from a satellite, %s: %s\n", sim_geoms[g].name, err);
			fails++;
		}
	}
#endif
#endif
#if CONFIG_TONE_LEARN
	// Pager tones learned: off at first, turned on; the pages heard, told once; one opened, named, forgotten; the VFO's
	static const char *const lt[] = {
		"learned expect:screen=learnedtones expect:shows=Off expect:shows=On:_keeps ok wait:100 expect:shows=No_pages_heard "
		"tones:1 wait:300 expect:toast=New_pager_tones:_Tools expect:shows=1006.9_/_1251.4 expect:hides=No_pages wait:4000",
		"down ok expect:screen=learnedtone expect:shows=1006.9_/_1251.4_Hz expect:shows=1.0_/_3.0_s expect:shows=x1 "
		"ok expect:screen=text 2 wait:1500 3 wait:1500 ok expect:screen=learnedtone back "
		"expect:shows=AD expect:hides=1006.9",
		"tones:1 wait:300 expect:toast= tones:2 wait:4000 tones:3 wait:4000 tones:4 wait:4000 expect:shows=1084.0_Hz expect:shows=Keys_1234 "
		"down ok expect:shows=8.0_s expect:shows=digital back down down ok expect:shows=VFO expect:hides=A_name_makes "
		"down ok expect:shows=OK_again ok expect:screen=learnedtones expect:hides=349.0 back back",
	};
	for (int g = 0; g < sim_geom_count; g++) {
		sim_reset(&sim_geoms[g], SIM_MAP_K);
		for (unsigned i = 0; i < sizeof lt / sizeof lt[0]; i++) {
			if (!sim_run(lt[i], err, sizeof err)) {
				printf("FAIL learned tones %u, %s: %s\n", i, sim_geoms[g].name, err);
				fails++;
			}
		}
		while (learned_tones_count() != 0) {
			learned_tone_t lr;
			(void)learned_tone(0, &lr);
			(void)learned_tone_forget(&lr);
		}
		(void)ui_svc_setting_set(UI_SET_TONE_LEARN, 0);
	}
#endif
#if CONFIG_PAGERS
	// Pagers: they come in while the page is open, the latest first; one read whole; a channel that can't
	static const char *const pg[] = {
		"pagers expect:screen=pagers expect:shows=quiet_FM expect:hides=No_messages back "
		"vfokey dlmode:fm wait:300 pagers expect:screen=pagers expect:shows=No_messages expect:shows=experimental pages:3 wait:300 "
		"expect:shows=CEDAR expect:shows=Tone_only expect:shows=Pine expect:hides=No_messages",
		"down down ok expect:screen=page expect:shows=1234567_D expect:shows=1200 expect:shows=CEDAR pages:1 wait:100 "
		"expect:shows=1234567_D back expect:screen=pagers back",
		"ownpagers pagers wait:300 expect:shows=1:_mine pages:3 wait:300 expect:screen=alerted "
		"expect:shows=PAGER_MESSAGE expect:shows=Pine_Office expect:shows=Pine_station back expect:screen=pagers expect:shows=CEDAR expect:shows=Pine_Office:_Pi "
		"expect:shows=Harbor:_Tone 1 wait:300 expect:shows=1:_all expect:hides=CEDAR expect:shows=Pine_Office:_Pi alshow:3,1 pages:4 wait:300 expect:screen=pagers expect:hides=CEDAR "
		"ok expect:screen=page expect:shows=Pine_Office,_1000200 back 1 wait:300 pages:1 wait:300 expect:shows=CEDAR expect:shows=1:_mine back alshow:3,0 ownpagers:0",
	};
	for (int g = 0; g < sim_geom_count; g++) {
		sim_reset(&sim_geoms[g], SIM_MAP_K);
		for (unsigned i = 0; i < sizeof pg / sizeof pg[0]; i++) {
			if (!sim_run(pg[i], err, sizeof err)) {
				printf("FAIL pagers %u, %s: %s\n", i, sim_geoms[g].name, err);
				fails++;
			}
		}
	}
#endif
#if CONFIG_ALERTS
	// The alerts (Tools > Alerts): the list, one with a recording, ones without, cleared
#if CONFIG_WEATHER
#define WX_DOWN "down down "
#else
#define WX_DOWN ""
#endif
#if CONFIG_SATELLITES
#define PASS_DOWN "down expect:focus=Pass_reminder "
#else
#define PASS_DOWN ""
#endif
	static const struct { const char *what, *script; } al[] = {
		{ "none", "alerts expect:screen=alerts expect:shows=No_alerts back" },
#if CONFIG_PAGERS && CONFIG_WEATHER
		{ "every alert's settings on one page, kind by kind", "ok 7 up up up expect:focus=Alerts ok expect:focus=Show_pages down expect:focus=Page_sound "
		  "down expect:focus=Page_color down expect:focus=Show_emergencies down expect:focus=Emergency_tone down expect:focus=Emergency_sound "
		  "down expect:focus=Emergency_color down expect:focus=List_all_emergencies down expect:focus=Weather_alerts "
		  "down expect:focus=Quiet_weather_channel down expect:focus=Show_weather down expect:focus=Weather_sound down expect:focus=Weather_color "
		  "down expect:focus=Show_my_pagers down expect:focus=Pager_sound down expect:focus=Pager_color " PASS_DOWN "down expect:focus=Repeat_sound "
		  "down expect:focus=Show_pages back back back" },
		{ "none of them on Settings > Sound", "ok 7 1 expect:hides=Page_sound up expect:hides=Pager_sound expect:hides=Weather expect:hides=Emergency back back back" },
#endif
		{ "list", "alerts:demo expect:shows=Alert expect:shows=SIXT expect:shows=22:00 expect:shows=4444" },
		{ "a kind from newer firmware", WX_DOWN "ok expect:screen=alert expect:shows=No_recording expect:shows=Alert back expect:screen=alerts" },
		{ "a page", "down ok wait:300 expect:screen=alert expect:shows=SIXT expect:shows=No_recording back" },
		{ "not heard", "down ok wait:300 expect:shows=Not_heard expect:shows=1234567 back" },
		{ "an emergency's recording", "down ok wait:300 expect:shows=0:12 ok wait:1200 expect:shows=0:01 ok wait:200 expect:shows=0:12" },
		{ "a list of calls over it", "recordings wait:200 down down wait:200 ctx wait:200 back back wait:300 expect:screen=alert expect:shows=0:12 back expect:screen=alerts expect:shows=4444" },
		{ "clear", "ctx expect:toast=#_again ok back ctx expect:toast=#_again ctx expect:toast=Alerts_cleared expect:shows=No_alerts back" },
		{ "a page heard", "fire:page wait:300 back alerts expect:shows=ENGINE_1 back" },
		{ "a page stays until it is dismissed", "fire:page expect:screen=alerted expect:shows=ENGINE_1 expect:shows=COUNTY_DMR wait:180000 expect:screen=alerted "
		  "expect:shows=ENGINE_1 1 expect:screen=alerted fire:page expect:screen=alerted ok expect:screen=home wait:2000 expect:screen=home "
		  "fire:page back expect:screen=home fire:page ctx expect:screen=alerts back expect:screen=home" },
		{ "several pages", "fire:page wait:120000 fire:page2 expect:shows=MEDIC_4 fire:page expect:shows=ENGINE_1 back expect:screen=home fire:page2 expect:shows=MEDIC_4 expect:hides=ENGINE_1 ok" },
		{ "a page with the keys locked, and over a menu", "long:quick fire:page expect:screen=alerted ok back expect:screen=alerted expect:locked=1 long:quick "
		  "expect:locked=0 ok expect:screen=home ok expect:screen=hub fire:page expect:screen=alerted back expect:screen=hub back" },
		{ "off: nothing on the screen, still in the list", "alshow:0,1 fire:page expect:screen=home expect:banner= expect:hides=PAGE alerts expect:shows=ENGINE_1 back alshow:0,0" },
		{ "a page for 15 s", "alshow:0,2 fire:page wait:12000 expect:screen=alerted wait:4500 expect:screen=home expect:banner= alshow:0,0" },
		{ "a second page starts its time again", "alshow:0,3 fire:page wait:20000 fire:page2 wait:20000 expect:screen=alerted wait:12000 expect:screen=home alshow:0,0" },
		{ "each kind on its own", "alshow:1,1 emergency:3101234,ENGINE_4 expect:screen=home fire:page expect:screen=alerted alshow:1,0 alshow:0,1 back "
		  "emergency:3101234,ENGINE_4 wait:180000 expect:screen=emergency back fire:page expect:screen=home alshow:0,0" },
		{ "two kinds: the newest on top, then the other; one's time ends under the other", "fire:page emergency:3101234,ENGINE_4 expect:screen=emergency back "
		  "expect:screen=alerted expect:shows=ENGINE_1 emergency:3101234 fire:page expect:screen=alerted back expect:screen=emergency back expect:screen=home "
		  "alshow:0,2 fire:page emergency:3101234 wait:20000 expect:screen=emergency ok wait:100 expect:screen=home alshow:0,0" },
		{ "sounds again until it is dismissed", "remind:0 fire:page wait:70000 expect:again=0 back remind:1 fire:page wait:28000 expect:again=0 wait:4000 expect:again=1 "
		  "wait:60000 expect:again=3 back wait:70000 expect:again=3 remind:2 alshow:1,2 emergency:3101234 wait:70000 expect:again=0 alshow:1,0 "
		  "emergency:3101234 wait:62000 expect:again=1 ok wait:70000 expect:again=1 remind:0" },
		{ "not over a call, a minute late at most", "remind:1 fire:page fmrx wait:60000 expect:again=0 wait:35000 expect:again=1 back remind:0 fire:quiet" },
		{ "left with a key that goes Home, the next page is alone", "fire:page long:back wait:1500 expect:screen=home fire:page2 expect:shows=MEDIC_4 expect:hides=ENGINE_1 back expect:screen=home" },
		{ "over a full stack", "ok 7 1 down ok fire:page expect:screen=alerted emergency:3101234 expect:screen=emergency back back wait:1500 expect:hides=PAGE long:back" },
		{ "open until a key: closing the page doesn't end it", "fire:page firemute:3 ok expect:screen=home expect:toast= expect:hides=Quiet 1 expect:toast=Quiet_until_the_next_page" },
#if CONFIG_WEATHER
		{ "weather, told", "alerts ctx ctx back wx:TOR,10001,45,1 expect:screen=alerted expect:shows=Tornado wait:300 back expect:screen=home alerts expect:shows=Tornado ok wait:300 "
				   "expect:shows=DE_001 expect:shows=No_recording down down down down down expect:shows=45_min back back" },
		{ "weather, for a time", "alshow:2,2 wx:TOR,10001,45,1 wait:12000 expect:shows=Tornado wait:4500 expect:screen=home alshow:2,1 wx:SVR,10001,45,1 "
				   "expect:screen=home alshow:2,0" },
		{ "weather, again though its channel never stops", "remind:1 wx:TOR,10001,45,1 fmrx wait:33000 expect:again=1 back remind:0" },
		{ "weather, only kept", "wait:70000 wx:RWT,0,60,0 wait:300 expect:hides=Weekly alerts expect:shows=Req ok wait:300 expect:shows=US down down down down down expect:shows=1_h back back" },
		{ "weather, the tone", "wx:-,0,0,1 wait:300 back alerts expect:shows=Weather ok wait:300 expect:hides=Lasts back back" },
#endif
	};
	for (int g = 0; g < sim_geom_count; g++) {
		sim_reset(&sim_geoms[g], SIM_MAP_K);
		for (unsigned i = 0; i < sizeof al / sizeof al[0]; i++) {
			if (sim_geoms[g].h < 100 && strncmp(al[i].what, "weather", 7) == 0)
				break;		// the last rows are below that screen
			if (!sim_run(al[i].script, err, sizeof err)) {
				printf("FAIL alerts, %s, %s: %s\n", sim_geoms[g].name, al[i].what, err);
				fails++;
				break;
			}
		}
	}
#endif
	// A long list: 200 rows down and back up, the same rows seen, each name looked up when its row comes up
	sim_reset(&sim_geoms[0], SIM_MAP_K);
	if (!sim_run("calls:900 recordings", err, sizeof err)) {
		printf("FAIL calls, long list: %s\n", err);
		fails++;
	}
	for (unsigned i = 0; i < 200; i++)
		(void)sim_run("down", err, sizeof err);
	uint32_t before = sim_contact_finds();
	if (!sim_run("wait:2000", err, sizeof err) || sim_contact_finds() != before) {
		printf("FAIL calls: names looked up while nothing moves\n");
		fails++;
	}
	for (unsigned i = 0; i < 200; i++)
		(void)sim_run("up", err, sizeof err);
	if (!sim_run("ok wait:300 expect:shows=0:00/0:20", err, sizeof err)) {
		printf("FAIL calls, back at the top: %s\n", err);
		fails++;
	}
}
#endif

#if CONFIG_DMR_REPLAY
static void replay_key_checks(void)
{
	char err[240];
	sim_reset(&sim_geoms[3], SIM_MAP_K);
	if (!sim_run("replaykey expect:toast=Enable_Record_calls_first expect:shows=Record", err, sizeof err)) {
		printf("FAIL DMR recording off message: %s\n", err);
		fails++;
	}
	if (!ui_svc_setting_set(UI_SET_DMR_REPLAY, 1) ||
	    !sim_run("replaykey", err, sizeof err) || !sim_view()->dmr.replay_playing ||
	    !sim_run("replaykey", err, sizeof err) || sim_view()->dmr.replay_playing) {
		printf("FAIL DMR Replay programmable action: %s\n", err);
		fails++;
	}
#if CONFIG_NXDN
	if (!sim_run("vfokey dlmode:nxdn replaykey", err, sizeof err) || !sim_view()->dmr.replay_playing ||
	    !sim_run("replaykey", err, sizeof err) || sim_view()->dmr.replay_playing) {
		printf("FAIL NXDN Replay programmable action: %s\n", err);
		fails++;
	}
#endif
}
#endif

static void home_options_checks(void)
{
	char err[240];
	const sim_geom_t *g = &sim_geoms[0];
#if CONFIG_DUAL_WATCH
	sim_reset(g, SIM_MAP_K);
	bool dual_ok = sim_run("quick 7 ctx 3 5 ok expect:dual=1 expect:shows=DUAL", err, sizeof err);
	ui_apply_setting(UI_SET_HOME_COMPACT_DUAL, 1);
	if (!dual_ok || !sim_run("wait:200 expect:dual=1 expect:shows=DUAL expect:hides=Heard", err, sizeof err)) {
		printf("FAIL compact Dual Watch: %s\n", err);
		fails++;
	}
#endif
	sim_reset(g, SIM_MAP_K);
	bool zone_ok = sim_run("expect:shows=Local", err, sizeof err);
	ui_apply_setting(UI_SET_HOME_ZONE, 0);
	if (!zone_ok || !sim_run("wait:200 expect:hides=Local", err, sizeof err)) {
		printf("FAIL Home zone option: %s\n", err);
		fails++;
	}
}

#if CONFIG_SCAN
// Settings > Display ends with Units (with CONFIG_UNITS), Language, then the reply window and the rest
#if CONFIG_UNITS
#define UNITS_UP "up "
#else
#define UNITS_UP ""
#endif
static void scan_channel_number_checks(void)
{
	static const struct { const char *geom; unsigned style; bool pink; } cases[] = {
		{ "128x64", UI_STYLE_RADIOFOUNDRY, false },
	};
	static const char name[] = "NORTHERN LINK FM";
	for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
		char error[240] = "";
		const char *number = cases[i].pink ? "100 NORTHERN LINK FM" : "100";
		sim_reset(sim_geom_find(cases[i].geom), SIM_MAP_K);
		ui_svc_setting_set(UI_SET_CLASSIC_STYLE, cases[i].style);
		ui_apply_setting(UI_SET_CLASSIC_STYLE, cases[i].style);
		const radio_view_t *v = sim_view();
		channel_t ch = v->ch;
		zone_t zone;
		strcpy(ch.name, name);
		if (!codeplug_zone(v->zone_index, &zone)) {
			puts("FAIL scan channel number: no test zone");
			fails++;
			return;
		}
		zone.channels[v->zone_pos] = 100;
		if (!codeplug_set_channel(100, &ch) || !codeplug_set_zone(v->zone_index, &zone) ||
		    !sim_run("dlpos:3 scankey expect:scanning=1", error, sizeof error) || !sim_text_height(number)) {
			printf("FAIL scan channel number default [%s, style %u]: %s\n", cases[i].geom, cases[i].style, error);
			fails++;
			continue;
		}
		int name_height = sim_text_height(name);
		if (!sim_run("back ok 7 2 up up "
#if CONFIG_W2_STYLES
			     "up "	/* past W2WFP's Display style row */
#endif
			     UNITS_UP "expect:focus=Scan_channel_number ok long:back wait:2000",
			     error, sizeof error) || ui_svc_setting_get(UI_SET_SCAN_CHANNEL_NUMBER) != 0 ||
		    !sim_run("reboot expect:scanning=0", error, sizeof error) || !sim_text_height(number) ||
		    !sim_run("scankey expect:scanning=1 expect:shows=SCAN", error, sizeof error) ||
		    sim_text_height(number) || !sim_text_height(name) ||
		    (strcmp(cases[i].geom, "128x64") == 0 && sim_text_height(name) <= name_height) ||
		    !sim_run("back expect:scanning=0", error, sizeof error) || !sim_text_height(number)) {
			printf("FAIL scan channel number [%s, style %u]: %s\n", cases[i].geom, cases[i].style, error);
			fails++;
		}
	}
}
#endif

#if CONFIG_SCAN
// sm00Z: the static scan screen shows one channel, the one the scan started from: its number, tone, squelch and mode as
// well as its name. A stop that holds a call shows as it is
static void scan_view_checks(void)
{
	static radio_view_t home, stop, v;
	home = *sim_view();
	home.scan = 0;
	home.scan_resume = 0;
	home.vfo = false;
	strcpy(home.ch.name, "Fire");
	home.ch.mode = RADIO_MODE_FM;
	home.ch.rx_tone = (subtone_t){ TONE_CTCSS, 1000 };
	home.zone_pos = 0;
	home.channel_number = 1;
	home.squelch = 5;
	home.am = false;
	stop = home;
	stop.scan = 1;
	strcpy(stop.ch.name, "Tower");
	stop.ch.rx_tone = (subtone_t){ TONE_NONE, 0 };
	stop.ch.rx_hz = 122800000;
	stop.zone_pos = 7;
	stop.channel_number = 8;
	stop.squelch = 2;
	stop.am = true;
	v = home;
	ui_app_scan_view(&v);
	for (uint8_t phase = 0; phase < 3; phase++) {
		stop.scan_phase = phase;
		v = stop;
		ui_app_scan_view(&v);
		const radio_view_t *want = phase < 2 ? &home : &stop;
		if (strcmp(v.ch.name, want->ch.name) != 0 || v.ch.rx_tone.type != want->ch.rx_tone.type || v.ch.rx_hz != want->ch.rx_hz ||
		    v.zone_pos != want->zone_pos || v.channel_number != want->channel_number || v.squelch != want->squelch || v.am != want->am) {
			printf("FAIL scan view, phase %u: %s %u, squelch %u\n", phase, v.ch.name, v.channel_number, v.squelch);
			fails++;
		}
	}
	v = *sim_view();	// the radio's own again
	ui_app_scan_view(&v);
}
#endif

#if CONFIG_DUAL_WATCH && CONFIG_P25_TRUNK && CONFIG_VFO
// sm00Z: dual watch looks for a channel for B among so many at most: with every zone full of trunked channels it read
// them all, and the radio restarted (its watchdog)
#define DUAL_READS	210u	// channels read at most (the ones looked at, B_LOOKS, and a few for the screen)
static void dual_full_checks(void)
{
	char error[240] = "";
	zone_t zone;
	channel_t ch;
	sim_reset(sim_geom_find("240x320i10x5"), SIM_MAP_K);
	const radio_view_t *v = sim_view();
	const uint16_t n = codeplug_zone_count(), here = v->zone_index;
	if (!codeplug_zone(here, &zone) || !codeplug_channel(zone.channels[1], &ch)) {
		puts("FAIL dual watch, trunked channels alone: no test zone");
		fails++;
		return;
	}
	const uint16_t plain = zone.channels[0], trunked = zone.channels[1];
	ch.kind = CODEPLUG_KIND_P25_TRUNK;
	ch.system = 0;
	ch.mode = RADIO_MODE_P25;
	bool ok = codeplug_set_channel(trunked, &ch);
	for (uint16_t z = 0; ok && z < n; z++) {
		if (codeplug_zone(z, &zone)) {
			zone.count = CODEPLUG_ZONE_MAX;
			for (uint16_t i = 0; i < zone.count; i++)
				zone.channels[i] = trunked;
			if (z == here)
				zone.channels[0] = plain;
			ok = codeplug_set_zone(z, &zone);
		}
	}
	ok = ok && sim_run("dlpos:0 wait:500", error, sizeof error);
	const uint32_t was = sim_channel_reads;
	ok = ok && sim_run("quick 7 expect:dual=1 expect:bvfo=1", error, sizeof error);
	const uint32_t reads = sim_channel_reads - was;
	if (!ok || reads > DUAL_READS) {
		printf("FAIL dual watch, trunked channels alone: %u zones, %u channels read, %s\n", n, (unsigned)reads, error);
		fails++;
	}
#if CONFIG_MONITOR_SCAN && CONFIG_P25
	// The scan of a P25 channel with an FM companion (hold OK on Tools > Scan) looks for that companion the same way
	const uint32_t before = sim_channel_reads;
	ok = sim_run("back back expect:dual=0 long:back dlpos:2 wait:300 expect:mode=p25 ok 6 long:ok wait:300", error, sizeof error);
	if (!ok || sim_channel_reads - before > DUAL_READS) {
		printf("FAIL scan with an FM companion: %u channels read, %s\n", (unsigned)(sim_channel_reads - before), error);
		fails++;
	}
#endif
}
#endif

// Faults the full check of a test build found (sm00Z), each with the way to it
static void found_checks(void)
{
	static const struct { const char *what, *script; } t[] = {
		{ "a new message leaves the open one", "msg:9991234,First_one wait:9000 ok 2 ok expect:screen=message expect:shows=First_one "
		  "msg:9995678,Second_one wait:9000 expect:shows=First_one expect:hides=Second_one expect:shows=2_of_2" },
		{ "... and deletes the open one", "to:Delete ok expect:toast=Message_deleted wait:3000 expect:screen=messages expect:shows=Second "
		  "expect:hides=First_one back back" },
#if CONFIG_CONTACT_EDIT
		{ "a contact saved from a message", "long:back msg:9991999,On_my_way wait:9000 ok 2 ok ctx expect:screen=actions to:Save_as_contact ok "
		  "expect:screen=contactedit expect:shows=9991999 back expect:screen=discard ok expect:screen=contactedit expect:shows=9991999 long:ok "
		  "wait:300 expect:toast=Saved_contact long:back" },
#endif
#if CONFIG_DUAL_WATCH
		{ "dual watch passes over a trunked channel", "chkind:4,p25tr expect:pos=3 quick 7 expect:apos=3 expect:bpos=5 up expect:apos=6 "
		  "expect:dual=1 down down expect:apos=2 back wait:300 back" },
#endif
#if CONFIG_CHANNEL_EDIT
		{ "a channel left out of scans for good", "long:back ok 6 1 expect:scanning=1 ctx expect:screen=scan 3 expect:toast=Left_out_of_scans "
		  "expect:screen=home expect:scanning=1 ok 6 1 long:back" },
#endif
		{ "the NAC and talk group tiles on a trunked channel say why not", "long:back p25t:2,1001,1,1 wait:300 quick 2 "
		  "expect:toast=Not_for_this_channel expect:hides=this_build 8 expect:toast=Not_for_this_channel back dlmode:fm" },
#if CONFIG_DSTAR
		{ "D-STAR has no monitor tile: every call is heard", "long:back dlmode:dstar quick wait:300 expect:hides=Monitor 5 expect:toast=none "
		  "expect:screen=quick back dlmode:fm" },
#endif
#if CONFIG_YSF
		{ "Monitor toggle on System Fusion", "ysf dlmode:ysf wait:300 montog wait:200 expect:hearall=1 montog wait:200 expect:hearall=0 dlmode:fm" },
		{ "System Fusion's Quick tiles: its DG-ID, no talk group, no tone", "ysf long:back dlmode:ysf quick wait:300 expect:shows=DG-ID "
		  "expect:shows=All expect:hides=Tone expect:hides=2CAN back dlmode:fm" },
#endif
		{ "Monitor toggle on P25", "dlmode:p25 wait:300 montog wait:200 expect:hearall=1 montog wait:200 expect:hearall=0 dlmode:fm" },
#if CONFIG_CALL_RECORD && CONFIG_ALERTS
		{ "the recording stays the one opened", "long:back calls:40 recordings ctx expect:screen=recording expect:shows=0:08 alerts:demo "
		  WX_DOWN "down down down ok wait:500 expect:screen=alert expect:shows=0:12 back back expect:screen=recording expect:shows=0:08 "
		  "expect:hides=0:12 back back" },
		// Calls 1 and 5 of the simulator's: full rate voice, and half rate with a P25 site
		{ "a recording says its phase", "long:back p2call recordings ctx expect:screen=recording to:Delete expect:shows=P25_P2 "
		  "expect:hides=DMR back back long:back p1call recordings ctx expect:screen=recording to:Delete expect:shows=P25_P1 back back" },
#if CONFIG_W2_STYLES
		{ "WaveX: the text rows after the last that can be picked are in reach", "long:back style:wavex p2call recordings ctx "
		  "expect:screen=recording expect:shows=Play to:Delete expect:shows=Length expect:shows=P25_P2 expect:shows=Site to:Play "
		  "expect:shows=Lock back back long:back style:standard" },
#endif
		{ "clear all alerts asks again later", "alerts:demo ctx expect:toast=#_again wait:7000 ctx expect:toast=#_again expect:hides=No_alerts "
		  "ctx expect:shows=No_alerts back" },
#endif
#if CONFIG_ALERTS && CONFIG_FIRE_TONES
		{ "an emergency outlasts newer alerts", "emergency:3101234,ENGINE_4 expect:screen=emergency fire:page fire:page2 fire:page3 fire:page4 "
		  "fire:page5 fire:page6 fire:page7 wait:300 back expect:screen=emergency back long:back" },
#endif
#if CONFIG_ALERTS && CONFIG_WEATHER
		{ "an alarm alone names no place", "wx:,0 expect:screen=alerted expect:hides=US back wx:TOR,0,45,1 expect:screen=alerted expect:shows=US back" },
#endif
	};
	char err[300];
	static const char *const geoms[] = { "240x320i10x5", "160x128" };
	for (unsigned g = 0; g < 2; g++) {
		if (sim_geom_find(geoms[g]) == NULL)
			continue;
		sim_reset(sim_geom_find(geoms[g]), SIM_MAP_K);
		for (unsigned i = 0; i < sizeof t / sizeof t[0]; i++) {
			if (!sim_run(t[i].script, err, sizeof err)) {
				printf("FAIL found, %s, %s: %s\n", geoms[g], t[i].what, err);
				fails++;
				sim_reset(sim_geom_find(geoms[g]), SIM_MAP_K);
			}
		}
	}
}

static int check_name_is_id(void)
{
	int bad = 0;
	static const struct { const char *name; uint32_t id; bool priv, want; } c[] = {
		{ "TG 201", 201, false, true }, { "TG201", 201, false, true }, { "tg 201 ", 201, false, true }, { "201", 201, false, true },
		{ "9996543", 9996543, true, true }, { "TG 202", 201, false, false }, { "Main Ops", 201, false, false },
		{ "TG 201 Ops", 201, false, false }, { "TG 9996543", 9996543, true, false }, { "", 201, false, false },
		{ "99999999999", 201, false, false },
	};
	for (size_t i = 0; i < sizeof c / sizeof c[0]; i++) {
		if (ui_name_is_id(c[i].name, c[i].id, c[i].priv) != c[i].want) {
			printf("FAIL ui_name_is_id(\"%s\", %u, %d)\n", c[i].name, (unsigned)c[i].id, c[i].priv);
			bad++;
		}
	}
	return bad;
}


#if MENU_FLOWS_ONLY
// sm00Z: the scanner's menus as they ship, without the rows only a transmitter uses
static const flow_t flows_menus[] = {
	{ "settings: no Privacy, no Connections", "", "ok 7", "screen=settings hides=Privacy", 2, false },
	{ "settings: the last groups", "", "ok 7 up up up up", "screen=settings hides=Connections hides=Privacy", 6, false },
	{ "sound: no transmit rows", "", "ok 7 1", "shows=Call_end_tone shows=Keys_in_calls hides=Talk_permit hides=TX_denied hides=Voice_prompts", 3, false },
	{ "talk and listen: no transmit rows", "", "ok 7 3", "shows=Reply_window hides=TX_timeout hides=talk_back", 3, false },
	{ "location: no transmit rows", "", "ok 7 4", "shows=Position_source hides=Send_position hides=Answer", 3, false },
	{ "key lock: no transmit rows", "", "ok 7 7", "shows=Auto_lock hides=PTT", 3, false },
	{ "audio: no microphone rows", "", "ok 7 9", "screen=group hides=Mic hides=Noise", 3, false },
	{ "aprs: only what is heard", "", "ok 6 8", "screen=aprs shows=Stations_heard hides=Send hides=beacons hides=SSID hides=Path", 3, false },
	{ "a text message is read, not answered", "msg:9991999,Hello_there", "ok 2 ok",
	  "screen=message shows=Hello_there shows=Delete hides=Reply hides=Call", 3, false },
	{ "the list of messages offers no reply", "msg:9991999,Hello_there wait:9000", "ok 2", "screen=messages shows=Hello hides=reply", 2, false },
	{ "a text message is deleted", "msg:9991999,Hello_there", "ok 2 ok ok", "toast=Message_deleted screen=messages", 4, false },
	{ "Recent is the call log after a DMR call too", "calls:3 call:9991999,91,g wait:11000", "ok 3", "screen=call-log", 2, false },
	{ "# on a P25 call: its caller", "p25 p25t:3,1001,1,1,1,1234567 wait:300", "ctx", "screen=actions shows=1234567", 1, false },
	{ "# with nothing on air: the newest caller of the call log", "calls:3", "ctx", "screen=actions", 1, false },
	{ "# before any call says so", "", "ctx", "screen=home toast=No_calls_heard_yet", 1, false },
	{ "quick: the arrows pass the places without a tile", "quick up", "up", "screen=quick", 1, false },
#if CONFIG_MONITOR_SCAN && CONFIG_CW
	{ "tools: the sweep and Morse are at the end", "", "ok 6 up up", "screen=tools shows=Monitor_Scan shows=Morse", 4, false },
	{ "monitor scan: its settings", "ok 6 up up", "ok", "screen=monitor-scan shows=Start_sweep shows=RSSI_threshold", 1, false },
	{ "monitor scan: sweeping, no word of a transmitter", "ok 6 up up ok", "ok wait:200", "shows=Sweeping hides=TX", 1, false },
	{ "monitor scan: paused", "ok 6 up up ok ok wait:200", "ok wait:200", "shows=Paused hides=TX", 1, false },
	{ "morse: nothing that sends", "ok 6 up", "ok", "screen=morse shows=Decode_Morse", 1, false },
	{ "morse: its last row plays, not sends", "ok 6 up ok", "up", "shows=Play_message hides=Send", 1, false },
	{ "morse: decoding", "vfokey dlmode:fm ok 6 up ok", "ok cwdecoded:SOS wait:200", "shows=SOS", 1, false },
#endif
#if CONFIG_STARTUP_PIN
	{ "my radio: the PIN rows", "", "ok 7 8", "shows=Set_startup_PIN shows=Codeplug_password shows=Programming_lock", 3, false },
	{ "pin: the two entries differ", "ok 7 8 down ok", "1 2 3 4 ok 1 2 3 5 ok", "screen=local-pin toast=PINs_do_not_match", 10, false },
	{ "pin: set", "ok 7 8 down ok", "1 2 3 4 ok 1 2 3 4 ok", "screen=group toast=Startup_PIN_is_on", 10, false },
	{ "pin: a wrong one doesn't remove it", "ok 7 8 down down ok", "9 9 9 9 ok", "screen=local-pin toast=Incorrect_PIN", 5, false },
	{ "pin: removed", "ok 7 8 down down ok", "1 2 3 4 ok", "screen=group toast=Startup_PIN_is_off", 5, false },
	// The codeplug password: set, what it covers, the reset's warning, a new one, and removed again
	{ "codeplug password: the two entries differ", "ok 7 8 down down down ok", "1 2 3 4 5 6 ok 1 2 3 4 5 7 ok", "screen=local-pin toast=PINs_do_not_match", 14, false },
	{ "codeplug password: set, then what it covers", "ok 7 8 down down down ok", "1 2 3 4 5 6 ok 1 2 3 4 5 6 ok",
	  "screen=cplock toast=Codeplug_password_on shows=Read_and_write", 14, false },
	{ "codeplug password: asked for, then writing only", "ok 7 8 down down down ok 1 2 3 4 5 6 ok", "down down ok", "screen=cplock focus=Writing_only shows=On", 3, false },
	{ "codeplug password: a reset says the codeplug goes", "", "ok 7 up ok down down down " ADV_BELOW_DIAG "ok", "screen=confirm shows=protected", 14, false },
	{ "codeplug password: a new one", "ok 7 8 down down down ok 1 2 3 4 5 6 ok down down down ok", "6 5 4 3 2 1 ok 6 5 4 3 2 1 ok",
	  "screen=group toast=Codeplug_password_on", 14, false },
	{ "codeplug password: the old one is wrong now", "ok 7 8 down down down ok", "1 2 3 4 5 6 ok", "screen=local-pin toast=Incorrect_PIN", 7, false },
	{ "codeplug password: removed", "ok 7 8 down down down ok 6 5 4 3 2 1 ok", "up ok", "screen=group toast=Codeplug_password_off", 2, false },
#endif
};
#endif

#if RX_ONLY_MENUS
int setenv(const char *name, const char *value, int over);	// (strict C11's stdlib.h leaves it out)
char *getenv(const char *name);

// No name or value is cut in the middle on the radio's screen: the main menu, any page of Settings, focused or not
static void whole_names_checks(void)
{
	static const char *const styles[] = { "wavex", "tactical", "small" };
	char err[300], step[40];
	for (unsigned st = 0; st < sizeof styles / sizeof styles[0]; st++)
		for (int page = 0; page <= 13; page++) {	// 0: the main menu, 13: the reminder of satellite passes
			static char told[24][32];
			unsigned n = 0;
			sim_reset(sim_geom_find("240x320i10x5"), SIM_MAP_K);
			snprintf(step, sizeof step, page == 13 ? "style:%s satpage ctx" :
				 page == 0 ? "style:%s ok" : "style:%s ok 7", styles[st]);
#if !CONFIG_SATELLITES
			if (page == 13)
				break;
#endif
			if (!sim_run(step, err, sizeof err)) {
				printf("FAIL whole names: %s\n", err);
				fails++;
				break;
			}
			for (int i = 1; i < page && page != 13; i++)
				(void)sim_run("down", err, sizeof err);
			if (page != 0 && !sim_run(page == 13 ? "expect:screen=group" : "ok expect:screen=group", err, sizeof err))
				continue;		// a row that isn't a page of settings
			for (int row = 0; row < 45; row++) {
				if (sim_run("expect:hides=\x80", err, sizeof err)) {
					(void)sim_run("down", err, sizeof err);
					continue;
				}
				(void)sim_run("down", step, sizeof step);
				const char *what = strstr(err, "shown in");
				unsigned k = 0;
				while (what != NULL && k < n && strncmp(told[k], what, sizeof told[k] - 1u) != 0)
					k++;
				if (what == NULL || k < n)
					continue;	// told
				if (n < sizeof told / sizeof told[0])
					strncpy(told[n++], what, sizeof told[0] - 1u);
				printf("FAIL whole names, %s, %s, page %d: %.40s\n", getenv("UI_LANG") ? "es" : "en", styles[st], page, what);
				fails++;
			}
		}
}
#endif

int main(void)
{
#if MENU_FLOWS_ONLY
	for (size_t i = 0; i < sizeof flows_menus / sizeof flows_menus[0]; i++)
		run_flow(&flows_menus[i], sim_geom_find("240x320i10x5"), SIM_MAP_K, "K DM-32");
	whole_names_checks();
	setenv("UI_LANG", "es", 1);
	whole_names_checks();
	// The Spanish names: short under WaveX's icons, whole in the lists and titles (a text the tool refuses is the English)
	static const char *const es[] = { "style:wavex ok expect:shows=CONTACT. expect:shows=RECIENT. expect:shows=HERRAM. expect:shows=PRIORID.",
		"style:tactical ok expect:shows=Contactos expect:shows=Recientes expect:shows=Herramientas expect:shows=Prioridad",
		"style:wavex ok 6 expect:screen=tools expect:shows=Herramientas",
		"style:wavex ok 1 expect:screen=contacts expect:shows=Contactos" };
	for (size_t i = 0; i < sizeof es / sizeof es[0]; i++) {
		char err[300];
		sim_reset(sim_geom_find("240x320i10x5"), SIM_MAP_K);
		if (!sim_run(es[i], err, sizeof err)) {
			printf("FAIL Spanish names: %s\n", err);
			fails++;
		}
	}
#if CONFIG_DUAL_WATCH && CONFIG_P25_TRUNK && CONFIG_VFO
	dual_full_checks();
#endif
	printf(fails ? "# FAILED uiFlowTestMenus: %d\n" : "# PASSED uiFlowTestMenus: %d failures, %d flows\n", fails, flows_run);
	return fails != 0;
#endif
	if (check_name_is_id() != 0)
		return 1;
#if CONFIG_SCAN
	scan_channel_number_checks();
#endif
	static const struct { sim_map_t map; const char *name, *geom; } runs[] = {
		{ SIM_MAP_K, "K DM-1701", "160x120i5" },
		{ SIM_MAP_M, "M GD-77", "128x64" },
		{ SIM_MAP_V, "V MD-9600 + mic", "128x64" },
		{ SIM_MAP_K, "K 240x320", "240x320" },
	};
	for (size_t r = 0; r < sizeof runs / sizeof runs[0]; r++) {
		const sim_geom_t *g = sim_geom_find(runs[r].geom);
		for (size_t i = 0; i < sizeof flows / sizeof flows[0]; i++)
			run_flow(&flows[i], g, runs[r].map, runs[r].name);
	}
	for (size_t i = 0; i < sizeof flows_mono / sizeof flows_mono[0]; i++)
		run_flow(&flows_mono[i], sim_geom_find("128x64"), SIM_MAP_M, "M GD-77");
	for (size_t i = 0; i < sizeof flows_k / sizeof flows_k[0]; i++)
		run_flow(&flows_k[i], sim_geom_find("160x120i5"), SIM_MAP_K, "K DM-1701");
	for (size_t i = 0; i < sizeof flows_p / sizeof flows_p[0]; i++)
		run_flow(&flows_p[i], sim_geom_find("128x64"), SIM_MAP_P, "P MD-9600 panel");
	const sim_geom_t *gf = sim_geom_find("160x128");
	for (size_t i = 0; i < sizeof flows_f / sizeof flows_f[0]; i++)
		run_flow(&flows_f[i], gf, SIM_MAP_F, "F few keys");
	for (size_t i = 0; i < sizeof flows_s / sizeof flows_s[0]; i++)
		run_flow(&flows_s[i], sim_geom_find("128x64"), SIM_MAP_S, "S side keys");
#if CONFIG_W2_STYLES
	for (size_t i = 0; i < sizeof flows_w2 / sizeof flows_w2[0]; i++)
		run_flow(&flows_w2[i], sim_geom_find("240x320i10x5"), SIM_MAP_K, "K DM-32 styles");
#endif
#if CONFIG_P25_TRUNK
	for (size_t i = 0; i < sizeof trunked_dual_flows / sizeof trunked_dual_flows[0]; i++)
		run_flow(&trunked_dual_flows[i], sim_geom_find("240x320"), SIM_MAP_K, "K 240x320");
#endif
#if CONFIG_W2_STYLES && CONFIG_P25_TRUNK && CONFIG_NXDN
	modes_styles_checks();	// sm00Z
#if CONFIG_SCAN
	scan_view_checks();
#endif
#if CONFIG_DUAL_WATCH && CONFIG_P25_TRUNK && CONFIG_VFO
	dual_full_checks();
#endif
#endif
	printf("# %d flows run\n", flows_run);
	about_checks();
	call_screen_checks();
#if CONFIG_P25_TRUNK
	call_log_checks();	// sm00Z
#endif
#if CONFIG_RX_ONLY
	ced_rx_only_checks();	// sm00Z
#endif
	heard_checks();
	station_checks();
	vfo_split_dmr_checks();
	no_battery_checks();
	diag_wrap_checks();
#if CONFIG_GPS_SKY
	gps_format_checks();
#endif
#if CONFIG_VOLUME_BAR
	volume_bar_checks();
#endif
	title_row_checks();
	home_options_checks();
#if CONFIG_CALL_RECORD
	calls_checks();
#endif
	found_checks();
#if CONFIG_DMR_REPLAY
	replay_key_checks();
#endif

	crawl(sim_geom_find("160x120i5"), SIM_MAP_K, "K DM-1701");
	crawl(sim_geom_find("128x64"), SIM_MAP_M, "M GD-77");
	crawl(gf, SIM_MAP_F, "F few keys");
	crawl(sim_geom_find("128x64"), SIM_MAP_P, "P MD-9600 panel");

	printf(fails ? "# FAILED uiFlowTest: %d\n" : "# PASSED uiFlowTest\n", fails);
	return fails != 0;
}
