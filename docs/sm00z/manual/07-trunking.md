<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 The sm00Z Authors -->

# 7. Trunked listening

## How a trunked system works

A trunked system has many **sites**, each with a few frequencies. One of them is the **control channel**: it says, all the time, which talk group is on which frequency. The radio listens to it, goes to the voice frequency when a call starts, and returns afterwards.

A **talk group** is a group of users, such as a sheriff's office. You listen to talk groups, not to frequencies. A site carries only the talk groups that someone uses there. So a far county's calls may not be on the site you hear, whatever you set.

## Finding a site

1. The radio first tries the control channels of its system that it remembers, the last one first. Then it tries the system's others, and after them remembered sites that aren't in the codeplug.
2. At power-on it compares the first good one with up to 6 others, and moves if one is clearly stronger (over 6 dB).
3. Home shows **SITE** and its number.

**It stays on the strongest.** Between calls it looks at one other site about every 25 seconds, or every 60 with a strong signal. It moves when the other is over 6 dB stronger, twice. On a weak signal (under -95 dBm) it looks at up to 6 others at once, and once is enough. Each look takes a quarter of a second, so a call that starts just then can begin a little late. After losing a site it checks 10 seconds later whether the site is back.

**Remember sites** (**OK**, **8** Systems) keeps up to 255 sites while the radio is off. Hold **OK** on **Forget** to erase them, for example after moving to another state.

## Zone following

The radio can go to the zone of the county whose site it hears. Set it in **OK**, **8** Systems, **Zone follow**.

| Setting | What it does |
|---|---|
| Off | You choose the zone. The radio uses only the sites of that zone's system |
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

Hearing only one talk group, and **Every talk group**, last until you change the channel. A talk group skipped with **0** stays skipped on all channels of its system, until you turn the radio off or go to another system. To skip one for good, set **Lock out** in [Priorities](#priorities).

## Priorities

Calls overlap. Priorities decide which one you hear.

| Priority | What happens |
|---|---|
| **1** | Interrupts every lower call at the next look at the control channel (**Check every**, below), and is never interrupted. The light turns red |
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

**Wait for reply** (**Settings > Listening**) is how long the radio stays on a call's frequency after it ends. **Off** (default) goes back at once, so other new calls are missed least, and a reply can lose its start. **1 s** and **2.5 s** wait for it. It only counts on channels with their own talk groups, such as a **Local** one. A channel that follows every talk group doesn't use it.

## Patched calls

A dispatcher can join talk groups, called a patch or simulselect. If one of them is a Priority 1 of yours, the radio follows the patch and plays it as that talk group. Home shows **PATCH** and the patch's number.

## Emergency calls

![An emergency call](img/radio-emergency.webp)

An emergency call on a P25 trunked or a DMR channel fills the screen with the caller, sounds an alert and flashes the light red. **OK** acknowledges it, **Back** hides it. It is kept in the list of [alerts](08-recordings.md#alerts). "No ID sent" means that the radio in trouble didn't send its number.

## Systems on the radio

![Systems](img/radio-systems.webp)
![One system](img/radio-system.webp)
![Its control channels](img/radio-control.webp)

**OK**, **8** lists the systems. **OK** on one opens it.

| Row | Does |
|---|---|
| Name | Renames it |
| Control channels | The frequencies. Type the digits without a point: 1509725 is 150.9725 MHz. **OK** on one: tried first, after the ones the radio remembers. Hold **OK**: removes it |
| Hold after call | 0 (default) to 10 seconds. How long the radio waits for an answer on the same talk group. Meanwhile it follows no other call, not even a Priority 1 |
| Priorities | Its talk groups with a priority or lockout |
| Add channel here | Makes a trunked channel for the system |
| Delete (hold **OK**) | Removes the system |

**New system** asks for a name. Add its control channels, then **Add channel here**. For anything larger, the CPS is quicker.

## What can be followed

| System | |
|---|---|
| P25, Phase 1 voice | Yes, on frequencies the radio receives |
| P25, Phase 2 voice | Yes, experimental |
| DMR Tier III, Motorola Connect Plus | Yes, listen only. Tested much less |
| Motorola Capacity Plus | One site, experimental |
| Linked Capacity Plus, Hytera XPT | No |

**700 and 800 MHz are experimental.** Turn on **Settings > Advanced > RX past bands**, and the radio tunes 761 to 824 and 849 to 869 MHz. It isn't made for these bands, so reception may be weak. No real system has been confirmed yet.

**Phase 1 or Phase 2?** Both use the same control channel. Phase 2 puts two calls on one voice frequency. The radio follows each call as it is announced, and Home says which it is. A system can use both. If a Phase 2 call is joined late, its first third of a second can be silent: the radio waits until it knows that the call isn't encrypted.

## Names of callers

Home shows a caller's name from your contacts or ID ranges. Some radios send their name, or their position, with the call: those show too (experimental). Few radios do.
