// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The sm00Z Authors
// The codeplug in the store (docs/spec/codeplug-store.md) against the same one in the open-firmware layout, through the
// calls the firmware uses: the same edits, in a random order, give the same answers and the same codeplug, and a power
// cut in an edit of several sectors leaves it done or not done. With two files (an image and the editor's store of it):
// everything read from both is the same
#include <stdarg.h>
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
#define IMAGE	0x120000u
#define OPENFW	{ .settings_addr = 0x11000u, .settings_size = 0x8000u, .journal_addr = 0x19000u, .openfw_eeprom = 0, \
		  .openfw_flash = 0x20000u, .openfw_end = IMAGE

static const hal_flash_map_t map_old = OPENFW };
static const hal_flash_map_t map_new = OPENFW, .store_a = A, .store_b = B, .store_size = SIZE };
static band_t bands[] = { { 136000000, 174000000, true }, { 400000000, 480000000, true } };
const board_t board = { .name = "test", .bands = bands, .band_count = 2, .power_count = 9, .flash = &sim_flash };

#include "sim/cpstore_make.h"

static bool store_write(void)
{
	bool ok = cpstore_new_begin(A, B, SIZE);
	for (uint16_t s = 1; ok && s < used; s++) {
		ok = cpstore_new_put(s, &img[s * SEC]);
	}
	return ok && cpstore_new_commit(img, (uint16_t)((img[6] | img[7] << 8) + 4));
}

// Every sector as its CRC says, and each system's chain exactly its entries, in order
static void store_sound(void)
{
	for (uint16_t s = 0; s < used; s++) {
		if (!cpstore_sector_ok(s)) {
			printf("sector %u is damaged\n", s);
			failures++;
		}
	}
	uint16_t at[256], n;
	uint8_t v[13];
	for (uint16_t s = 0; s < 128; s++) {
		CHECK(cpstore_read(CPSTORE_SYSTEMS, s, 0, v, 6));
		at[s] = (uint16_t)(v[4] | v[5] << 8);
		CHECK((v[0] | v[1] << 8) != 0 || at[s] == 0);
	}
	for (uint16_t e = 0; e < 4000; e++) {
		CHECK(cpstore_read(CPSTORE_ENTRIES, e, 0, v, sizeof(v)));
		n = (uint16_t)(v[2] | v[3] << 8);
		if ((v[0] | v[1] << 8) == 0) {
			CHECK(n == 0);
			continue;
		}
		uint8_t h[2];
		CHECK(cpstore_read(CPSTORE_SYSTEMS, v[12], 0, h, 2));
		if ((h[0] | h[1] << 8) != 0) {
			CHECK(at[v[12]] == e + 1);
			at[v[12]] = n;
		}
	}
	for (uint16_t s = 0; s < 128; s++) {
		CHECK(at[s] == 0);
	}
}

// ── All of a codeplug as text ──

typedef struct { char *s; size_t n, cap; } text_t;
static void say(text_t *t, const char *f, ...)
{
	va_list a;
	if (t->n + 4096 > t->cap) {
		t->cap = t->cap * 2 + 65536;
		t->s = realloc(t->s, t->cap);
	}
	va_start(a, f);
	t->n += (size_t)vsnprintf(t->s + t->n, 4096, f, a);
	va_end(a);
}
static void hex(text_t *t, const char *name, const void *p, int n)
{
	say(t, "%s", name);
	for (int i = 0; i < n; i++) {
		say(t, "%02x", ((const uint8_t *)p)[i]);
	}
	say(t, "\n");
}
static bool say_name(uint16_t n, const char *name, void *ctx)
{
	if (name != NULL) {
		say(ctx, "name %u %s\n", n, name);
	}
	return true;
}
static bool say_contact(uint16_t i, const contact_t *c, void *ctx)
{
	contact_t d;
	CHECK(codeplug_contact(i, &d) == (c != NULL));
	if (c != NULL) {
		CHECK(strcmp(c->name, d.name) == 0 && c->id == d.id);
		say(ctx, "contact %u %s %u %u %u find %u\n", i, c->name, c->id, c->type, c->timeslot,
		    codeplug_contact_find_index(c->id, c->type != CONTACT_PRIVATE, &d));
	}
	return true;
}

