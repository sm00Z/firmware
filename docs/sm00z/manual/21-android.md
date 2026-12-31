<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 The sm00Z Authors -->

# 21. The Android app

sm00Z for Android does the CPS's work on a phone or tablet. It needs Android 10 or later and a USB adapter (OTG) for the programming cable.

![Home](img/phone-home.webp)
![Radio](img/phone-radio.webp)
![Codeplug](img/phone-codeplug.webp)
![More](img/phone-more.webp)

## Install it

1. Copy the app's file (.apk) to the phone and open it.
2. Android asks whether this source may install apps. Allow it.
3. The app is called **sm00Z Scanner** on the phone. If you have an older one called **sm00Z**, remove it now: the new app doesn't replace it. Your files in Downloads/sm00Z stay. Its notes don't, such as when you last made a backup.
4. Plug the cable into the phone with the adapter, and into the radio. Allow the app to use the cable when Android asks.

## The five pages

| Page | What's there |
|---|---|
| **Home** | Is the cable plugged in, and the most used jobs |
| **Radio** | Codeplug, firmware, and Recovery and full backup |
| **Codeplug** | The editor |
| **Calls** | Recordings and the call log |
| **More** | App updates, practice, light or dark, language, files, about |

**Language:** the app is in the phone's language if it has it: English, Spanish, Portuguese, French, German, Italian, Polish, Greek, Russian, Serbian, Malay or Filipino. **More**, **Language** sets another. Android's questions before a restore and the notification follow it. No native speaker has checked the translations: if a warning is unclear, choose English.

Android's Back button goes one step back. During a transfer it is held, so you can't leave by mistake.

## Codeplugs

**Read codeplug** copies the radio's codeplug to the phone. Every page of the computer's editor is there, made for a small screen: tap an entry to open it, **+** adds one, **…** has more. **Filter** finds an entry by its name.

![Zones](img/phone-zones.webp)
![Priorities](img/phone-priorities.webp)
![Display settings](img/phone-display.webp)
![Recordings](img/phone-calls.webp)

**Save** puts the file in **Downloads/sm00Z**. **Write to Radio** sends it. The radio must run sm00Z v2.0 or later: the app doesn't write the older kind of codeplug.

## Update or install the firmware

**Update radio** is for a radio that already runs sm00Z and starts. **Install or repair** is for the first time, on a radio with Baofeng's firmware, or for one that doesn't start. The steps are the same as on the computer ([chapter 3](03-install.md)). The firmware is inside the app, so no internet is needed.

## Recovery and full backup

This is a copy of the whole radio, not only its codeplug. If the radio works when you make it, restoring it on that radio brings back the same working state. [Chapter 20](20-recovery.md) lists what it holds and its limits.

![Before the backup](img/phone-recovery.webp)
![Backup complete](img/phone-backup-done.webp)

The same as on the computer ([chapter 20](20-recovery.md)), with these differences:

- The backup goes to **Downloads/sm00Z**. **Share the file** sends it to a computer or a drive.
- The phone powers the cable. Charge the phone first. Unless it is charging, the app doesn't start a restore under 30 %, or an installation or update under 20 %.
- Before a restore, Android itself asks once more, in a window of its own.
- It runs on with the screen off, and shows its progress as a notification.

Backups made on the phone work on the computer, and the other way round.

## Recordings

**Calls** gets the list from the radio. Play, save, share, lock or delete calls, and save the call log.

With a radio whose firmware has them, the editor also has the pages **Satellites** and **SSTV pictures** ([chapter 17](17-cps-calls-map.md#satellites)). Pictures are saved in **Downloads/sm00Z**.

## Practice

**More** has practice versions of recovery, codeplugs, recordings and updates, with a simulated radio. No cable is needed, and nothing reaches a real radio. Your own codeplug isn't touched.

## Light or dark

The app is light or dark like the phone. To keep it one way, choose **Light** or **Dark** under **More**, **Light or dark**.

## App updates

![A new version](img/phone-update-new.webp)

The first time, the start page asks whether the app may look for new versions. After a **Yes** it looks once a day at most. When there is one, the start page shows it. **More**, **Install** downloads it, checks it and hands it to Android, which asks before it installs. Your codeplugs, backups and recordings stay.

- **More**, **Check now** looks at once. **Stop looking by itself** and **Look once a day** change your answer.
- If a version turns out to have a serious fault, it is withdrawn, and the app warns you.
- No account or sign-in is needed.

## What's new

The first time you open the app, and after each update, a page shows what sm00Z can do or what changed. A button leads from one list to the other. **Got It** closes it. To see it again, tap
**More**, then **What's new**.

## What it can't do

| Not in the app | Use |
|---|---|
| Build your own firmware | sm00Z CPS. The app can install the file |
| Put back only Baofeng's firmware (the flasher's **Restore**) | sm00Z CPS. Or **Recovery** in the app, with a full backup |
| Search every page at once | The **Filter** of each table |
| Build or write an APRS map, or add or write DMR ID names and MDC-1200 unit names (a file keeps the ones it has) | sm00Z CPS |
| Write a codeplug to firmware older than v2.0 | Update the radio first |

## Privacy

The app uses the internet for two things:

- to look for its own updates on sm00Z's website, only if you allow it;
- to get orbit data for satellites from celestrak.org, only when you tap **Update the orbit data** ([chapter 17](17-cps-calls-map.md#satellites)).

It sends nothing about you, your radio or your codeplug. Like any website, these two see the internet address the request comes from. Your codeplugs, backups, recordings and pictures stay on the phone.
