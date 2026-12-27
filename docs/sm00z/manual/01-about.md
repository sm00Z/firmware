<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 The sm00Z Authors -->

# 1. About sm00Z

sm00Z turns the Baofeng DM-32UV into a **scanner that only listens**. It follows P25 trunked radio systems, the kind many states and counties use for public safety, and it receives a good deal more.

This manual covers version **3.6.10** of the firmware, of the computer programs **sm00Z CPS** and **sm00Z Rescue** and of the **Android app**. The programs and the app show their version themselves: the CPS and Rescue in the title of the window.

![Home on a trunked channel, waiting for a call](img/radio-home-idle.webp)
![A Priority 1 call](img/radio-home-call.webp)
![Recordings](img/radio-recordings-list.webp)

## What it does

- **Follows P25 trunked systems.** It finds the strongest site, follows the calls and plays the talk groups you care about first.
- **Records calls.** The P25 and DMR calls you hear are kept on the radio, about 3½ hours of talk, with the time, the talk group and the caller.
- **Goes to the right zone by itself.** It can change to the zone of the county whose site it hears.
- **Receives other modes:** DMR, NXDN, M17, D-STAR, FM, the AM air band, broadcast FM and APRS.
- **Is set up from a computer or an Android phone,** and in part on its own keys.

## What it doesn't do

| It doesn't | Because |
|---|---|
| Transmit | Every way to transmit is left out of the firmware. PTT does nothing |
| Play encrypted calls | There is no decryption in it. Encrypted calls are shown and skipped |
| Receive 700 and 800 MHz systems | The radio can't receive a useful signal there |
| Follow P25 Phase II voice | The radio can't decode its TDMA voice |
| Follow Motorola SmartZone or EDACS systems | They aren't P25 Phase I |

The names on the radio's pictures in this manual are samples.

## The parts

| Part | What it is |
|---|---|
| **Firmware** | The program inside the radio |
| **Codeplug** | The radio's channels, zones, talk groups, systems and most settings. One file |
| **sm00Z CPS** | The Windows program, in the Start menu as **sm00Z CPS - Scanner Version**. CPS means customer programming software: it isn't a scanner itself. Edits codeplugs, installs firmware, plays recordings, backs up and restores |
| **sm00Z Rescue** | Only the backup and restore part, as a program of its own |
| **sm00Z for Android** | The same jobs from a phone or tablet |

## How to use this manual

New to sm00Z? Read chapters [2](02-what-you-need.md), [3](03-install.md) and [4](04-first-steps.md), in that order. Later, use the search box or the list of chapters. Messages the radio shows are explained in [chapter 22](22-troubleshooting.md), words in [chapter 25](25-glossary.md).

**OK**, **6** means: press the OK key, then 6. Names in **bold** are on a key, a button or a screen.

> **Listening and the law**
> Receiving public safety radio is legal in many places, restricted in some, and often restricted in a vehicle or while committing a crime. Know the rules where you are. Don't repeat what you hear if the law forbids it.