static bool raw_policy;	// also how a system's priorities are divided over its entries: a set, so edits may differ in it
static int by_tg(const void *a, const void *b)
{
	return ((const p25_prio_item_t *)a)->tg - ((const p25_prio_item_t *)b)->tg;
}

// The byte between a tone's type and its value belongs to neither, and holds whatever was there
static void tone_plain(subtone_t *t)
{
	const subtone_t was = *t;
	memset(t, 0, sizeof *t);
	t->type = was.type;
	t->value = was.value;
}

static text_t dump(void)
{
	text_t t = { 0 };
	static uint8_t v[4096];
	char a[17], b[17];
	uint16_t q[CODEPLUG_QUICK_KEYS];
	say(&t, "source %d channels %u free %u zones %u stored %d\n", codeplug_source(), codeplug_channel_count(), codeplug_free_channel(),
	    codeplug_zone_count(), codeplug_zones_stored());
	for (uint16_t n = 1; n <= CODEPLUG_CHANNELS_MAX; n++) {
		channel_t c;
		int32_t la, lo;
		memset(&c, 0, sizeof c);
		if (!codeplug_channel(n, &c)) {
			continue;
		}
		tone_plain(&c.rx_tone);
		tone_plain(&c.tx_tone);
		say(&t, "channel %u %s ", n, c.name);
		hex(&t, "", &c, sizeof c);
		if (codeplug_channel_location(n, &la, &lo)) {
			say(&t, " at %d %d\n", la, lo);
		}
		int len = codeplug_tag_params(n, &c, v, 100);
		if (len >= 0) {
			hex(&t, " params ", v, len);
		}
		static p25_trunk_cfg_t cfg;
		memset(&cfg, 0, sizeof cfg);
		if (p25_trunk_load(n, &c, &cfg, NULL)) {
			hex(&t, " trunk ", &cfg, sizeof cfg);
		}
	}
	codeplug_channel_names_each(say_name, &t, true);
	for (uint16_t i = 0; i < codeplug_zone_count(); i++) {
		zone_t z;
		memset(&z, 0, sizeof z);
		CHECK(codeplug_zone(i, &z) && codeplug_zone_name(i, a) && strcmp(a, z.name) == 0);
		hex(&t, "zone ", &z, sizeof z);
	}
	codeplug_contacts_each(say_contact, &t);
	for (uint16_t i = 1; i <= CODEPLUG_LISTS_MAX; i++) {
		listen_list_t l;
		memset(&l, 0, sizeof l);
		if (codeplug_listen_list(i, &l)) {
			say(&t, "list %u ", i);
			hex(&t, "", &l, sizeof l);
		}
	}
	codeplug_radio_name(a);
	say(&t, "radio %s id %u\n", a, codeplug_dmr_id());
	codeplug_boot_text(a, b);
	say(&t, "boot %s|%s\n", a, b);
	say(&t, "keys %d ", codeplug_quick_keys(q));
	hex(&t, "", q, sizeof q);
	for (unsigned s = 0; s < 255; s++) {
		codeplug_system_t sy;
		memset(&sy, 0, sizeof sy);
		int len = codeplug_system((uint8_t)s, &sy, v, 600), at = -1;
		if (len < 0) {
			continue;
		}
		say(&t, "system %u %s ", s, sy.name);
		hex(&t, "", &sy, sizeof sy);
		hex(&t, " block ", v, len);
		len = codeplug_system_secret((uint8_t)s, v, 600);
		hex(&t, " secret ", v, len);
		for (unsigned cls = 0; cls < 256; cls++) {
			codeplug_sys_entry_t e;
			if (cls == 128 && !raw_policy) {
				continue;	// (compared below, by talk group)
			}
			for (at = -1; codeplug_sys_entry_next(&at, (uint8_t)s, (uint8_t)cls, &e, v, 64) >= 0; ) {
				say(&t, " entry %u %u %u ", e.cls, e.group, e.flags);
				hex(&t, "", v, e.len);
			}
			if (cls == 3) {
				cls = 127;	// 4-127: reserved
			}
			if (cls == 131) {
				break;
			}
		}
	}
	// (the walk: its answers sorted by number whatever order they come in)
	static p25_sys_info_t l[32];
	uint8_t num[32], n = p25_sys_numbers(num, 32);
	for (uint8_t i = 0; i < n; i++) {
		l[i].num = num[i];
	}
	p25_sys_info(l, n);
	for (uint8_t i = 0; i < n; i++) {
		uint32_t hz[P25_SYS_CTL_MAX];
		static p25_prio_item_t p[P25_SYS_PRIO_MAX];
		uint8_t k = p25_sys_ctl(l[i].num, hz, 0, P25_SYS_CTL_MAX);
		say(&t, "p25 %u %s hold %u ctl %u\n", l[i].num, l[i].name, l[i].hold_s, l[i].nctl);
		hex(&t, " hz ", hz, (int)(4 * k));
		uint16_t np = p25_sys_prios(l[i].num, p, P25_SYS_PRIO_MAX);
		qsort(p, np, sizeof p[0], by_tg);
		for (uint16_t j = 0; j < np; j++) {
			say(&t, " prio %u %u\n", p[j].tg, p[j].flags);
		}
	}
	// Every key but the system entries (their numbers mean nothing) and those kept per contact or channel
	for (uint32_t k = 1; k < 0xFFFF; k++) {
		if ((k >= 0x200 && k < 0x300) || (k >= CODEPLUG_KEY_WIDE_TAG && k < CODEPLUG_KEY_WIDE_SCANLIST + 0x100u) || k == 0x8025 || k == 0x8028 || (k >= 0x8035 && k <= 0x8037) || k == 0x8104) {
			continue;
		}
		int len = codeplug_kv_get((uint16_t)k, v, sizeof v);
		if (len >= 0) {
			say(&t, "key %04x ", k);
			hex(&t, "", v, len);
			uint8_t w[3];
			CHECK(codeplug_kv_get_at((uint16_t)k, 2, w, 3) == (len > 2 ? len - 2 : 0) && (len < 5 || memcmp(w, v + 2, 3) == 0));
		}
	}
	for (unsigned k = 0; k < 6; k++) {
		static const uint16_t keys[] = { 0x8025, 0x8028, 0x8035, 0x8036, 0x8037, 0x8104 };
		for (uint16_t i = 0; i < 1024; i++) {
			uint8_t x = 0;
			if (codeplug_kv_get_at(keys[k], i, &x, 1) > 0 && x != 0) {
				say(&t, "of %u in %04x: %u\n", i, keys[k], x);
			}
		}
	}
	// A walk over the settings: each key once
	codeplug_kv_cursor_t c;
	uint16_t key;
	uint32_t sum = 0, count = 0;
	for (codeplug_kv_begin(&c, 0x1000, 0x7FFF); codeplug_kv_next(&c, &key, v, 0) >= 0; count++) {
		sum += key * 31u;
	}
	say(&t, "walk %u %u\n", count, sum);
	return t;
}

