// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The sm00Z Authors
// A codeplug store with every table full: everything in it is read, the last record of each takes an edit, one past the
// limit is refused, and no single thing the radio does with it reads the flash more often than MOST times. (The radio
// restarts when one job keeps the processor for 4 seconds; screens that read 3,600 times are known to be fine on it.)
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

#define CHANNELS	4000u
#define PLAIN		2000u	// of them, before the trunked ones
#define ZONES		500u
#define CONTACTS	10000u
#define LISTS		250u
#define MEMBERS		256u
#define SYSTEMS		128u
#define ENTRIES		4000u
#define SCANLISTS	100u
#define MOST		3600u	// (a system deleted takes more, in the storage task, which waits for each sector erased)

#define COST(what, most, ...) do { \
		uint32_t was = sim_flash_reads(); \
		__VA_ARGS__; \
		uint32_t reads = sim_flash_reads() - was; \
		printf("  %-46s %5u reads\n", what, (unsigned)reads); \
		if (reads > (most)) { \
			printf("FAIL %s:%d: %s: at most %u\n", __FILE__, __LINE__, what, (unsigned)(most)); \
			failures++; \
		} \
	} while (0)

static uint32_t id_of(uint32_t n) { return n <= 5000 ? n : 1000000 + n; }	// contact n: a talk group, or a radio past 5000
static uint32_t ctl_of(uint32_t s, uint32_t i) { return 150000000 + s * 6250 + i * 12500; }

static bool write_store(void)
{
	bool ok = cpstore_new_begin(A, B, SIZE);
	for (uint16_t s = 1; ok && s < used; s++) {
		ok = cpstore_new_put(s, &img[s * SEC]);
	}
	return ok && cpstore_new_commit(img, (uint16_t)((img[6] | img[7] << 8) + 4));
}

static void name(uint8_t *r, const char *what, unsigned n)
{
	char s[17];
	snprintf(s, sizeof s, "%s %u", what, n);
	memset(r, 0xFF, 16);
	memcpy(r, s, strlen(s));
}

static void entry(uint16_t *e, uint16_t s, uint8_t cls, const uint8_t *body, uint16_t len)
{
	uint8_t *r = store_rec(CPSTORE_ENTRIES, *e);
	put16(r, 4u + len);
	r[12] = (uint8_t)s;
	r[13] = cls;
	r[14] = CODEPLUG_GROUP_NONE;
	r[15] = 0;
	memcpy(&r[16], body, len);
	(*e)++;
}

