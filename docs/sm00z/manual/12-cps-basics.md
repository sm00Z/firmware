<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 The sm00Z Authors -->

# 12. The codeplug editor

Click **Codeplug editor** in sm00Z CPS. A codeplug is one file with the channels, zones, talk groups, systems and most settings.

![The codeplug editor](img/cps-channels.webp)

## The four steps

1. **Read from Radio.** Do this first, so that changes made on the radio aren't lost.
2. Change what you want. **Problems** lists what isn't right. Errors must be corrected before you can save or write. Warnings don't stop you.
3. **Save** a file. That's your copy.
4. **Write to Radio.** A summary says how much is sent and how long it takes. It warns you when the write would remove channels of the radio, or replace changes made on the radio since you read it. Click **Write to Radio** in it.

The radio keeps working with the old codeplug until the new one is complete and checked. A pulled cable does no harm. No restart is needed. Only the parts that changed are sent, so a second write is quick.

> The radio must be on, showing Home. For a backup of everything, with the radio waiting for the program, use [Recovery](20-recovery.md).

## The buttons

| Button | Does |
|---|---|
| **New** | An empty codeplug |
| **Open File** | A codeplug (.bin), or a file to import, see [chapter 18](18-cps-import.md) |
| **Save** | A menu: the codeplug file, tables, or other programs' formats |
| **Read from Radio**, **Write to Radio** | Over the cable |
| **Undo**, **Redo** | Every change, one by one. Also Ctrl+Z and Ctrl+Y |

A green dot means that everything is saved. The editor also keeps a draft by itself. If the program closes before you save, your codeplug is there again the next time. **New** starts over.

## The pages

| Group | Pages |
|---|---|
| Radio | Sound, Display, Buttons & keys, Listening, Alerts, Scanning, Power, Location & clock, Start screen & name |
| Memory | Channels, Zones, Scan Lists |
| Talk groups | Talkgroups, Contacts, RX Group Lists, ID Ranges, MDC Units, DMR ID Database, Fire Tones |
| Trunking | Systems, Talk groups followed, Priorities |
| APRS | APRS, APRS Map |
| Calls | What to record, Recordings. With a radio that has them, also Satellites and SSTV pictures |
| Check | Problems, Room |

The number beside a page is how many entries it has. While the codeplug has no channels, **First channels** stands at the top and helps you begin. A page is hidden if the connected radio's firmware can't use it.

## Working in a table

| To | Do |
|---|---|
| Change a cell | Click it. Lists open and boxes change at once. Enter saves, Esc cancels, Tab goes on |
| Copy, paste, duplicate, delete | Right-click. Ctrl+C and Ctrl+V work on a cell. Paste takes one value at a time |
| Move without the mouse | Arrow keys. Enter or F2 opens a cell, Space ticks a box |
| Sort the view | Click a column's title. The order on the radio doesn't change |
| Change its number | **Move Up**, **Move Down**, and **Renumber** in the tables that have numbers |
| Open the full form | The pencil at the start of the row, or **Edit Row** in the right-click menu (Channels, Zones and RX Group Lists). The other tables are changed in their cells |
| Find an entry | Type in **Filter** |
| Change many at once | Tick two or more rows, then **Bulk Edit** (not on Zones and RX Group Lists) |
| Copy one | Tick it, then **Duplicate** |

A line above the table says why a gray cell can't be changed, and what is wrong with a value.

## Find anything

Press **Ctrl+K** or use the box at the top. It searches channels, talk groups, zones, systems, settings and pages, and opens the place you choose. In the Android app each table has its **Filter** instead.

## Unsaved changes

Before **New**, **Open File** or **Read from Radio** replaces your work, the CPS asks: **Save First**, **Discard My Changes** or **Cancel**.

## More than one radio

A codeplug belongs to the radio it was read from. Write it to another radio and it goes there whole, after a warning about what would be lost there. The two never get mixed.

## If the radio has a password

The CPS asks for the six digits of the [codeplug password](11-radio-settings.md#the-codeplug-password) when it needs them.

## What the firmware can't use

The CPS knows which features the connected radio's firmware has. What it can't use is marked, and **Write to Radio** asks what to do with it. That matters after you [built your own firmware](19-flasher.md#build-your-own-firmware). **Problems** has the setting for it.

## Listen only

sm00Z never transmits, whatever a channel says. A new channel is **RX Only**; an imported one can keep the setting of its file. The forms show only what a listen-only radio uses. If you open a codeplug from another program, its transmit settings stay in the file untouched, but sm00Z ignores them.

## Light or dark

The pages are light or dark like your computer. The round button at the top right switches between them, and the program keeps your choice. sm00Z Rescue always follows the computer.

## Another language

The flag at the top right switches between English and 11 other languages. No native speaker has checked the translations yet, and every translated page says so. If a warning is unclear, read it in English. **Recovery** opens in the language of the page you came from and has its own choice at the top, until the radio is connected. This manual and the guides are in English only, and so are a few messages, such as details of a failed connection. The Android app has its own choice of language under **More**.

## Which version you have

The window's title and the last line of every page say it, such as **v3.8.0**. A test build has a build number, a release has none. The Android app shows the same number in **More**.

## What's new

After the first installation a window lists what sm00Z can do. After an update it lists what changed. A button leads from one list to the other. It opens once by itself. To see it again,
click **What's new** in the menu at the top. An open codeplug stays open.

## New versions of sm00Z CPS

The first time, sm00Z CPS asks whether it may look for new versions.

- **After a Yes** it reads the newest version number from sm00Z's website, once a day at most. It sends nothing about you, your radio or your codeplug. Like any website, that one sees the address the question comes from.
- **After a No** it never asks the website by itself.
- **When a new version is out**, a blue notice opens the download page for you. The program downloads and installs nothing itself. The newest radio firmware comes with it.
- **If your version was withdrawn** because of a serious fault, a red notice says so. Don't write to a radio with it.

**Check now**, **Turn on** and **Turn off** are at the bottom of every page. sm00Z Rescue on its own never looks.