static bool same(const char *what, const text_t *x, const text_t *y)
{
	if (x->n == y->n && memcmp(x->s, y->s, x->n) == 0) {
		return true;
	}
	size_t i = 0, from;
	while (i < x->n && i < y->n && x->s[i] == y->s[i]) {
		i++;
	}
	for (from = i; from > 0 && x->s[from - 1] != '\n'; from--) {
	}
	printf("FAIL %s: differs at line \n  old: %.*s\n  new: %.*s\n", what, (int)strcspn(x->s + from, "\n") < 300 ? (int)strcspn(x->s + from, "\n") : 300,
	       x->s + from, (int)strcspn(y->s + from, "\n") < 300 ? (int)strcspn(y->s + from, "\n") : 300, y->s + from);
	failures++;
	return false;
}

// ── The same edits on both ──

static uint32_t seed;
static uint32_t rnd(uint32_t n)
{
	seed = seed * 1103515245u + 12345u;
	return (seed >> 12) % n;
}

static bool edit_one(void)
{
	char name[17];
	uint8_t v[80];
	snprintf(name, sizeof name, "N%u", (unsigned)rnd(100000));
	switch (rnd(22)) {
	case 0: case 1: case 2: {
		channel_t c;
		uint16_t n = (uint16_t)(1 + rnd(rnd(4) ? 40 : 1024));
		memset(&c, 0, sizeof c);
		if (!codeplug_channel(n, &c)) {
			c.squelch = 5;
			c.power = CODEPLUG_POWER_DEFAULT;
			c.timeslot = 1;
			c.color_code = 1;
		}
		snprintf(c.name, sizeof c.name, "%s", name);
		c.rx_hz = c.tx_hz = 150000000u + rnd(1000) * 12500u;
		c.mode = rnd(2) ? RADIO_MODE_DMR : RADIO_MODE_FM;
		c.contact = c.mode == RADIO_MODE_DMR ? (uint16_t)rnd(50) : 0;
		c.listen_list = c.mode == RADIO_MODE_DMR ? (uint16_t)rnd(77) : 0;
		return codeplug_set_channel(n, &c);
	}
	case 3: return codeplug_delete_channel((uint16_t)(1 + rnd(40)));
	case 4: case 5: {
		zone_t z;
		memset(&z, 0, sizeof z);
		snprintf(z.name, sizeof z.name, "%s", name);
		for (uint16_t n = (uint16_t)(1 + rnd(20)); n <= 1024 && z.count < rnd(80); n++) {
			if (codeplug_channel_used(n)) {
				z.channels[z.count++] = n;
			}
		}
		z.priority = z.count && rnd(2) ? z.channels[0] : 0;
		return codeplug_set_zone((uint16_t)rnd(codeplug_zone_count() + 1u), &z);
	}
	case 6: return rnd(3) == 0 && codeplug_delete_zone((uint16_t)rnd(5));
	case 7: case 8: {
		contact_t c = { .id = 1 + rnd(60), .type = (uint8_t)rnd(3), .timeslot = (uint8_t)rnd(3) };
		snprintf(c.name, sizeof c.name, "%s", name);
		return codeplug_set_contact((uint16_t)(1 + rnd(rnd(3) ? 60 : 1024)), &c);
	}
	case 9: return codeplug_delete_contact((uint16_t)(1 + rnd(60)));
	case 10: {
		listen_list_t l = { .count = (uint8_t)rnd(33) };
		snprintf(l.name, sizeof l.name, "%s", name);
		for (unsigned i = 0; i < l.count; i++) {
			l.contacts[i] = (uint16_t)(1 + rnd(1024));
		}
		return codeplug_set_listen_list((uint16_t)(1 + rnd(76)), &l);
	}
	case 11: return codeplug_delete_listen_list((uint16_t)(1 + rnd(76)));
	case 12: return p25_sys_new((uint8_t)rnd(6), name);
	case 13: return rnd(2) ? p25_sys_rename((uint8_t)rnd(6), name) : p25_sys_hold((uint8_t)rnd(6), (uint8_t)rnd(20));
	case 14: return p25_sys_ctl_add((uint8_t)rnd(6), 150000000u + rnd(500) * 12500u);
	case 15: return rnd(2) ? p25_sys_ctl_del((uint8_t)rnd(6), (uint8_t)rnd(6)) : p25_sys_ctl_top((uint8_t)rnd(6), (uint8_t)rnd(6));
	case 16: case 17: return p25_sys_prio_set((uint8_t)rnd(6), (uint16_t)(1 + rnd(60)), (uint8_t)rnd(4));
	case 18: {
		channel_t c;
		uint16_t n = (uint16_t)(1 + rnd(40));
		if (!codeplug_channel(n, &c)) {
			return false;
		}
		c.kind = CODEPLUG_KIND_P25_TRUNK;
		c.system = (uint8_t)rnd(6);
		c.mode = RADIO_MODE_DMR;
		c.rx_only = true;
		codeplug_tag_t t = { .kind = c.kind, .system = c.system };
		for (unsigned i = 0; i < 20; i++) {
			v[i] = (uint8_t)rnd(256);
		}
		return codeplug_set_channel(n, &c) && codeplug_tag_write(n, c.name, &t, v, (uint16_t)rnd(20));
	}
	case 19: {
		uint16_t k = (uint16_t)(0x2100 + rnd(12)), n = (uint16_t)rnd(40);
		for (unsigned i = 0; i < n; i++) {
			v[i] = (uint8_t)rnd(256);
		}
		return rnd(3) == 0 ? codeplug_kv_remove(k) : codeplug_kv_set(k, v, (uint16_t)(n | (rnd(2) ? CODEPLUG_KV_HEAD : 0)));
	}
	case 20: {
		uint32_t x = rnd(1000), y = rnd(1000);
		codeplug_kv_op_t ops[4] = { { 0x2200, 4, &x }, { (uint16_t)(0x8012 + rnd(16)), 30, v }, { (uint16_t)(0x2200 + rnd(3)), CODEPLUG_KV_REMOVE, NULL },
					    { 0x2202, 2, &y } };
		memset(v, (int)rnd(256), 30);
		return codeplug_kv_write(ops, 4);
	}
	default:
		if (rnd(8) == 0) {
			return p25_sys_delete((uint8_t)rnd(6));
		}
		return rnd(2) ? codeplug_set_radio_name(name) : codeplug_set_boot_text(name, "x") && codeplug_set_dmr_id(1 + rnd(9999));
	}
}

