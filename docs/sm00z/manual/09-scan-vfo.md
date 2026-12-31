<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 The sm00Z Authors -->

# 9. Scan, dual watch, pages and radio tools

## Scan

**OK**, **6** Tools, **1** Scan starts it. So does a key set to **Scan**. **Back** stops it.

- On a channel it scans the **scan list** that holds the channel. A channel in no list scans its zone. A key set to **Scan: list / zone** switches between the two.
- In the VFO it scans the band, or from **Scan low** to **Scan high** (in Tools while you're in the VFO).
- **Trunked P25 channels are left out,** unless you turn them on, below. A trunked channel already follows its whole system.
- **Started on a P25 trunked channel,** a scan stays on that system. It then also plays the talk groups of the zone's other channels for it.
- While it searches, the screen stays on the channel you started from.

| # during a scan | Does |
|---|---|
| **1** Skip channel for now | Leaves it out until the scan stops |
| **2** Stay here | Stops on this channel |
| **3** Always skip | Leaves it out of every scan, until you change that in the channel editor |

A scan list can have two priority channels, which are checked more often. Make scan lists in the CPS.

To leave a noisy channel out for good, press **#**, **3** while the scan is on it, set **Scan** to **Always skip** in its channel editor, or turn on **Zone Scan Skip** for it in the CPS.

### Scan settings

**Tools > Scan settings**, or **Scanning** in the CPS.

![Scan settings](img/radio-scan-settings.webp)

| Row | Default | What it does |
|---|---|---|
| Zones to Scan | None | [Several zones in one scan](#several-zones-in-one-scan) |
| Empty-channel dwell | 25 ms | The time on a quiet channel |
| Resume after call | 2 s | The wait after a call |
| P25 trunked in scan | Off | On: a zone scan also visits P25 trunked channels, about 1.5 seconds each. The round takes longer |
| Frequency scan | Fast | **Thorough** is slower and misses fewer weak signals |
| Monitor finds DMR sys | Off | On: Monitor Scan also stops on the control channel of a DMR system |

### Several zones in one scan

There are 8 sets of up to 32 zones. A scan then goes through all zones of the set in use.

1. **Tools > Scan settings > Zones to Scan.**
2. **OK** on the first row chooses what a scan covers: this zone, or one of the sets.
3. The other rows are the zones. **OK** takes one in or out.
4. Start the scan. It ends as any other.

P25 trunked systems in those zones take part, whatever the setting above says. The sets get their names in the CPS, on **Scanning**.

## Dual watch

The radio listens to two channels in turn. Trunked channels can't be used for it. Hold **SK2**, or press **\***, **7**.

![Dual watch](img/radio-home-dual.webp)

| Key | Does |
|---|---|
| **SK2** | The other side |
| **Up**, **Down**, knob | Changes the channel of the selected side |
| **#** | Its menu: select or change a side, stop |
| **Back** twice, within 2 seconds | Stops. The radio stays on the side you selected |

Scan and dual watch can't run together. **Settings > Listening > Dual watch delay** is how long it waits for an answer.

## Monitor

**SK1** on FM opens the squelch while you hold it. On a digital channel a press turns **digital monitor** on or off: you then hear every talk group, code and slot.

## Tone search

Finds the tone of an FM signal. Choose the channel, stop any scan, then **Tools > Tone search**. Choose CTCSS or DCS and wait for a signal. **Use for RX** puts the tone on the channel until you go to another one: save the channel to keep it. A DCS search can need a minute and a half of signal, and every search ends 2 minutes after you started it.

## FM radio

**OK**, **0** opens the FM radio for broadcast stations from 87.5 to 108 MHz.

![FM radio](img/radio-fm-radio.webp)

| Key | Does |
|---|---|
| **Up**, **Down**, knob | The next frequency |
| Digits | Type one: 981 is 98.1 MHz |
| **OK** | Your presets. **OK** on one plays it. Hold **OK** on one to remove it |
| Hold **OK** | Saves the station. Up to 20 |
| **Back** | Ends it. Your channel comes back |

If the station sends its name, a text, traffic news or an emergency message, they show. **Paused** means that something else took the receiver: **Up** or **Down** plays on. A scan or dual watch that was running ends and doesn't start again.

## Signal graph

**Tools > RSSI graph** draws the signal over time. **Up** and **Down** change the number of seconds. It helps to compare antennas and places.

![The signal graph](img/radio-rssi.webp)

## Spectrum: see what is on the air

**Tools > Spectrum** draws the signals around your frequency. Above is the last sweep, below the last 32, the newest on top. The radio follows no calls meanwhile. It starts when the channel is quiet and no scan runs.

![Spectrum](img/radio-spectrum.webp)

| Key | Does |
|---|---|
| **1** to **5** | The width: 125, 250, 375, 750 kHz or 1.5 MHz |
| **Up**, **Down** | Move the line. Over the edge the picture goes on |
| **0** | The line goes back to the strongest signal |
| **OK** | Listens there, with Monitor Scan. **Back** returns to the picture. In the air band and outside the normal bands it opens in the VFO instead |
| Hold **OK** | Opens the frequency in the VFO |

A sweep takes 1 to 3 seconds, so very short calls can fall through.

## Monitor Scan: find signals you don't know

*Experimental.*

**Tools > Monitor Scan** goes through a whole band and stops where it hears something. The radio follows nothing else meanwhile, trunked systems included.

1. Choose the **Band**, or type **Scan low** and **Scan high** in MHz. A smaller range is quicker.
2. **Frequency step** is usually 12.5 kHz. **RSSI threshold** is how strong a signal must be: -75 dBm stops on strong ones only, -95 dBm on weaker ones too. **Mode** can be all modes, FM, digital or CW.
3. **Start sweep.** It needs a quiet channel that isn't trunked or in the air band, and no scan. Otherwise the radio says "Sweep couldn't start". When it stops, it shows the frequency, the mode it found and what it could read, such as a talk group.

![Monitor Scan](img/radio-monitor-scan.webp)
![A signal found](img/radio-monitor-scan-hit.webp)

While it runs: **Pause**, **Skip frequency**, **Save as channel** and **Stop sweep**. **Save as channel** makes a receive-only channel out of what it stopped on; it works while a signal is held. Leaving the page ends the sweep and brings your channel back.

## Morse

*Experimental.*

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

## Pages

Fire and rescue departments are often called out with tones: two in a row, one long one, or touch tones. When a department in the codeplug is paged, the radio shows its name, sounds an alert and flashes red. The page goes on the [list of alerts](08-recordings.md#alerts).

![A fire tone page](img/radio-home-fire.webp)

Set departments up in the CPS, on **Fire Tones**, and choose which channels listen for them.

| Sent as | Heard on |
|---|---|
| Two tones, or one long one | FM, and P25 Phase 1 voice (experimental) |
| Touch tones | FM. DMR, NXDN and P25 Phase 2 voice (experimental), if the dispatcher's radio sends them as digits |

### Quiet until paged

A channel can keep the speaker silent until its page comes. In the CPS, on **Fire Tones**, choose for each channel under **Speaker**:

| Choice | |
|---|---|
| Always heard | Default |
| Quiet until paged (30 s) | After the page you hear the channel for 30 seconds, and to the end of a call |
| Quiet until paged (to a key) | After the page you hear it until you press a key |

- What comes in still shows on the screen, and is still recorded.
- Monitor (**SK1**) opens the speaker at any time.
- Emergency calls are always heard. On a trunked channel, so are talk groups with a priority.
- **Settings > Audio > Quiet until paged** set to **Off** makes every channel heard again.

### Learn the tones of your departments

Don't know a department's tones? Turn on **Settings > Audio > Learn pager tones**. The radio then keeps the tones it hears, with the channel and how often. Look at them in **Tools > Learned tones** or in the CPS, on **Fire Tones**, and give them a name: from then on they are a department, and page you on the channel where they were heard. Tones heard in the VFO don't. The radio keeps up to 16.

Tones heard in P25 voice are a little off. The CPS offers the closest standard ones.

## Pagers

*Experimental. Only while the page is open.*

**Tools > Pagers** shows messages of a pager network (POCSAG) on the FM channel in use.

![Pagers](img/radio-pagers.webp)

1. Go to the network's FM channel.
2. **Tools > Pagers**. The messages appear, the newest first. Nothing is kept when you leave the page.
3. **1** changes between all pagers and your own.

**Your own pagers:** name up to 32 numbers in the CPS, on **Alerts**. A message for one of them makes a sound and fills the screen, as long as **Tools > Pagers** is open.

> In the United States it's against the law to pass on pager messages that are meant for others. Know the rules where you are.

## MDC-1200

On FM channels set to show it, the caller's unit ID appears until 3 seconds after the transmission, with its name if the codeplug has one ([chapter 15](15-cps-talkgroups.md#mdc-units)).

## DMR roaming

For DMR repeaters that share a network. **Tools > 6 Roaming** has **Roam in this zone**, **Roam now**, **Lock to this site** and **Site survey**. The channels need a repeater's frequencies. P25 trunking doesn't use this: it finds its sites by itself.

A site is found by the signals it sends by itself. A repeater that only wakes when a radio calls it won't be found, because sm00Z never calls.
