<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 The sm00Z Authors -->

# sm00Z: install and update guide

For the Baofeng DM-32UV. Do the steps in order. Each one says what to click and what you should see.

## Which way is yours?

| Your radio runs | Do | Hands-on time | Waiting |
|---|---|---|---|
| The original Baofeng firmware, or another project's | [First installation](#first-installation) | 15 minutes | up to 25 minutes, for the backup |
| An older sm00Z | [Update](#update-from-an-older-sm00z) | 5 minutes | the same |

**After the first installation the radio can't transmit,** not even in an emergency. Don't rely on it to call for help. You can go back to Baofeng's firmware
later, with the backup from step 1.

## What you need

- The radio with a **full battery**. Don't start below half.
- The USB programming cable, in a USB port of the computer itself, not a hub.
- A Windows computer. With an Android phone, follow chapter 21 of the [manual](manual/) instead.

> **Two rules for every step**
> Close every other sm00Z or Baofeng program first. Only one can use the cable.
> Don't unplug the cable or turn the radio off while a progress bar moves.

The factory calibration and the bootloader are never changed by an installation or an update.

---

## First, both ways

### 1. Make a full backup

*When: before anything else. It takes up to about 25 minutes, and you don't have to watch it.*

1. Run **sm00Z-CPS-Scanner-Setup-3.8.0.exe** to install sm00Z CPS. If Windows
   warns about an unknown publisher, click **More info**, then **Run anyway**.
2. Click **Recovery** at the top. (Is it missing? Then an older version is still open: close it.)
3. Click **Connect the radio**. Turn the radio **off**, connect the cable, and click **The radio is off and plugged in**.
4. Turn the radio **on** when it says so. The radio's screen stays dark. That's normal.
5. Click **Back up** and wait for **Backup complete**. It has then checked every part against the radio.
6. Click **Back to start**, then **Finish and restart the radio**.

**You should have:** a new file in `Documents\sm00Z Backups`, in a folder for this radio. Copy it to another drive too. It's the way back to exactly
today's radio, and it may be the only copy of this radio's factory calibration.

**If it says the backup couldn't be checked, stop here.** Try another USB port, and start this step again.

### 2. Check the program's version

The bottom of its **Home**, **Flasher** and **Codeplug editor** pages must say **sm00Z-v3.8.0**: that's the firmware it holds.

---

## First installation

*For a radio on the original Baofeng firmware, or on another project's.*

> **A newer radio?** Some DM-32UVs come with Baofeng's version **NRFB.01.050** or later. sm00Z has never been tested on them: the radio may not receive
> afterward, and nobody has tried going back. The flasher tells you, and stops before it writes. Read chapter 3 of the [manual](manual/) first.
> If the flasher doesn't know your radio's firmware, it writes nothing.

1. **Back up.** Do [step 1](#1-make-a-full-backup) above. For a radio that has never run sm00Z this matters most: the backup
   is how you get the original firmware back.
2. **Check the program.** It is open from step 1. Do [step 2](#2-check-the-programs-version) above.
3. **Choose the firmware.** Click **Flasher**, **Install**, **Baofeng DM-32UV**. Check that the menu says **sm00Z v3.8.0: this
   editor's firmware (default)**, then click **Next**.
4. **Connect.** Click **Choose Cable** and pick the cable if a list opens. Turn the radio **off** and click **Radio Is Off**.
   Then turn it **on** without holding any key. The screen stays dark and the light on top blinks yellow.
   With some other projects' firmware the page does this by itself: then go on with step 5.
5. **Install.** Click **Back Up and Verify**. When it's done, click **Next**. Read the boxes and tick each one, then click **Install** and wait.
6. **Restart.** When it says the radio doesn't respond yet, turn the radio **off and on**, wait for its Home screen, and click
   **Check Again**. Coming from Baofeng's firmware, the editor then brings your channels over.
7. **Write the codeplug.** Click **Codeplug editor**, **Open File**, pick your codeplug, click
   **Write to Radio**, and **Write to Radio** again in the summary. Skip this to keep the channels it brought over.
   No codeplug yet? The [sm00Z Manual](manual/) shows how to make one, and **sm00Z-Example.bin** is one to look around in.
8. **Check it.** Do [Check the radio](#check-the-radio) below.

---

## Update from an older sm00Z

*Takes about 2 minutes. Your channels, settings and calibration stay.*

1. On the radio, choose an **FM channel**. Stop any scan, and turn dual watch off.
2. In sm00Z CPS click **Flasher**, then **Update**, then **Connect**. If a list of ports appears, choose the radio's.
3. Check two things before you go on:
   - the **Firmware** line shows **→ sm00Z v3.8.0**
   - the menu says **sm00Z v3.8.0: this editor's firmware (default)**, with a green box under it
4. Click **Update**. You can leave "Save a backup first" alone: you made one in step 1. If the page says that no full backup of this radio is on
   record, or that the last one is older than 30 days, it waits: click **Install** to go on, or **Make a full backup first**.
5. The radio restarts, and the page says it doesn't respond over the cable yet. That's normal on this radio: turn it
   **off and on**, wait for its Home screen, then click **Check Again**.

**You should see:** "sm00Z is running", and your own channels on the radio. The first start can take a second or two longer.

### New after the update

**From v3.7.0:** your settings, channels and recordings stay as they are. Long names are now shortened instead of cut off at the edge.

**From an older version,** also this:

| What you may notice | Good to know |
|---|---|
| **US weather alerts are on** | On a NOAA weather channel, watches and warnings sound and show. To turn them off: **OK**, **7** Settings, **9** Alerts, **Weather alerts**, then **OK** until it says **Off** |
| **Menus only in English and Spanish** | A radio set to French or Italian shows English. The CPS and the app keep all 12 languages |
| **Settings have moved** | **Talk & listen** is called **Listening**. Everything about alerts is in **Alerts** |
| **The CPS read PIN** | It is called **Codeplug password** now, and protects writing too. You can choose reading or writing only |
| **The APRS map shows kilometers** | It follows **Settings > Display > Units** now, which is Metric at first. Choose Imperial for miles, everywhere on the radio |
| **Some recordings can be gone** | The last 16 KB of their space now hold the list of boats |
| **The US cellular bands** | 824 to 849 and 869 to 894 MHz can no longer be tuned |

**A second radio?** A codeplug belongs to the radio it was read from now. Written to another radio it goes there whole, after a warning.

**From v1.2 or older,** the page then offers **Move my codeplug**. Click it: it saves a copy on the computer, puts the codeplug in its new and larger place, and
checks it. Then leave the radio on for 5 minutes, while it erases the old copy by itself. Clicked **Not now**? Nothing is wrong: the radio works with the
codeplug where it is.

---

## Check the radio

*Takes about 5 minutes.*

| Do this | You should see |
|---|---|
| **OK**, **7** Settings, **8** My radio, **About** | sm00Z v3.8.0 |
| Turn the channel knob, change the zone | your channels and zones |
| Choose a trunked channel and wait | a **SITE** number within about 10 seconds |
| Listen to one or two calls, then **OK**, **6** Tools, **3** Recordings | those calls. **OK** plays one |
| Turn the radio off and on | the same settings and channel. On a trunked channel it may go to your county's zone by itself: that's the new zone following |

The [sm00Z guide](guide.md) explains the everyday use, the [manual](manual/) everything.

---

## Going back

**To exactly how the radio was** when you made the backup (firmware, codeplug and settings; Baofeng's firmware if the radio had it then): in sm00Z CPS click **Recovery**, connect, click **Restore**,
and pick the backup from step 1. Other ways are in chapter 3 of the [manual](manual/).

---

## If something goes wrong

| What you see | What to do |
|---|---|
| The editor can't find the radio | Is it on, with the cable pushed all the way in? Close other radio programs. Try another USB port. Turn the radio off and on |
| "Port is busy", or no port in the list | An old sm00Z CPS or Baofeng CPS is still open. Close it, or end it in Task Manager |
| The update stopped part way, or the radio stays dark | Nothing is lost: the bootloader isn't touched. Leave the cable in and click **Try Again**. If that fails, close the editor, open it again, and use **Flasher > Install** |
| "No answer" after the update | Turn the radio off and on, wait for its Home screen, then click **Check Again**. If the power knob does nothing, take the battery out for a few seconds |
| "The codeplug was not moved" | The radio still uses the codeplug it has. Check the cable, turn the radio off and on, click **Move my codeplug** again |
| No channels on the radio | Open your saved codeplug file and click **Write to Radio** |
| It says "No Cedar site here" (or another zone's name) | You picked a zone by hand and you're out of its range. Choose **Zones > Resume following** |
| Nothing above helps | Restore the backup from step 1 with **Recovery** in the editor, or with sm00Z Rescue on its own. They work even when the firmware won't start |
