<!-- SPDX-License-Identifier: GPL-3.0-or-later -->
<!-- Copyright (c) 2026 The sm00Z Authors -->
# P25 site memory

The radio remembers the control channels of the P25 sites it has heard, and of the neighbors those sites name, across a
power-off. A trunked channel then starts with the site heard last. Build switch `CONFIG_P25_SITES`; code
`core/p25/p25_sites.c`. A board gives the area as `sites_addr` and `sites_size` in its `hal_flash_map_t` (2 erase units
or more; none: nothing is stored).

## 1. What is kept

A record is 16 bytes: the network (WACN and system ID), the control channel's frequency, RFSS, site, the level it was
last received at, and whether it was only named as a neighbor. At most 255 records; the oldest go first.

In RAM are the 32 newest. Their order is the order of use: the site held, its neighbors, the others heard before; then
the stored list. A site or a frequency the radio's bands don't have is not kept.

## 2. The area

A save writes the whole list into the next erase unit of the area, so every unit wears alike. The header (magic, a
sequence number, the count, a checksum) is written last: a power cut leaves the list before it. The newest valid list
is used at start-up. A unit that fails is passed over.

| When | |
|---|---|
| First save | 60 s after the first new site since power-on |
| Later | when something is new, at most every 10 minutes |
| Power-off | when something is new |
| Never | during a call, or when nothing is new |

## 3. Hunt order

When a trunked channel starts, its own control channels that were heard before go first, the most recent first; the
remembered ones of its network that the codeplug doesn't list are tried after the programmed ones. The rest of the hunt
is in [p25-trunking.md](p25-trunking.md) 4.

A zone selected by hand is kept to its system's own sites: nothing remembered or learned off air is tried
([p25-zone-follow.md](p25-zone-follow.md) 4). What is heard is noted all the same.

## 4. Setting and forgetting

Byte 0 of codeplug setting 0x8103 ([codeplug-settings.md](codeplug-settings.md)): 0 off, 1 on (absent: on). Off: nothing
is noted, stored or used; what is stored stays. On the radio: Systems, **Remember sites**. **Forget** (hold OK) erases
every stored list, the oldest first.

Tests: `p25SitesTest` (power cut at every step, a year of driving, a worn unit), `p25TrunkTest`.
