<!-- SPDX-License-Identifier: GPL-3.0-or-later -->
<!-- Copyright (c) 2026 The sm00Z Authors -->
# 10-codes

What the ten-codes heard on public safety channels mean (`CONFIG_TEN_CODES`, `core/ui/ui_tencodes.c`): **Tools > 10-codes**, and
in Find.

## 1. The common list

10-0 to 10-99, in words of our own, short enough for one row, in the radio's languages. No list is valid everywhere:

- The list here has the meanings of the expanded APCO list in current use. Older copies differ in 10-0, 10-1, 10-11, 10-19,
  10-48, 10-61, 10-70, 10-71, 10-87, 10-93 and 10-96.
- APCO's own card of 1974 is said to define only 10-1 to 10-34, some of them otherwise (10-10 "negative", 10-33 "help me
  quick"), and to leave 10-40 and up to each agency. The card itself wasn't seen, only a copy of its text.
- Agencies differ, so the owner's own list goes before it.

## 2. The owner's list

Codeplug key 0x8107, written by the CPS (Radio > Listening): up to 60 records of 32 bytes, a code of 10 bytes and its meaning
of 22, each 0 filled. Codes that aren't 10-0 to 10-99 ("Code 3", "Signal 100") come first, then those by number.

- An owner's "10-n" stands in the list instead of the common one, and what the common list has is told after it, over the list.
- The other codes stand before 10-0.
- Records in another order are all still listed, each with its own meaning; only the common one may then stay as well.

## 3. "Code 1, 2, 3"

A second list, in Tools right under the 10-codes. What such a code means depends on the place, so the CPS asks:

| First byte of key 0x8108 | The list |
|---|---|
| 0 (or no key) | **Response codes**: Code 1 to Code 7 with the meanings most United States agencies share (routine, urgent, lights and siren, no more help needed, stakeout, out investigating, meal break), the owner's before them. An owner's "Code 3" takes the common one's place, which is still told over the list. Code 8 and up differ from city to city: not listed |
| 1 | **Location codes**: the owner's places alone |
| 2 | No list, no row in Tools |

After the byte up to 25 records as in section 2. The radio keeps the byte until the codeplug changes: Tools asks on every draw.

## 4. Keys

| Key | Does |
|---|---|
| Digits | Go to a code: 5 to 10-5 or Code 5, then 0 to 10-50. A third digit starts again |

A row can be too narrow for its meaning: the one the cursor is on stands in full over the list.

## 5. Cost

The list reads the record once when it opens, a lookup for each of the owner's codes, and one for each of them on the screen
when it is drawn. 6 KB of flash with a second language, 100 bytes of RAM.
