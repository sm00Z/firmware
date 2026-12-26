<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 The sm00Z Authors -->

# 12. The codeplug editor

Click **Codeplug editor** in sm00Z CPS. A codeplug is one file with the channels, zones, talk groups, systems and most settings.

![The codeplug editor](img/cps-channels.webp)

## The four steps

1. **Read from Radio.** Do this first, so that changes made on the radio aren't lost.
2. Change what you want. **Problems** lists what isn't right.
3. **Save** a file. That's your copy.
4. **Write to Radio.** A summary says how much is sent and how long it takes. It also warns you when the radio has channels that your codeplug doesn't: they are removed. Click **Write to Radio** in it.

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

A green dot means that everything is saved. The editor also keeps a draft by itself. If the program closes before you save, it offers the draft the next time.

## The pages

| Group | Pages |
|---|---|
| Radio | Sound, Display, Buttons & keys, Listening, Scanning, Power, Location & clock, Start screen & name |
| Memory | Channels, Zones, Scan Lists |
| Talk groups | Talkgroups, Contacts, RX Group Lists, ID Ranges, Fire Tones |
| Trunking | Systems, Talk groups followed, Priorities |
| APRS | APRS, APRS Map |
| Calls | What to record, Recordings |
| Check | Problems, Room |

The number beside a page is how many entries it has.

## Working in a table

| To | Do |
|---|---|
| Move | Arrow keys |
| Change a cell | Type, or press Enter or F2. Enter keeps it, Esc doesn't, Tab goes on |
| Tick a box | Space |
| Sort the view | Click a column's title. The order on the radio doesn't change |
| Change its number | **Move Up**, **Move Down**, **Renumber** |
| Open the full form | The pencil at the start of the row |
| Find an entry | Type in **Filter** |
| Change many at once | Tick the rows, then **Bulk Edit** |
| Copy one | Tick it, then **Duplicate** |

## Listen only

Every new and imported channel is **RX Only**. The forms show only what a listen-only radio uses. If you open a codeplug from another program, its transmit settings stay in the file untouched, but sm00Z ignores them.

## Light or dark

The pages are light or dark like your computer. The round button at the top right switches between them, and the program keeps your choice. sm00Z Rescue always follows the computer.

## Another language

The flag at the top right switches between English and 11 other languages. No native speaker has checked the translations yet, and every translated page says so. If a warning is unclear, read it in English. **Recovery** opens in the language of the page you came from and has its own choice at the top, until the radio is connected. This manual, the guides and the Android app are in English only, and so are a few messages, such as details of a failed connection.

## Which version you have

The window's title and the last line of every page say it, such as **v3.6.9**. A test build has a build number, a release has none. The Android app shows the same number in **More**.

## What's new

After the first installation a window lists what sm00Z can do. After an update it lists what changed. It opens once by itself. To see it again,
click **What's new** in the menu at the top. An open codeplug stays open.

## New versions of sm00Z CPS

The first time, sm00Z CPS asks whether it may look for new versions.

- **After a Yes** it reads the newest version number from sm00Z's website, once a day at most. It sends nothing about you, your radio or your codeplug. Like any website, that one sees the address the question comes from.
- **After a No** it never asks the website by itself.
- **When a new version is out**, a blue notice opens the download page for you. The program downloads and installs nothing itself. The newest radio firmware comes with it.
- **If your version was withdrawn** because of a serious fault, a red notice says so. Don't write to a radio with it.

**Check now**, **Turn on** and **Turn off** are at the bottom of every page. This is switched off until sm00Z is public. sm00Z Rescue on its own never looks.