static void make_full(void)
{
	// One record of each kind from the firmware's own edits, then copied
	static uint8_t plain[128], trunk[128], sys[512];
	channel_t c = { .name = "Plain", .rx_hz = 155000000, .tx_hz = 155000000, .mode = RADIO_MODE_FM, .power = 255, .squelch = 255, .rx_only = true };
	empty_store();
	CHECK(write_store());
	codeplug_init();
	CHECK(codeplug_set_channel(1, &c));
	strcpy(c.name, "ValleyNet");
	CHECK(p25_sys_new(0, "ValleyNet"));
	codeplug_tag_t t = { .kind = CODEPLUG_KIND_P25_TRUNK, .system = 0, .flags = 0 };
	uint8_t p[2] = { 0, 0 };
	c.mode = RADIO_MODE_DMR;	// what a tagged channel's record says
	CHECK(codeplug_set_channel(2, &c) && codeplug_tag_write(2, c.name, &t, p, sizeof p));
	CHECK(cpstore_read(CPSTORE_CHANNELS, 0, 0, plain, sizeof plain) && cpstore_read(CPSTORE_CHANNELS, 1, 0, trunk, sizeof trunk));
	CHECK(cpstore_read(CPSTORE_SYSTEMS, 0, 0, sys, sizeof sys));

	store_begin();
	for (uint32_t n = 1; n <= CHANNELS; n++) {
		uint8_t *r = store_rec(CPSTORE_CHANNELS, n - 1);
		memcpy(r, n <= PLAIN ? plain : trunk, 128);
		if (n <= PLAIN) {
			name(r, "Channel", n);
		}
		put16(&r[58], 1 + n % LISTS);
		store_rec(CPSTORE_CH_USED, 0)[(n - 1) / 8] |= (uint8_t)(1u << ((n - 1) % 8));
	}
	put16(&store_rec(CPSTORE_CHANNELS, CHANNELS - 1)[58], LISTS);
	for (uint32_t z = 0; z < ZONES; z++) {
		uint8_t *r = store_rec(CPSTORE_ZONES, z);
		name(r, "Zone", z + 1);
		for (uint32_t i = 0; i < 80; i++) {
			put16(&r[16 + 2 * i], 1 + (z * 80 + i) % CHANNELS);
		}
	}
	for (uint32_t n = 1; n <= CONTACTS; n++) {
		uint8_t *r = store_rec(CPSTORE_CONTACTS, n - 1);
		uint32_t id = id_of(n), bcd = 0;
		name(r, "Contact", n);
		for (unsigned i = 0; i < 8; i++, id /= 10) {
			bcd |= id % 10 << 4 * i;
		}
		r[16] = (uint8_t)(bcd >> 24);
		r[17] = (uint8_t)(bcd >> 16);
		r[18] = (uint8_t)(bcd >> 8);
		r[19] = (uint8_t)bcd;
		r[20] = n <= 5000 ? 0 : 1;	// a talk group; a radio
		r[21] = r[22] = 0;
		r[23] = 0xFF;
		uint8_t *x = store_rec(CPSTORE_CONTACT_INDEX, n - 1);
		put32(x, id_of(n) | (n <= 5000 ? 0 : CPSTORE_PRIVATE));
		put16(&x[4], n);
	}
	for (uint32_t l = 0; l < LISTS; l++) {
		uint8_t *r = store_rec(CPSTORE_LISTS, l);
		name(r, "List", l + 1);
		put16(&r[16], MEMBERS + 1);
		for (uint32_t i = 0; i < MEMBERS; i++) {
			put16(&r[18 + 2 * i], 1 + (l + i * 19) % 5000);
		}
	}
	uint16_t e = 0;
	for (uint16_t s = 0; s < SYSTEMS; s++) {
		uint16_t first = e, most = s == SYSTEMS - 1 ? ENTRIES : (uint16_t)(first + 31);
		uint8_t *r = store_rec(CPSTORE_SYSTEMS, s), b[63];
		memcpy(r, sys, 512);
		put16(&r[4], first + 1);
		name(&r[16 + 12], "System", s);
		for (uint32_t i = 0; i < P25_SYS_CTL_MAX; i += 15) {
			uint32_t n = P25_SYS_CTL_MAX - i < 15 ? P25_SYS_CTL_MAX - i : 15;
			for (uint32_t k = 0; k < n; k++) {
				put32(&b[4 * k], ctl_of(s, i + k));
			}
			entry(&e, s, P25_CP_ENTRY_HUNT, b, (uint16_t)(4 * n));
		}
		for (uint32_t i = 0; i < P25_SYS_PRIO_MAX; i += 21) {
			uint32_t n = P25_SYS_PRIO_MAX - i < 21 ? P25_SYS_PRIO_MAX - i : 21;
			for (uint32_t k = 0; k < n; k++) {
				put16(&b[3 * k], 100 + i + k);
				b[3 * k + 2] = (uint8_t)(1 + (i + k) % 3);
			}
			entry(&e, s, P25_CP_ENTRY_POLICY, b, (uint16_t)(3 * n));
		}
		while (e < most) {
			entry(&e, s, 200, b, 40);	// a class this firmware doesn't know
		}
		for (uint16_t i = first; i + 1 < e; i++) {
			put16(&store_rec(CPSTORE_ENTRIES, i)[2], i + 2);
		}
	}
	CHECK(e == ENTRIES);
	for (uint32_t n = 0; n < SCANLISTS; n++) {
		uint8_t *r = store_rec(CPSTORE_SCANLISTS, n);
		put16(r, CODEPLUG_SCANLIST_HDR + 6 + 2 * 100);
		r[2 + CODEPLUG_SCANLIST_HDR - 1] = 6;
		memcpy(&r[2 + CODEPLUG_SCANLIST_HDR], "Scan00", 6);
		for (uint32_t i = 0; i < 100; i++) {
			put16(&r[2 + CODEPLUG_SCANLIST_HDR + 6 + 2 * i], 1 + n * 40 % CHANNELS + i);
		}
	}
	store_finish();
}