#define STEPS	3000u
#define EACH	150u
static void test_same_edits(uint32_t first)
{
	static bool did[STEPS];
	static text_t was[STEPS / EACH];
	unsigned ok = 0;
	for (int store = 0; store < 2; store++) {
		sim_flash_create(FLASH, store ? &map_new : &map_old);
		CHECK(storage_init());
		empty_store();
		if (store) {
			CHECK(store_write());
		}
		codeplug_init();
		CHECK(cpstore_active() == (store == 1));
		// (the built-in channels become the stored codeplug at the first edit)
		seed = first;
		for (unsigned i = 0; i < STEPS && failures == 0; i++) {
			uint32_t at = seed;
			bool r = edit_one();
			if (store && r != did[i]) {
				printf("FAIL step %u (edit %u): old %d, new %d\n", i, (unsigned)(((at * 1103515245u + 12345u) >> 12) % 100000), did[i], r);
				failures++;
			}
			did[i] = r;
			ok += r;
			if (i % EACH == EACH - 1) {
				if (i % (4 * EACH) == EACH - 1) {
					codeplug_init();	// as after a restart
				}
				text_t t = dump();
				if (store) {
					char what[40];
					snprintf(what, sizeof what, "seed %u, step %u", (unsigned)first, i);
					same(what, &was[i / EACH], &t);
					free(t.s);
					free(was[i / EACH].s);
				} else {
					was[i / EACH] = t;
				}
			}
		}
		if (store) {
			store_sound();
			// Nothing of it went to the open-firmware codeplug
			bool blank = true;
			for (uint32_t i = 0; i < IMAGE; i++) {
				blank = blank && (sim_flash_data[i] == 0xFF || (i >= 0x11000 && i < 0x1B000));
			}
			CHECK(blank);
		}
		CHECK(sim_flash_violations() == 0);
		sim_flash_free();
	}
	CHECK(ok > STEPS);
}

