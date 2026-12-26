// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The sm00Z Authors
// Zone following: which zone a P25 site belongs to (p25_zones.c), in a codeplug store as the scanner has it: counties of a
// few sites with an All and a Local channel, and one system with every site. And what one step reads from the flash
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "codeplug/codeplug.h"
#include "codeplug/codeplug_kv.h"
#include "codeplug/codeplug_records.h"
#include "codeplug/codeplug_tag.h"
#include "codeplug/cpstore.h"
#include "p25/p25_codeplug.h"
#include "p25/p25_sys_edit.h"
#include "p25/p25_zones.h"
#include "board.h"
#include "storage/storage.h"
#include "sim/sim_flash.h"

static int failures;
#define CHECK(cond) do { if (!(cond)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); failures++; } } while (0)

void storage_lock(void) {}
void storage_unlock(void) {}

#define SEC	4096u
#define SIZE	0x200000u
#define A	0x200000u
#define B	0x400000u
#define FLASH	0x600000u
static const hal_flash_map_t map = { .settings_addr = 0x11000u, .settings_size = 0x8000u, .journal_addr = 0x19000u,
	.openfw_eeprom = 0, .openfw_flash = 0x20000u, .openfw_end = 0x120000u, .store_a = A, .store_b = B, .store_size = SIZE };
static band_t bands[] = { { 136000000, 174000000, true }, { 400000000, 480000000, true } };
const board_t board = { .name = "test", .bands = bands, .band_count = 2, .power_count = 9, .flash = &sim_flash };

#include "sim/cpstore_make.h"

#define STEP_MOST	700u	// reads in one step: about 0.15 s on the radio
#define NET		0xBEE00u
#define SYSID		0x1A4u

static uint16_t entries;

static void add_site(uint8_t sys, uint8_t rfss, uint8_t site)
{
	uint8_t v[CODEPLUG_SYS_ENTRY_HDR + 2] = { sys, CODEPLUG_ENTRY_SITE, 0, 0, rfss, site };
	codeplug_kv_op_t op = { codeplug_kv_record(CODEPLUG_REC_ENTRY, entries++), sizeof v, v };
	CHECK(codeplug_kv_write(&op, 1));
}

static void add_system(uint8_t sys, const char *name, uint32_t wacn, uint16_t sysid)
{
	uint8_t v[128];
	p25_tsys_t t;
	CHECK(p25_sys_new(sys, name));
	int len = codeplug_kv_get((uint16_t)(CODEPLUG_KEY_SYSTEM + sys), v, sizeof v);
	CHECK(len >= (int)CODEPLUG_SYS_HDR + 5);
	p25_tsys_decode(&v[CODEPLUG_SYS_HDR], len - (int)CODEPLUG_SYS_HDR, &t);
	t.wacn = wacn;
	t.sysid = sysid;
	uint8_t b[P25_CP_TSYS_LEN];
	p25_tsys_encode(&t, b);
	memcpy(&v[CODEPLUG_SYS_HDR], b, 5);
	codeplug_kv_op_t op = { (uint16_t)(CODEPLUG_KEY_SYSTEM + sys), (uint16_t)len, v };
	CHECK(codeplug_kv_write(&op, 1));
}

static void add_channel(uint16_t n, const char *name, uint8_t sys, bool all)
{
	channel_t c = { .rx_hz = 155000000, .tx_hz = 155000000, .mode = RADIO_MODE_DMR, .power = 255, .squelch = 255, .rx_only = true };
	codeplug_tag_t t = { .kind = CODEPLUG_KIND_P25_TRUNK, .system = sys };
	uint8_t p[2] = { all ? P25_TCH_FOLLOW_ALL : 0, 0 };
	strcpy(c.name, name);
	CHECK(codeplug_set_channel(n, &c) && codeplug_tag_write(n, name, &t, p, sizeof p));
}