typedef struct { uint32_t n; } count_t;
static bool count_name(uint16_t n, const char *s, void *ctx)
{
	char want[17];
	snprintf(want, sizeof want, "Channel %u", n);
	if (s == NULL || strcmp(s, n <= PLAIN ? want : "ValleyNet") != 0) {
		CHECK(s != NULL && n > PLAIN);
	}
	((count_t *)ctx)->n++;
	return true;
}
static bool count_contact(uint16_t n, const contact_t *c, void *ctx)
{
	char want[17];
	snprintf(want, sizeof want, "Contact %u", n);
	CHECK(c != NULL && c->id == id_of(n) && strcmp(c->name, want) == 0);
	((count_t *)ctx)->n++;
	return true;
}

static uint32_t walk(uint16_t list, uint32_t *sum)
{
	codeplug_list_walk_t w;
	uint32_t n = 0;
	uint16_t c;
	codeplug_list_begin(&w, list);
	for (*sum = 0; (c = codeplug_list_next(&w)) != 0; n++) {
		*sum += c;
	}
	return n;
}

static void test_reads(void)
{
	channel_t c;
	zone_t z;
	contact_t k;
	count_t n = { 0 };
	uint32_t sum, want = 0;
	char s[CODEPLUG_NAME_LEN + 1];
	COST("start-up", MOST, codeplug_init());
	CHECK(cpstore_active() && codeplug_channels_max() == CHANNELS && codeplug_zones_max() == ZONES);
	CHECK(codeplug_contacts_max() == CONTACTS && codeplug_lists_max() == LISTS && codeplug_list_len() == MEMBERS);
	CHECK(codeplug_channel_count() == CHANNELS && codeplug_free_channel() == 0 && codeplug_zone_count() == ZONES);
	for (uint16_t i = 1; i <= CHANNELS; i++) {
		CHECK(codeplug_channel(i, &c) && c.rx_hz == 155000000 && c.rx_only && c.listen_list != 0);
		CHECK((c.kind == CODEPLUG_KIND_P25_TRUNK) == (i > PLAIN));
	}
	CHECK(!codeplug_channel(CHANNELS + 1, &c) && !codeplug_channel_used(CHANNELS + 1));
	COST("the channel list, names", 1100, CHECK(codeplug_channel_names_each(count_name, &n, true)));
	CHECK(n.n == CHANNELS);
	COST("every zone, its channels", 600, for (uint16_t i = 0; i < ZONES; i++) {
		CHECK(codeplug_zone(i, &z) && z.count == 80 && z.channels[79] == 1 + (i * 80 + 79) % CHANNELS);
	});
	CHECK(codeplug_zone_name(ZONES - 1, s) && strcmp(s, "Zone 500") == 0 && !codeplug_zone(ZONES, &z));
	n.n = 0;
	COST("the contact list", 740, CHECK(codeplug_contacts_each(count_contact, &n)));
	CHECK(n.n == CONTACTS);
	COST("a talk group by its ID", 40, CHECK(codeplug_contact_find_index(4999, true, &k) == 4999));
	COST("a radio by its ID", 40, CHECK(codeplug_contact_find_index(id_of(CONTACTS), false, &k) == CONTACTS));
	COST("an ID without a contact", 40, CHECK(codeplug_contact_find_index(900000, true, &k) == 0));
	for (uint32_t i = 0; i < MEMBERS; i++) {
		want += 1 + (LISTS - 1 + i * 19) % 5000;
	}
	COST("the longest receive list", 80, CHECK(walk(LISTS, &sum) == MEMBERS && sum == want));
	static listen_list_t l;
	CHECK(codeplug_listen_list(LISTS, &l) && l.count == MEMBERS && l.contacts[MEMBERS - 1] == 1 + (LISTS - 1 + 255 * 19) % 5000);
	strcpy(s, "List 1");
	COST("a receive list that isn't there, by name", 300, CHECK(codeplug_listen_more(s) == 0));
	uint8_t v[700];
	for (uint16_t i = 0; i < SCANLISTS; i++) {
		CHECK(codeplug_kv_get(codeplug_kv_record(CODEPLUG_REC_SCANLIST, i), v, sizeof v) == (int)CODEPLUG_SCANLIST_HDR + 206);
	}
	CHECK(codeplug_kv_record(CODEPLUG_REC_SCANLIST, SCANLISTS) == CODEPLUG_KV_NONE);
}

