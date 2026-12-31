<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 The sm00Z Authors -->

# 11. Every setting on the radio

**OK**, **7** opens Settings. A change works and is saved at once. Where a name is too long for the screen, the radio shows a shorter one, such as **Low battery** for Low battery warning. Nearly all of these can be set in the CPS too ([chapter 13](13-cps-radio.md)).

## 1 Sound

| Row | Choices | Default | What it does |
|---|---|---|---|
| Key tones | On, Off | On | A sound for each key |
| Key sound | Click, Soft beep, Beep | Soft beep | What a key sounds like |
| Key pitch | Low, Medium, High | Medium | How high it is |
| Key volume | 0 to 10 | 5 | How loud keys are, apart from the other tones |
| Keys in calls | On, Off | On | Off: keys are silent while you hear a call or a recording |
| Tone volume | 0 to 10 | 5 | How loud beeps are |
| Call end tone | On, Off | On | Beeps when a DMR call ends |
| Battery tone | On, Off | On | Beeps when the battery is low |
| Scan stop tone | On, Off | Off | Beeps when a scan stops on a signal |
| Message / alert tones | On, Off | On | A chime for a text message or a call alert |
| Digital RX level | 0, +6, +12, -6, -12, -18 dB, Auto up, Auto level | 0 dB | How loud digital voice is beside FM. **Auto up** raises quiet talkers, **Auto level** also lowers loud ones |

![Sound](img/radio-set-sound.webp)
![Display](img/radio-set-display.webp)
![Listening](img/radio-set-listen.webp)
![Keys](img/radio-set-keys.webp)
![Advanced](img/radio-set-advanced.webp)

## 2 Display

| Row | Choices | Default | What it does |
|---|---|---|---|
| Brightness | 10 to 100% | 100% | The screen's light |
| Backlight Dim/Off | 5 s/20 s to 2 min/8 min, dim only, Never | 30 s/2 min | When it dims, and when it goes off |
| Theme | Dark, Light, High contrast, Red on black | Dark | Colors. Red on black keeps your eyes used to the dark |
| Highlight color | Default or 7 colors | Default | The selected row |
| Filled status bar | On, Off | On | Fills the top line (Standard) |
| Large text | On, Off | Off | A Home with only the essentials, large (Standard) |
| Hint row | On, Off | On | The bottom line with key hints |
| Talkgroup name first | On, Off | Off | The name before the number |
| Status LEDs | Default, Scan amber, Off | Default | The light on top |
| Zone name on Home | On, Off | On | Shows the zone (Standard) |
| Home text color | Default or 7 colors | Default | Text on Home |
| Hide second watch pane | On, Off | Off | Dual watch shows only the selected side |
| Scan channel number | On, Off | On | Channel numbers while scanning |
| Units | Metric, Imperial | Metric | Kilometers and meters, or miles and feet |
| Display style | Standard, Tactical, Modern, WaveX | Standard | The look |
| Language | English, Español | English | The radio's language |

## 3 Listening

