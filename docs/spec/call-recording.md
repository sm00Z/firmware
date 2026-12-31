<!-- SPDX-License-Identifier: GPL-3.0-or-later -->
<!-- Copyright (c) 2026 The sm00Z Authors -->
# Call recording

The coded voice of the calls heard is kept on the data flash as it came in, in a log that goes round its area. Build switch
`CONFIG_CALL_RECORD`.

| Code | Is |
|---|---|
| `core/storage/callrec.c` | the recordings' store |
| `core/storage/callhist.c` | the call log |
| `core/radio/radio_rec.c` | between the voice paths and the two |
| `core/ui/ui_calls.c` | the screens |
| `core/cps/cps_calls.c` | what a computer asks for |

## 1. Tasks

| Task | Does |
|---|---|
| The voice path's | puts frames in a RAM queue: no flash, no wait. Full: frames are dropped and the call is marked as having a gap |
| Housekeeping | writes the queue to the flash, keeps sectors erased for the next call |
| One other at a time | lists, reads, locks and deletes calls |

4 sectors are kept erased, so an erase falls between calls: 30 s of P25 or 45 s of half-rate voice. A longer call erases as
it goes, with the queue holding the voice meanwhile.

## 2. On the flash (little endian)

The area is up to two ranges of whole 4 KB sectors, 9 MB from the first to the last. A sector is 16 pages of 256 bytes:

| Offset | Size | Field |
|---|---|---|
| 0 | 1 | 0xC5; 0xC6 in the space of FM and AM calls (4) |
| 1 | 1 | 1 P25 full-rate frames, 2 half-rate frames, 3 the end of a call |
| 2 | 1 | frames in the page |
| 3 | 1 | check of the header's other 11 bytes |
| 4 | 4 | lap: the round of the area it was written in, from 1 |
| 8 | 4 | the call's number |
| 12 | 4 | CRC-32 of bytes 0-11 and 16-247 |
| 16 | 232 | 21 frames of 11 bytes, or 33 of 7 (49 bits). All 0xFF: a lost frame |
| 248 | 4 | end page: lock marks |
| 252 | 1 | end page: 0 when the call was deleted |

The end page holds, from offset 16: time (4, seconds since 1970 UTC, 0 unknown), called ID (4), caller (4), channel (2), frames
(2), codec, flags, priority, RFSS, site, system (1 each), then at 24 the first page's lap (4), sector (2) and page (1), at 32 the
number of voice pages (2), and at 38 the local time's offset from UTC in quarter hours (1, signed, -1 not known).

- A call without an end page is none: a power cut loses only the call it interrupts.
- (lap, address) is the order in time, whichever sectors were skipped.
- Locked: an odd number of zero bits in the lock marks. A call can be locked and unlocked 16 times. A deleted call can't be
  locked.

## 3. What is overwritten

Sectors are used in the order of their addresses, over and over, so they wear alike. Skipped:

| Sector with | Until |
|---|---|
| a locked call | it is unlocked. Locked calls take at most half the area |
| a Priority 1 call | one more round, while such sectors are at most a quarter of the area |
| a write or erase that failed | the next start, then it is tried again |

A sector is spared whole, so a neighbor of a locked call can stay longer too.

At the start the newest sector is found by one pass over the sectors; locked and priority calls are then looked for 64 sectors a
step. Nothing is erased before that is done.

## 4. The area

From the end of the ID database (never below its second area) to `record_end` of the flash map, without the map's place when it
holds one: two ranges then, before the map and after it. With `CONFIG_SSTV` it ends where the SSTV pictures begin, 1.3 MB earlier
([sstv.md](sstv.md) 4). It is worked out at the start and again when a computer has written the
flash. Nothing is recorded while a computer writes.

**FM and AM** (`CONFIG_FM_RECORD`) have a part of their own, the last sectors of the area, so neither kind makes room for the
other. Each part is a ring by itself: its own laps, erased sectors, locks and priority rounds. The calls' numbers go on through both, and
a list shows them in one order.

| Setting **Space for FM/AM** | The parts |
|---|---|
| 0 % (as it comes) | none: FM and AM aren't recorded |
| 5 to 95 % | that share of the sectors, never fewer than 16 for either |
| 100 % | all of it: P25 and DMR calls aren't recorded |

- A new share is used when the setting has rested for 3 s. The sectors that change sides lose what they held, locked calls too;
  the rest stays.
- Item 49 of key 0x8101 sets it from the editor.

## 5. What is recorded

| Setting **Record calls** | Recorded |
|---|---|
| All | every P25 and DMR call that is played |
| Priority only | P25 calls of a talk group with a priority |
| Manual | calls of the talk groups chosen, and emergency calls |
| Off | none. The call log goes on |

- Each transmission is one recording. One shorter than 15 frames (300 ms) isn't kept.
- A trunked channel's priority look pauses the recording. It goes on when the receiver is back on the same talk group within
  2 s, and the call is marked as having a gap.
- The queue holds 4,800 bytes, 8 s of P25. Voice that finds it full is counted as lost. What is heard never waits for it.
- Encrypted calls are neither recorded nor logged.

**FM and AM channels** (`CONFIG_FM_RECORD`, experimental). A channel is recorded when it is marked: bits 4-7 of byte 0x2C of its
record are 2 ([open-firmware-cps.md](open-firmware-cps.md)). All, Priority only and Manual are about talk groups: a marked channel is
recorded with each of them, and with Off not.