static void test_systems(void)
{
	static p25_trunk_cfg_t cfg;
	static uint32_t more[P25_CP_MORE_MAX], hz[P25_SYS_CTL_MAX];
	static p25_prio_item_t pr[P25_SYS_PRIO_MAX];
	uint8_t num[SYSTEMS];
	p25_sys_info_t io[12];
	channel_t c;
	COST("the Systems page: the list", 300, CHECK(p25_sys_numbers(num, SYSTEMS) == SYSTEMS && num[SYSTEMS - 1] == SYSTEMS - 1));
	for (uint8_t i = 0; i < 12; i++) {
		io[i].num = (uint8_t)(SYSTEMS - 12 + i);
	}
	COST("the Systems page: 12 rows", 1500, p25_sys_info(io, 12));
	CHECK(io[11].nctl == P25_SYS_CTL_MAX && strcmp(io[11].name, "System 127") == 0);
	COST("a system's 250 control channels", 300, CHECK(p25_sys_ctl(SYSTEMS - 1, hz, 0, P25_SYS_CTL_MAX) == P25_SYS_CTL_MAX));
	for (uint32_t i = 0; i < P25_SYS_CTL_MAX; i++) {
		CHECK(hz[i] == ctl_of(SYSTEMS - 1, i));
	}
	COST("a system's 256 priorities", 200, CHECK(p25_sys_prios(SYSTEMS - 1, pr, P25_SYS_PRIO_MAX) == P25_SYS_PRIO_MAX));
	CHECK(codeplug_channel(CHANNELS, &c));
	c.system = SYSTEMS - 1;
	COST("tuning a trunked channel: its system", 400, CHECK(p25_trunk_load(CHANNELS, &c, &cfg, more)));
	CHECK(cfg.ctl_count == P25_CP_CTL_MAX && cfg.more_count == P25_CP_MORE_MAX);
	for (uint32_t i = 0; i < P25_SYS_CTL_MAX; i++) {
		CHECK((i < P25_CP_CTL_MAX ? cfg.ctl[i].rx_hz : more[i - P25_CP_CTL_MAX]) == ctl_of(SYSTEMS - 1, i));
	}
	// Full: no more of either, and what is there can still be changed
	CHECK(!p25_sys_ctl_add(SYSTEMS - 1, 170000000) && !p25_sys_prio_set(SYSTEMS - 1, 9999, 1) && !p25_sys_new(SYSTEMS - 1, "Again"));
	COST("a priority changed", MOST, CHECK(p25_sys_prio_set(SYSTEMS - 1, 355, P25_POLICY_LOCKOUT)));
	COST("a control channel removed", MOST, CHECK(p25_sys_ctl_del(SYSTEMS - 1, 249)));
	COST("a control channel added", MOST, CHECK(p25_sys_ctl_add(SYSTEMS - 1, 170000000)));
	CHECK(p25_sys_ctl(SYSTEMS - 1, hz, 249, 1) == 1 && hz[0] == 170000000);
	COST("the control channel hunted first", MOST, CHECK(p25_sys_ctl_top(SYSTEMS - 1, 249)));
	CHECK(p25_sys_first_ctl(SYSTEMS - 1) == 170000000 && p25_sys_first_ctl(SYSTEMS - 2) == ctl_of(SYSTEMS - 2, 0));
}

