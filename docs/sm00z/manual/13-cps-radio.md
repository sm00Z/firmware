<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 The sm00Z Authors -->

# 13. The radio's settings in the editor

The pages under **Radio** hold the radio's own settings, so you can set up a radio, or several alike, from the computer.

## Radio's own, or a value

Each setting starts as **Radio's own** or **Not set**.

| In the editor | When you write |
|---|---|
| Radio's own, or Not set | The radio keeps what is set on it |
| A value | The radio takes it once. You can still change it on the radio. It stays changed until you write a different value |

**Display style** and the **buttons** are kept in the codeplug itself, and the radio writes its own changes into it. Read the radio before you write, and they stay.

## Sound

![Sound](img/cps-sound.webp)

Key tones with their sound, pitch and volume, Tone volume, Scan stop tone, Message / alert tones, Digital RX level, Call end tone, Battery tone, Quiet until paged, Learn pager tones and **Speaker EQ**. Speaker EQ changes digital voice only. **Clear voice** or **Bright** helps in a noisy truck. **Warm** or **Bass boost** is easier on the ears in a quiet room.

## Display

![Display](img/cps-display.webp)

Everything of the radio's Display menu, and these, which exist only here:

| Setting | What it does |
|---|---|
| Home screen | **Standard**, or **Simple mode**: the zone and the channel large, and who is talking |
| Talkgroup display | In simple mode: number, name or both |
| Night mode, Night mode brightness | Red or green, and how bright. Picking a color puts Night mode on SK2's hold if that is free |
| Mode | **Bright mode** or **Dark mode**. If set, it decides over **Theme** |
| Home extras | More lines in the Modern and Tactical styles |

## Alerts

![Alerts](img/cps-alerts.webp)

The same rows as **Settings > Alerts** on the radio ([chapter 8](08-recordings.md#alerts)), and three things that exist only here:

| Part | What it does |
|---|---|
| Your own sounds | Up to three, each of up to 10 tones and pauses, with a preview. Choose them above as **My sound 1** to **3** |
| Weather alert places | Up to 10 counties or states. None chosen: every alert of the station counts |
| Your pagers | Up to 32 numbers with a name, one per line, such as `1234567 = Station 4` |

## Buttons & keys

![Buttons and keys](img/cps-keys.webp)

A press and a hold for SK1, SK2, P1 and P2, from the list in [chapter 5](05-keys-home.md#give-the-keys-other-jobs). Also Long press time, Key repeat, Up/Down on Home and Auto key lock.

## Listening

![Listening](img/cps-listening.webp)

| Setting | What it does |
|---|---|
| Zone following | [Chapter 7](07-trunking.md#zone-following) |
| Remember P25 sites | Keeps the sites while the radio is off |
| VFO auto-detect at power up | The VFO starts by finding the mode of what it hears |
| Receive sensitivity | Medium, Low and Local each need a stronger signal, so far and noisy stations stay quiet |
| Default squelch, VFO step, FM broadcast step, Dual watch delay | As on the radio |
| Monitor by default | Digital channels play every talk group, code and NAC they hear |
| Record calls | [Chapter 8](08-recordings.md#what-is-recorded) |
| Wait for reply | [Chapter 7](07-trunking.md#priorities) |
| Weak UHF boost | As on the radio |
| Show talker alias | Names sent with DMR calls |
| Receive past the band table | Frequencies outside the radio's bands. How well it hears there isn't rated |
| APRS region, and a frequency of your own | The frequency APRS is heard on. 0 uses the region's |
| Mute APRS sound | The speaker stays silent there |
| Your own radio codes | [10-codes](06-menus.md#10-codes) of your area, one per line, or from a spreadsheet. **Code 1, 2, 3** can be response codes, places, or off |
| Codeplug password | Explains it. You set it on the radio |
| DMR roaming | How it looks for sites. Beacon times must match the repeaters |

## Scanning

| Setting | What it does |
|---|---|
| Scan display | Home stays on the first channel, or shows each one |
| Empty-channel dwell | Time on a quiet channel, 25 to 500 ms |
| Resume after call | The wait after a call, 0 to 10 s |
| VFO scan from, to | The limits of a VFO scan. 0 is the whole band |
| P25 trunked in scan, Frequency scan, Monitor finds DMR sys | [Chapter 9](09-scan-vfo.md#scan-settings) |
| Zones to scan | 8 sets of up to 32 zones, with names ([chapter 9](09-scan-vfo.md#several-zones-in-one-scan)) |

## Power

Battery saver, Auto power off and Low battery warning, as on the radio.

## Location & clock

![Location and clock](img/cps-location.webp)

**Clock time zone**: automatic from the GPS position with daylight saving time, or a fixed offset. This is only here. Also GPS, Position source, Fixed latitude and longitude (north and east are positive, so longitudes in the Americas are negative) and Position format.

## Start screen & name

The radio's name (8 characters), two start-up lines, a start-up picture in four shades (PNG, JPEG or WebP) and which start screen to show. The preview shows the result.

## Only on the radio

The volume, which the firmware can't read or set, and **Freq trim**, which belongs to one radio.