- A recording lasts while the squelch is open (with the channel's tone, when it has one). It goes on when the squelch opens again
  within 1 s, without the pause, and a new one begins after 5 minutes.
- The sound comes the way the tone decoders' does (`hal_afsk_t.rx_read`), and P25's open encoder (`core/mbe/imbe_enc.c`) makes full-rate
  frames of it in the memory P25's voice path has while P25 runs. Music and tones suffer; speech is understood.
- What is heard is recorded, a channel quiet until paged too. Signals passed by a moving scan and the VFO aren't.
- A recording has the flags 0x10 (FM or AM) and 0x20 (AM), called ID 0, and the frequency in Hz as the caller. It isn't in the
  call log.
- While a recording plays on an FM or AM channel, its memory is the player's. A call that comes in stops the playing and is
  recorded.

**Manual.** A talk group is chosen when a contact with its ID has bit 0 of byte 30 set (codeplug-store.md 4.4; settings key 0x8104
in the open-firmware layout). The contact counts when it is of the call's mode or of any mode, whatever trunked system it names.

- The housekeeping task looks the talk group up. The call is recorded meanwhile and dropped if it isn't chosen.
- A call of one radio to another is recorded only as an emergency.
- An emergency that shows only later in a call that was dropped is recorded from there on.
- The setting's values: 0 All, 1 Priority only, 2 Off, 3 Manual. Item 48 of key 0x8101 sets it from the editor.

## 6. Playing

Housekeeping reads 32 frames ahead, the radio task hands them to the voice path that decodes live calls. P25 plays with the
built-in decoder; DMR needs the voice codec.

- It starts only when the channel is quiet and nothing scans.
- Only a Priority 1 call stops it. Other calls are recorded unheard meanwhile.

## 7. The call log

A ring of 32-byte entries in the flash map's `history` area (`core/storage/evring.c`, shared with [alerts.md](alerts.md)). Entry number n, from 1, is always in slot (n - 1) of the ring.

| Offset | Size | Field |
|---|---|---|
| 0 | 4 | its number |
| 4 | 24 | the call, as in an end page from offset 16 with the offset from UTC in its byte 22 |
| 28 | 4 | CRC-32 of bytes 0-27 |

The next sector is erased when one is half full, so the oldest 128 go at a time. An entry that a power cut left half written is
skipped.

## 8. Screens

| Screen | Shows |
|---|---|
| Tools > Recordings | the newest first. **OK** plays and stops, **#** opens the recording |
| A recording | Play, Lock, Delete (asks once more), talk group, caller, time, length, site |
| Recent > Call log | the call log |
| Tools > Diagnostics | the storage: size, locked, worn out, lost, erases |

The key function **Replay call** plays the newest recording, and stops it.

## 9. From a computer

Requests of the fast codeplug protocol ([cps-fast.md](cps-fast.md)), little endian. Each answer starts with the status byte.
Reading them needs what reading the codeplug needs (the startup PIN), SET what writing it needs.

A call's 24 bytes are the end page's from offset 16: time (4), called ID (4), caller (4), channel (2), frames (2), codec, flags,
priority, RFSS, site, system, offset from UTC, 0 (1 each). Flags: 1 called ID is a unit's, 2 emergency, 4 has a gap, 8 locked, 16 FM or AM, 32 AM. A
reference is 20 bytes, given back as it came.

| Op | Request | Answer |
|---|---|---|
| 32 INFO | | version (1), flags (1: 1 ready, 2 the voice codec is there), sectors (2), locked (2), worn out (2), frames lost (4), round (4), log entries (4), newest entry (4), entries at most (4), the area: from, to, from, to (4 each) |
| 33 LIST | reference (all 0: the newest), count (1) | count, then a reference and a call each, back in time |
| 34 READ | reference, codec (1), first frame (2) | first frame (2), count (1), frames of 11 or 7 bytes. Count 0: the end, or overwritten |
| 35 LOG | entry (4, 0: the newest), count (1) | count, then the entry's number (4) and a call each, back in time |
| 36 PCM | 0, reference, call: start. 1: next. 2: stop | state (0 idle, 1 decoding, 2 done), why it stopped, blocks (1), blocks of 84 bytes |
| 37 SET | 0 unlock, 1 lock, 2 delete, then the reference. 3: clear the log. 4: clear the debugging log | |
| 38 TRACE | entry (4, 0: the newest), count (1) | count, then the entry's number (4) and its 24 bytes ([debug-log.md](debug-log.md)) each, back in time. Only with `TRACE_LOG` in the features |

PCM decodes a DMR call with the radio's codec, at the speed it was spoken and unheard on the speaker. A block is 160 samples at
8 kHz in IMA ADPCM: first value (2), index (1), 0, 80 bytes, low nibble first. A computer that is slow is waited for. Without a
request for 3 s it stops.

A radio with this lists `CALL_RECORD` in its features.

## 10. Tests

| Test | Covers |
|---|---|
| `callrecTest`, `callhistTest` | the two stores: power cuts, rounds, locks, worn sectors |
| `callrecTestFm` | both again with two parts: every share, a share that changes, power cuts, a full list's flash reads |
| `radioCoreTestP25Page` | FM and AM channels recorded and played (`test_fm_record`) |
| `radioCoreTestRec` | recording, playing and the computer's requests with the voice paths |
| `uiFlowTestScanner` | the screens |
| `cpsSimCalls`, `imbeDump` | the web editor's code against this: `tools/check_calls.mjs` in its repository |

The clock of the recordings (`radio_rec_time`) is set by the board's GPS: a fix's time counts from when that fix came, so the clock
goes on when the satellites are lost. A time more than 3 s off is taken when two fixes say so. 0 until the first fix.