static void test_edits(void)
{
	channel_t c;
	zone_t z;
	contact_t k;
	static listen_list_t l;
	uint32_t sum;
	CHECK(codeplug_channel(PLAIN, &c));
	strcpy(c.name, "Changed");
	COST("a channel saved", MOST, CHECK(codeplug_set_channel(PLAIN, &c)));
	CHECK(codeplug_channel(PLAIN, &c) && strcmp(c.name, "Changed") == 0 && !codeplug_set_channel(CHANNELS + 1, &c));
	COST("a channel deleted", MOST, CHECK(codeplug_delete_channel(PLAIN)));
	CHECK(codeplug_free_channel() == PLAIN && codeplug_set_channel(PLAIN, &c) && codeplug_free_channel() == 0);
	CHECK(codeplug_zone(ZONES - 1, &z));
	strcpy(z.name, "Last");
	z.priority = z.channels[79];
	COST("a zone saved", MOST, CHECK(codeplug_set_zone(ZONES - 1, &z)));
	CHECK(codeplug_zone_written() == ZONES - 1 && !codeplug_set_zone(ZONES, &z));
	codeplug_init();
	CHECK(codeplug_zone(ZONES - 1, &z) && strcmp(z.name, "Last") == 0 && z.priority == z.channels[79]);
	COST("a zone deleted", MOST, CHECK(codeplug_delete_zone(299)));
	CHECK(codeplug_zone_count() == ZONES - 1 && codeplug_zone(299, &z) && strcmp(z.name, "Zone 301") == 0);
	CHECK(codeplug_zone(ZONES - 2, &z) && z.priority == z.channels[79] && codeplug_zone_add_index() == 299);
	strcpy(z.name, "New");
	z.priority = 0;
	CHECK(codeplug_set_zone(ZONES - 1, &z) && codeplug_zone_written() == 299 && codeplug_zone(299, &z) && z.priority == 0);
	CHECK(codeplug_contact(CONTACTS, &k));
	k.id = 77777;
	COST("a contact saved", MOST, CHECK(codeplug_set_contact(CONTACTS, &k)));
	CHECK(codeplug_contact_find_index(77777, false, NULL) == CONTACTS && codeplug_contact_find_index(id_of(CONTACTS), false, NULL) == 0);
	uint16_t same[4];
	k.type = CONTACT_GROUP;
	k.id = 500;
	CHECK(codeplug_set_contact(CONTACTS, &k) && codeplug_set_contact(3, &k));
	COST("every contact of an ID", 100, CHECK(codeplug_contacts_same(500, true, same, 4) == 3));
	CHECK(same[0] == 3 && same[1] == 500 && same[2] == CONTACTS && codeplug_contacts_same(500, true, same, 1) == 1 && same[0] == 3);
	CHECK(!codeplug_set_contact(CONTACTS + 1, &k));
	// Chosen to be recorded: the contact stays as it is and the index of what was edited doesn't grow
	uint16_t edits = 0;
	while (cpstore_edited(edits) != 0)
		edits++;
	contact_t k0, k1;
	CHECK(codeplug_contact(700, &k0) && !codeplug_contact_record(700));
	COST("a talk group chosen to be recorded", MOST, CHECK(codeplug_set_contact_record(700, true)));
	COST("... asked", 10, CHECK(codeplug_contact_record(700)));
	CHECK(codeplug_contact(700, &k1) && memcmp(&k0, &k1, sizeof k1) == 0 && cpstore_edited(edits) == 0);
	codeplug_init();
	CHECK(codeplug_contact_record(700) && !codeplug_contact_record(699) && !codeplug_contact_record(701));
	CHECK(codeplug_set_contact(700, &k0) && codeplug_contact_record(700));	// edited: still chosen
	CHECK(codeplug_delete_contact(700) && !codeplug_contact_record(700));	// deleted: the next one there isn't
	CHECK(codeplug_set_contact(700, &k0) && !codeplug_contact_record(700));
	CHECK(!codeplug_set_contact_record(CONTACTS + 1, true) && !codeplug_contact_record(0));
	CHECK(codeplug_listen_list(LISTS, &l));
	l.contacts[MEMBERS - 1] = CONTACTS;
	COST("a receive list saved", MOST, CHECK(codeplug_set_listen_list(LISTS, &l)));
	CHECK(walk(LISTS, &sum) == MEMBERS && codeplug_listen_list(LISTS, &l) && l.contacts[MEMBERS - 1] == CONTACTS);
	CHECK(!codeplug_set_listen_list(LISTS + 1, &l) && walk(LISTS + 1, &sum) == 0 && walk(0, &sum) == 0);
	l.count = MEMBERS + 1;
	CHECK(!codeplug_set_listen_list(LISTS, &l));
	CHECK(codeplug_kv_set(codeplug_kv_record(CODEPLUG_REC_SCANLIST, SCANLISTS - 1), "0123456789abcdefghij", 20));
	COST("a system deleted, with its 63 entries", 6500, CHECK(p25_sys_delete(SYSTEMS - 1)));
	uint32_t erased = sim_flash_units();
	COST("a system deleted, with 2,000 channels on it", 45000, CHECK(p25_sys_delete(0)));
	printf("  (%u bytes written)\n", (unsigned)(sim_flash_units() - erased));
	CHECK(codeplug_channel(CHANNELS, &c) && c.kind == 0 && codeplug_channel(PLAIN + 1, &c) && c.kind == 0);
	CHECK(p25_sys_new(0, "Again"));
	uint8_t num[SYSTEMS];
	CHECK(p25_sys_numbers(num, SYSTEMS) == SYSTEMS - 1 && p25_sys_new(SYSTEMS - 1, "New") && p25_sys_ctl_add(SYSTEMS - 1, 151000000));
	for (uint16_t i = 0; i < used; i++) {
		CHECK(cpstore_sector_ok(i));
	}
	CHECK(sim_flash_violations() == 0);
}

