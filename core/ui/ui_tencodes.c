// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The sm00Z Authors
// Tools > 10-codes (docs/spec/ten-codes.md): what the ten-codes and the "Code 3" kind heard on public safety channels mean. The list in common
// use, and before it the owner's own (CODEPLUG_KEY_TEN_CODES, written by the CPS), since every agency has its own
#include "config.h"
#if CONFIG_TEN_CODES
#include <string.h>
#include "ui_app.h"
#include "ui_nav.h"
#include "fmt.h"
#include "font.h"
#include "i18n.h"
#include "codeplug/codeplug_kv.h"

#define CODES	100u	// 10-0 to 10-99
#define PLAIN	7u	// Code 1 to Code 7
#define NONE	0xFFu
static const tr_id_t names[CODES] = {
	TRN(TENCODES_NAME_00, "Deceased, or caution"),
	TRN(TENCODES_NAME_01, "Signal weak"),
	TRN(TENCODES_NAME_02, "Signal good"),
	TRN(TENCODES_NAME_03, "Stop transmitting"),
	TRN(TENCODES_NAME_04, "OK, understood"),
	TRN(TENCODES_NAME_05, "Relay"),
	TRN(TENCODES_NAME_06, "Busy"),
	TRN(TENCODES_NAME_07, "Out of service"),
	TRN(TENCODES_NAME_08, "In service"),
	TRN(TENCODES_NAME_09, "Say again"),
	TRN(TENCODES_NAME_10, "Fight"),
	TRN(TENCODES_NAME_11, "Animal problem"),
	TRN(TENCODES_NAME_12, "Stand by"),
	TRN(TENCODES_NAME_13, "Weather, road report"),
	TRN(TENCODES_NAME_14, "Prowler"),
	TRN(TENCODES_NAME_15, "Civil disturbance"),
	TRN(TENCODES_NAME_16, "Domestic disturbance"),
	TRN(TENCODES_NAME_17, "Meet complainant"),
	TRN(TENCODES_NAME_18, "Quickly"),
	TRN(TENCODES_NAME_19, "Go to station"),
	TRN(TENCODES_NAME_20, "Location"),
	TRN(TENCODES_NAME_21, "Call by phone"),
	TRN(TENCODES_NAME_22, "Disregard"),
	TRN(TENCODES_NAME_23, "Arrived at scene"),
	TRN(TENCODES_NAME_24, "Assignment done"),
	TRN(TENCODES_NAME_25, "Meet in person"),
	TRN(TENCODES_NAME_26, "Holding subject, hurry"),
	TRN(TENCODES_NAME_27, "Driver license check"),
	TRN(TENCODES_NAME_28, "Registration check"),
	TRN(TENCODES_NAME_29, "Check if wanted"),
	TRN(TENCODES_NAME_30, "Needless radio use"),
	TRN(TENCODES_NAME_31, "Crime in progress"),
	TRN(TENCODES_NAME_32, "Person with gun"),
	TRN(TENCODES_NAME_33, "Emergency"),
	TRN(TENCODES_NAME_34, "Riot"),
	TRN(TENCODES_NAME_35, "Major crime alert"),
	TRN(TENCODES_NAME_36, "Correct time"),
	TRN(TENCODES_NAME_37, "Suspicious vehicle"),
	TRN(TENCODES_NAME_38, "Stopping a vehicle"),
	TRN(TENCODES_NAME_39, "Urgent: lights, siren"),
	TRN(TENCODES_NAME_40, "Silent run, no siren"),
	TRN(TENCODES_NAME_41, "On duty"),
	TRN(TENCODES_NAME_42, "Off duty"),
	TRN(TENCODES_NAME_43, "Information"),
	TRN(TENCODES_NAME_44, "May I leave?"),
	TRN(TENCODES_NAME_45, "Dead animal"),
	TRN(TENCODES_NAME_46, "Help a motorist"),
	TRN(TENCODES_NAME_47, "Urgent road repair"),
	TRN(TENCODES_NAME_48, "Traffic control"),
	TRN(TENCODES_NAME_49, "Traffic light out"),
	TRN(TENCODES_NAME_50, "Traffic accident"),
	TRN(TENCODES_NAME_51, "Tow truck needed"),
	TRN(TENCODES_NAME_52, "Ambulance needed"),
	TRN(TENCODES_NAME_53, "Road blocked"),
	TRN(TENCODES_NAME_54, "Livestock on road"),
	TRN(TENCODES_NAME_55, "Drunk driver?"),
	TRN(TENCODES_NAME_56, "Drunk pedestrian"),
	TRN(TENCODES_NAME_57, "Hit and run"),
	TRN(TENCODES_NAME_58, "Direct traffic"),
	TRN(TENCODES_NAME_59, "Convoy or escort"),
	TRN(TENCODES_NAME_60, "Squad nearby"),
	TRN(TENCODES_NAME_61, "Personnel nearby"),
	TRN(TENCODES_NAME_62, "Reply to message"),
	TRN(TENCODES_NAME_63, "Get ready to write"),
	TRN(TENCODES_NAME_64, "Message to deliver"),
	TRN(TENCODES_NAME_65, "Net message coming"),
	TRN(TENCODES_NAME_66, "Message canceled"),
	TRN(TENCODES_NAME_67, "Clear for net message"),
	TRN(TENCODES_NAME_68, "Dispatch information"),
	TRN(TENCODES_NAME_69, "Message received"),
	TRN(TENCODES_NAME_70, "Fire alarm"),
	TRN(TENCODES_NAME_71, "What kind of alarm?"),
	TRN(TENCODES_NAME_72, "Fire progress report"),
	TRN(TENCODES_NAME_73, "Smoke report"),
	TRN(TENCODES_NAME_74, "Negative"),
	TRN(TENCODES_NAME_75, "In contact with"),
	TRN(TENCODES_NAME_76, "On the way"),
	TRN(TENCODES_NAME_77, "Arrival time"),
	TRN(TENCODES_NAME_78, "Needs assistance"),
	TRN(TENCODES_NAME_79, "Notify coroner"),
	TRN(TENCODES_NAME_80, "Chase in progress"),
	TRN(TENCODES_NAME_81, "Breath test"),
	TRN(TENCODES_NAME_82, "Reserve lodging"),
	TRN(TENCODES_NAME_83, "School crossing"),
	TRN(TENCODES_NAME_84, "Say your arrival time"),
	TRN(TENCODES_NAME_85, "Delayed"),
	TRN(TENCODES_NAME_86, "Officer on duty"),
	TRN(TENCODES_NAME_87, "Pick up"),
	TRN(TENCODES_NAME_88, "Phone number of"),
	TRN(TENCODES_NAME_89, "Bomb threat"),
	TRN(TENCODES_NAME_90, "Bank alarm"),
	TRN(TENCODES_NAME_91, "Pick up a prisoner"),
	TRN(TENCODES_NAME_92, "Badly parked vehicle"),
	TRN(TENCODES_NAME_93, "Blockage"),
	TRN(TENCODES_NAME_94, "Drag racing"),
	TRN(TENCODES_NAME_95, "Prisoner in custody"),
	TRN(TENCODES_NAME_96, "Detain subject"),
	TRN(TENCODES_NAME_97, "Signal test"),
	TRN(TENCODES_NAME_98, "Jail break"),
	TRN(TENCODES_NAME_99, "Wanted or stolen"),
};
static const tr_id_t plain[PLAIN] = {	// (8 and up differ from city to city)
	TRN(TENCODES_PLAIN_1, "Routine, no siren"),
	TRN(TENCODES_PLAIN_2, "Urgent, no siren"),
	TRN(TENCODES_PLAIN_3, "Lights and siren"),
	TRN(TENCODES_PLAIN_4, "No more help needed"),
	TRN(TENCODES_PLAIN_5, "Stakeout, stay away"),
	TRN(TENCODES_PLAIN_6, "Out investigating"),
	TRN(TENCODES_PLAIN_7, "Meal break"),
};

