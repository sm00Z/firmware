// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The sm00Z Authors
// Tools > Scan settings > Zones to scan (docs/spec/scan-sets.md): what a scan covers, the zone in use or one of the
// sets, and the zones of that set, put in and taken out with OK
#include "config.h"
#if CONFIG_SCAN_ZONES
#include <string.h>
#include "ui_app.h"
#include "ui_nav.h"
#include "ui_svc.h"
#include "fmt.h"
#include "i18n.h"
#include "codeplug/codeplug.h"
#include "codeplug/scan_sets.h"
#include "radio/radio.h"

static uint32_t zone_of(uint16_t i, char name[CODEPLUG_NAME_LEN + 1])
{
	return codeplug_zone_name(i, name) ? radio_mdc_zone_hash(name, CODEPLUG_NAME_LEN) : 0;
}

void ui_scan_set_title(uint8_t set, char *out, uint8_t len)
{
	char name[SCAN_SET_NAME_LEN + 1u];
	sbuf_t b;
	sb_init(&b, out, len);
	scan_set_name(set, name);
	if (set == 0) {
		sb_str(&b, TR(SCANSETS_VALUE_THIS_ZONE, "This zone"));
	} else if (name[0] != '\0') {
		sb_str(&b, name);
	} else {
		sb_str(&b, TR(SCANSETS_VALUE_SET, "Set "));
		sb_u32(&b, set, 1);
	}
}

static uint16_t sets_count(void) { return (uint16_t)(1u + codeplug_zone_count()); }

static void sets_item(uint16_t i, ui_item_t *it)
{
	uint8_t set = scan_set_used();
	if (i == 0) {
		str_copy(it->label, sizeof it->label, TR(SCANSETS_LABEL_SCAN, "Scan"));
		ui_scan_set_title(set, it->value, sizeof it->value);
		return;
	}
	char name[CODEPLUG_NAME_LEN + 1] = "";
	uint32_t z = zone_of((uint16_t)(i - 1u), name);
	str_copy(it->label, sizeof it->label, name);
	str_copy(it->value, sizeof it->value, scan_set_has(set, z) ? TR(ZONE_VALUE_IN, "In") : "-");
	if (set == 0)
		it->flags |= UI_ITEM_DIM;
}

// OK on the first row: the zone in use, then each set that has a name or a zone, and one more to fill
static uint8_t next_set(uint8_t set)
{
	bool empty = set != 0 && !scan_set_there(set);	// the one in use is the one to fill
	for (uint8_t s = (uint8_t)(set + 1u); s <= SCAN_SETS; s++) {
		if (scan_set_there(s) || !empty)
			return s;
	}
	return 0;
}

static void sets_select(uint16_t i, bool hold)
{
	(void)hold;
	uint8_t set = scan_set_used();
	bool ok;
	if (i == 0) {
		ok = ui_svc_scan_set(next_set(set), 0, false);
	} else {
		char name[CODEPLUG_NAME_LEN + 1];
		uint32_t z = zone_of((uint16_t)(i - 1u), name);
		uint8_t to = set != 0 ? set : 1u;	// a zone picked while the scan was of the zone in use: the first set
		bool in = !scan_set_has(to, z);
		if (set == 0 && !in) {
			ok = ui_svc_scan_set(to, 0, false);
		} else {
			if (in && scan_set_full(to)) {
				ui_toast(TR(SCANSETS_TOAST_FULL, "The set is full: 32 zones"));
				return;
			}
			ok = ui_svc_scan_set(to, z, in);
		}
	}
	if (!ok)
		ui_toast(TR(CALLS_TOAST_BUSY, "Busy: try again"));
	ui_dirty();
}

const ui_scr_def_t ui_scan_zones_screen = {
	.name = "scanzones", .flags = SF_LIST, .prefix = TRN(SCANSETS_TITLE, "Zones to Scan"),
	.hint = TRX(ZONE_HINT_IN_ZONES, "OK in/out  Back"),
	.count = sets_count, .item = sets_item, .select = sets_select,
};
#endif
