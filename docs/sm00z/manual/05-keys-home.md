<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 The sm00Z Authors -->

# 5. The keys, Home and the light

## The keys

| Key | On Home | Held, on Home |
|---|---|---|
| **OK** (green) | Opens the menu | Saves changes made with quick settings |
| **Back** (red) | Undoes one thing at a time | Home |
| **Up**, **Down** | Next or previous channel | Repeats |
| Channel knob (top) | Next or previous channel, always | – |
| **P1**, **P2** | Previous zone, next zone | The same, unless you choose otherwise |
| **0** to **9** | Find: type a name or number | "Speed dial N unavailable" |
| **\*** | Quick settings | Locks the keys |
| **#** | Actions for the last caller. During a scan: the scan's menu | Pick the talk group to hear |
| **SK1** (side, below PTT) | Digital channels: hear every talk group, on or off | FM and AM: opens the squelch while held |
| **SK2** (side, lower) | The other side, in dual watch | Dual watch on or off |
| **PTT** | Never transmits. The radio beeps and says "This channel is RX only". A scan stops | The channel is silent while you hold it |
| Volume knob (top) | Volume, and power on or off | – |

A hold is a little over half a second.

**#** takes the caller on the air now, P25 or DMR, or else the newest one in the [call log](08-recordings.md#the-call-log) that sent a radio ID. Encrypted calls aren't in the log.

**Back** undoes the first of these that applies: a typed digit, a banner, a scan, the hold after a DMR call, digital monitor, changes from quick settings, the other side in dual watch.

## In menus and lists

| Key | Does |
|---|---|
| **Up**, **Down**, channel knob | Move. The list goes round |
| **OK** | Opens or chooses. On a setting: the next value, or a number to type |
| Hold **OK** | Saves, or does what the bottom line says |
| **Back** | One step back |
| Hold **Back** | Home, from anywhere |
| **#** | More actions for the selected row |
| **0** to **9** | In menus: opens the row with that number. In long lists: searches |

The first press on a dark screen only turns the light on.

**To search a list,** type with the digit keys: 2 is A, B or C. **Back** deletes a digit. A search shows up to 128 rows; type more to narrow it.

## Typing a name

| Key | Does |
|---|---|
| **2** to **9** | Letters, then the digit, then the other case |
| **1** | Signs: `. - / , ' & ( ) @ _ ! ? 1` |
| **0** | Space, then 0, +, #, \* |
| Hold a digit | The digit itself |
| **#** | Changes between ABC, 123 and abc |
| **Back** | Deletes the last character |
| **OK** | Keeps the text |

The next letter starts by itself after a second. Names hold 16 characters.

## Give the keys other jobs

**SK1**, **SK2**, **P1** and **P2** each have a job for a press and one for a hold. Set them in **Settings > Keys**, or in the editor on **Buttons & keys**. P1 and P2 do theirs on Home only: in menus they are left and right.

| Function | What it does |
|---|---|
| Default | The key's own job, from the first table |
| Nothing | Turns the key off |
| Monitor | FM: opens the squelch while held. Digital: hear every talk group, on or off. A press only, on SK1 or SK2 |
| Pick talk group | The list of talk groups, to hear one |
| Next zone, Prev zone | Changes the zone |
| Scan | Starts or stops the scan |
| Scan: list / zone | Scans the channel's scan list, or every channel of the zone |
| Key lock | Locks or unlocks the keys |
| Home zone | Goes to the codeplug's first zone |
| Copy to VFO | Copies the channel to the VFO |
| VFO/Channel | Goes to the VFO and back |
| TG name / number | Which one shows first |
| A/B | In dual watch, the other side |
| Dual watch | On or off |
| Replay call | Plays the newest recording, or stops it |
| Night mode | A dim red or green screen, on or off |
| Bright / Dark mode | Light or dark colors |
| APRS Map | Opens or closes the map |
| Resume zone follow | Lets the radio follow the site's zone again |
| Hold talk group | During a call: hears only that talk group. Again: all of them. On P25 trunked and DMR Tier III channels |
| Scan skip | Leaves the channel a scan stopped on out, until the scan ends |
| Monitor toggle | Monitor on, and off with the next press, without holding the key |

Good choices for a scanner: **Replay call** on SK2, **Hold talk group** on its hold, and **Resume zone follow** on another hold. A key that can't do anything on the channel says why.

## Locking the keys

Hold **\*** on Home to lock. Hold **\*** anywhere to unlock. A padlock shows at the top. Monitor, Night mode, Bright / Dark mode and APRS Map still work. **Settings > Key lock > Auto lock** locks by itself.