typedef struct {
	char code[TEN_CODE_LEN + 1], name[TEN_CODE_NAME_LEN + 1];
} own_t;

// The list that is open: the 10-codes, else the local ones ("Code 3"), and what was read of the owner's when it opened
static bool local;
static uint8_t own_first;	// 10-codes: entries that aren't 10-0 to 10-99, first in the record. Local: all of them
static uint8_t has[(CODES + 7u) / 8u];	// the codes the owner has: bit n for 10-n, bit n - 1 for Code n
static uint8_t typed_n, typed;		// the digits typed since another key

// What "Code 3" is here, LOCAL_CODES_*: read again when the codeplug changes (Tools asks on every draw)
uint8_t ui_local_codes_kind(void)
{
	static uint8_t kind, seen;
	static bool known;
	uint8_t serial = codeplug_kv_serial();
	if (!known || seen != serial) {
		if (codeplug_kv_get_at(CODEPLUG_KEY_LOCAL_CODES, 0, &kind, 1) < 1 || kind > LOCAL_CODES_NONE)
			kind = LOCAL_CODES_RESPONSE;
		known = true;
		seen = serial;
	}
	return kind;
}

const char *ui_local_codes_title(void)
{
	return ui_local_codes_kind() == LOCAL_CODES_PLACES ? TR(TENCODES_TITLE_PLACES, "Location codes") :
		TR(TENCODES_TITLE_RESPONSE, "Response codes");
}