static void add_zone(uint16_t i, const char *name, uint16_t a, uint16_t b, uint16_t c)
{
	zone_t z;
	memset(&z, 0, sizeof z);
	strcpy(z.name, name);
	const uint16_t ch[] = { a, b, c };
	for (int k = 0; k < 3; k++)
		if (ch[k])
			z.channels[z.count++] = ch[k];
	CHECK(codeplug_set_zone(i, &z));
}

static uint32_t most;
static int find(uint8_t sys, bool all, uint8_t rfss, uint8_t site, uint16_t *zone, uint16_t *pos)
{
	const p25_zones_want_t w = { .system = sys, .all = all, .rfss = rfss, .site = site };
	int r, n = 0;
	*zone = *pos = 999;
	p25_zones_begin(&w);
	do {
		uint32_t was = sim_flash_reads();
		r = p25_zones_step(zone, pos);
		uint32_t reads = sim_flash_reads() - was;
		most = reads > most ? reads : most;
	} while (r == 0 && ++n < 2000);
	CHECK(n < 2000);
	return r;
}

// With a codeplug's store file: where each of the sites its widest system has leads, from every trunked zone's channels
static int check_file(const char *path)
{
	FILE *f = fopen(path, "rb");
	size_t n = f != NULL ? fread(img, 1, sizeof img, f) : 0;
	if (f != NULL)
		fclose(f);
	uint16_t sectors = (uint16_t)(img[12] | img[13] << 8);
	bool ok = n >= (size_t)sectors * SEC && cpstore_new_begin(A, B, SIZE);
	for (uint16_t s = 1; ok && s < sectors; s++)
		ok = cpstore_new_put(s, &img[s * SEC]);
	CHECK(ok && cpstore_new_commit(img, (uint16_t)((img[6] | img[7] << 8) + 4)));
	codeplug_init();
	CHECK(cpstore_active());
	static uint8_t site[255][2];
	uint8_t sys[128], count = p25_sys_numbers(sys, sizeof sys), widest = 0;
	unsigned sites = 0;
	for (uint8_t i = 0; i < count; i++) {
		uint8_t b[CODEPLUG_SYS_ENTRY_HDR + 2];
		codeplug_kv_system_t w;
		uint16_t k;
		unsigned have = 0;
		codeplug_kv_system_begin(&w, sys[i]);
		while (codeplug_kv_system_next(&w, &k, b, sizeof b) >= 0)
			have += b[1] == CODEPLUG_ENTRY_SITE;
		if (have <= sites || have > 255)
			continue;
		sites = 0;
		widest = sys[i];
		codeplug_kv_system_begin(&w, sys[i]);
		while (codeplug_kv_system_next(&w, &k, b, sizeof b) >= 0)
			if (b[1] == CODEPLUG_ENTRY_SITE) {
				site[sites][0] = b[4];
				site[sites++][1] = b[5];
			}
	}
	printf("%u systems, %u zones; system %u has %u sites\n", count, codeplug_zone_count(), widest, sites);
	// What a zone picked by hand is kept to (docs/spec/p25-sites.md 3): each system's sites and control channels
	bool listed[256] = { false };
	for (uint16_t k = 1; k <= codeplug_channels_max(); k++) {
		static p25_trunk_cfg_t cfg;
		static uint32_t more[P25_CP_MORE_MAX];
		channel_t c;
		if (!codeplug_channel(k, &c) || c.kind != CODEPLUG_KIND_P25_TRUNK || listed[c.system] || !p25_trunk_load(k, &c, &cfg, more))
			continue;
		listed[c.system] = true;
		printf("system %u (%s): %u control channels, ", c.system, c.name, cfg.ctl_count + cfg.more_count);
		if (cfg.nsites == 0)
			printf("any site");
		for (uint8_t i = 0; i < cfg.nsites; i++)
			printf("%s%u-%u", i ? " " : "own sites ", cfg.site[i][0], cfg.site[i][1]);
		printf("\n");
	}
	for (uint16_t from = 0; from < codeplug_zone_count(); from++) {
		static zone_t zn;
		CHECK(codeplug_zone(from, &zn));
		char here[17], name[17];
		strcpy(here, zn.name);
		for (uint16_t k = 0; k < zn.count; k++) {
			channel_t c, to;
			codeplug_tag_t t;
			uint8_t p[8];
			if (!codeplug_channel(zn.channels[k], &c) || c.kind != CODEPLUG_KIND_P25_TRUNK || !codeplug_tag_read(zn.channels[k], &t))
				continue;
			bool all = codeplug_tag_params(zn.channels[k], &c, p, 1) >= 1 && (p[0] & P25_TCH_FOLLOW_ALL) != 0;
			for (unsigned i = 0; i < sites; i++) {
				uint16_t z, pos;
				int r = find(t.system, all, site[i][0], site[i][1], &z, &pos);
				static zone_t tz;
				strcpy(name, "stay");
				to.name[0] = 0;
				if (r == 1) {
					CHECK(codeplug_zone(z, &tz) && codeplug_channel(tz.channels[pos], &to));
					strcpy(name, tz.name);
				}
				printf("%s|%s|%u-%u|%s|%s\n", here, c.name, site[i][0], site[i][1], name, to.name);
			}
		}
	}
	// Contacts marked for another mode (key 0x8025, 2 bits each): a trunked call's ID still finds its own
	for (uint16_t k = 1; k <= codeplug_contacts_max(); k++) {
		uint8_t bits = 0;
		contact_t c, first;
		if (codeplug_kv_get_at(0x8025, (uint16_t)((k - 1u) / 4u), &bits, 1) <= 0 || !(bits >> (2u * ((k - 1u) % 4u)) & 3u) ||
		    !codeplug_contact(k, &c))
			continue;
		CHECK(codeplug_contact_find(c.id, true, &first));
		printf("marked contact %u \"%s\" (%u): the ID alone finds \"%s\"\n", k, c.name, (unsigned)c.id, first.name);
	}
	printf("most reads in a step %u; %s\n", (unsigned)most, failures ? "FAILED" : "all read");
	return failures != 0;
}

