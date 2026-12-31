<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 The sm00Z Authors -->

# 17. Recordings, the map and the checks

## Recordings

![Recordings](img/cps-recordings.webp)

1. Connect the radio, turned on.
2. Open **Recordings** and click **Get the list from the radio**. The newest calls come first. **Get older ones** goes on.
3. Click **Play** in its row. In the Android app, tap the call.

| To | Do |
|---|---|
| Find one | Type a talk group, ID or date in the search box |
| Save one or several | Choose them and click **Save**. Each becomes a WAV file, named by date and talk group. Several come in one zip |
| Keep one on the radio | Lock it. Up to half of the space can be locked |
| Delete | It is gone from the radio. This can't be undone |

A DMR or P25 Phase 2 call is decoded by the radio itself, so getting one takes as long as the call lasted. The radio is quiet meanwhile, except for a Priority 1 call. P25 Phase 1 calls come much faster.

**Call log:** **Get the call log** reads the last 10,000 calls or so. **Save as CSV** gives a table for Excel. **Clear the log** empties it. The recordings stay.

Names come from the codeplug that is open. Open yours first.

**Debugging log:** at the bottom, if the radio's firmware has one ([chapter 22](22-troubleshooting.md#the-debugging-log)).

## What to record

![What to record](img/cps-record.webp)

The same setting as **Record calls** on the radio. For **Manual**, tick talk groups here. Use the search box and **Choose the … shown** to take many at once. Then **Write to Radio**.

**FM and AM channels** (experimental) have a part of their own on this page: how much of the space they get, and which channels are recorded. The page says when one of the two is missing. A new share erases recordings, see [chapter 8](08-recordings.md#fm-and-air-band-recordings).

## APRS

Settings for APRS on a channel. A listen-only radio needs none of them: choose the region on **Listening**.

## APRS Map

![APRS Map](img/cps-aprsmap.webp)

Builds a street map for the radio.

1. Search for a place, type its latitude and longitude, or click **Use My Location**.
2. Choose a radius, up to 150 km. A bigger area keeps fewer small streets.
3. Click **Build Map**. This needs the internet: the streets come from OpenStreetMap.
4. Click **Write Map to Radio**, or **Save Map File** to keep it.

It takes up to 2 MB. That space is taken from the recordings, and the editor warns you first. Map data © OpenStreetMap contributors.

## Satellites

*Only with a radio whose firmware has Satellites ([chapter 10](10-gps-aprs.md#satellites)). The page appears once that radio is connected.*

![Satellites](img/cps-satellites.webp)

Which satellites the radio works out passes for, up to 10.

1. Tick the ones you want. Six are offered. **Add a satellite** takes any other: its name, its catalog number (NORAD) and up to 4 frequencies.
2. Click **Update the orbit data**. This gets one file from celestrak.org, a free public source, and only when you click. The same file isn't asked for again within two hours, because that website blocks computers that ask often. A satellite that isn't in the file gets a button of its own.
3. Click **Write to Radio**.

**Use a file instead** takes orbit data in CSV, JSON or two-line format. Get new data about every two weeks: the page shows how old yours is.

## SSTV pictures

*Only with a radio whose firmware has SSTV pictures ([chapter 10](10-gps-aprs.md#sstv-pictures)).*

![SSTV pictures](img/cps-sstv.webp)

**Get the pictures from the radio** shows what the radio kept, the last 10 at most. **Save** makes a PNG file of one, **Save all** one zip of all. **Delete** takes one off the radio. This can't be undone.

## Problems

![Problems](img/cps-problems.webp)

Everything that would not work as you expect. **Show** goes to the entry.

| Often seen | What to do |
|---|---|
| The same ID as another contact | Delete one, or give it its own ID |
| The zone has no channels | Add some, or delete the zone |
| Outside the radio's bands | Check the frequency |
| The channel has no system | Choose one in its form |
| The system has no control channel | Add one, or the radio can't find it |
| A channel in a scan list but in no zone | Add it to a zone, or the scan skips it |
| What the radio's firmware can't use | Nothing, if you left the feature out on purpose. Here you also choose what a write does with it |

## Room

![Room](img/cps-room.webp)

How full the codeplug is.