// A batch cut after every number of steps is all there after the restart, or not at all
static void test_cuts(int which)
{
	static uint8_t start[FLASH];
	sim_flash_create(FLASH, &map_new);
	CHECK(storage_init());
	empty_store();
	CHECK(store_write());
	codeplug_init();
	// Entries of two systems in turn, so they are spread over two sectors
	for (uint8_t s = 0; s < 2; s++) {
		CHECK(p25_sys_new(s, s ? "Two" : "One"));
	}
	for (uint16_t i = 0; i < 100; i++) {
		CHECK(p25_sys_prio_set((uint8_t)(i & 1u), (uint16_t)(1 + i), 1));
	}
	uint8_t v[68] = { 1, 2, 0, 0 };
	for (uint16_t i = 0; i < 48; i++) {
		v[2] = (uint8_t)i;
		CHECK(codeplug_kv_set((uint16_t)(0x200 + 10 + i), v, 40));
	}
	CHECK(codeplug_kv_set(0x301, "secret", 6));
	memcpy(start, sim_flash_data, FLASH);
	text_t before = dump(), after = { 0 };
	unsigned done = 0, not = 0;
	uint32_t u = 0;
	for (uint32_t cut = 0; cut == 0 || cut <= u + 1; cut += cut < 700 || cut + 40 > u ? 1 : 113) {
		memcpy(sim_flash_data, start, FLASH);
		codeplug_init();
		uint32_t was = sim_flash_units();
		if (cut != 0) {
			sim_flash_cut_after(cut - 1);
		}
		bool r = which == 0 ? p25_sys_delete(1) : which == 1 ? p25_sys_prio_set(0, 500, 2) :
			 codeplug_kv_write((codeplug_kv_op_t[]){ { 0x23A, 40, v }, { 0x2200, 4, "abcd" }, { 0x100, CODEPLUG_KV_REMOVE, NULL } }, 3);
		sim_flash_cut_after(0);
		if (cut == 0) {
			CHECK(r);
			u = sim_flash_units() - was;
			after = dump();
			CHECK(after.n != before.n || memcmp(after.s, before.s, after.n) != 0);
			continue;
		}
		sim_flash_power_on();
		CHECK(storage_init());
		codeplug_init();
		text_t t = dump();
		if (t.n == before.n && memcmp(t.s, before.s, t.n) == 0) {
			not++;
		} else if (same("after a cut", &after, &t)) {
			done++;
		} else {
			printf("  edit %d cut at %u of %u\n", which, (unsigned)cut, (unsigned)u);
		}
		store_sound();
		free(t.s);
		if (failures > 5) {
			break;
		}
	}
	CHECK(done > 0 && not > 0);
	free(before.s);
	free(after.s);
	sim_flash_free();
}

