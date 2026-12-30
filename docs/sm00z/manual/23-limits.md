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
| Priorities and lockouts in a system | 256, of which 128 lockouts |
| Sites remembered | 255 |
| Patches followed at once | 4 |
| Fire tone departments | 255, and 32 for a channel |
| Sets of zones to scan | 8, of up to 32 zones |
| Presets of the FM radio | 20 |
| Your own pagers | 32 |
| Weather alert places | 10 |
| Your own 10-codes, response or location codes | 60, 25 |
| Boats | 24 |
| Call log | About 10,000 calls |
| Recordings | About 3½ hours of P25, or 5 hours of DMR |
| APRS stations | 12 |
| APRS map | 2 MB, up to 150 km around a point |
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
- A forgotten startup PIN can only be removed by restoring a full backup made before it was set.
- DMR roaming uses zones 1 to 80. A contact can name zones 1 to 255.
- The translations haven't been checked by native speakers. The manual, the guides, the license texts and the details of some errors are in English only.

## Not yet confirmed on a real radio

- P25 Phase 2, System Fusion, M17, D-STAR and Motorola Capacity Plus.
- Weather alerts, pagers, boats and aircraft.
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
| Call log | 280 years at 10,000 calls a day |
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
