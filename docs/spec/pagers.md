<!-- SPDX-License-Identifier: GPL-3.0-or-later -->
<!-- Copyright (c) 2026 The sm00Z Authors -->
# Pager messages (POCSAG)

`CONFIG_PAGERS`: Tools > Pagers shows the messages of a paging network on the FM channel in use. Receive only. Tested with
made-up signals, not yet with a real network's: the page says "experimental".

## 1. The signal

ITU-R M.584: two frequencies, a 1 below the carrier and a 0 above it (some networks the other way round), 512, 1200 or
2400 bit/s. At least 576 alternating bits, then batches: a sync word (0x7CD215D8) and 8 frames of two words.

| Word of 32 bits | Bit 31 | 30-13 | 12-11 | 10-1 | 0 |
|---|---|---|---|---|---|
| Address | 0 | the address's upper 18 bits; its lower 3 are the frame's number | function, A to D | BCH(31,21), generator 0x769 | even parity |
| Message | 1 | 20 bits of text (30-11) | | the same | the same |
| Idle | 0x7A89C197 | | | | |

Text is 7 bits a character or, for numbers, 4 (`0123456789*U -)(`), lowest bit first, over the words' ends.

## 2. The receiver (`core/pager/pocsag.c`)

| Part | How |
|---|---|
| Samples | 8 kHz, from `hal_afsk_t` with `rx_flat`: without de-emphasis and voice filters, off the speaker |
| Bit clock | One for each rate. The area half a bit before a change and half a bit after it cancel when it is right |
| The middle | The average until a sync word; then each bit's distance from what a bit makes, so the sag of a path that isn't DC coupled is followed |
| Sync | 1 wrong bit at most, either polarity; at its known place in a transmission 4 |
| Words | Two wrong bits repaired. A word past repair leaves `?` in the text; three in a row end the page |
| Noise | A page with more repairs than its words account for is dropped |
| Text or numbers | Function A numbers, else text; the other where this makes no sense and that does |
| The list | The latest pages in 1,848 bytes, 10 of the longest; 160 characters each. A copy of one in the list moves it to the front |

It reads a page with noise as strong as the signal at 512 bit/s, with noise half as strong at any rate, and 60 minutes of
noise give no page (`tests/host/pocsagTest.c`).

## 3. In the radio

It listens while the page is open (`RREQ_PAGERS`), on a 12.5 or 25 kHz FM channel with nothing else going on. The audio
and the memory are the APRS demodulator's, as for MDC-1200, two-tone pages and weather alerts, which wait meanwhile; any
request but a sound or the volume ends it. The pages are gone when it closes: none is written to the flash. Battery saving
and automatic power off wait.

## 4. The owner's pagers

Codeplug key 0x8109, written by the CPS (Radio > Listening): a byte, 1 when only theirs are listened for as the page opens,
then up to 32 records of 16 bytes: the pager's number, u32 little endian, and a name of 12, 0 filled.

- A page for one of them has its name before the text. The number alone counts, not the function letter.
- Key 1 changes between all pagers and theirs. Theirs alone: the others' pages in the list go, and none is kept from then
  on, so a busy network doesn't push theirs out.
- The radio reads the list when it begins to listen. Without one, key 1 does nothing and nothing about it is shown.
- With `CONFIG_ALERTS` a page for one of them sounds: Settings > Alerts > Pager sound ([alerts.md](alerts.md) 3), three beeps at
  first. A copy within a minute of the one before it, as networks send them, is silent. `PAGER_SOUND` tells the CPS.
- `PAGERS_OWN` in the build's features tells the CPS that the firmware has this.
