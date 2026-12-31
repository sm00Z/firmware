<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 The sm00Z Authors -->

# 23. Limits, and how long the memory lasts

## Limits

| What | Most |
|---|---|
| Channels | 4,000 |
| Zones, and channels in one | 500, 80 |
| Contacts | 10,000 |
| RX group lists | 250 records of 256 talk groups |
| Talk groups a trunked channel follows | 512 |
| Scan lists, and channels in one | 100, 80 |
| Trunked systems | 128 |
| Control channels in a system | 250 |
| System entries, all systems together | 4,000 |
| Priorities, and lockouts, in a system | 256, 128 |
| DMR trunked systems, channels of each, control channels of each | 8, 8, 4 |
| Sites remembered | 255 |
| Patches followed at once | 4 |
| Fire tone departments | 255, and 32 for a channel |
| Sets of zones to scan | 8, of up to 32 zones |
| Presets of the FM radio | 20 |
| Your own pagers | 32 |
| Weather alert places | 10 |
| Your own 10-codes, response or location codes | 60, 25 |
| Learned pager tones | 16 |
| Boats | 24 |
| Aircraft messages | 7 long ones to 40 short ones |
| Call log | About 10,000 calls |
| Recordings | About 3½ hours of P25, or 5 hours of DMR |
| APRS stations | 12 |
| APRS map | 2 MB, up to 150 km around a point |
| Satellites, and frequencies of one | 10, 4 (only in a firmware built with them) |
| SSTV pictures kept | 10, or 7 with the biggest APRS map (only in a firmware built with them) |
| Names | 16 characters. The radio's name 8 |

## Known limits

- The volume knob is wired to the amplifier. The firmware can't show the volume, and the knob can't wake the screen.
- Speaker EQ works on digital voice only.
- Weather alerts are heard only while the radio is on a weather channel, pagers only while their page is open.
- NXDN, M17, D-STAR and System Fusion calls aren't recorded.
- M17 voice sounds rougher than it could: a better decoder doesn't fit.
- A setting changed in the last 3 seconds before the battery is pulled out can be lost.
- Emergencies on P25 channels that aren't trunked, and on NXDN, raise no alert.
- Zone following follows coverage, not county lines.
- Morse is read from taps and from beeps sent as sound, but not while someone talks over the beeps.
- The startup PIN keeps people from using the radio casually. It doesn't protect against someone with a cable and a computer. To remove a forgotten one, restore a full backup made before it was set.
- DMR roaming uses zones 1 to 80. A contact can name zones 1 to 255.
- The translations haven't been checked by native speakers. The manual, the guides, the license texts and the details of some errors are in English only.

## Not yet confirmed on a real radio

- P25 Phase 2, System Fusion, M17, D-STAR, Motorola Capacity Plus and NXDN trunking.
- Weather alerts, pagers, boats and aircraft.
- Satellites and SSTV pictures: no real pass followed and no real picture received yet.
- Reception on 700 and 800 MHz, with **RX past bands** on.
- Pages in digital voice, and learned pager tones.
- Recording of FM and air band channels.
- Monitor Scan, Morse, names from the DMR ID database and for MDC units, received DMR text messages.
- The Weak UHF boost.
- Zone following while driving.
- Setting a priority from the call log.
- Recovery inside the Windows editor. The same page in sm00Z Rescue was used on a radio.

## How long the memory lasts

**Longer than the radio.** The data chip is rated for 100,000 erases of each block. Only writing wears it. Listening, reading and leaving the radio on don't. Recordings wear it most, and they go round the whole space, so every part wears alike.

| Talk recorded, every day of the year | Normal | With a full map | Map, and half the space locked |
|---|---|---|---|
| 24 hours without a pause | 40 years | 30 years | 15 years |
| 8 hours | 120 years | 90 years | 47 years |
| 2 hours | over 400 years | over 300 years | about 190 years |

These are calculated from the chip's rating and measured on a simulated chip. They count talk, not hours switched on.

| Also written | Lasts about |
|---|---|
| Call log | 260 years at 10,000 calls a day |
| Remembered sites | 120 years with 6 hours of new sites a day |
| Settings, last zone and channel | 70 years at 500 changes a day |
| Codeplug from the computer | 200,000 writes |
| Codeplug edited on the radio | 27 years at 10 edits of one item a day |
| Firmware | 100,000 installations |

**See it on your radio:** Diagnostics shows `erased 12x`, which means 12 of the 100,000. A block that wears out is skipped, and recording goes on with 4 KB less.

**To wear it less,** set Record calls to **Priority only**, **Manual** or **Off**, and unlock calls you no longer need.

The chip also promises to keep data for 20 years. The factory calibration is never written again, so keep a full backup on two drives.

## Newer DM-32UV radios (NRFB)

sm00Z has never been tested on radios that came with Baofeng's NRFB.01.050. They have a different receiver part. They may not receive, and the air band won't work. The flasher warns before it writes anything: [chapter 3](03-install.md#a-newer-radio-nrfb).