static bool own_at(uint8_t i, own_t *o)
{
	char b[TEN_CODE_BYTES];
	if (i >= (local ? LOCAL_CODES_MAX : TEN_CODES_MAX) ||
	    codeplug_kv_get_at(local ? CODEPLUG_KEY_LOCAL_CODES : CODEPLUG_KEY_TEN_CODES, (uint16_t)(i * TEN_CODE_BYTES + local), b,
			       sizeof b) < (int)sizeof b)
		return false;
	memset(o, 0, sizeof *o);
	memcpy(o->code, b, TEN_CODE_LEN);
	memcpy(o->name, b + TEN_CODE_LEN, TEN_CODE_NAME_LEN);
	return o->code[0] != '\0';
}

// n of "10-n", 0 to 99 with no 0 before it; else NONE
static uint8_t ten_of(const char *s)
{
	uint8_t n;
	if (memcmp(s, "10-", 3) != 0 || s[3] < '0' || s[3] > '9')
		return NONE;
	n = (uint8_t)(s[3] - '0');
	if (s[4] == '\0')
		return n;
	return n != 0 && s[4] >= '0' && s[4] <= '9' && s[5] == '\0' ? (uint8_t)(n * 10u + (uint8_t)(s[4] - '0')) : NONE;
}

// The number a local code ends with ("Code 12", "Loc 3", "7"), below CODES; else NONE
static uint8_t local_of(const char *s)
{
	size_t n = strlen(s);
	uint8_t v, d = n != 0 ? (uint8_t)(s[n - 1u] - '0') : NONE;
	if (d > 9)
		return NONE;
	v = d;
	if (n > 1 && (d = (uint8_t)(s[n - 2u] - '0')) <= 9) {
		if (n > 2 && (uint8_t)(s[n - 3u] - '0') <= 9)
			return NONE;
		v = (uint8_t)(v + d * 10u);
	}
	return v;
}

// n - 1 of a response "Code n" the common list has, else NONE
static uint8_t plain_of(const char *s)
{
	return (s[0] | 0x20) == 'c' && (s[1] | 0x20) == 'o' && (s[2] | 0x20) == 'd' && (s[3] | 0x20) == 'e' && s[4] == ' ' &&
	       s[5] > '0' && s[5] <= (char)('0' + PLAIN) && s[6] == '\0' ? (uint8_t)(s[5] - '1') : NONE;
}

static bool has_own(uint8_t n) { return (has[n / 8u] >> (n % 8u) & 1u) != 0; }

static void codes_open(bool which)
{
	own_t o;
	uint8_t last = 0, i;
	local = which;
	memset(has, 0, sizeof has);
	typed_n = own_first = 0;
	for (i = 0; own_at(i, &o); i++) {
		uint8_t n = local ? plain_of(o.code) : ten_of(o.code);
		if (local) {
			own_first++;
			if (n != NONE)
				has[0] |= (uint8_t)(1u << n);
			continue;
		}
		// In order, or it is only listed (a program that didn't sort them): a code never gets another's meaning
		if (n == NONE || (own_first != i && n <= last)) {
			if (own_first == i) {
				own_first++;
				continue;
			}
			own_first = (uint8_t)(i + 1u);
			memset(has, 0, sizeof has);
			continue;
		}
		has[n / 8u] |= (uint8_t)(1u << (n % 8u));
		last = n;
	}
}
static void ten_enter(void) { codes_open(false); }
static void local_enter(void) { codes_open(true); }

static uint16_t codes_count(void)
{
	uint16_t c = own_first;
	if (!local)
		return (uint16_t)(c + CODES);
	for (uint8_t k = 0; k < PLAIN && ui_local_codes_kind() == LOCAL_CODES_RESPONSE; k++)
		c = (uint16_t)(c + !has_own(k));
	return c;
}

