// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The sm00Z Authors
// The sets of zones a scan covers (docs/spec/scan-sets.md), in the codeplug's settings area on a simulated flash
#include <stdio.h>
#include <string.h>
#include "sim/sim_flash.h"
#include "storage/storage.h"
#include "settings/settings.h"
#include "codeplug/codeplug.h"
#include "codeplug/codeplug_kv.h"
#include "codeplug/scan_sets.h"
#include "codeplug/zone_edit.h"
#include "radio/radio.h"

static int checks, failures;
#define CHECK(c) do { checks++; if (!(c)) { failures++; printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

void storage_lock(void) {}
void storage_unlock(void) {}
void storage_quick_lock(void) {}
void storage_quick_unlock(void) {}

#define FLASH_SIZE	0x200000u
#define EE		0x000000u
#define FL		0x020000u

static const hal_flash_map_t map = {
	.settings_addr = 0x11000u, .settings_size = 0x8000u, .journal_addr = 0x19000u,
	.openfw_eeprom = EE, .openfw_flash = FL, .openfw_end = FLASH_SIZE,
	.calibration_addr = 0x10000u, .calibration_size = 0x200u,
};

static band_t bands[] = { { 136000000, 174000000, true }, { 400000000, 480000000, true } };

const board_t board = { .name = "test", .bands = bands, .band_count = 2, .power_count = 9, .flash = &sim_flash };

static void fresh(void)
{
	sim_flash_create(FLASH_SIZE, &map);
	CHECK(storage_init());
	settings_init();
	codeplug_init();
}

static uint32_t hash(const char *n) { return radio_mdc_zone_hash(n, CODEPLUG_NAME_LEN); }

int main(void)
{
	fresh();
	uint32_t h[SCAN_SET_ZONES + 1];
	char name[SCAN_SET_NAME_LEN + 1];

	// Nothing stored
	CHECK(scan_set_used() == 0 && scan_set_zones(1, h, 32) == 0 && !scan_set_there(1) && !scan_set_has(1, 5) && !scan_set_full(1));
	scan_set_name(1, name);
	CHECK(name[0] == 0);
	// In, twice the same, out: a set without a name goes with its last zone
	CHECK(scan_set_put(1, hash("Cedar"), true) && scan_set_put(1, hash("Cedar"), true) && scan_set_zones(1, h, 32) == 1 && h[0] == hash("Cedar"));
	CHECK(scan_set_there(1) && scan_set_has(1, hash("Cedar")) && !scan_set_has(1, hash("Harbor")) && !scan_set_has(2, hash("Cedar")));
	CHECK(scan_set_put(1, hash("Cedar"), false) && !scan_set_there(1) && scan_set_put(1, hash("Cedar"), false) && !scan_set_there(1));
	// The set in use
	CHECK(scan_set_use(8) && scan_set_used() == 8 && !scan_set_use(9) && scan_set_used() == 8 && scan_set_use(0) && scan_set_used() == 0);
	const uint8_t odd = 9;	// written by something else
	CHECK(codeplug_kv_set(CODEPLUG_KEY_SCAN_SET_USED, &odd, 1) && scan_set_used() == 0 && scan_set_use(0));
	// Full at 32, each found, no more taken
	for (uint32_t i = 0; i < SCAN_SET_ZONES; i++)
		CHECK(!scan_set_full(2) && scan_set_put(2, 1000u + i, true));
	CHECK(scan_set_full(2) && !scan_set_put(2, 7, true) && scan_set_zones(2, h, 33) == 32 && scan_set_zones(2, h, 1) == 1);
	for (uint32_t i = 0; i < SCAN_SET_ZONES; i++)
		CHECK(scan_set_has(2, 1000u + i));
	CHECK(!scan_set_has(2, 999) && !scan_set_has(2, 1032));
	CHECK(scan_set_put(2, 1015, false) && !scan_set_full(2) && !scan_set_has(2, 1015) && scan_set_has(2, 1031) && scan_set_zones(2, h, 32) == 31);
	// The CPS's name stays with the zones put in and out, and an empty set with a name stays
	uint8_t v[12 + 4] = "Two by two x";
	v[12] = 1;
	CHECK(codeplug_kv_set(CODEPLUG_KEY_SCAN_SET + 2u, v, sizeof v) && scan_set_has(3, 1));
	scan_set_name(3, name);
	CHECK(strcmp(name, "Two by two x") == 0);
	CHECK(scan_set_put(3, 1, false) && scan_set_there(3) && scan_set_zones(3, h, 32) == 0 && scan_set_put(3, 2, true));
	scan_set_name(3, name);
	CHECK(strcmp(name, "Two by two x") == 0 && scan_set_has(3, 2));
	// A zone renamed on the radio stays in its sets
	zone_t z = { .name = "Cedar", .count = 1, .channels = { 1 } };
	uint16_t at;
	channel_t ch = { .name = "One", .rx_hz = 146520000, .tx_hz = 146520000, .mode = RADIO_MODE_FM };
	CHECK(codeplug_set_channel(1, &ch) && zone_edit_create(&z, &at) == ZONE_EDIT_OK);
	CHECK(scan_set_put(3, hash("Cedar"), true) && scan_set_put(4, hash("Cedar"), true));
	CHECK(zone_edit_rename(at, "Mesa") == ZONE_EDIT_OK);
	for (uint8_t s = 3; s <= 4; s++)
		CHECK(scan_set_has(s, hash("Mesa")) && !scan_set_has(s, hash("Cedar")));
	CHECK(scan_set_has(3, 2) && scan_set_zones(3, h, 32) == 2);
	// Not a set
	CHECK(!scan_set_put(0, 1, true) && !scan_set_put(9, 1, true) && scan_set_zones(0, h, 32) == 0 && scan_set_zones(9, h, 32) == 0);
	printf("scanSetsTest: %d checks, %s\n", checks, failures ? "FAILED" : "all passed");
	return failures != 0;
}
