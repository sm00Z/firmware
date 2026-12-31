<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 The sm00Z Authors -->

# 24. A codeplug for your area

sm00Z has no channels of its own. For a few channels to begin with, use [your first channels](04-first-steps.md#your-first-channels). This chapter shows a layout that works well for a county, and for a whole state.

## The example codeplug

**2 Codeplug\sm00Z-Example.bin** shows that layout, and most pictures in this manual are of it. Its names, frequencies and talk groups are **made up**, so its trunked channels stay on **FINDING**. Only its seven NOAA weather channels are real.

| In it | |
|---|---|
| Trunked systems | 5: ValleyNet Cedar, Harbor, Mesa and Pine, and ValleyNet Roam |
| Zones and channels | 10 and 32 |
| Contacts | 65 talk groups |
| Scan list | Conventional |

Open it with **Open File** to look around. Nothing reaches the radio until you click **Write to Radio**.

## The layout

| Make | What for |
|---|---|
| A **system** for each county, with that county's sites | Zone following knows which county a site belongs to |
| A **zone** for each county, with two trunked channels | The radio goes there by itself |
| In it a channel **All** | Plays every talk group the sites carry |
| In it a channel **Local** | Plays the county's own talk groups |
| A zone **Conv** for each county | Its FM, P25 and DMR channels that aren't trunked |
| A system and a zone **Roaming**, with every site | For traveling, and where no county's zone fits |

Put your own county's zone first: that's the one **Home zone** goes to.

## Step by step

1. Look up your county and its trunked system on RadioReference.com. The system must be **P25**, best on **136-174 or 400-480 MHz**. 700 and 800 MHz sites are experimental: turn on **Settings > Advanced > RX past bands**, and the radio tunes 761 to 824 and 849 to 869 MHz. It isn't made for these bands, so reception may be weak. No real system has been confirmed yet.
2. In the CPS click **New**, and bring the system in as in [chapter 18](18-cps-import.md#from-radioreference), or make it by hand as in [chapter 16](16-cps-trunking.md#make-a-system-by-hand).
3. Keep only your county's sites in its system. Add a system for each neighbor county you hear.
4. Make the channels **All** and **Local** ([chapter 14](14-cps-channels.md)). On **Talk groups followed**, choose what each plays.
5. Set the **Priorities**, as below.
6. Add the conventional channels and put everything in zones.
7. Look at **Problems**, click **Save**, then **Write to Radio**.

Start with one county and listen for a day. It's easier to add the next ones when the first works.

## Priorities that work

| Priority | Give it to |
|---|---|
| 1 | The main dispatch groups: law enforcement, fire, EMS. Four or five at most: a Priority 1 call interrupts everything else |
| 2 | Their other groups: tactical, second channels, neighbors |
| 3 | Mutual aid |
| Lockout | What you never want to hear, such as data or maintenance |
| None | Everything else. It plays when nothing better is on |

## DMR channels

- A repeater's channel needs its color code and time slot. If the slot isn't published, make a channel for each.
- If the talk group isn't published, turn on digital monitor (**SK1**).

## About the data

Frequencies and talk groups from RadioReference.com are for your own use. Their terms don't allow passing them on or publishing them, and that includes a codeplug made from them. Agencies change their systems, so check a talk group that seems wrong.
