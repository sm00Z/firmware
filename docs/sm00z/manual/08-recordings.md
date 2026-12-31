<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 The sm00Z Authors -->

# 8. Recordings, the call log and alerts

## Recordings

The radio keeps the P25 and DMR calls you hear, with the time, talk group, caller and site. One transmission is one recording. P25 Phase 2 calls are recorded like the others. FM and air band channels can be too, [if you choose them](#fm-and-air-band-recordings). NXDN, M17, D-STAR and System Fusion aren't recorded, nor are encrypted calls or transmissions shorter than 0.3 seconds.

![Recordings](img/radio-recordings-list.webp)
![One playing](img/radio-recordings-play.webp)
![A recording's actions](img/radio-recording-actions.webp)

**OK**, **6** Tools, **3** Recordings. The newest is first.

| Key | Does |
|---|---|
| **OK** | Plays it, or stops |
| **#** | Lock, Delete (**OK** twice), and its details: talk group, caller, time, length, site |

Give a side key the function **Replay call** to hear the last call again with one press.

A recording plays on a P25, a DMR or a quiet FM channel. It doesn't play on the others, or during a scan. On P25 and DMR the calls that come in meanwhile are recorded, but you don't hear them. Only a Priority 1 call stops it.

## What is recorded

**Settings > Listening > Record calls**, or **What to record** in the CPS.

| Choice | Records |
|---|---|
| All (default) | Every P25 and DMR call you hear |
| Priority only | P25 talk groups that have a priority. No DMR |
| Manual | The talk groups you chose, and every emergency call |
| Off | Nothing. The call log goes on |

FM and air band channels that you chose are recorded with every choice but **Off**.

**To choose talk groups for Manual** on the radio, press **#** on a contact and turn on **Record its calls**. In the CPS, tick them on **What to record**. A choice counts in every zone.

## FM and air band recordings

*Experimental.*

They need two things, and both are off at first:

1. **A share of the space:** **Settings > Listening > Space for FM/AM**, 5 to 100%.
2. **The channels:** **Record its calls** in the channel editor, or in the CPS on **What to record**.

One recording is at most 5 minutes long. A channel that never goes quiet, such as a weather station, fills the share with one after the other.

> **Changing the share erases recordings,** locked ones too: those in the part that changes sides. At 100% no P25 or DMR call is recorded any more.

## How much fits

About **3½ hours of P25** talk or 5 hours of DMR. With the largest APRS map on the radio, about 2½ and 4 hours. A long list of DMR ID names takes room too.

- When it's full, the radio records over the oldest. It doesn't stop and doesn't warn.
- **Locked** calls are never recorded over. They can take up to half the space.
- **Priority 1** calls stay one round longer than others, up to a quarter of the space.
- Recordings stay when the radio is off, and when you write a codeplug or update the firmware.
- **Writing an APRS map or DMR ID names deletes the recordings in the room it needs,** locked ones too. The CPS asks first.
- Nothing is recorded while a computer writes to the radio.

## The call log

The radio also lists about the last 10,000 P25 and DMR calls, recorded or not, with the time, talk group, caller and site. It stays when the radio is off. Encrypted calls aren't in it.

**To open it:** **OK**, **3** Recent. Or type **2 2 5 5** on Home and choose **Call log**.

| Key | Does |
|---|---|
| **OK** | The talk group's actions: priority, lock out, save as contact |
| **#** | The caller's actions |

## Alerts

**OK**, **6** Tools, **4** Alerts lists what set off an alert, the newest first. It stays when the radio is off.

| Kind | What it is |
|---|---|
| Page | A department's tones were heard ([chapter 9](09-scan-vfo.md#pages)) |
| Emergency | A P25 trunked or DMR emergency call |
| Weather | A warning on a NOAA weather channel, below |

**OK** opens one. If the call was recorded, **Play** plays it. **#** twice clears the list.

When an alert comes in, it sounds and fills the screen. **OK** or **Back** closes it. **Settings > Alerts** has the same choices for each kind, and for [your own pagers](09-scan-vfo.md#pagers):

| Row | Choices |
|---|---|
| Show pages, Show emergencies, Show weather, Show my pagers | Until closed, for 15 seconds to 10 minutes, or Off. Off still sounds, and still goes on the list |
| Its color | Default, or one of 10 |
| Its sound | Standard, Off, one of 6 others, or one of three you make in the CPS. Choosing one plays it |
| Repeat sound | Off (default), or again every 30 s, 1 min or 5 min while the alert is on the screen |
| Emergency tone | Off keeps emergencies silent |
| List all emergencies | Off (default). On: also P25 emergencies of talk groups you don't follow, without a sound |

## Weather alerts

*Experimental. For the United States: NOAA Weather Radio.*

While the radio is on one of the seven NOAA channels, it reads the coded alerts that go out before a spoken warning. It shows the event, the place and how long it lasts.

> **The radio must be on the weather channel.** On any other channel it hears nothing of it. Don't rely on it as your only warning.

| Settings > Alerts | |
|---|---|
| Weather alerts | **Watches and warnings** (default), All, Warnings only, Off. What isn't chosen is listed without a sound |
| Quiet weather channel | Off (default). On: the channel is silent until an alert chosen above for your places, and plays until its end, 3 minutes at most |

**To choose your counties,** open **Alerts** in the CPS and pick up to 10. Without a choice every alert of the station counts. If only the alarm tone was heard, the list says "Weather alarm tone".

## On the computer

The CPS page **Recordings** plays calls, saves them as sound files and saves the log for Excel. See [chapter 17](17-cps-calls-map.md#recordings). The Android app does it on its **Calls** page.

## The time

The radio's clock comes from GPS only. Calls recorded before the first GPS fix have no time.
