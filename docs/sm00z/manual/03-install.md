<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 The sm00Z Authors -->

# 3. Install, update and go back

Start with a **charged battery**, at least half full. The factory calibration and the bootloader aren't changed by any of this. A first installation copies the DMR voice codec from the radio's own firmware into a space of its own.

| Your radio | Use |
|---|---|
| Starts and shows sm00Z | [Update](#update-a-radio-that-runs-sm00z) |
| Has Baofeng's firmware or another project's | [Install](#first-installation) |
| Doesn't start any more | [Troubleshooting](22-troubleshooting.md#installing-and-updating) |

## Make a full backup first

This is the way back to exactly today's radio, and it may be the only copy of its factory calibration. It takes up to 25 minutes, and you don't have to watch.

1. Open sm00Z CPS and click **Recovery**.
2. Click **Connect the radio**. Turn the radio **off**, plug in the cable, and click **The radio is off and plugged in**.
3. Turn the radio **on** when it says so. The screen stays dark. That's normal.
4. Click **Back up**. Wait for **Backup complete**.
5. Click **Back to start**, then **Finish and restart the radio**.

The backup is in `Documents\sm00Z Backups`. Copy it to another drive too. [Chapter 20](20-recovery.md) explains Recovery.

> If it says the backup couldn't be checked, stop. Try another USB port and make the backup again.

## Update a radio that runs sm00Z

*About 2 minutes. Channels, settings and calibration stay.*

1. On the radio, choose an **FM channel**. Stop any scan and turn dual watch off.
2. In the CPS click **Flasher**, **Update**, then **Connect**. If a list of ports opens, choose the radio's.
3. Look at the **Firmware** line. It shows what the radio has and what it will get. The menu says **sm00Z v3.8.0: this editor's firmware (default)**, with a green box under it.
4. Click **Update** and wait. If the page says there's no full backup of this radio from the last 30 days, it stops first: click **Make a full backup first**, or **Install** to go on without.
5. The page then says that the radio doesn't respond yet. That's normal here. Turn the radio **off and on**, wait for its Home screen, and click **Check Again**.

![The flasher, ready to update](img/cps-flash-update.webp)

**You should see** "sm00Z is running".

**Coming from v3.6.10 or older?** A few things are different afterward:

- **US weather alerts are on.** On a NOAA weather channel, watches and warnings now sound and show. To turn them off: **Settings > Alerts > Weather alerts**, **OK** until it says **Off**.
- **The radio's menus are in English and Spanish only.** A radio set to French or Italian shows English. The CPS and the app keep all 12 languages.
- **Settings > Talk & listen** is called **Listening**, and the alerts have a page of their own.
- **The US cellular bands** (824 to 849 and 869 to 894 MHz) can no longer be tuned.
- Recordings in the last 16 KB of their space are lost: the list of boats lives there now.

If the radio still has a codeplug from v1.2 or older, the page now offers **Move my codeplug**. Click it. It saves a copy on the computer, puts the codeplug in its new and larger place, and checks it. Then leave the radio on for 5 minutes: it erases the old copy by itself.

## First installation

*For a radio with Baofeng's own firmware, or another project's. About 15 minutes after the backup.*

1. Make the full backup described above. Only that brings Baofeng's firmware back.
2. Click **Flasher**, **Install**, **Baofeng DM-32UV**.
3. Check that the menu says **sm00Z v3.8.0: this editor's firmware (default)**. Click **Next**.
4. Click **Choose Cable** and pick the cable if a list opens. Turn the radio **off** and click **Radio Is Off**. Then turn it **on** without holding a key. The screen stays dark and the light blinks yellow.
5. Click **Back Up and Verify**. The flasher reads the radio's firmware, saves it, and compares the saved file with what it read. This backup can't be skipped. Tick **All channels and settings** too for a full backup.
   - In sm00Z CPS it goes to `Documents\sm00Z Backups`; in the app, to `Downloads/sm00Z`.
   - In a browser, pick the file that was just saved when the page asks for it. That is the check.
6. Click **Next**. Read the boxes and tick each one, then click **Install**:
   - After this, your radio can't transmit. Not even in an emergency. Don't rely on it to call for help. You can go back to Baofeng's firmware later.
   - There is no warranty.
   - Laws about listening and about recording differ from place to place. You follow yours.
   - Only on a radio with another project's firmware: you know that it isn't one of the newer ones (NRFB), or can live with losing it.
7. When the page says that the radio doesn't respond yet, turn it **off and on**, wait for Home, and click **Check Again**.
8. Coming from Baofeng's firmware, the page brings your channels over.
9. Click **Get Your First Channels** to see them and to add more ([chapter 4](04-first-steps.md#your-first-channels)). Already have a codeplug file? See [chapter 4](04-first-steps.md#put-your-codeplug-on-the-radio).

### If the flasher stops

"The flasher doesn't know this radio or its firmware" means it read a version it has never seen. It can't tell which kind of DM-32UV it is, so it writes nothing, and there is no way around that. Your radio is as it was. Save a report with **Report a Problem**: it helps to add that version.

### A newer radio (NRFB)

The flasher shows **Stop and read this. sm00Z has never been tested on your radio.** Believe it:

- The radio may not receive after the installation. The air band won't work.
- Nobody has tried going back. Even a full backup may not bring everything back.
- sm00Z never writes the bootloader, so the radio should still take Baofeng's firmware afterward. That is likely, but not proven.
- Never install Baofeng's versions 01.046 to 01.049 on it. They leave its receiver dead.

To go on, you make a full backup and type a sentence saying you can live with losing the radio. If in doubt, don't.

A radio that runs another project's firmware doesn't say which kind it is. The flasher tells you so and asks you.

## Check the version

On the radio: **OK**, **7** Settings, **8** My radio, **About**. It must say sm00Z v3.8.0.

## Go back

| Back to | How |
|---|---|
| Exactly how the radio was | **Recovery**, **Restore**, and pick the full backup you made. It brings back firmware, codeplug and settings |
| Baofeng's firmware only | **Flasher**, **Restore**, and pick the file the installation saved. It holds no channels or settings. The channels Baofeng's firmware had may still be on the radio |
| Baofeng's firmware, without any backup | **Flasher**, **Restore**, and pick Baofeng's own firmware file. A `.bin` file shows only after you choose **All files** in the file window. The flasher refuses a file made for the other kind of radio, and asks you when it can't tell |

The [install and update guide](../install.md) has the same steps on one page.