enum { CEDAR, HARBOR, MESA, ROAM, OTHER, PINE };

int main(int argc, char **argv)
{
	uint16_t z, p;
	sim_flash_create(FLASH, &map);
	CHECK(storage_init());
	if (argc > 1)
		return check_file(argv[1]);
	store_begin();
	store_finish();
	bool ok = cpstore_new_begin(A, B, SIZE);
	for (uint16_t s = 1; ok && s < used; s++)
		ok = cpstore_new_put(s, &img[s * SEC]);
	CHECK(ok && cpstore_new_commit(img, (uint16_t)((img[6] | img[7] << 8) + 4)));
	codeplug_init();
	CHECK(cpstore_active());

	add_system(CEDAR, "Cedar", NET, SYSID);
	add_system(HARBOR, "Harbor", NET, SYSID);
	add_system(MESA, "Mesa", P25_CP_WACN_ANY, P25_CP_SYSID_ANY);	// made on the radio: any network
	add_system(ROAM, "WY Roam", NET, SYSID);
	add_system(OTHER, "Elsewhere", 0x92000u, 0x123u);
	add_system(PINE, "Pine", NET, SYSID);
	add_site(CEDAR, 1, 39);
	add_site(CEDAR, 1, 31);
	add_site(CEDAR, 2, 2);
	for (uint8_t s = 1; s <= 5; s++)
		add_site(HARBOR, 1, s);
	add_site(HARBOR, 1, 31);	// a site at the border, in both
	add_site(MESA, 1, 46);
	add_site(PINE, 1, 42);	// no channel uses it
	for (uint8_t s = 1; s <= 60; s++)
		add_site(ROAM, 1, s);
	add_site(ROAM, 2, 2);
	add_site(OTHER, 1, 39);		// the same numbers in another network
	add_channel(1, "Cedar All", CEDAR, true);
	add_channel(2, "Cedar Local", CEDAR, false);
	add_channel(3, "Harbor Local", HARBOR, false);
	add_channel(4, "Harbor All", HARBOR, true);
	add_channel(5, "WY Roam", ROAM, true);
	add_channel(6, "Mesa All", MESA, true);
	add_channel(7, "Elsewhere", OTHER, true);
	add_zone(0, "WY Roam", 5, 0, 0);
	add_zone(1, "Elsewhere", 7, 0, 0);
	add_zone(2, "Cedar", 1, 2, 0);
	add_zone(3, "Harbor", 4, 3, 0);
	add_zone(4, "Mesa", 6, 0, 0);
	add_zone(5, "Favorites", 1, 4, 6);	// later: the county's own is the first

	CHECK(find(HARBOR, true, 1, 39, &z, &p) == 1 && z == 2 && p == 0);
	CHECK(find(HARBOR, false, 1, 39, &z, &p) == 1 && z == 2 && p == 1);
	CHECK(find(CEDAR, true, 1, 3, &z, &p) == 1 && z == 3 && p == 0);
	CHECK(find(CEDAR, false, 1, 3, &z, &p) == 1 && z == 3 && p == 1);
	CHECK(find(ROAM, true, 1, 39, &z, &p) == 1 && z == 2);		// from the statewide one to the county's
	CHECK(find(ROAM, true, 2, 2, &z, &p) == 1 && z == 2);
	CHECK(find(CEDAR, false, 1, 46, &z, &p) == 1 && z == 4 && p == 0);	// only an All channel there
	CHECK(find(CEDAR, true, 1, 31, &z, &p) == -1);			// the border's: either county stays
	CHECK(find(HARBOR, true, 1, 31, &z, &p) == -1);
	CHECK(find(CEDAR, true, 1, 39, &z, &p) == -1);			// right already
	CHECK(find(CEDAR, true, 1, 42, &z, &p) == -1);			// a system without a channel
	CHECK(find(CEDAR, true, 1, 55, &z, &p) == 1 && z == 0);	// no county has it: the statewide one
	CHECK(find(CEDAR, true, 7, 77, &z, &p) == -1);			// no system has it
	CHECK(find(OTHER, true, 1, 3, &z, &p) == -1);			// another network
	CHECK(find(100, true, 1, 3, &z, &p) == -1);			// no such system

	// A large codeplug: 128 systems, 4,000 channels and 500 zones. No step reads long
	uint32_t small = most;
	for (uint8_t s = 6; s < 127; s++)
		CHECK(p25_sys_new(s, "More"));
	for (uint16_t c = 8; c <= 3990; c++)
		add_channel(c, "Trunk", (uint8_t)(6 + c % 100), true);
	for (uint16_t i = 6; i < 499; i++)
		add_zone(i, "Zone", (uint16_t)(8 + i), (uint16_t)(9 + i), (uint16_t)(10 + i));
	most = 0;
	add_system(127, "Far", NET, SYSID);
	add_site(127, 3, 9);
	add_channel(4000, "Far", 127, true);
	add_zone(499, "Far", 8, 9, 4000);
	uint32_t was = sim_flash_reads();
	CHECK(find(CEDAR, true, 3, 9, &z, &p) == 1 && z == 499 && p == 2);
	printf("p25ZonesTest: most reads in a step %u, in a full codeplug %u of %u in all\n", (unsigned)small, (unsigned)most,
	       (unsigned)(sim_flash_reads() - was));
	CHECK(most <= STEP_MOST && small <= STEP_MOST);
	sim_flash_free();
	printf("p25ZonesTest: %s\n", failures ? "FAILED" : "all passed");
	return failures != 0;
}
