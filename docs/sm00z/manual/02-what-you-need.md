<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 The sm00Z Authors -->

# 2. What you need

## The radio

A **Baofeng DM-32UV**. The firmware is for that model only. The installer reads which radio is connected and refuses another.

There are two kinds of DM-32UV, and they look the same. The newer one has a different receiver part. Baofeng ships it with firmware **NRFB.01.050**; look at the radio's version page before you install. **sm00Z has never been tested on the newer kind.** While Baofeng's firmware is on it, the installer recognizes a newer radio and warns you. With another project's firmware on it the installer can't tell, and only asks: you have to know, see [chapter 3](03-install.md#a-newer-radio-nrfb).

## The cable

The USB programming cable with the two-pin plug. Plug it into the computer itself, not into a hub.

## A computer or a phone

| | Windows computer | Android phone or tablet |
|---|---|---|
| Needs | Windows 10 or 11, 64-bit, and a USB port | Android 10 or later, and a USB adapter (OTG) for the cable |
| Program | sm00Z CPS | sm00Z for Android |
| Back up and restore everything | Yes | Yes |
| Install and update the firmware | Yes | Yes |
| Edit codeplugs | Yes | Yes |
| Recordings and call log | Yes | Yes |
| Build and write an APRS map | Yes | No |
| Build a firmware of your own | Yes | No |

On a Mac, Linux or a Chromebook, the browser version can install firmware and edit codeplugs. A firmware of your own is then built on GitHub ([chapter 19](19-flasher.md#build-your-own-firmware)). **Recovery** needs Windows or Android. Make sure you can get to one of them before you install.

## The release folder

Each program can be downloaded by itself. The complete package has everything in one folder. Unzip it before you start.

| File or folder | Holds |
|---|---|
| START HERE - Install and update guide | Read this first |
| sm00Z-CPS-Scanner-Setup | sm00Z CPS for Windows |
| sm00Z-Rescue | sm00Z Rescue for Windows, as a .zip file |
| sm00Z-Scanner-Android | The Android app |
| sm00Z Manual, sm00Z Guide, sm00Z Features | This manual, the short guide and the feature list |
| Firmware | The firmware file. You don't need to open it: the CPS and the app have it inside |
| Example codeplug | Made-up channels, to look around in |
| Source | The source code of this version |

`CHECKSUMS.txt` lists a SHA-256 sum of every file, to check a download with.

## Install sm00Z CPS

Run the file that starts with **sm00Z-CPS-Scanner-Setup**. If it finds the older **sm00Z CPS**, it asks whether to remove that one: click **Yes**, and confirm. Settings and backups stay.

Windows may warn about an unknown publisher, because the program isn't signed with a paid certificate. Click **More info**, then **Run anyway**.

![sm00Z CPS with a codeplug open](img/cps-channels.webp)

The menu at the top has **Home**, **Flasher**, **Codeplug editor**, **Recovery**, **Guides** and **What's new**. The flag changes the language, and the button beside it changes between dark and light. Only one copy of the program runs at a time.

## Two rules that prevent most trouble

> Close every other radio program first. Only one can use the cable.
> Don't unplug the cable or turn the radio off while a progress bar moves.
