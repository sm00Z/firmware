<!-- SPDX-License-Identifier: GPL-3.0-or-later -->
<!-- Copyright (c) 2026 The sm00Z Authors -->

# Spectrum

Tools > Spectrum (`CONFIG_SPECTRUM`, needs `CONFIG_MONITOR_SCAN`) draws the signals around a frequency. The idea and the
steps of 6.25 to 25 kHz are lyra XE1POC's (its RF waterfall); the sweep, the store and the screen are sm00Z's.

## 1. The sweep

The receiver hears one frequency at a time, so the picture is made of single measurements (`radio/spectrum.h`,
`spectrum_tick()` in `radio_sm.c`): tune, wait 25 ms for the level to be the new frequency's, read it, tune the next. A
frequency that gives no level within 100 ms has none in that sweep. 21 frequencies take less than a second, 61 two to three.
A call shorter than a sweep can fall between two measurements.

| Key | Width | Step | Frequencies |
|---|---|---|---|
| 1 | 125 kHz | 6.25 kHz | 21 |
| 2 | 250 kHz | 6.25 kHz | 41 |
| 3 | 375 kHz | 6.25 kHz | 61 |
| 4 | 750 kHz | 12.5 kHz | 61 |
| 5 | 1.5 MHz | 25 kHz | 61 |

A frequency outside what the board receives (`board_in_band`) and the broadcast band, which has a receiver of its own, are
left out.

The sweep runs in Monitor Scan's session (`mc_cfg.sweep`): receive only, every other request refused, the channel, its
settings and its trunking given back at the end. It may start where Monitor Scan may not: from a busy FM channel, the air
band and a trunked channel. While a digital call is received the page waits for its end. No calls are followed meanwhile.
Another width, or a frequency handed to Monitor Scan, takes the place of a running sweep without the channel coming back between.

## 2. The screen

`ui_spectrum.c`. Above, each level as it was last measured (-125 to -50 dBm); a white mark shows the frequency being
measured. Below, the last 32 whole sweeps, the newest on top, cold to hot; in the red theme and in night mode by brightness.
A line marks one frequency, named above with its level.

| Key | Does |
|---|---|
| Up, Down | moves the line; over the edge the picture goes on by half its width |
| 0 | the line back to the strongest signal, where it starts and stays until moved |
| 1-5 | the width, around the line |
| OK | listens to the line's frequency in Monitor Scan, which names the mode; Back returns to the picture |
| Long OK | the frequency in the VFO |

Outside the bands Monitor Scan covers, OK opens the VFO too.

## 3. Memory

About 1.2 KB of RAM: 32 sweeps of 61 levels, 4 bits each, and the two rows the radio task writes. The UI reads them without a
lock: single bytes, and a whole row only when the number of sweeps is the same before and after its copy.

## 4. Tests

`radioCoreTestMonitor` (`test_spectrum`: each level at its frequency, the band's edge, no transmission, the channel restored),
`radioCoreTestP25T` (from a trunked channel and back), `uiSignalToolsTest` (the keys and the hand-over).
