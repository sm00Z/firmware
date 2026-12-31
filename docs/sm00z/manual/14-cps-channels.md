<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 The sm00Z Authors -->

# 14. Channels, zones and scan lists

## Channels

![Channels](img/cps-channels.webp)

Click **Add** for a new channel. The pencil at the start of a row opens its form. The form shows only what the chosen mode uses.

![An FM channel](img/cps-form-fm.webp)
![A DMR channel](img/cps-form-dmr.webp)
![A P25 trunked channel](img/cps-form-p25t.webp)

| Field | Modes | What it is |
|---|---|---|
| Name | All | Up to 16 characters |
| Mode | All | FM, AM (receive only), DMR, P25, NXDN, M17, D-STAR, YSF (System Fusion), P25 Trunking, DMR Tier III Trunking |
| RX MHz | All but trunked | The frequency to listen on |
| TX MHz | DMR | Only for a repeater: the frequency the repeater listens on. A TX that differs from RX tells the radio that it is a repeater. Nothing is ever sent |
| Bandwidth | FM | 12.5 kHz for public safety and business, 25 kHz for weather and older systems |
| RX Tone | FM | The CTCSS or DCS tone. With one set, only signals with that tone are heard |
| Squelch | FM | Blank uses the radio's default |
| Squelch | P25, NXDN | **Normal** plays every call on the NAC or RAN, **Selective** only your talk groups |
| Color Code, Timeslot | DMR | From the repeater's listing |
| NAC | P25 | Blank is 293, the usual one. F7E hears every NAC |
| RAN, CAN | NXDN, M17 | The access code of that mode |
| Trunk | NXDN | Follows an NXDN Type-C trunked system (experimental, not tried on a real one yet). RX MHz is then the site's control channel. **Group** plays the channel's talk group, **All groups** every one. It works on sites that announce a call's frequency, not on those that send only a channel number |
| Rate | NXDN | 4800 or 9600, from the listing. A new channel has 9600. With the wrong one you hear nothing |
| DG-ID | System Fusion | 0 plays every call, 1 to 99 only calls with that number |
| Talkgroup | DMR, P25, NXDN, trunked | The talk group to hear. On P25 and NXDN it counts only with **Squelch: Selective** |
| RX Group List | DMR, P25, trunked | More talk groups to hear |
| System | Trunked | Which trunked system it follows |
| Follow every group of the system | P25 trunked | All talk groups, instead of the list |
| Fire Tones, Speaker | FM, P25, DMR, NXDN | The departments this channel listens for, and whether it is quiet until one is paged ([chapter 9](09-scan-vfo.md#pages)) |
| Record its calls | FM, AM | Records the channel, once FM and AM have space ([chapter 8](08-recordings.md#fm-and-air-band-recordings)) |
| Hear everything | DMR | Every talk group, both time slots, any color code |
| Decode MDC IDs | FM | Shows MDC-1200 unit IDs |
| Zone Scan Skip, All-Channel Scan Skip | All | Leaves it out of those scans |
| Channel DMR ID | DMR, P25, NXDN | As the next row |
| Force Direct Mode (DMR, P25), No Beeps (DMR) | | Leave them as they are. They matter to a radio that transmits, except that a call to this ID counts as a call to you |
| Roaming Site | DMR, FM | The channel takes part in DMR roaming |
| Fallback channel | Trunked | Where the radio goes when it can't find the system. **P25 doesn't use it yet** |
| No Power Saving | All | The battery saver doesn't sleep on it |
| Use Fixed Location | All | The channel's position, used by **Nearby repeaters** |
| APRS Configuration | All | Not needed on a listen-only radio |

**A trunked channel has no frequency of its own.** The frequency in the table is the system's first control channel.

### Add a conventional channel

1. **Channels**, **Add**.
2. Choose the mode, type the name and the RX frequency.
3. Fill in the tone, NAC or color code. Without the right one you hear nothing.
4. **Save**. Then add it to a zone: a channel in no zone can't be reached with the zone keys.

## Zones

![Zones](img/cps-zones.webp)
![A zone's channels](img/cps-form-zone.webp)

The pencil opens a zone. Move channels in and out, and change their order. The order is the order on the radio. A zone holds 80 channels, and a channel can be in several zones.

The first zone is the one **Home zone** goes to. For zone following, a county's zone must hold a channel of that county's system.

## Scan lists

![Scan lists](img/cps-scan.webp)

A list holds up to 80 channels from any zones. On the radio, the list that scans is the first one that holds the current channel.

**Make it priority 1** or **2** has the radio check a channel more often during the scan. **Channel the radio is on** makes the channel you started from the priority. If both are the same channel, priority 2 does nothing.

Trunked P25 channels in a list are left out by the radio, unless **P25 trunked in scan** (**Radio**, **Scanning**) is on.
