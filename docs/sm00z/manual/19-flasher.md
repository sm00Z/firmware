<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 The sm00Z Authors -->

# 19. The flasher

**Flasher** installs firmware. The usual steps are in [chapter 3](03-install.md). This chapter explains the choices.

![The flasher's start page](img/cps-flash-start.webp)

| Choice | For |
|---|---|
| **Update** | A radio that already runs sm00Z and starts. Puts a newer version on it in about 2 minutes. Channels, settings and calibration stay |
| **Install** | The first time: a radio with Baofeng's firmware or another project's. It finds out which radio it is and makes a backup before it writes. Also repairs a radio that no longer starts |
| **Back Up** | Parts of a radio, to a file |
| **Restore** | Puts such a file back |
| **Troubleshooting** | Asks what you see, checks the radio without changing it, and recommends a repair ([chapter 22](22-troubleshooting.md#let-the-flasher-find-out)) |
| **Radio Stuck in Update Mode** | Restarts a radio left in update mode, with nothing to install |
| **Change Startup Image** | Opens the codeplug editor, where the picture is chosen |

For a whole radio, use [Recovery](20-recovery.md) instead of Back Up and Restore: it saves both chips and checks every part.

**Not sure which?** Turn the radio on. If it shows sm00Z, use **Update**. If it shows anything else, or nothing, use **Install**. If you pick Update for a radio with Baofeng's firmware, nothing happens to it: the page sends you to Install.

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
| The three boxes are ticked | **Install** stays gray |

This also counts for **Update** on a radio that runs another project's firmware. Updating sm00Z itself is as quick as before. Baofeng's own update mode can't read the radio, so the flasher uses it only to repair a radio that was backed up on the same computer.

## The radio's light

| Light | Means |
|---|---|
| Slow yellow blink | Update mode, waiting |
| Fast yellow blink | Data is moving. Don't touch the cable |
| Three green flashes | Done |

"PC Loader Connected" on the screen means update mode too.

## If it stops half way

Nothing is lost. Leave the cable in and click **Try Again**. If that doesn't help, use **Troubleshooting** on the flasher's first page. More in [chapter 22](22-troubleshooting.md#installing-and-updating).

## Practice

The Android app can practice an update with a simulated radio: **More**, **Practice an update**.

## Report a Problem

Saves a text file on your computer that says what the page did and what went wrong. Nothing is sent. **You see the whole text before you save it**, and the file is exactly that text. Attach it to a new issue at github.com/sm00z/cps/issues. Issues are public.

| In the report | Left out |
|---|---|
| Your own words, as you typed them | Channel, zone and talk group names |
| The program's version, and the browser or phone it runs on | Radio IDs, call signs, e-mail addresses |
| The steps and the errors, and what Troubleshooting found | Positions, serial numbers, file names and folders |

It never holds a codeplug, a backup or a firmware.