static int check_files(const char *image, const char *store)
{
	text_t t[2];
	uint32_t reads[2];
	raw_policy = true;
	for (int k = 0; k < 2; k++) {
		sim_flash_create(FLASH, k ? &map_new : &map_old);
		FILE *f = fopen(k ? store : image, "rb");
		if (f == NULL) {
			printf("can't open %s\n", k ? store : image);
			return 1;
		}
		memset(img, 0xFF, sizeof(img));
		size_t n = fread(img, 1, k ? SIZE : IMAGE, f);
		fclose(f);
		if (k) {
			used = (uint16_t)(n / SEC);
			CHECK(storage_init() && store_write());
		} else {
			memset(&img[0x10000], 0xFF, 0x10000);	// (the radio's own settings aren't the codeplug's)
			memcpy(sim_flash_data, img, IMAGE);
			CHECK(storage_init());
		}
		codeplug_init();
		CHECK(cpstore_active() == (k == 1));
		reads[k] = sim_flash_reads();
		t[k] = dump();
		reads[k] = sim_flash_reads() - reads[k];
		if (k) {
			store_sound();
		}
		sim_flash_free();
	}
	bool ok = same(image, &t[0], &t[1]);
	printf("%s: %zu bytes of answers, %u reads in the old layout, %u in the store\n", ok && failures == 0 ? "ok" : "FAILED", t[0].n,
	       (unsigned)reads[0], (unsigned)reads[1]);
	return failures != 0;
}

int main(int argc, char **argv)
{
	if (argc == 3) {
		return check_files(argv[1], argv[2]);
	}
	for (uint32_t s = 1; s <= 4 && failures == 0; s++) {
		test_same_edits(s * 7919u);
	}
	for (int k = 0; k < 3 && failures == 0; k++) {
		test_cuts(k);
	}
	printf("cpstoreUseTest: %s\n", failures ? "FAILED" : "all passed");
	return failures != 0;
}
