// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The sm00Z Authors
// The names in a codeplug file the editor saved, looked up by the radio's own code:
//   ./iddbFileTest names.bin 9990001 [more IDs]     (sm00z/cps sm00z/qa/names.mjs makes such a file)
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "codeplug/codeplug.h"
#include "codeplug/dmr_iddb.h"
#include "board.h"

void storage_lock(void) {}
void storage_unlock(void) {}

#define SIZE	0x1000000u
static uint8_t *image;

static bool fake_init(void) { return true; }
static bool fake_read(uint32_t addr, void *buf, uint32_t len)
{
	if (addr > SIZE || len > SIZE - addr)
		return false;
	memcpy(buf, &image[addr], len);
	return true;
}
static bool fake_write(uint32_t addr, const void *buf, uint32_t len) { (void)addr; (void)buf; (void)len; return false; }
static bool fake_erase(uint32_t addr) { (void)addr; return false; }
static hal_flash_t flash = { .init = fake_init, .size = SIZE, .erase_size = 4096,
			     .read = fake_read, .write = fake_write, .erase = fake_erase };
static band_t bands[] = { { 136000000, 174000000, true }, { 400000000, 480000000, true } };
const board_t board = { .name = "test", .bands = bands, .band_count = 2, .power_count = 9, .flash = &flash };

int main(int argc, char **argv)
{
	FILE *f = argc > 2 ? fopen(argv[1], "rb") : NULL;
	if (f == NULL) {
		printf("usage: iddbFileTest <codeplug.bin> <DMR ID> ...\n");
		return 2;
	}
	image = malloc(SIZE);
	memset(image, 0xFF, SIZE);
	size_t n = fread(image, 1, SIZE, f);
	fclose(f);
	bool ok = dmr_iddb_init();
	printf("%zu bytes, database %s, format %c, %u entries\n", n, ok ? "found" : "missing", ok ? dmr_iddb_format() : '-',
		(unsigned)dmr_iddb_count());
	int fails = !ok;
	for (int i = 2; i < argc; i++) {
		char text[DMR_IDDB_TEXT_MAX + 1];
		if (dmr_iddb_lookup((uint32_t)strtoul(argv[i], NULL, 0), text, sizeof text)) {
			printf("ok   %s: %s\n", argv[i], text);
		} else {
			printf("FAIL %s: no name\n", argv[i]);
			fails++;
		}
	}
	return fails != 0;
}
