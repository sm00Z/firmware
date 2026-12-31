<!-- SPDX-License-Identifier: GPL-3.0-or-later -->
<!-- Copyright (c) 2026 The sm00Z Authors -->
# SSTV pictures

`CONFIG_SSTV`: Tools > SSTV pictures listens for slow scan television on an FM frequency, shows a picture line by line as it comes in,
in its colors, and keeps the latest ten on the data flash. Receive only. The page says "experimental".

| File | What |
|---|---|
| `core/sstv/sstv_rx.c` | The receiver: 8 kHz sound in, pairs of rows out |
| `core/sstv/sstv_store.c` | The pictures on the data flash |
| `core/radio/radio_sstv.c` | Between the two: the receiver's memory, the queue to the housekeeping task |
| `core/radio/radio_sm.c` (`sstv_*`) | Where the radio listens, and the way back |
| `core/ui/ui_sstv.c`, `core/ui/gfx.c` (`gfx_picture`) | The screens, true color on a 16-color panel |
| `core/cps/cps_pics.c` | The pictures read by a computer |

It needs `CONFIG_MDC1200` and `CONFIG_APRS_RX` (the way to the receive audio) and `CONFIG_CPSTORE`, and a board whose
`hal_flash_map_t` has room (`sstv_addr`, `sstv_size`). A 16-color panel shows pictures if its `hal_display_t` has `flush_row`.

## 1. The formats

| Format | Code | Rows kept | Seconds |
|---|---|---|---|
| PD90 | 99 | 256 | 89 |
| PD120 | 95 | 248 | 126 |
| PD180 | 96 | 248 | 187 |
| Robot 36 | 8 | 240 | 36 |
| Robot 72 | 12 | 240 | 72 |
| Martin 1, Martin 2 | 44, 40 | 256 | 114, 58 |
| Scottie 1, 2, DX | 60, 56, 76 | 256 | 109, 71, 268 |

Every row has 320 points. PD120 and PD180 send 640 x 496; the two rows of a line are averaged into one, and so are neighboring points.
The code before a picture (1900 Hz, a break, 1900 Hz, then seven bits and a parity bit of 30 ms each at 1100 or 1300 Hz) says the
format. A code with a wrong parity, or of a format not in the table, starts nothing.

## 2. The receiver

- A steady level in the sound (the carrier beside the frequency) is taken away, sound louder than the tones is clipped while tones are
  most of it, and a filter leaves 950 to 2650 Hz. Frequency is the turn of that signal's angle from sample to sample.
- Each line's sync pulse (1200 Hz) is looked for where it is expected. Its place corrects the line and, over many lines, the sender's
  speed (1 % off is followed); its tone corrects a wrong pitch. A line whose pulse isn't heard is drawn where it belongs.
- A picture ends after its last line, or after 10 s more of unsure lines than of sure ones. One with fewer than half its pulses heard is
  dropped, and one whose first six lines have fewer than four.
- A PD picture is also found without its code, by its pulses. What is received is then the end of the picture (`SSTV_LATE`).

## 3. Memory

The receiver's 5.7 KB are the memory P25 runs in, or what the DMR vocoder lends; both are free on an FM channel. Whoever needs that
memory takes it at once (`radio_sstv_give`); the picture then ends there. The housekeeping task checks after each copy that the memory
was still the receiver's.

## 4. The pictures on the flash

`SSTV_AREA_BYTES` at the end of the recordings' room: 11 places of 31 sectors (124 KB), numbered from the area's end down. Ten
pictures are kept; the eleventh place is erased ahead, sector by sector, while nothing is received. When a picture is finished, the
oldest makes room.

A place's first sector holds the head (64 bytes, little endian): magic "SSTV", number, time (seconds since 1970 UTC, 0 unknown),
frequency, rows, format, flags, quality, quarter hours from UTC, 2 spare, the channel's or satellite's name (16), CRC-32 of all that, 16
bytes free, and a word that is written to 0 when the picture is deleted. It is written last, so after a power cut a picture is either whole or not
there. The rows follow in pairs of 960 bytes: 320 of Y, 320 of Y, 160 of Cb, 160 of Cr, studio range (Rec. 601).

A picture is kept if at least a quarter of it came. `SSTV_CUT` says that it ended early.

The map for APRS shares this end of the flash. A very big one takes places away: with the largest, 7 pictures are kept instead of 10
(`sstv_store_room`). The recordings end where the pictures begin (`sstv_store_low`), so recordings lose 1.3 MB. A factory reset erases
the pictures; a write of the codeplug doesn't.

## 5. The radio

`radio_req_sstv`: on an FM channel or the frequency of a satellite that is followed, the radio listens where it is; anywhere else it goes
to a frequency of the space station and comes back when the page is left. `RADIO_SSTV_NEXT` takes the next one: 437.550 MHz (where its pictures
are sent since 2026), 437.545 and 437.540 as a pass goes away, 145.800 (its frequency before), 437.560 and 437.555 as a pass comes. Within
the band the receiver only moves, so a picture goes on. The one chosen stays until the radio is switched off. Scanning stops for it. A request to change the channel, a call that is taken
and the other listening tools end it. While it listens, calls on FM channels aren't recorded.

## 6. The screens

| Screen | What | Keys |
|---|---|---|
| `sstv` | The frequency and how many are saved; the picture being received, its format and the time left | OK stops and starts, 1 the saved ones, # the next frequency when the radio left its channel |
| `sstv-list` | The saved ones, the newest first; a picture that isn't whole shows how much is there | OK opens, # twice deletes |
| `sstv-picture` | One of them, when, on what frequency, from where | Up / Down the next, # twice deletes |

The page of a satellite that is followed opens `sstv` with 1; the satellite is followed on.

A 16-color panel shows a picture in true color with `gfx_picture`: its place in the frame buffer is filled with one color of its own, and as
a row is sent, the picture's points take the place of that color. A box drawn over it covers it. A row is read from the flash each
time it is sent, so there is no copy of the picture in RAM, and only rows with news are sent again.

## 7. Read by a computer

Requests of the fast codeplug protocol ([cps-fast.md](cps-fast.md)), under its password rules: listing and reading need the right to read,
deleting the right to write. The features have `SSTV`.

| Request | Payload | Answer |
|---|---|---|
| 40 LIST | none | version (1), how many can be kept, count, then 48 bytes each, the newest first |
| 41 READ | number u32, row u16 (even) | 960 bytes: that pair of rows, as on the flash |
| 42 DELETE | number u32 | none |

A picture in the list: number u32, time u32, frequency u32, rows u16, the format's rows u16, format u8, flags u8 (1 its start is missing, 2
it ended early), quality u8, quarter hours from UTC s8, from (16), the format's name (12). A picture that is no longer there answers
"unavailable".

## 8. Tests

| Test | What |
|---|---|
| `sstvTest` | Every format from a test sender through a made-up radio path: noise, a wrong speed, a carrier beside the frequency, tones under it, gaps, cut and late pictures, wrong codes, two hours of speech, music, noise and tones without a false picture |
| `sstvStoreTest` | The pictures on the flash, with a power cut at every step |
| `radioCoreTestP25Page` | The radio behind it: in place, away and back, on a satellite, memory taken away, everything that ends it |
| `gfxPictureTest`, `st7789Test` | True color on the panel, compared point by point |
| `uiFlowTestStore`, `uiFlowTestMenus` | The screens |
| `cpsSimStore` with the editor's `tools/check_pics.mjs` | The requests of a computer |
