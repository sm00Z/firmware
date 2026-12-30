<!-- SPDX-License-Identifier: GPL-3.0-or-later -->
<!-- Copyright (c) 2026 The sm00Z Authors -->

# Codeplug store

A codeplug format for a data flash with room to spare: far higher limits than the open-firmware layout
([open-firmware-cps.md](open-firmware-cps.md) 7), two copies so a bad write never costs the codeplug, and limits that can
rise later without a new format. Code: `core/codeplug/cpstore.c`. Switch: `CONFIG_CPSTORE`, off.

State: the firmware reads and edits it at its full size, and the editor converts to and from it (`static/js/codeplug/cpstore.js`,
`tools/check_cpstore.mjs` there). Host tests: `cpstoreTest` (the format), `cpstoreUseTest` (the same edits here and in the
open-firmware layout), `cpstoreSendTest` (written from the PC), `cpstoreFullTest` (every table full; 8), `cpstoreOldTest` (what earlier firmware left; 9).

## 1. Copies

The board gives two areas of the same size. Each holds one whole codeplug, a copy. The valid copy with the higher sequence
number is the active one. A new codeplug is written to the other copy and becomes active only once every sector of it has
been read back and checked, so a cut or a failed write leaves the active copy as it was.

All numbers are little endian. A sector is 4096 bytes, numbered from the copy's start.

## 2. Sector 0: the header

| Offset | Size | Field |
|---|---|---|
| 0 | 4 | Magic: the bytes `52 46 43 53` ("RFCS") |
| 4 | 2 | Version: 1. Changes only when a version 1 reader would misread the store |
| 6 | 2 | Header length n: 32 + 16 for each table |
| 8 | 4 | Sequence number, set by the radio at the commit |
| 12 | 2 | Sectors in use, the header's included |
| 14 | 2 | Tables |
| 16 | 4 | CRC-32 of the SUMS table's sector |
| 20 | 12 | Reserved, 0 |
| 32 | 16 each | The tables (3) |
| n | 4 | CRC-32 of bytes 0 to n - 1 |

CRC-32 is `storage_crc32` everywhere.

## 3. Tables

Nothing is at a fixed address: a reader finds each table here.

| Offset | Size | Field |
|---|---|---|
| 0 | 2 | Type (4) |
| 2 | 2 | Record size, bytes |
| 4 | 4 | Capacity, records |
| 8 | 2 | First sector |
| 10 | 2 | Sectors |
| 12 | 2 | Records per sector (a record never crosses a sector) |
| 14 | 2 | Reserved, 0 |

How it grows:

- **Capacity** is the file's. The firmware's own limit is a separate number, so a limit rises by a larger table and a firmware
  that takes it.
- **Record size** may grow by appending. A reader takes the bytes it knows; a field past a shorter record's end reads 0. An
  edit rewrites only the bytes it names, so a newer writer's fields stay.
- **An unknown type** is ignored. New data takes a new type and unused sectors.
- Record numbers are 16 bits wherever stored.

## 4. Types

| Type | Name | Record | Standard capacity | Holds |
|---|---|---|---|---|
| 1 | SUMS | 4 | 512 | CRC-32 of each sector as committed (5) |
| 2 | LOG | 4096 | 4 | The CRCs of sectors edited since (5) |
| 3 | CHANNELS | 128 | 4000 | Channel n at record n - 1 (4.1) |
| 4 | CH_USED | 4096 | 1 | Bit (n - 1) set: channel n is in use |
| 5 | ZONES | 256 | 500 | Zone slot n (4.2) |
| 6 | CONTACTS | 32 | 10000 | Contact n at record n - 1 (4.4) |
| 7 | CONTACT_INDEX | 6 | 10000 | Contacts sorted by ID (6) |
| 8 | CONTACT_EDITED | 2 | 2048 | Contacts edited since the index was made (6) |
| 9 | LISTS | 544 | 250 | Receive list n at record n - 1: name (16), members + 1 (2; 0: no such list), 256 contact numbers (2 each), 14 reserved (0) |
| 10 | SYSTEMS | 512 | 128 | System n (4.3) |
| 11 | ENTRIES | 80 | 4000 | System entries: sites, control channels, priorities (4.3) |
| 12 | SCANLISTS | 640 | 100 | Length (2), then the scan list's value as its settings key holds it |
| 13 | SETTINGS | 4096 | 8 | Codeplug settings areas ([codeplug-settings.md](codeplug-settings.md) 2), each whole and valid by itself: every key without a table here |
| 14 | EEPROM | 4096 | 16 | The open-firmware EEPROM image, for what has no table: general settings, boot text, keys, APRS, VFOs. Its channels, zones and settings area are blank and not read |
| 15 | REDO | 4096 | 1 | An edit of several sectors that isn't finished (5.1) |

