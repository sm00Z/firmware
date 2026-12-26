<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 The sm00Z Authors -->

# 9. Scan, dual watch and FM tools

## Scan

**OK**, **6** Tools, **1** Scan starts it. So does a key set to **Scan**. **Back** stops it.

- On a channel it scans the **scan list** that holds the channel. A channel in no list scans its zone. A key set to **Scan: list / zone** switches between the two.
- In the VFO it scans the band, or from **Scan low** to **Scan high** (in Tools while you're in the VFO).
- **Trunked P25 channels are left out.** A trunked channel already follows its whole system.

| # during a scan | Does |
|---|---|
| **1** Skip channel for now | Leaves it out until the scan stops |
| **2** Stay here | Stops on this channel |

A scan list can have two priority channels, which are checked more often. Make scan lists in the CPS. **Zone scan speed** in Tools sets the time on an empty channel (25 ms) and the wait after a call (2 seconds).

To leave a noisy channel out for good, turn on **Zone Scan Skip** for it in the CPS.

## Dual watch

The radio listens to two channels in turn. Hold **SK2**, or press **\***, **7**.

![Dual watch](img/radio-home-dual.webp)

| Key | Does |
|---|---|
| **SK2** | The other side |
| **Up**, **Down**, knob | Changes the channel of the selected side |
| **#** | Its menu: select or change a side, stop |
| **Back** | Back to the first side. Again: stops |

Scan and dual watch can't run together. **Settings > Talk & listen > Dual watch delay** is how long it waits for an answer.

## Monitor

**SK1** on FM opens the squelch while you hold it. On a digital channel a press turns **digital monitor** on or off: you then hear every talk group, code and slot.

## Tone search

Finds the tone of an FM signal. Choose the channel, stop any scan, then **Tools > Tone search**. Choose CTCSS or DCS and wait for a signal. **Use for RX** puts the tone on the channel. A DCS search can need a minute and a half of signal.

## Signal graph

**Tools > RSSI graph** draws the signal over time. **Up** and **Down** change the number of seconds. It helps to compare antennas and places.

![The signal graph](img/radio-rssi.webp)

## Monitor Scan: find signals you don't know

*Experimental: not yet tried on a real radio.*

**Tools > Monitor Scan** goes through a whole band and stops where it hears something. The radio follows nothing else meanwhile, trunked systems included.

1. Choose the **Band**, or type **Scan low** and **Scan high** in MHz. A smaller range is quicker.
2. **Frequency step** is usually 12.5 kHz. **RSSI threshold** is how strong a signal must be: -75 dBm stops on strong ones only, -95 dBm on weaker ones too. **Mode** can be all modes, FM, digital or CW.
3. **Start sweep.** When it stops, it shows the frequency, the mode it found and what it could read, such as a talk group.

![Monitor Scan](img/radio-monitor-scan.webp)
![A signal found](img/radio-monitor-scan-hit.webp)

While it runs: **Pause**, **Skip frequency**, **Save as channel** and **Stop sweep**. **Save as channel** makes a receive-only channel out of what it stopped on; it works while a signal is held. Leaving the page ends the sweep and brings your channel back.

## Morse

*Experimental: not yet tried on a real radio.*

**Tools > Morse** turns Morse into letters. It reads both a signal switched on and off and beeps sent as sound, and finds out by itself which it is.

| How the Morse is sent | Can it read it? |
|---|---|
| Someone taps the transmit button of any FM radio | Yes, even without a word spoken |
| A ham beacon that switches its signal on and off | Yes |
| Beeps sent as sound, such as most repeaters' IDs | Yes, between 400 and 1400 Hz, when nobody talks over them |
| Taps through a repeater | No: the repeater stays on the air between them |

1. Go to a quiet FM channel, then **Tools > Morse**.
2. For taps, set **Speed** close to the sender's: for someone tapping by hand start with 5 words per minute. Beeps set their speed by themselves; the first letter or two can be wrong until then.
3. **Decode Morse** on. The letters appear at **Decoded text**. A letter tapped with uneven timing is left out. The signal must be -105 dBm or stronger.

On the frequency APRS listens on, only taps are read. While Morse decodes, fire tones and MDC-1200 IDs aren't.

![Morse](img/radio-morse.webp)

**Sidetone**, **Practice key** and the **Play** rows are for practice. They sound in this radio's speaker only.

## Fire tones and MDC-1200

**Fire tones.** When a department in the codeplug is paged with its two tones, the radio shows its name, sounds an alert and flashes red. Set departments up in the CPS, on **Fire Tones**. The channel must be FM and listen for them.

![A fire tone page](img/radio-home-fire.webp)

**MDC-1200.** On FM channels set to show it, the caller's unit ID appears for 3 seconds, with its name if the codeplug has one ([chapter 15](15-cps-talkgroups.md#mdc-units)).

## DMR roaming

For DMR repeaters that share a network. **Tools > 6 Roaming** has **Roam in this zone**, **Roam now**, **Lock to this site** and **Site survey**. The channels need a repeater's frequencies. P25 trunking doesn't use this: it finds its sites by itself.

A site is found by the signals it sends by itself. A repeater that only wakes when a radio calls it won't be found, because sm00Z never calls.
