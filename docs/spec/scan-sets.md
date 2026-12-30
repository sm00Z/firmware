<!-- SPDX-License-Identifier: GPL-3.0-or-later -->
<!-- Copyright (c) 2026 The sm00Z Authors -->
# A scan of several zones

`CONFIG_SCAN_ZONES`: a zone scan covers the zones of a set instead of the zone in use. There are 8 sets, each with an
optional name and up to 32 zones. One of them is in use, or none: then a scan is of the zone, or of the channel's scan
list, as without the switch.

## 1. In the codeplug

| Key | Holds |
|---|---|
| 0x810A | The set in use, 1 to 8. Absent: none |
| 0x8110 + n | Set n + 1: a name of 12 bytes, 0 filled, then each zone's name hash (`radio_mdc_zone_hash`, u32 LE) |

A zone is found by its name, so the order of the zones doesn't matter. Zones of the same name go together. The radio's own
Rename keeps the zone in its sets (`scan_sets_renamed`), and the CPS writes the hashes from the names as they are. A set with
neither a name nor a zone has no key.

## 2. On the radio

Tools > Scan settings > Zones to Scan. The first row is what a scan covers: OK goes from this zone through the sets that have
a name or a zone, then to one empty set. The other rows are the zones, in or out of that set. A zone picked while no set is in
use goes in the first set, which is then in use. The names come from the CPS; a set without one is shown by its number.

The key function that chooses between the zone alone and its scan list chooses between the zone alone and the set.

## 3. The scan

- It starts at the channel in use when its zone is in the set, else at the set's first zone, and goes through the zones in the
  codeplug's order. The screen has the zone and channel of the stop.
- A zone without a stop leaves the scan until it is started again, the set changes or a channel is skipped. One zone at most
  is read in a poll of the radio task.
- **P25 trunked systems** (needs `CONFIG_SCAN_P25T`) take part whatever `P25 trunked in scan` is set to: the zone was picked.
  A system is one stop for the whole set. The radio stays on its control channel for the usual time and follows the talk
  groups of every channel of the system in the set, at most 128 for all systems. A call is named by its own channel. With
  one system alone the radio never leaves the control channel. From the ninth system on, each channel is a stop.
- **Skip for now** leaves out the channel of the talk group heard, else the stop; at most 32 of them.
- **Priority:** the priority channel of the zone the scan started in, or with none the channel it started on when the
  scan's priority is on, is looked at every 2 s from whichever zone the scan is in. Only the zone's own also during a call.
- A codeplug written meanwhile, by the radio's own editors too: the scan goes on with the set as it is now, and ends when
  the set has no zone left.
- It ends as any zone scan does: Stop stays on the stop, Cancel goes back to the zone and channel it started from.

The zones and the skipped channels are kept where a VFO scan keeps its skipped frequencies.