With every table at its standard capacity a copy uses 432 of 512 sectors (1.69 MB of 2 MB).

### 4.1 Channels

| Offset | Size | Field |
|---|---|---|
| 0 | 56 | The open-firmware channel record (open-firmware-cps.md 7.3.3), byte for byte |
| 56 | 1 | Length of the channel tag, 0 none |
| 57 | 1 | The channel's contact list, as settings key 0x8037 holds it, 0 none |
| 58 | 2 | Receive list, 0 none. Used in place of the record's byte 0x2B |
| 60 | 2 | System number + 1, 0 none. Used in place of the tag's system byte |
| 62 | 2 | Reserved, 0 |
| 64 | 64 | The tag's value ([channel-modes.md](channel-modes.md) 2). A writer refuses a longer one: every kind's is far shorter |

The two bytes "used in place of" are written too when the number fits them, so the record alone still reads right.

### 4.2 Zones

| Offset | Size | Field |
|---|---|---|
| 0 | 16 | Name; first byte 0x00 or 0xFF: the slot is empty |
| 16 | 160 | 80 channel numbers, 0 ends the list |
| 176 | 80 | Reserved, 0 |

### 4.3 Systems

| Record | Offset | Size | Field |
|---|---|---|---|
| System | 0 | 2 | Length of the value, 0: no such system |
| | 2 | 2 | Length of its secret, 0 none |
| | 4 | 2 | Its first entry's number + 1, 0 none |
| | 6 | 10 | Reserved, 0 |
| | 16 | 496 | The value ([channel-modes.md](channel-modes.md) 7.1), then the secret |
| Entry | 0 | 2 | Length of the value, 0: the entry is free |
| | 2 | 2 | The system's next entry's number + 1, 0 at the end |
| | 4 | 8 | Reserved, 0 |
| | 12 | 68 | The value (channel-modes.md 7.2) |

A system's entries are a chain, so reading one system never walks another's. The value's own system byte is kept as it was; the chain says whose the entry is.

### 4.4 Contacts

| Offset | Size | Field |
|---|---|---|
| 0 | 24 | The open-firmware contact record (open-firmware-cps.md 7.3.5), byte for byte |
| 24 | 1 | Mode, as settings key 0x8025 numbers them, 0 any |
| 25 | 1 | Folder, as key 0x8035 holds it, 0 none |
| 26 | 2 | System number, from 1; 0 none (key 0x8028) |
| 28 | 2 | Zone, as key 0x8036 holds it, 0 none |
| 30 | 1 | Bit 0: its calls are recorded when Record calls is Manual, as key 0x8104 (one byte a contact) holds it ([call-recording.md](call-recording.md) 5). The other bits 0 |
| 31 | 1 | Reserved, 0 |

Bytes 24 on can be changed without a place in CONTACT_EDITED: the index doesn't depend on them.

A settings key has to fit in one sector, which a byte for each of 10,000 contacts doesn't. So what those keys hold for each
contact or channel is in its record. SETTINGS holds such a key without a value when any contact or channel has one, so a
reader that finds no key needs no walk of the records.

## 5. Damage and power cuts

SUMS names the CRC-32 of every sector as committed; the entries of the header, SUMS, LOG, CONTACT_EDITED and REDO are 0 and
not checked. An edit on the radio changes one sector:

1. The sector's CRC as it will be is appended to LOG.
2. The sector is rewritten through the journal ([settings-store.md](settings-store.md) 4).

A cut between the two leaves the old content with a newer CRC on record, so a sector is good when it matches its last CRC or
the one before that. When the last one isn't what the sector holds, the next edit records that first.

A LOG sector is a header (a generation number and its complement, 4 bytes each) and 511 entries of 8 bytes: sector (2),
check (2), CRC (4). The check is the complement of the sector and both halves of the CRC XORed: it tells a torn entry, which
is passed over. When a LOG sector is full, the last CRC of each sector goes to the next one, whose header is written last. The
erases go round the LOG sectors.

### 5.1 Edits of several sectors

An edit that changes more than one sector (a system deleted with its entries, a priority list written again) is written to
REDO first and applied after that. At the next start a whole record there is applied again, which gives the same result
however far the first time got, and then ended. So such an edit is done or not done, never half done.

One edit is longer than REDO: a system deleted with many channels or entries. It is done in steps of up to 62, the system's own
record in the last. A cut between two steps leaves the system there with fewer entries, to be deleted again.