![Keys locked](img/radio-locked.webp)

## Home on a trunked channel

The radio has four display styles. This manual shows **WaveX**.

![On a site, no call](img/radio-home-idle.webp)
![A call](img/radio-home-call.webp)
![Looking for a site](img/radio-home-finding.webp)
![A patched call](img/radio-home-patch.webp)

| On the screen | Means |
|---|---|
| **CC** and a frequency | The control channel the radio listens to |
| **VC** and a frequency | The voice channel of the call |
| **SITE 1-39** (blue) | The site: RFSS 1, site 39 |
| **FINDING** (red) | Looking for the system |
| **ROAMING** (orange) | Moving to another site |
| **CONTROL** | On a control channel whose site isn't known yet |
| **NO SITE** (red) | None of the sites of the zone you picked can be heard |
| **P1** red, **P2** orange, **P3** yellow | The call's priority |
| **PATCH** and a number | The dispatcher joined talk groups, and one of them is a Priority 1 of yours. The number is the patch's own ID |
| **-71 dBm** | Signal. Closer to zero is stronger: -70 is strong, -110 weak |
| **Listening**, **NAC** | Waiting for a call, and the system's access code |
| Name in green | The talk group of the call. Orange: encrypted |
| **ENC** | Encrypted: it can't be played |
| **P25 PHASE 1**, **P25 PHASE 2**. Short: **PHASE 1**, **PH 1**, in Tactical and Modern **P25 P1** | How the call is sent. Between calls it says **P25**: the next one can be either |
| **Phase 2: too weak**, **Phase 2: wait** | Why a Phase 2 call is silent |
| **ENC call skipped**, **Phase 2: skipped**, **Unknown channel**, **Out of tuning range** | For 3 seconds: a call the radio didn't follow, and why |
| **LAST TG** | The last call |
| **ONLY TG** | You picked one talk group to hear |
| **43s ago** | Time since the last call |

## Home on other channels

![FM](img/radio-home-fm.webp)
![Dual watch](img/radio-home-dual.webp)
![A fire tone page](img/radio-home-fire.webp)

| On the screen | Means |
|---|---|
| **CH 003**, **VFO**, **SCAN** | The channel's number, the VFO, or a scan |
| **SQ 5**, **MON** | The squelch level, or the squelch held open |
| **PL 100.0**, **DPL 023**, **CSQ** | FM: the tone, the digital code, or none |
| **NAC**, **RAN**, **CAN**, **DG-ID**, **CC 1 TS 1** | The access code of P25, of NXDN, of M17, of System Fusion, of DMR |
| A call sign | M17, D-STAR and System Fusion: who is talking. System Fusion also shows the distance, if the caller's radio sends its position |
| **Quiet until paged** | The channel waits for its page ([chapter 9](09-scan-vfo.md#quiet-until-paged)) |
| **Out of tuning range** | The radio can't receive this frequency |
| A station's name | Broadcast FM: what the station sends |
| **DW** | Dual watch |
| **Other TG: not played** | DMR: a talk group this channel doesn't play. SK1 plays it |
| **No codec: voice off** | The DMR voice codec is missing. Install the firmware again with the CPS |

## The top line

Clock (from GPS, `--:--` until it knows the time), padlock, tower (trunked channels: green on a site, blinking gray while searching. Home on a P25 channel shows the site itself instead), map pin (green when the position is known), signal bars, battery.

## The other display styles

**Settings > Display > Display style** changes the look at once. The menus below are the same in each. Every style shows only what belongs to the mode you hear, such as squelch and tone on FM only.

![WaveX, light](img/radio-style-wavex-light.webp)
![Standard](img/radio-style-standard.webp)
![Standard, light](img/radio-style-standard-light.webp)
![Tactical](img/radio-style-tactical.webp)
![Modern](img/radio-style-modern.webp)
![High contrast](img/radio-style-contrast.webp)

## The light on top

With **Status LEDs** on **Off** the light always stays dark, also in an emergency. Otherwise the first line that applies wins.

| Light | Means |
|---|---|
| Fast red and green | The PTT line is stuck. Turn the radio off and on |
| Flashing red | An emergency call or a fire tone page. It stops 15 seconds after the last one |
| Red | A Priority 1 call on a trunked channel |
| Amber | A trunked channel is looking for its system |
| Green | A call, or an open squelch |
| Short amber blink | Scanning, when **Status LEDs** is set to **Scan amber** |
| Dark | Quiet |
