<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 The sm00Z Authors -->

# 7. Trunked listening

## How a trunked system works

A trunked system has many **sites**, each with a few frequencies. One of them is the **control channel**: it says, all the time, which talk group is on which frequency. The radio listens to it, goes to the voice frequency when a call starts, and returns afterwards.

A **talk group** is a group of users, such as a sheriff's office. You listen to talk groups, not to frequencies. A site carries only the talk groups that someone uses there. So a far county's calls may not be on the site you hear, whatever you set.

## Finding a site

1. The radio tries the sites it remembers, the last one first, then the control channels in the codeplug.
2. At power-on it compares the first good one with up to 6 others and takes the strongest.
3. Home shows **SITE** and its number.

**It stays on the strongest.** Between calls it looks at one other site about every 25 seconds, or every 60 with a strong signal. It moves when the other is over 6 dB stronger, twice. Each look takes a quarter of a second, so a call that starts just then can begin a little late. After losing a site it checks 10 seconds later whether the site is back.

**Remember sites** (**OK**, **8** Systems) keeps up to 255 sites while the radio is off. Hold **OK** on **Forget** to erase them, for example after moving to another state.

## Zone following

The radio can go to the zone of the county whose site it hears. Set it in **OK**, **8** Systems, **Zone follow**.

| Setting | What it does |
|---|---|
| Off | You choose the zone |
| Power-on (default) | Once, about 5 seconds after it finds the first site |
| Driving | Also later, after 30 seconds on another county's site, at most once a minute |

- It follows **coverage, not county lines**. Near a line the stronger site may be the neighbor's.
- It never leaves a channel that isn't trunked.
- **A zone you pick by hand stays**, and uses only that county's sites. If none can be heard, Home says "No Cedar site here".
- To go back to automatic: **OK**, **4** Zones, **Resume following**. Turning the radio off and on does the same.

![The zone picked by hand has no site here](img/radio-home-nosite.webp)
![Resume following](img/radio-zones-resume.webp)

## Hear one talk group, or skip one

Hold **#** on a trunked channel.

![Talkgroups](img/radio-talkgroups.webp)
![Every talk group](img/radio-talkgroups-every.webp)

| Row or key | Does |
|---|---|
| **All talkgroups** | Hears everything the channel follows |
| A talk group, **OK** | Hears only that one |
| A talk group, **0** | Skips it, or follows it again |
| **Every talk group** (last row) | Also hears talk groups that aren't in the channel's list. Lockouts still count |

These choices last until you change the channel.

## Priorities

Calls overlap. Priorities decide which one you hear.

| Priority | What happens |
|---|---|
| **1** | Interrupts every lower call and is never interrupted. The light turns red |
| **2**, **3** | Interrupt lower ones |
| None | Plays when nothing better is on |
| **Lock out** | Never played |

**Set one from a call:** open the call log, **OK** on the call, **Priority / lock out**. **From Contacts:** **#** on the talk group. **From the menu:**

![Priority](img/radio-priorities.webp)

Press **OK**, **9**, choose the system, then the talk group. **1**, **2** and **3** set a priority, **4** locks out, **5** clears it. **Add: type TG** adds a number that isn't listed. Each county's system has its own list. In the CPS, **Apply to all** sets a talk group in every system at once.

**The three times** decide how the radio watches for a better call. The defaults interrupt as little as possible.

| Row | Default | Means |
|---|---|---|
| Wait time | 150 ms | How long it waits for a better call before it takes a lower one |
| Check every | 5 s | During a lower call, how often it looks at the control channel. **Never** means no gaps, but a better call is missed until the end |
| Look for | 250 ms | How long that look takes. You hear it as a short gap |

A shorter **Check every** joins important calls sooner and cuts more small gaps into the others.

## Patched calls

A dispatcher can join talk groups, called a patch or simulselect. If one of them is a Priority 1 of yours, the radio follows the patch and plays it as that talk group. Home shows **PATCH** and the patch's number.

## Emergency calls

![An emergency call](img/radio-emergency.webp)

An emergency call on a P25, DMR or NXDN channel shows a banner with the caller, sounds an alert and flashes the light red. **OK** acknowledges it, **Back** hides it. "No ID sent" means that the radio in trouble didn't send its number.

## Systems on the radio

![Systems](img/radio-systems.webp)
![One system](img/radio-system.webp)
![Its control channels](img/radio-control.webp)

**OK**, **8** lists the systems. **OK** on one opens it.

| Row | Does |
|---|---|
| Name | Renames it |
| Control channels | The frequencies. Type the digits without a point: 1509725 is 150.9725 MHz. **OK** on one: tried first. Hold **OK**: removes it |
| Hold after call | 0 to 10 seconds. How long the radio waits for an answer on the same talk group |
| Priorities | Its talk groups with a priority or lockout |
| Add channel here | Makes a trunked channel for the system |
| Delete (hold **OK**) | Removes the system |

**New system** asks for a name. Add its control channels, then **Add channel here**. For anything larger, the CPS is quicker.

## What can be followed

P25 Phase I, on frequencies the radio receives. DMR Tier III and Motorola Connect Plus systems can be set up in the CPS too, listen only. They have been tested much less.
