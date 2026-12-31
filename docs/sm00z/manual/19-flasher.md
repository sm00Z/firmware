<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 The sm00Z Authors -->

# 19. The flasher

**Flasher** installs firmware. The usual steps are in [chapter 3](03-install.md). This chapter explains the choices.

![The flasher's start page](img/cps-flash-start.webp)

| Choice | For |
|---|---|
| **Update** | A radio that already runs sm00Z and starts. Puts a newer version on it in about 2 minutes. Channels, settings and calibration stay |
| **Install** | The first time: a radio with Baofeng's firmware or another project's. It finds out which radio it is and makes a backup before it writes. Also repairs a radio that no longer starts |
| **Build your own firmware** | Only the features you want, [below](#build-your-own-firmware) |
| **Back Up** | Parts of a radio, to a file |
| **Restore** | Puts such a file back |
| **Troubleshooting** | Asks what you see, checks the radio without changing it, and recommends a repair ([chapter 22](22-troubleshooting.md#let-the-flasher-find-out)) |
| **Radio Stuck in Update Mode** | Restarts a radio left in update mode, with nothing to install |
| **Change Startup Image** | Opens the codeplug editor, where the picture is chosen |
| **Recovery and full backup** | In the Windows program: opens [Recovery](20-recovery.md) |

The Android app has no **Restore** and no **Build your own firmware**.

For a whole radio, use [Recovery](20-recovery.md) instead of Back Up and Restore: it checks every part against the radio, and only it puts a whole radio back. A **Back Up** with every part ticked holds both chips too, and Recovery can restore it.

**Not sure which?** Turn the radio on. If it shows sm00Z, use **Update**. If it shows anything else, or nothing, use **Install**. If you pick Update for a radio with Baofeng's firmware, nothing happens to it: the page sends you to Install.

## Build your own firmware

The ready-made sm00Z has nearly every feature. Here you make a firmware with only what you want. **Most people don't need this.** Reasons to do it:

- a shorter menu, or more room for later versions;
- the features that are only here: [Satellites and SSTV pictures](10-gps-aprs.md#satellites) (both experimental), and the [debugging log](22-troubleshooting.md#the-debugging-log).

![Build your own firmware](img/cps-builder.webp)

1. Click **Build your own firmware**.
2. Choose a start: **All-round**, **Public safety and business**, **Ham radio**, **Small and simple**, or **Nothing**.
3. Check what you want. Each feature has an explanation. **Show the parts of each feature** opens the smaller choices.
4. Watch the two bars. What no longer fits says so and offers **Make room**.
5. Click **Get this firmware**. The Windows program builds it on your computer, in a few seconds to a few minutes, depending on the computer. Nothing is sent anywhere.
6. **Put it on the radio** goes on to the flasher, **Save as a file** keeps it.

| Good to know | |
|---|---|
| What's always included | FM with its tones, zones, the VFO, scanning, editing on the radio, settings, and the care for battery and crashes. The box at the top lists it |
| Channels for a feature you left out | They stay in the codeplug and do nothing. They work again with a firmware that has it |
| Little room left | Under 16 KB of free program space the page tells you: a later version with the same choices may not fit |
| Too big | Nothing is sent to the radio. The page says how much too big, and what to turn off |
| The build code | Your choices in one line. Keep it, or give it to someone |
| Transmitting | No firmware made here can transmit |

**In a browser, or if your computer can't build it:** GitHub builds it for you, free of charge. You need an account there. The page **Build it on GitHub instead** has the steps. The Android app has no builder.

## The blocks on the screen

While it writes, the page shows the radio's program memory as small squares.

| Part | What happens to it |
|---|---|
| Start-up area | The bootloader. Never written |
| Firmware | Only the squares that differ are written. Green means written and checked |
| Voice codec | A space of its own, 24 squares. Baofeng's firmware leaves it empty. A first installation copies the DMR voice codec there from the radio's own firmware, so the whole row turns green. An update leaves it alone |

## Another firmware file

The flasher offers one firmware: sm00Z, stored inside the editor. A green box shows its version.

You can also pick a file yourself: your own build, an older sm00Z, or another project's firmware.

1. Make a full backup with [Recovery](20-recovery.md).
2. Choose **Install**, and connect.
3. Open **Pick a firmware file yourself**, and choose the `.bin`. Take the one without the voice codec, as projects publish it.
4. If it isn't sm00Z, a red box says so. Tick the box to go on.

> **Other firmware can transmit.** It doesn't know the sm00Z codeplug, its recordings or its settings, and this manual doesn't describe it. Digital voice may not work if it needs the voice codec in its own form, as WaveX does. To come back, install sm00Z again.

**See the projects**, under the green box, lists the other projects with links.

## What the flasher writes

- Only the parts that differ, in blocks of 4 KB. Each block is read back and compared.
- **Never the bootloader.** That is the small program that takes new firmware. As long as it is there, a radio that stopped half way can be installed again.
- **Not the DMR voice codec** in an update. A first installation takes it from the radio's own firmware. It is not part of sm00Z and never leaves your computer.

## What it checks before a first installation

| Check | If not |
|---|---|
| It knows the firmware in the radio, and so which kind of DM-32UV it is | It stops. Nothing is written |
| The radio's firmware is saved, and the saved file is the same as what was read | **Install** isn't offered |
| A newer radio (NRFB): a full backup, and a sentence you type | **Install** stays gray |
| The boxes are ticked: three, or four on a radio with another project's firmware | **Install** stays gray |

This also counts for **Update** on a radio that runs another project's firmware. Updating sm00Z itself is as quick as before. Baofeng's own update mode can't read the radio, so the flasher uses it only to repair a radio that was backed up on the same computer.

## The radio's light

| Light | Means |
|---|---|
| Slow yellow blink | Update mode, waiting |
| Fast yellow blink | Data is moving. Don't touch the cable |
| Three green flashes | Done |

"PC Loader Connected" on the screen means update mode too.

## If it stops half way

Nothing is lost. An installation goes on by itself when the cable comes back. Otherwise leave the cable in and click **Try Again**. If that doesn't help, use **Troubleshooting** on the flasher's first page. More in [chapter 22](22-troubleshooting.md#installing-and-updating).

## Practice

You can practice with a simulated radio. On a computer: the links at the bottom of the flasher's first page. In the Android app: **More**, **Practice an update**.

## Report a Problem

Saves a text file on your computer that says what the page did and what went wrong. Nothing is sent. **You see the whole text before you save it**, and the file is exactly that text. Attach it to a new issue at github.com/sm00z/cps/issues. Issues are public.

| In the report | Left out |
|---|---|
| Your own words, as you typed them | Channel, zone and talk group names |
| The program's version, and the browser or phone it runs on | Radio IDs, call signs, e-mail addresses |
| The steps and the errors, and what Troubleshooting found | Positions, serial numbers, file names and folders |

It never holds a codeplug, a backup or a firmware.
