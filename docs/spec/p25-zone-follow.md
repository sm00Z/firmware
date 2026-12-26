<!-- SPDX-License-Identifier: GPL-3.0-or-later -->
<!-- Copyright (c) 2026 The sm00Z Authors -->
# Zone following

The radio selects the zone of the area it is in, known by the P25 site it receives. Build switch
`CONFIG_P25_ZONE_FOLLOW` (needs `CONFIG_P25_TRUNK`).

It follows radio coverage, not borders: near one, the neighbor's site may be the stronger.

## 1. What it needs from the codeplug

Site entries (RFSS and site, [p25-codeplug.md](p25-codeplug.md) 3.1) in each area's trunked system, and a zone with a
channel of that system. Nothing else is stored: which zone belongs to a site is looked up. A codeplug without site
entries is never changed by it.

## 2. Which zone (`core/p25/p25_zones.c`)

1. Of the systems of the same network (WACN and system ID; "any" matches) that have the site, the one with the fewest
   sites is the area's own. A statewide system has them all, so it comes last.
2. The channel stays when its own system has the site too and has at most 4 times as many sites as that one. Two
   areas that share a border site don't take turns.
3. Among that system's channels, those of the same kind as the present one (every talk group, or the chosen ones);
   without any, those of the other kind.
4. The first zone with one of them, and that channel.

The lookup runs in steps of 2 systems, 48 channels or 16 zones, one a pass, so nothing waits for it.

## 3. When (`core/p25/p25_zfollow.c`)

| Mode | |
|---|---|
| 0 Off | never |
| 1 Power-on (default) | once: after 5 s on the first site since power-on |
| 2 Driving | the same, then whenever another site was held for 30 s, at most once a minute |

It happens only on Home, on a zone's trunked channel. Not during a call, a scan, in the VFO or hotspot mode, or on any
other kind of channel.

A zone selected by hand pauses it until the power goes off, the mode is changed, or it is resumed: **Resume following**,
the first row of Zones while it is paused, or a key with the function **Resume zone follow** (26, `KEYFN_ZONE_FOLLOW`). A
zone whose number moved because one before it was added or deleted is not a change by hand.

## 4. A zone selected by hand: its own sites only

While following is paused by a zone selected by hand, or the mode is Off, a trunked channel uses only the sites its
system lists (its site entries, up to 32). Following again (resumed, or after the power was off), any site is used.

| | Own sites only | Any site |
|---|---|---|
| Control channels tried | the programmed ones | also the remembered ones and those learned off air |
| One is held | when its RFSS status names a listed RFSS and site: sites reuse frequencies | on the system's identity |
| It names a site not listed | left, the next is tried | held |
| None received after a pass | Home: "No (zone) site here"; the hunt goes on | Home: "Finding system" |

A system that lists no sites, or more than 32 (one that covers many areas), isn't limited. The change applies at once: a
channel on another area's site, or in a call there, leaves it; one on a listed site stays.

The UI decides (`p25_zf_own`), the radio task is told (`radio_p25_own_sites`), the follower does it
(`P25_FOLLOW_OWN_SITES`, `p25_follow_own_changed`).

## 5. Setting

Byte 1 of codeplug setting 0x8103 ([codeplug-settings.md](codeplug-settings.md)). On the radio: Systems, **Zone follow**.

Tests: `p25TrunkTest` and `radioCoreTestP25T` (own sites only), `p25ZoneFollowTest` (when), `p25ZonesTest` (which, and the flash reads of a step), `uiFlowTestStore` (screens).
