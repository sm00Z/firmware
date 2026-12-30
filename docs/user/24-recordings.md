<!-- SPDX-License-Identifier: GPL-3.0-or-later -->
<!-- Copyright (c) 2026 The sm00Z Authors -->
# Recordings and the Call Log

A radio with **Tools > Recordings** keeps the P25 and DMR calls it plays, also while it is off. Each transmission is one
recording. FM and AM channels you mark can be recorded too. NXDN and encrypted calls aren't.

## Which calls

**Settings > Talk & listen > Record calls**:

| Value | Keeps |
|---|---|
| All | every P25 and DMR call you hear |
| Priority only | P25 calls of talk groups that have a priority |
| Manual | the P25 and DMR talk groups you chose, and any emergency call |
| Off | nothing. The call log goes on |

To choose talk groups for Manual:

- **On the radio:** press **#** on a talk group in Contacts, or **OK** on one in the call log, then **Record its calls**. It has
  to be a contact. A choice counts in every zone.
- **In the editor:** the **What to record** page has them all with a box each. Read the radio first if you chose some on it, then
  write the codeplug.

When the space is full, the oldest calls are recorded over. Priority 1 calls stay longer. Locked calls stay until you unlock or
delete them; they can take up to half the space.

## FM and AM channels (experimental)

Two things turn it on:

1. **Settings > Talk & listen > Space for FM/AM**: the part of the recordings' space these channels have, from 0 % (off) to 100 %.
2. **Record its calls** in the settings of each FM or AM channel you want (**OK**, **5**, then **OK** on the channel). In the editor it
   is a box in the channel's form.

| | |
|---|---|
| Recorded | what is heard while the squelch is open. A pause of up to a second is left out, and a recording is 5 minutes at most |
| Which channels | only the marked ones, whatever Record calls says, unless it is Off |
| Full | the oldest FM and AM recordings go. They never take the place of P25 and DMR calls, nor the other way around |
| 100 % | P25 and DMR calls are no longer recorded |
| Sound | understandable, not as clear as live: the radio codes it as P25 does voice. Music and tones suffer |

Changing the space takes effect after 3 seconds. The recordings in the part that changes sides are lost, locked ones too. Save the
ones you need on the computer first.

A call on the channel stops a recording being played there. An FM or AM channel isn't recorded in the VFO, and these calls aren't in
the call log.

## Playing them on the radio

**Tools > Recordings** (Hub, then **3**) lists them, the newest first.

| Key | Does |
|---|---|
| **OK** | Plays the recording, or stops it |
| **#** | Opens it: Play, Lock, Delete, and who, when, how long and which site |

**Settings > Keys** can give a key **Replay call**: it plays the newest recording, and stops it.

| Message | Means |
|---|---|
| Not now: scan or signal on this channel | A recording plays only on a quiet channel. Stop the scan, or wait |
| Can't play it: no voice codec | DMR needs the radio's voice codec |
| Stopped: Priority 1 call | Only a Priority 1 call interrupts a recording. Other calls are recorded meanwhile, and you can play them after it |
| Half the space is locked: unlock some | No more can be locked |

## On the computer

The editor's **Recordings** page lists what the radio holds.

- **Play** and **Save** work on one call. Tick several to save them together in a .zip.
- Files are WAV, named by date, time and talk group. The names come from the codeplug open in the editor.
- A DMR call is decoded by the radio, so it takes as long as the call lasted.
- **Lock** and **Delete** act on the radio at once.
- Storing a map or DMR ID names can take space from the recordings. The editor says so before it writes.

## The call log

**Call log** (type 2 2 5 5 on Home, or open **Recent** before any DMR call was heard) lists the calls heard with their time, talk group, caller and length: about the last 10,000. Encrypted
calls aren't in it. It is kept while the radio is off. The editor's Recordings page saves it as a CSV file.

Times come from GPS. A call heard before the radio first knew the time has none.
