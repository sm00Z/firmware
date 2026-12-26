<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 The sm00Z Authors -->

# 8. Recordings and the call log

## Recordings

The radio keeps the P25 and DMR calls you hear, with the time, talk group, caller and site. One transmission is one recording. FM, AM and the other digital modes aren't recorded, nor are encrypted calls or transmissions shorter than 0.3 seconds.

![Recordings](img/radio-recordings-list.webp)
![One playing](img/radio-recordings-play.webp)
![A recording's actions](img/radio-recording-actions.webp)

**OK**, **6** Tools, **3** Recordings. The newest is first.

| Key | Does |
|---|---|
| **OK** | Plays it, or stops |
| **#** | Lock, Delete (**OK** twice), and its details: talk group, caller, time, length, site |

Give a side key the function **Replay call** to hear the last call again with one press.

A recording plays only while the channel is quiet and no scan runs. A Priority 1 call stops it.

## What is recorded

**Settings > Talk & listen > Record calls**, or **What to record** in the CPS.

| Choice | Records |
|---|---|
| All (default) | Every P25 and DMR call you hear |
| Priority only | P25 talk groups that have a priority |
| Manual | The talk groups you chose, and every emergency call |
| Off | Nothing. The call log goes on |

**To choose talk groups for Manual** on the radio, press **#** on a contact and turn on **Record its calls**. In the CPS, tick them on **What to record**. A choice counts in every zone.

## How much fits

About **3½ hours of P25** talk or 5 hours of DMR. With the largest APRS map on the radio, about 2½ and 4 hours.

- When it's full, the radio records over the oldest. It doesn't stop and doesn't warn.
- **Locked** calls are never recorded over. They can take up to half the space.
- **Priority 1** calls stay one round longer than others, up to a quarter of the space.
- Recordings stay when the radio is off, and when you write a codeplug or update the firmware.
- Nothing is recorded while a computer writes to the radio.

## The call log

The radio also lists about the last 10,000 P25 and DMR calls, recorded or not, with the time, talk group, caller and site. It stays when the radio is off. Encrypted calls aren't in it.

**To open it:** **OK**, **3** Recent. Or type **2 2 5 5** on Home and choose **Call log**.

| Key | Does |
|---|---|
| **OK** | The talk group's actions: priority, lock out, save as contact |
| **#** | The caller's actions |

## On the computer

The CPS page **Recordings** plays calls, saves them as sound files and saves the log for Excel. See [chapter 17](17-cps-calls-map.md#recordings). The Android app does it on its **Calls** page.

## The time

The radio's clock comes from GPS only. Calls recorded before the first GPS fix have no time.