| Offset | Size | Field |
|---|---|---|
| 0 | 4 | CRC-32 of bytes 4 to 19 continued from the operations' CRC, XOR 0x4F444552 ("REDO"). Written last; 0 ends the record |
| 4 | 4 | Length of the operations |
| 8 | 4 | CRC-32 of the operations |
| 12 | 1 | Systems whose chains are made again, at most 4 |
| 13 | 4 | Their numbers |
| 17 | 3 | 0xFF |
| 20 | | The operations: settings key (2), length (2, as [codeplug-settings.md](codeplug-settings.md) numbers a removal and a value's start), value |

An edit that fails is ended too: it is reported as not saved, so it must not be done later.

## 6. Contacts by ID

CONTACT_INDEX is sorted by key, then by contact number: key (4) = the ID, with bit 31 set for a private contact; number (2).
The radio's passes over the contacts (a search, the contact list) end at the highest contact number in this index or
among the contacts edited since, found once after each change of the codeplug: without it every key of a search read all
10,000 places.

An all call has the ID 0xFFFFFF. Unused records are 0xFF, so they sort last. The PC makes it. A lookup is a binary search, some 14 short reads for 10,000
contacts.

A contact edited on the radio is not moved in the index. Its number is appended to CONTACT_EDITED (once), and a lookup also
reads the contacts named there. The caller checks that a contact found still has the ID. With CONTACT_EDITED full, 2048
different contacts edited since the last write from the PC, a further one can't be edited until the PC writes.

## 7. Record numbers past a settings key's range

The firmware reaches tags, entries and scan lists by settings key ([codeplug-settings.md](codeplug-settings.md)). The keys a
settings area uses have room for 1,024 tags, 256 entries and 16 scan lists. While a store is active these ranges name the same
records, all of them:

| Keys | Record |
|---|---|
| 0x4000-0x4FFF | The tag of channel key - 0x4000 + 1 |
| 0x5000-0x5FFF | Entry key - 0x5000 |
| 0x6000-0x60FF | Scan list key - 0x6000 |

They are never stored in a settings area. Code takes a record's key from `codeplug_kv_record` and the number of records from
`codeplug_kv_records`, never from a key and an offset. A system's entries are read with `codeplug_kv_system_next`, which follows its
chain.

## 8. Limits and reading costs

`codeplug_channels_max` and the functions beside it give the limits of the codeplug in use: the store's, or the open-firmware
layout's (1,024 channels, 68 zones, 1,024 contacts, 76 receive lists of 32).

| Item | In a store |
|---|---|
| Channels | 4,000 |
| Zones | 500 of 80 channels |
| Contacts | 10,000 |
| Receive lists | 250 of 256 contacts |
| Systems | 128, each with 250 control channels and 256 priority talk groups |
| System entries | 4,000 |
| Scan lists | 100 |

What stays smaller: DMR roaming takes zones 1 to 80; a trunked channel follows 512 talk groups.

A flash read takes some 0.2 ms, and a task that keeps the processor for 4 s restarts the radio. So nothing walks the codeplug once
for each row of a screen, a pass over all channels or contacts reads blocks, and `cpstoreFullTest` fails when one thing the radio
does with a full store takes more than 3,600 reads. Its counts:

| What | Reads |
|---|---|
| Start-up | 1,327 |
| The contact list | 625 |
| The channel list | 688 |
| A contact by its ID | 17 |
| A trunked channel's system, 250 control channels | 392 |
| A system deleted, 63 entries (in the background) | 5,921 |

A list with keys typed (Contacts) and the search from the home screen read every contact for the first key only. What a further key
matches also matched before it, so they look at the contacts found so far, and past the last of them when the list was full. The
number itself is looked up in the index (6).

## 9. What earlier firmware left

A board that kept a codeplug, the settings and the journal elsewhere before it had a store names those places in its flash map
(`openfw_eeprom`, `openfw_flash`, `old_settings_addr`, `old_journal_addr`). The settings are taken over at the first start
([settings-store.md](settings-store.md) 1.1). The rest is erased by the housekeeping task (`core/codeplug/cpstore_old.c`), one
short step each 100 ms, when:

1. A store is active. Without one, the open-firmware codeplug is the radio's codeplug and stays.
2. The settings in use are saved in their new place.
3. Every sector of the store is as its CRC says. One that isn't: nothing is erased until the next start checks again.

| Order | Erased |
|---|---|
| 1 | The open-firmware codeplug: the EEPROM image (16 sectors), and channels 129 on, contacts and lists in the flash image (offsets 0x7B000 to 0x8EFFF, 20 sectors) |
| 2 | The old journal (2 sectors) |
| 3 | The old settings ring, a sector with no whole record first |

The rest of the flash image stays: the ID database is there. So does a calibration copy between the two images. The ring goes last
because a whole record in it is what tells the next start that there is more to erase. Without one, nothing at these addresses is
touched again. A cut in the very last erase can leave part of a sector there with no whole record in it, which nothing reads.

After this, a store with both copies damaged leaves the radio without a codeplug until one is written from the PC, and firmware
from before the store starts without a codeplug and with its default settings.
