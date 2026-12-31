<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 The sm00Z Authors -->

# 16. Trunking in the editor

## Systems

**Add System** makes one. **Edit** opens its form.

![Systems](img/cps-systems.webp)
![A system's form](img/cps-form-system.webp)

| Field | What it is |
|---|---|
| Name | Shown on the radio |
| WACN (hex), System ID (hex) | The network's identity, two hexadecimal numbers. Blank accepts any system the radio finds |
| Control channel NAC (hex) | Blank accepts any |
| Control channels | The frequencies the radio searches, from top to bottom. RX MHz is enough. **Site** ties one to a row under Sites |
| Compact hunt list | More control channels, as frequencies only, tried after the ones above. A few for each area are enough: the radio learns a site's neighbors from the site |
| Channel plan | Can stay empty. The control channel sends it |
| Sites | The site numbers. Zone following needs them |
| Roaming: Change site below (dBm) | Below this signal the radio looks for a better site at once. 0 uses the radio's -95 dBm |
| Hold after a call (s) | The wait for an answer on the same talk group. Meanwhile the radio follows no other call |

A system holds 250 control channels. All systems together hold 4,000 entries.

### Make a system by hand

1. **Systems**, choose **P25 Trunking**, **Add System**.
2. Type a name, and the WACN and System ID if you know them.
3. Add the control channels of the sites near you, the nearest first.
4. **Save**.
5. On **Channels** add a channel, mode **P25 Trunking**, and choose the system. Tick **Follow every group of the system** to start with.
6. Add it to a zone and write the codeplug.

Importing a RadioReference page does all of that at once ([chapter 18](18-cps-import.md#from-radioreference)).

### DMR Tier III, Connect Plus and Capacity Plus

Choose **DMR Tier III Trunking**. The network model, NET number and color code come from the system's operator or a listing. **Learn the system from the air** takes the first control channel it hears. **Connect Plus** and **Motorola Capacity Plus** (one site, experimental) are choices in the same form. Linked Capacity Plus and Hytera XPT are different systems and can't be followed. The radio runs up to 8 DMR systems, each with up to 8 channels in its plan, of which up to 4 can be control channels.

## Talk groups followed

![Talk groups followed](img/cps-followed.webp)

For each trunked channel: **Every talk group**, or **Choose talk groups** to pick them. This is where a **Local** channel gets its list.

## Priorities

![Priorities](img/cps-priorities.webp)

**Timing** holds the three times of [chapter 7](07-trunking.md#priorities), and whether the radio looks for higher calls at all. Leave them blank for the radio's own.

Below, choose a **System**. Each talk group has a priority and a **Locked out** box. The ones with a priority come first.

**Apply to all** copies a talk group's setting to the other systems of the same network that already have priorities, for example a highway patrol group that you want first in every county. **Same in all** means that it already is.

A system keeps 256 talk groups with a priority and 128 locked out.