// Row i's: the owner's entry (true; n: the common one it stands for, or NONE), or false: n of the common list, NONE when
// the codeplug changed under the list
static bool row_own(uint16_t i, uint8_t *n, own_t *o)
{
	*n = NONE;
	if (i < own_first) {
		if (!own_at((uint8_t)i, o))
			return false;
		if (local && ui_local_codes_kind() == LOCAL_CODES_RESPONSE)
			*n = plain_of(o->code);
		return true;
	}
	i = (uint16_t)(i - own_first);
	if (local) {
		for (uint8_t k = 0; k < PLAIN && ui_local_codes_kind() == LOCAL_CODES_RESPONSE; k++) {
			if (!has_own(k) && i-- == 0) {
				*n = k;
				break;
			}
		}
		return false;
	}
	if (i >= CODES)
		return false;
	*n = (uint8_t)i;
	if (!has_own(*n))
		return false;
	uint8_t at = own_first;
	for (uint8_t k = 0; k < *n; k++)
		at = (uint8_t)(at + has_own(k));
	return own_at(at, o);
}

static const char *common(uint8_t n) { return tr(local ? plain[n] : names[n]); }

static void sb_code(sbuf_t *b, bool own, const own_t *o, uint8_t n)
{
	if (own) {
		sb_str(b, o->code);
		return;
	}
	sb_str(b, local ? "Code " : "10-");
	sb_u32(b, local ? n + 1u : n, 1);
}

static void codes_item(uint16_t i, ui_item_t *it)
{
	own_t o;
	uint8_t n;
	sbuf_t b;
	bool own = row_own(i, &n, &o);
	if (!own && n == NONE)
		return;		// the codeplug changed under the list
	sb_init(&b, it->label, sizeof it->label);
	sb_code(&b, own, &o, n);
	sb_chr(&b, ' ');
	sb_str(&b, own ? o.name : common(n));
	it->flags |= UI_ITEM_PREVIEW;
}

// Over the list: the meaning in full of the code the cursor is on (a row can be too narrow for it), and for one of the
// owner's the common one too
static const char *codes_body(void)
{
	own_t o;
	uint8_t n;
	sbuf_t b;
	bool own = row_own(ui_frame()->focus, &n, &o);
	if (!own && n == NONE)
		return NULL;
	const char *text = ui_page_text(&b);
	sb_code(&b, own, &o, n);
	sb_str(&b, ": ");
	sb_str(&b, own ? o.name : common(n));
	if (own && n != NONE) {
		sb_str(&b, ". ");
		sb_str(&b, TR(TENCODES_WORD_ELSEWHERE, "Elsewhere: "));
		sb_str(&b, common(n));
	}
	return text;
}

// Digits go to a code: 5 to 10-5 (Code 5), then 0 to 10-50. Any other key starts the number again
static bool codes_key(const input_event_t *ev)
{
	bool press = ev->gesture == GESTURE_PRESS || ev->gesture == GESTURE_LONG;
	if (!press)
		return false;
	if (ev->action < ACT_DIGIT_0 || ev->action > ACT_DIGIT_9) {
		typed_n = 0;
		return false;
	}
	uint8_t d = (uint8_t)(ev->action - ACT_DIGIT_0), n;
	typed = typed_n == 1 ? (uint8_t)(typed * 10u + d) : d;
	typed_n = typed_n == 1 ? 2 : 1;
	uint16_t to = (uint16_t)(own_first + typed), rows = codes_count();
	if (local) {
		own_t o;
		for (to = 0; to < rows; to++) {
			bool own = row_own(to, &n, &o);
			if ((own ? local_of(o.code) : (uint8_t)(n + 1u)) == typed)
				break;
		}
	}
	if (to < rows)
		ui_frame()->focus = to;
	ui_dirty();
	return true;
}

const ui_scr_def_t ui_ten_codes_screen = {
	.name = "ten-codes", .flags = SF_LIST | SF_FIELD, .prefix = TRN(TENCODES_TITLE_LIST, "10-codes"),
	.hint = TRN(TENCODES_HINT_LIST, "0-9 go to a code  Back"),
	.count = codes_count, .item = codes_item, .body = codes_body, .key = codes_key, .enter = ten_enter,
};
const ui_scr_def_t ui_local_codes_screen = {
	.name = "local-codes", .flags = SF_LIST | SF_FIELD, .title = ui_local_codes_title,
	.hint = TRN(TENCODES_HINT_LIST, "0-9 go to a code  Back"), .empty = TRN(TENCODES_EMPTY_PLACES, "Add yours with the CPS"),
	.count = codes_count, .item = codes_item, .body = codes_body, .key = codes_key, .enter = local_enter,
};
#endif
