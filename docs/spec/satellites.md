<!-- SPDX-License-Identifier: GPL-3.0-or-later -->
<!-- Copyright (c) 2026 The sm00Z Authors -->
# Satellites

`CONFIG_SATELLITES`: Tools > Satellites lists the passes of up to 10 satellites over the radio's place in the next 24 hours, tunes
a satellite's frequency for the time it is up, with the shift its speed gives, and can remind of a pass. Receive only. The page
says "experimental".

| File | What |
|---|---|
| `core/satellite/orbit.c` | Where a satellite is at a time, and how it looks from a place. RadioFoundry's calculation, the elements as numbers |
| `core/satellite/pass.c` | A satellite's next pass; the shifted frequency |
| `core/satellite/satellites.c` | The codeplug's satellites, all their passes, the one that is looked at |
| `core/ui/ui_satellites.c` | The screens, the reminder |
| `core/radio/radio_sm.c` (`sat_*`) | Receiving a satellite's frequency and coming back |

## 1. The satellites in the codeplug

Key 0x810C of the settings area ([codeplug-settings.md](codeplug-settings.md)), up to 10 records of 72 bytes, little endian. A CPS
writes them, the orbit data included; the radio only reads them.

| Offset | Size | Field |
|---|---|---|
| 0 | 12 | name, 0 filled |
| 12 | 4 x 4 | frequencies in Hz, 0 none and none after it |
| 28 | 4 | what each is for: 0 voice, 1 pictures, 2 data |
| 32 | 4 | catalog number |
| 36 | 4 | epoch, seconds since 1970 UTC |
| 40 | 4 x 4 | inclination, right ascension of the ascending node, argument of perigee, mean anomaly: millionths of a degree |
| 56 | 4 | eccentricity, 1e-7 |
| 60 | 4 | revolutions a day, 1e-8 |
| 64 | 4 | half their change a day, signed, 1e-8 |
| 68 | 2 | epoch, the part of a second, 1/65536 |
| 70 | 2 | 0 |

Key 0x810D is the radio's: the catalog numbers (u32 each) of those whose passes are not told. A CPS keeps it.

## 2. Accuracy

The calculation is Kepler's orbit with the slow turning the flattened Earth gives it, not SGP4. `satelliteTest` compares it with
SGP4's answers over made-up orbits and places, with data up to 8 days old: a rise or set at most 12 s off, the height 0.8 degrees, the
frequency 160 Hz at 437 MHz. Data from 14 days on is said to be old; past 30 days it isn't used.

## 3. The passes

Worked out in the UI task, the lowest, 10 positions a tick (`satellites_poll`), and only while a page shows them or a reminder
waits. The first list takes some seconds; after that the end of the 24 hours moves on every 30 minutes. Everything is worked out
anew when the records change (a checksum, so other codeplug changes don't matter), when the radio has moved more than 0.2
degrees, or when its clock was set back by more than 10 minutes. At most 48 passes are kept.

Place and time come from the GPS; a fixed position (Settings > Location) serves as the place. After the fix is lost the time goes
on from the last one. A time that differs from the clock's counts when two fixes in a row say so.

## 4. Following

`radio_req_satellite(hz)` receives FM on the frequency `satellites_hz()` gives, and moves with it. 0 ends it.

- The receiver is moved when it is 400 Hz or more off, with `hal_radio_t.rx_move` where a board has it (the audio goes on), else by
  tuning.
- The radio's own channel, or VFO, comes back exactly. Any other channel, zone, mode or tool the user picks ends it too, as do power
  off and a loaded codeplug. Volume, squelch and Monitor leave it alone.
- While a satellite is followed the battery saver is off. A recording of FM is one recording, with the nominal frequency.
- Followed before the rise: the channel stays until the satellite is up. When it has set, the radio goes back by itself.

## 5. The reminder

Off at first. It works while the radio is on, on any screen, as an alert ([alerts.md](alerts.md)) of a kind of its own: a screen,
a color, a sound, repeats. It never changes the channel. Its sound waits for a call to end, a minute at most. A pass is told once.

| Setting | Code in 0x8101 | Values |
|---|---|---|
| Reminder | 100 | 0 off, 1 on |
| Before the pass | 101 | 1 to 60 minutes, 5 at first |
| Passes above | 102 | 0 to 90 degrees, 20 at first; lower passes are gray in the list |
| Show passes | 103 | `UI_SHOW_*` |
| Pass color | 104 | `UI_ALERT_*` + 1, 0 blue |
| Pass sound | 105 | `ALERT_SND_*`, Standard is the double ring |

They are in the settings store as `sat[4]` ([settings-store.md](settings-store.md) 3).

## 6. Tests

`satelliteTest` (orbits, passes, the list), `radioCoreTestP25Page` (following, the settings), `uiFlowTestStore` (the screens, the
reminder), `alertSoundTest`.
