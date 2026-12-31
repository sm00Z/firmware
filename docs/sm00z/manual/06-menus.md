<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 The sm00Z Authors -->

# 6. The menu

Press **OK** on Home.

![The menu, WaveX](img/radio-hub.webp)
![The menu, Standard](img/radio-hub-standard.webp)
![Tools](img/radio-tools.webp)
![Settings](img/radio-settings.webp)

| Key | Opens | Chapter |
|---|---|---|
| **1** | Contacts: talk groups and people | [Below](#contacts) |
| **2** | Messages | [Below](#messages) |
| **3** | Recent: the call log | [8](08-recordings.md#the-call-log) |
| **4** | Zones | [Below](#zones) |
| **5** | Channels | [Below](#channels) |
| **6** | Tools | [Below](#tools) |
| **7** | Settings | [11](11-radio-settings.md) |
| **8** | Systems | [7](07-trunking.md#systems-on-the-radio) |
| **9** | Priority | [7](07-trunking.md#priorities) |
| **0** | FM radio | [9](09-scan-vfo.md#fm-radio) |

The numbers work in every style, and every style shows them.

## Find: type on Home

Type on Home and the radio searches the channels of this zone, all zones, contacts, menus and settings at once. It shows up to 16 results. Letters are on the digit keys. **OK** opens a result, **#** shows more actions, **Back** deletes a digit.

In the VFO the digits type a frequency instead. That entry closes after 10 seconds without a key.

| Type | And you can |
|---|---|
| A name, such as 7 5 2 8 for "Plat…" | Go to that zone, channel or contact |
| A number, such as 2255 | Listen to that talk group for now, or save it as a contact |
| A frequency | Tune the VFO to it |
| **2 2 5 5** ("CALL") | Find the **Call log** among the results |

## Zones

A zone is a group of channels.

![Zones](img/radio-zones.webp)
![After a zone was picked by hand](img/radio-zones-resume.webp)

| Row | OK | # |
|---|---|---|
| Resume following (only after you picked a zone by hand) | The radio follows the site's zone again | – |
| VFO | Goes to the VFO | – |
| A zone | Goes to it | Its channels |
| Create New Zone | Asks for a name | – |

In a zone's list you can add, move, copy and remove channels. **Zone options** renames, copies or deletes the zone. Its channels stay. The order of the zones is changed in the CPS.

## Channels

![Channels](img/radio-channels.webp)

**OK** opens a channel to edit it. **#** goes to it. **New from current** makes a copy to change. In the editor **OK** changes a row and **hold OK** saves.

You can change the name, number, mode, frequency, bandwidth, tone, color code, time slot, talk group and scan settings. The rows Own ID and Direct mode matter only to a transmitter. **TX contact** is different: on DMR it is the talk group the channel plays. Squelch is set with [quick settings](#quick-settings) and saved by holding **OK** on Home.

| Row | On | Does |
|---|---|---|
| Hear everything | DMR | Every talk group, both time slots, any color code |
| Record its calls | FM, AM | Records the channel ([chapter 8](08-recordings.md#fm-and-air-band-recordings)) |
| Scan | All | **Always skip** leaves it out of scans |

Trunked channels are easier to make with **Systems > Add channel here**, or in the CPS.

## The VFO

The VFO is one channel without a memory place, for trying frequencies. Go there from **Zones**. Type a frequency, or step with the arrows. **\***, **4** changes the mode. **A** before the mode means that it finds the mode by itself.

| MHz | Receives |
|---|---|
| 136 to 174, 400 to 480 | Every mode |
| 66 to 88 | FM, receive only by design of the radio |
| 220 to 230, 240 to 270 | FM and digital, receive only by design of the radio |
| 88 to 108 | Broadcast FM |
| 108 to 136 | Air band, AM |
| 16 to 65, 174 to 220, 230 to 240, 270 to 400, 480 to 628, 761 to 824, 849 to 869 | Only with **RX past bands** on (**Settings > Advanced**). Experimental: the radio isn't made for these bands, so reception may be weak. It can't tune from 628 to 761 MHz |
| 824 to 849, 869 to 894 | Never: the US cellular bands |

## Quick settings

Press **\***. The tiles change the channel for now. Places 1 and 6 are empty: they were for transmitting.

![Quick settings on an FM channel](img/radio-quick.webp)

| Key | FM and AM | DMR | P25 and NXDN |
|---|---|---|---|
| **2** | Squelch | Time slot | Access code |
| **3** | Tone | Color code | – |
| **4** | To the VFO. In the VFO: mode | the same | the same |
| **5** | Monitor | Digital monitor | Digital monitor |
| **7** | Dual watch | the same | the same |
| **8** | Width | Talk group | Talk group |
| **9** | Brightness | the same | the same |
| **0** | All settings | the same | the same |

On M17, D-STAR and System Fusion the code and the talk group are changed in the channel's editor, not here. In the VFO, NXDN has **9** Trunk instead of brightness: it follows an NXDN Type-C trunked system from its control channel (experimental).

A dot after the channel's name means that something is changed for now. Hold **OK** on Home to save it, or press **Back** to undo it. On a trunked channel the system decides the code and the talk group.

## Contacts

A contact gives a name to a talk group or a person. **OK** opens its actions. To hear one talk group alone, hold **#** on Home, or type its number there.

![A talk group's actions](img/radio-actions.webp)

| Action | Does |
|---|---|
| Priority / lock out | Priority 1, 2 or 3, Lock out, or No priority |
| Save as contact | Keeps its name |
| Save to channel | Only after a change with quick settings: keeps the change in the channel |
| Record its calls | Records this talk group when **Record calls** is **Manual** |

**New contact** asks for a name, an ID and a type. Change or delete contacts in the CPS.

## Messages

DMR text messages the radio hears are listed here, newest first, and a banner shows each one as it arrives. **OK** opens one, and **Delete** removes it.

The radio shows a message that is sent to the channel's talk group, to a talk group in its RX group list, or to the DMR ID in **Settings > My radio**. Private messages between other people aren't shown. It keeps the last 4, until the radio is turned off.

It never answers or confirms a message, so the sender's radio may report that it wasn't delivered.

## Tools

| Key | Tool | Chapter |
|---|---|---|
| **1** | Scan | [9](09-scan-vfo.md#scan) |
| **2** | Position (GPS) | [10](10-gps-aprs.md) |
| **3** | Recordings | [8](08-recordings.md) |
| **4** | Alerts: pages, emergencies, weather | [8](08-recordings.md#alerts) |
| **5** | 10-codes | [Below](#10-codes) |
| – | Response codes | [Below](#10-codes) |
| – | Pagers, Learned tones | [9](09-scan-vfo.md#pagers) |
| – | Boats, Aircraft | [10](10-gps-aprs.md#boats) |
| – | Satellites, SSTV pictures (only in a firmware built with them) | [10](10-gps-aprs.md#satellites) |
| **6** | Roaming (DMR repeaters) | [9](09-scan-vfo.md#dmr-roaming) |
| **7** | Diagnostics | [22](22-troubleshooting.md#diagnostics) |
| **8** | APRS | [10](10-gps-aprs.md#aprs) |
| **9** | Battery | Percent left |
| – | Scan settings, RX past bands, Scan low and Scan high (only in the VFO), Tone search (only on FM), RSSI graph, Spectrum, Monitor Scan, Morse, APRS Map | [9](09-scan-vfo.md), [10](10-gps-aprs.md) |

Use the arrows for the tools without a number.

## 10-codes

![10-codes](img/radio-ten-codes.webp)

**Tools > 5** lists what 10-0 to 10-99 usually mean. Digits go to a code: **5** and **0** for 10-50. The full text of the selected one stands at the top.

**Agencies differ.** The list is a common one, not a promise. Your own list from the CPS (**Listening**) comes before it, up to 60 codes. **Response codes**, the row below, does the same for Code 1 to Code 7. If "Code 2" is a place where you live, the CPS can turn that list into your own **Location codes**, or take it off the menu.
