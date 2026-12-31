<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 The sm00Z Authors -->

# 20. Recovery and sm00Z Rescue

Recovery copies **everything** on the radio to one file: firmware, bootloader, voice codec, factory calibration, codeplug, settings and recordings. A restore puts back the firmware, voice codec, codeplug, settings and recordings. It works even when the radio's firmware doesn't start.

**This backup is not like the others.** A codeplug file holds only channels and settings. A full backup is the whole radio at that moment. If the radio works when you make it, restoring it on that radio brings back the same working state.

| | Codeplug file | Flasher, **Back Up** | Recovery, **Back up** |
|---|---|---|---|
| Holds | Channels and settings | The parts you choose. All are ticked at first | Both memory chips, whole |
| Puts a whole radio back | No | Only with every part ticked, and through Recovery | Yes |

What a restore can't do:

- It works only on the radio the backup was made from.
- It brings back that moment. Anything changed since then is lost, and a fault that was in the radio's memory when you made the backup comes back too.
- It doesn't write the bootloader, and writes the factory calibration only in the [emergency repair](#repair-the-factory-calibration).
- It can't repair broken hardware.

Click **Recovery** in sm00Z CPS. **sm00Z Rescue** is the same page as a program of its own, for a computer without the CPS. Both use the same backups and the same names.

Choose the **Language** at the top before you connect the radio. sm00Z Rescue starts in your computer's language if it has it. No native speaker has checked the translations: if a warning is unclear, choose English. The technical log keeps the details of an error in English, and the word you type to confirm a calibration repair is **REPAIR** in every language.

![Recovery](img/cps-recovery.webp)

| Button | What it does | Changes the radio? |
|---|---|---|
| **Back up** | Saves both memory chips and checks every part. Up to 25 minutes | No |
| **Check** | Compares the radio with a backup and shows what differs | No |
| **Restore** | Writes only what differs from the backup | Yes, after you confirm |

## Connect

1. Click **Connect the radio**. Turn the radio **off**, plug in the cable, and click **The radio is off and plugged in**.
2. Turn the radio **on** when it says so, without holding another key. The screen stays dark. That's normal: the radio waits for the program.
3. The page shows the radio's ID, whether it found the factory calibration, and the date of the last full backup.

When you're done, click **Finish and restart the radio**.

## Back up

Click **Back up** and leave the radio and cable alone. **Backup complete** means that both chips were saved and compared with the radio. If you close the program during a backup, it asks first.

The file is named like `DM32UV_Full_ddeeff_2026-12-24_1956.zip`: the end of the radio's ID, the date and the time.

> **Keep a copy on a second drive.** It may be the only copy of this radio's factory calibration. No other radio's calibration can replace it.

> **Keep it to yourself.** It holds Baofeng's or the voice codec's software, which you may not give to others.

## Restore

1. Choose the backup. The page tests it and shows seven results as **Pass**, **Note** or **Fail**, such as "It was made from this radio".
2. It compares the radio with the backup. This only reads.
3. It shows what will be written. If nothing differs, it says **The radio matches this backup exactly** and there is nothing to restore.
4. Read the date of your last backup. Anything changed since then is lost. Tick the box and confirm.
5. Keep the radio on and the cable in until it's done. If it is interrupted, connect again and restore again.

A restore never writes the bootloader: that part starts the radio and takes new firmware, so a mistake there might not be repairable with the cable. It leaves the factory calibration alone too, except in the repair below.

### Repair the factory calibration

Only when a radio stopped receiving properly or lost its calibration. The choice is under **Emergency**, and it needs a backup **of the same radio**. Make a full backup of the radio as it is first.

## Your radios

Each radio has its own folder. **Rename** gives it a name you know, such as Radio 1. The folder gets that name too.

## The backups folder

It is `Documents\sm00Z Backups`. **Change folder** picks another place, such as a USB drive, and offers to copy the backups along. Nothing is ever overwritten or deleted.

## Add older backups

Pick a folder or files. The page finds the full backups in them, matches each to its radio and copies it in. The originals stay. Backups of only the firmware are listed as left out, because they can't restore a whole radio. A backup without a radio's ID waits under a temporary name until that radio is connected.
