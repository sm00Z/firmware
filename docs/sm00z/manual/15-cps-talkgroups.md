<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 The sm00Z Authors -->

# 15. Talk groups, contacts and fire tones

## Talkgroups and Contacts

**Contacts** shows every entry as one table. **Talkgroups** shows the talk groups only, in folders by network.

![Talkgroups](img/cps-talkgroups.webp)
![Contacts](img/cps-contacts.webp)

| Column | What it is |
|---|---|
| Name | What Home shows during a call |
| DMR ID or Talkgroup | The number |
| Call Type | **Group** for a talk group, **Private** for one radio or person, **All Call** for a DMR call to everybody |
| Timeslot Override | DMR only |

- **Give radios names.** Add a private contact with a unit's ID, and calls show its name.
- **Two contacts with one ID:** the radio shows the first one's name. Problems points this out. Different modes may share an ID.
- **Add from RadioID** looks up a DMR ID in the RadioID.net list. It needs the internet.

## RX Group Lists

![A list](img/cps-form-rxlist.webp)

A list of talk groups that a digital channel plays. A normal channel uses up to 256. A trunked channel can follow up to 512, and the editor divides a long list for the radio by itself.

For trunked channels, **Talk groups followed** is easier ([chapter 16](16-cps-trunking.md#talk-groups-followed)).

## ID Ranges

A name for a block of unit IDs, such as 111500 to 111599 as "Cedar Portable". A call from an ID in the range shows that name. A contact with the exact ID comes first, then the narrowest range.

## MDC units

A name for a unit ID heard as an MDC-1200 data burst on an FM channel. **List** says where the name counts: one zone, or every zone (Shared).

## DMR ID Database

Names for DMR callers who aren't in your contacts, such as ham operators.

1. Click **Download user.csv from RadioID.net**, then **Open user.csv**.
2. Choose the countries or states you hear. A smaller list leaves more room for recordings.
3. Click **Write ID Database**. That puts the names into the open codeplug. Then **Write to Radio**.

The names already on the radio stay there. The editor doesn't read them, and a write without a new database leaves them.

A contact's name comes first, then an ID range's, then the database's. **Fetch from RadioID.net** gets a few regions without the file. Those requests go through a public relay service, as the page says; the file doesn't.

The database shares its space with the recordings. A larger one overwrites the recordings in its way, so save the ones you want first.

## Fire Tones

One row for each department that is paged with tones.

| Column | What it is |
|---|---|
| Name | What the radio shows |
| Dispatch | A heading to group them |
| Type | Two-tone, Long tone, or Touch tones |
| Tone A, Tone B | In Hz, 250 to 3200. Leave B empty for one long tone |
| Touch tones | 1 to 8 digits |
| A length, B length | In seconds |
| Channels | How many channels listen for it. Choose the departments in a channel's form, on **Channels**: FM and P25 for tones; FM, DMR, NXDN and P25 Phase 2 for touch tones |

**Tone chart** fills in tones from Motorola's standard groups. **Play** lets you hear them. A channel listens for up to 32 departments. The radio holds 255.

**Speaker** says for each channel whether it is always heard or quiet until paged ([chapter 9](09-scan-vfo.md#quiet-until-paged)).

**Heard by the radio.** With **Learn pager tones** on, the tones the radio picked up are listed here after you read it. Give one a name and click **Add to the table**.