| Row | Choices | Default | What it does |
|---|---|---|---|
| Reply window | 0 to 30 s | 10 s | After a DMR call on a talk group other than the channel's own, the radio stays with that group this long. Dual watch and DMR roaming wait meanwhile |
| Default squelch | 0 to 9 | 5 | FM squelch for channels without their own |
| VFO step | Auto, 2.5 to 100 kHz | Auto | The step in the VFO |
| FM broadcast step | 200, 100 kHz | 200 kHz | The step between 88 and 108 MHz |
| Monitor by default | On, Off | Off | Digital monitor is on each time you choose a digital channel. Not in the VFO or during a scan |
| Show talker alias | On, Off | On | Names sent with DMR calls |
| Dual watch delay | 0.5 to 5 s | 1 s | How long dual watch waits for an answer |
| Record calls | All, Priority only, Manual, Off | All | [Chapter 8](08-recordings.md#what-is-recorded) |
| Space for FM/AM | 0 to 100% | 0% | [Chapter 8](08-recordings.md#fm-and-air-band-recordings). A new share erases recordings |
| Wait for reply | Off, 1 s, 2.5 s | Off | How long the radio stays on a trunked call's frequency after it ([chapter 7](07-trunking.md#priorities)) |

## 4 Location

| Row | Choices | Default | What it does |
|---|---|---|---|
| GPS | On, Off | On | Off also stops the clock from being set |
| Position format | Degrees, Deg min sec, Grid, UTM, MGRS | Degrees | How a position is written |
| Position source | Auto, GPS, Computer, Fixed | Auto | Where your position comes from |
| Fixed position | Latitude, longitude | Not set | A position you type |

## 5 Power saving

| Row | Choices | Default | What it does |
|---|---|---|---|
| Battery saver | On, Off | Off | On a quiet FM channel the receiver sleeps between short looks |
| Auto power off | Off, 30 min, 1 h, 2 h | Off | Switches off after no key press, call or scan for this long, with a warning one minute before. Broadcast FM and the listening tools keep it on |
| Low battery warning | 5 to 30% | 15% | When the first warning comes. After that one at each step lower: 25, 15, 10 and 5% |

After an automatic power off the radio is quiet and dark. Turn the knob off too: only that saves the battery fully.

## 6 Keys

| Row | Choices | Default | What it does |
|---|---|---|---|
| Long press time | 400 to 1200 ms | 600 ms | How long a hold is |
| Key repeat | 60 to 300 ms | 120 ms | How fast a held arrow repeats |
| Up/Down on Home | Channel, Zone, Pick talk group | Channel | What the arrows change |
| SK1, SK2, P1, P2 and their holds | See [chapter 5](05-keys-home.md#give-the-keys-other-jobs) | Default (P1 and P2 show **Prev zone** and **Next zone**) | What each key does |

## 7 Key lock

| Row | Choices | Default | What it does |
|---|---|---|---|
| Auto lock | Off, 30 s, 1 min, 5 min | Off | Locks the keys after no use |

## 8 My radio

**DMR ID, name, splash** opens a page with DMR ID, Radio name (8 characters), Boot 1 and Boot 2 (the two start-up lines) and Preview splash. **About** shows the version. With a DMR ID set, DMR calls to that number count as calls to you.

### A PIN for the radio

![My radio](img/radio-set-radio.webp)

All of these are off until you set them.

| Row | What it does |
|---|---|
| Set startup PIN | Four digits, typed twice. From then on the radio asks for them each time it is turned on, and plays nothing until they are right |
| Remove startup PIN | Needs the PIN |
| Codeplug password | Six digits a computer needs to read the codeplug, to write it, or both, below |
| Programming lock | With a startup PIN set: reading and writing over the cable needs **Unlock programming** on the radio first. While it is on, unlock before you use the editor or the flasher's Update |

After three wrong tries the radio waits 20 seconds.

> **Forgotten the startup PIN?** There is no master code, and the editor can't reach a radio that waits for its PIN. Only [Recovery](20-recovery.md#restore) works then, with a full backup made **before** the PIN was set: it puts the radio back to that day, without the PIN. So make a full backup first, and write the PIN down.

The PIN keeps people from using the radio casually. It doesn't protect against someone with a cable and a computer, and it doesn't encrypt anything.

### The codeplug password

**Codeplug password** asks for six digits, twice, and for what they protect: reading, writing or both. The CPS then asks for them once, and again after a minute without use. After three wrong tries the radio waits 20 seconds. A radio with a **CPS read PIN** from an older version keeps it, now for reading and writing.

- A firmware update never asks for it.
- It stops someone with a CPS, not someone who copies the whole memory with a flashing tool.

> **Forgotten the password?** **Settings > Advanced > Factory reset** takes it off, and **erases the codeplug, the recordings and the logs with it**. That takes up to 3 minutes. The radio says so before.

## 9 Alerts

![Alerts](img/radio-set-alerts.webp)

Pages, emergencies, weather and your own pagers: what shows, how it sounds, and its color. [Chapter 8](08-recordings.md#alerts) explains every row. A firmware with Satellites also has the [Pass reminder](10-gps-aprs.md#pass-reminder) here.

## 0 Audio

![Audio](img/radio-set-audio.webp)

| Row | Choices | Default | What it does |
|---|---|---|---|
| Speaker EQ | Flat, Clear voice, Bright, Bass boost, Warm, Low cut | Flat | The tone of digital voice. Not FM or AM. **Warm** makes it less tinny |
| Receive sensitivity | Normal, Medium, Low, Local | Normal | Keeps weak signals silent. **Medium** plays only signals above about -115 dBm, **Low** -107, **Local** -97. It doesn't help against a strong transmitter nearby |
| Quiet until paged | On, Off | On | Off: channels that wait for a page are heard all the time ([chapter 9](09-scan-vfo.md#quiet-until-paged)) |
| Learn pager tones | On, Off | Off | Keeps the pager tones it hears ([chapter 9](09-scan-vfo.md#learn-the-tones-of-your-departments)) |

## Advanced

The last row, without a number.

| Row | What it does |
|---|---|
| About | Version and credits |
| Codeplug | Which codeplug is loaded, and how full it is |
| Diagnostics | Technical readings, [chapter 22](22-troubleshooting.md#diagnostics) |
| Factory reset | Puts all settings back, the buttons too, and removes the startup PIN. Channels, zones, contacts and recordings stay. **With a codeplug password or the programming lock set, it erases the codeplug, the recordings, the call log and the alerts too** |
| Crash log | "No crash recorded." is good |
| RX past bands | Receives outside the normal bands, 700 and 800 MHz among them ([chapter 6](06-menus.md#the-vfo)). Experimental. Off (default), On |
| Weak UHF boost | More gain from 600 to 900 MHz. Only radios with the newer receiver part use it. Experimental |
| Debugging log | Only in a firmware built with it ([chapter 22](22-troubleshooting.md#the-debugging-log)) |
| Freq trim | -10 to +10 ppm. Corrects this one radio's frequency. Never copy it to another radio |