// A codeplug with few contacts: a pass over them ends at the last one, not at the table's end, whatever was edited
static bool last_contact(uint16_t n, const contact_t *c, void *ctx)
{
	if (c != NULL) {
		*(uint32_t *)ctx = n;
	}
	return true;
}

static void test_few_contacts(void)
{
	uint32_t last = 0;
	contact_t k;
	for (uint32_t n = 0; n < CONTACTS; n++) {
		if (n >= 1226 || n == 700) {
			memset(store_rec(CPSTORE_CONTACTS, n), 0xFF, 24);
		}
		memset(store_rec(CPSTORE_CONTACT_INDEX, n), 0xFF, 6);
	}
	for (uint32_t n = 1, at = 0; n <= 1226; n++) {	// (talk groups all, 700 of them after a hole)
		if (n != 701) {
			uint8_t *x = store_rec(CPSTORE_CONTACT_INDEX, at++);
			put32(x, id_of(n));
			put16(&x[4], n);
		}
	}
	store_finish();
	CHECK(write_store());
	codeplug_init();
	COST("1,225 contacts, the first pass", 140, CHECK(codeplug_contacts_each(last_contact, &last)));
	CHECK(last == 1226);
	COST("... and the next", 80, CHECK(codeplug_contacts_each(last_contact, &last)));
	CHECK(codeplug_contact(5, &k));
	k.id = 654321;
	CHECK(codeplug_set_contact(9000, &k) && codeplug_contacts_each(last_contact, &last) && last == 9000);
	CHECK(codeplug_delete_contact(9000) && codeplug_contacts_each(last_contact, &last) && last == 1226);
	last = 0;
	CHECK(codeplug_contacts_from(1227, last_contact, &last) && last == 0);
}

int main(int argc, char **argv)
{
	sim_flash_create(FLASH, &map);
	CHECK(storage_init());
	make_full();
	CHECK(write_store());
	if (argc > 1) {		// the full store, for a radio
		FILE *f = fopen(argv[1], "wb");
		CHECK(f != NULL && fwrite(img, SEC, used, f) == used);
		if (f != NULL) {
			fclose(f);
		}
	}
	test_reads();
	test_systems();
	test_edits();
	test_few_contacts();
	sim_flash_free();
	printf("cpstoreFullTest: %s\n", failures ? "FAILED" : "all passed");
	return failures != 0;
}
