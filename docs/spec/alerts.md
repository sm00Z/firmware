<!-- SPDX-License-Identifier: GPL-3.0-or-later -->
<!-- Copyright (c) 2026 The sm00Z Authors -->

# Alerts

Pages, emergencies and weather warnings the radio heard, kept in a list as the recordings are, and the sound each kind makes.
`CONFIG_ALERTS`; needs `CONFIG_CALL_RECORD` and `CONFIG_SIG_TONES`.

| File | What |
|---|---|
| `core/storage/evring.c` | a ring of fixed-size entries on the data flash, shared with the call log |
| `core/storage/alertlog.c` | the alerts |
| `core/radio/alert_sound.c` | the sounds |
| `core/ui/ui_calls.c` | the screens |
| `core/ui/ui_svc_emergency.c`, `core/ui/ui_app.c` | what is kept, and when |

## 1. What is kept

| Kind | When | Details |
|---|---|---|
| Page (1) | a department's two tones on a channel that listens for it ([paging.md](paging.md)) | its name; on P25 the talk group |
| Emergency (2) | a DMR emergency; a P25 trunked call with the emergency flag that the radio follows | talk group and caller. P25: once the caller is known, or 3 s later without one |
| Emergency, not heard | a P25 emergency the site announces on a talk group the radio doesn't follow, or that it can't decode. Only with **List all emergencies** on (default off); without a sound or a screen of its own | talk group and caller. The same talk group again within 2 minutes is the same one |
| Weather (3) | a warning on a weather channel | its name, place and length |

A kind this firmware doesn't know (written by a newer one) shows as "Alert".

## 2. On the flash

The flash map's `alerts_addr` and `alerts_size`; no area, no alerts kept. Entries of 64 bytes, 64 to a sector. Entry number n,
from 1, is always in slot (n - 1) of the ring. The next sector is erased when one is half full, but not
while a call plays: the entry is written, the erasing waits for the end of the call. An entry a power cut left half
written is skipped.

| Offset | Size | Field |
|---|---|---|
| 0 | 4 | its number |
| 4 | 56 | the alert (`alert_t`): time, talk group, caller, place, channel, minutes, kind, flags, offset from UTC, text |
| 60 | 4 | CRC-32 of bytes 0-59, with a seed of its own: an old call log entry in the area is never taken for an alert |

The flag bits: 1 not heard, 2 the destination is a talk group, 4 P25.

One alert waits in RAM for the housekeeping task to write it; a second at the same moment is offered again by its source.

## 3. Sounds

A choice for each kind, in the settings store (`alert[2]`, 4 bits a kind; `pager_sound`, a page for one of the owner's pagers
([pagers.md](pagers.md) 4), which has no entry in the list):

| Number | Sound |
|---|---|
| 0 | Standard: a page the chime, an emergency the warble, a weather warning the long tone, the owner's pagers three beeps |
| 1 | Off |
| 2-7 | Chime, Warble, Double ring, Three beeps, Long tone, Urgent |
| 8-10 | the owner's own 1 to 3 |

The owner's own are in the codeplug's settings area, key 0x8105: three records of 31 bytes, each a count of steps (0: not made)
and 10 steps of a frequency (u16 little endian, 200 to 3400 Hz, 0 a pause) and a length (u8, units of 10 ms). One not made, or
with no tone in it, sounds as Standard: an alert is silent only when Off is chosen.

An emergency sounds only with **Emergency tone** on, a P25 one too. A change in the menu plays the sound.

## 4. Screens

| Screen | Shows |
|---|---|
| Tools > Alerts | the newest first. **OK** opens one, **#** twice clears them all |
| An alert | Play, what, from, channel, when |

**Play** is there when the call the alert came with was recorded: a recording of the same channel, and the same talk group when
the alert has one, that was on the air then. The search reads a few recordings a draw, up to 400 or 15 minutes back.
FM is not recorded, so a page on FM has none.

## 5. The screen when one comes in

`core/ui/ui_alerted.c`, in any build with fire tones, emergencies, weather alerts or pagers (`UI_ALERT_SCREENS`; `ALERT_SCREENS` in
VERSION). Each kind has a screen of its own over whatever is open, the newest on top; the ones under it come up as it closes.
OK or Back closes it, # opens Tools > Alerts (an emergency: OK acknowledges, # the caller's actions). With the keys locked nothing
closes it until they are unlocked. The backlight comes on for each alert.

| Kind | Large | Under it | Default color |
|---|---|---|---|
| Page | the department | the channel, how long ago, others not dismissed yet | red |
| Emergency | EMERGENCY | the caller | the display style's own |
| Weather | the event | the place, how long ago, others | orange |
| A pager of the owner's | its name | its newest message, how long ago, others | blue |

| Settings > Alerts | Codes | |
|---|---|---|
| Show pages, Show emergencies, Show weather, Show my pagers | 39, 63, 65, 67 | `UI_SHOW_*`: 0 until closed (at first), 1 off, 2 to 7 closed after 15 s, 30 s, 1, 2, 5 or 10 min, counted from the kind's newest. Off: the sound, the list and the vibration are as always |
| their colors | 59, 64, 66, 68 | 0 the default above, else `UI_ALERT_*` + 1, in every display style. The text is white or black, whichever reads |
| Repeat sound | 69 | `UI_REMIND_*`: off (at first), 30 s, 1 min, 5 min. The newest alert's sound again while one is on the screen (without `CONFIG_ALERTS`: the emergency's own for an emergency, the message tone for the rest). It waits for a call that is heard, a minute at most; a weather alert's doesn't wait, as its channel never stops |

The same menu holds everything else about alerts, each kind's rows together: the sounds of chapter 3 (codes 12, 13, 14, 37), Emergency
tone (4), List all emergencies (15), Weather alerts (16) and Quiet weather channel (17). It is there with `UI_ALERT_SCREENS` or
`CONFIG_ALERTS`, each row under its own switch. Without `CONFIG_ALERTS` Emergency tone is on Settings > Sound. Long names and values
have a shorter form for narrow rows (`TEXT_ALT_*`). The CPS has the same rows, in the same order, on Radio > Alerts.

They are in the settings store: `alert_screen[4]`, a byte a kind (time in bits 0-3, color in 4-7), and `pager_sound` bits 4-5.

A fifth kind is the reminder of a satellite's pass, with `CONFIG_SATELLITES`: its settings are on a page of their own
([satellites.md](satellites.md) 5).

## 6. Tests

`alertlogTest`, `alertSoundTest`, `callhistTest`; `p25TrunkTest` (emergencies not followed); `radioCoreTestP25Page` (the sounds
through the radio code); `uiFlowTestStore` (the screens, their times and the reminder).
