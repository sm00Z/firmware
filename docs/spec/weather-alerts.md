<!-- SPDX-License-Identifier: GPL-3.0-or-later -->
<!-- Copyright (c) 2026 The sm00Z Authors -->
# Weather alerts

`CONFIG_WEATHER`. Reads the digital alerts of weather radio stations (SAME, Specific Area Message Encoding) and hears their 1050 Hz
warning alarm tone, from the FM receive audio. Code: `core/weather/same.c`. The event codes are in
`core/weather/same_events.c`. Test: `tests/host/sameTest.c`.

The decoder is this project's own work, from the public description of the signal: 47 CFR 11.31, and the National
Weather Service's pages.

## 1. The signal

| Item | Value |
|---|---|
| Modulation | Audio FSK, 520.83 bit/s, 1.92 ms a bit |
| 1 (mark) | 2083.3 Hz: four whole cycles a bit |
| 0 (space) | 1562.5 Hz: three whole cycles a bit |
| Character | 7-bit ASCII, lowest bit first, then a 0 |
| Preamble | 16 bytes 0xAB before every burst |
| Header | `ZCZC-ORG-EEE-PSSCCC+TTTT-JJJHHMM-LLLLLLLL-`, three bursts, 1 s apart |
| End | `NNNN`, three bursts, 1 s apart |
| Alarm tone | 1050 Hz for several seconds, after the header, not with every message |

| Field | Meaning |
|---|---|
| ORG | Originator: WXR, CIV, EAS, PEP. EAN is an old one |
| EEE | Event |
| PSSCCC | Location, up to 31, a dash before each. P: part of the county, 0 all of it. SS: state. CCC: county, 000 the whole state. 000000: the whole country |
| TTTT | How long it is valid, hours and minutes |
| JJJHHMM | Issued: day of the year, hour, minute, UTC |
| LLLLLLLL | The station, 8 characters |

There is no checksum. The three bursts are the only protection.

## 2. Input and output

The input is signed 16-bit audio at 8000 samples/s, in blocks of any size. `same_feed` stops at an event and returns
how many samples it took. The caller calls again with the rest.

| Event | When |
|---|---|
| `SAME_EV_MESSAGE` | A header was read, once for its three bursts. `d->u.msg` is valid until the next `same_feed` |
| `SAME_EV_END` | `NNNN` was heard, once for its three bursts, with or without a header before it |
| `SAME_EV_ALARM` | 1050 Hz has lasted 4 s, once for a tone |

A header sent again later is reported again, with `repeat` set. The station's name isn't compared: another station may
pass the message on. `same_reset` is for a change of channel and keeps what `repeat` needs.

## 3. The design

| Step | How |
|---|---|
| Front end | One oscillator at the bit clock. Four and three times its phase are the two tones. The sound is summed at both in eighths of a bit. The last eight are a bit |
| Preamble | At each of the 8 bit clocks the louder tone gives a bit. The last 64 bits are compared with the preamble; up to 14 may differ. The best match within 22 bits is taken |
| Alignment | 8 bits of the preamble. The tones are one cycle a bit apart, so the angle between them is the time to the real start of a bit, whatever the audio path does to both alike |
| Learning | 16 bits more: each tone's size and phase, and the noise at it while the other one sounds |
| Bits | Read coherently, with a figure for how likely each is (a log-likelihood ratio, in steps of 1.5 nats, at most 4). Phase, size, noise and clock are followed |
| Clicks | A bit in which neither tone is as learned says nothing. A gap in a burst doesn't end it |
| Bursts | ZCZC gives every character its place. The three bursts' figures are added there, 4 bits each |
| Reading | Each field takes the likeliest text its format allows |

Bits 5 and 6 are always opposite in this text, so a character has six figures. 247 characters take 741 bytes, the
largest part of the decoder. The message is written over them once it is read.

## 4. The evidence rule

The lead of the best text over the next best gives the chance that a choice is wrong. The chances add up over the
header. The station's name isn't counted: a character that isn't clear is `?`.

| Bursts | Reported when | `sure` |
|---|---|---|
| 1 | Every bit of it is clean and every character fits. No correction | `SAME_SURE_SINGLE` |
| 2, a third may come | The chance adds up to 0.4 % or less | `COMBINED` or `AGREED` |
| 2, no third came | 1.2 % or less | `COMBINED` or `AGREED` |
| 3 | 1.2 % or less | `COMBINED` or `AGREED` |

`SAME_SURE_AGREED`: every choice has a larger lead than one burst can give. `SAME_SURE_COMBINED`: some of it rests on
one burst. The figures are the decoder's own estimate, not a measured error rate (section 6).

A header is refused when:

- the originator isn't one of the five;
- a dash, a plus or a digit is missing, or strongly contradicted;
- the event isn't three capital letters. A code the list doesn't have must be at full strength in all its bits;
- the day isn't 1 to 366, the hour is above 23, the minute above 59, or the length isn't in quarter hours.

Bursts belong to one message when they come within two burst periods of the first. The end mark closes the message.

The alarm tone counts in blocks of 40 ms. In a block 1050 Hz must be a good part of the sound, and its phase must go
on as 1050 Hz does, within 6 Hz.

## 5. Cost

| | |
|---|---|
| RAM | 1040 bytes on a 32-bit CPU, the message included |
| Flash | 5.2 KB, without the event codes |
| Stack | 284 bytes at the deepest, when a header is read |

There is no 64-bit arithmetic. Reading a header with many locations is a short extra load, once or twice a message.

## 6. Measured

SNR: the tones' power over the power of white noise in 0 to 4000 Hz, before any filter. Eb/N0 is 8.9 dB more. Clock
errors up to 0.1 %. Made signals, 1000 messages with one location for each figure (`same_signal.h`).

| SNR, dB | 3 bursts | 2 bursts (the second lost) | 1 burst | 3 bursts, 300-3000 Hz, noise rising with frequency | Misread, of 4000 |
|---|---|---|---|---|---|
| -6 | 0 % | 0 % | 0 % | 5.8 % | 0 |
| -5 | 5.3 % | 0 % | 0 % | 34.2 % | 1 |
| -4 | 35.7 % | 0 % | 0 % | 70.2 % | 4 |
| -3 | 75.4 % | 1.3 % | 0 % | 91.2 % | 4 |
| -2 | 93 % | 14.7 % | 0 % | 98.2 % | 2 |
| -1 | 98.7 % | 52 % | 0 % | 99.6 % | 2 |
| 0 | 99.8 % | 78.8 % | 0 % | 99.9 % | 0 |
| 1 | 100 % | 93.4 % | 0 % | 100 % | 0 |
| 2 | 100 % | 98.6 % | 0 % | 100 % | 0 |
| 4 | 100 % | 99.9 % | 0.9 % | 100 % | 0 |
| 6 | 100 % | 99.9 % | 37.1 % | 100 % | 0 |
| 8 | 100 % | 100 % | 92.2 % | 100 % | 0 |
| 10 | 100 % | 100 % | 99.8 % | 100 % | 0 |

A message can be reported with a field misread near the lower end: see the last column. Two bursts with the same bit
wrong can't be told from a good header.

False reports in made sound, 40 hours (noise, speech-like sound with and without noise, music-like sound, random
full-scale squares, 8 hours each): none.

## 7. Limits

- Tested on made signals only, not on a station's recording.
- A burst needs about 12 of its 16 preamble bytes.
- A gap in each burst filled with noise nearly as loud as the tones is often not repaired: 5 of 20 in the test.
- With 1 bit in 100 turned over at full strength, 6 of 8 messages were read in the test.
- The end mark must come between two messages less than two burst periods apart. Without it they can be taken as one.
- A paging tone within 6 Hz of 1050 Hz that lasts 4 s is taken for the alarm tone.

## 8. In the radio

`core/weather/weather.c` (which channels, places and kinds), `core/radio/radio_sm.c` (`wx_feed`), `core/ui/ui_weather.c`.

The decoder runs while an FM channel on one of the seven weather frequencies (162.400 to 162.550 MHz, every 25 kHz) is
received, squelch open or not, and a scan isn't moving. One receiver: on any other channel nothing is listened for. It takes
the receive audio and the memory MDC-1200 IDs use elsewhere.

| Setting (code 16) | Told: screen and sound |
|---|---|
| Watches and warnings (0, the default) | those, and events of a kind not known |
| All (1) | every message, tests and statements too |
| Warnings only (2) | warnings and emergencies, and events of a kind not known |
| Off (3) | the decoder doesn't run |

- A message not told is still kept in the alerts ([alerts.md](alerts.md)), without a sound.
- With places in the codeplug (key 0x8106) only a message that covers one of them counts, and it carries that place's name.
  Another's is passed over whole, its alarm tone too. Without places every message counts, under its first place.
- A repeated message isn't told again.
- The alarm tone with no message read in the minute before is told as "Weather alarm tone": what it is for isn't known.
- It has a screen as every alert ([alerts.md](alerts.md) 5): the event large, its place under it. The sound is the one chosen for
  weather (alerts.md 3).

**Quiet until an alert** (Settings > Alerts > Quiet weather channel, code 17, off at first): while the decoder runs the speaker
is off, and the screen says so. An alert that is told opens it, to the message's end (`NNNN`) or for 3 minutes; so does the
alarm tone alone. A message for another place, or of a kind not told, leaves it shut, and so does a repeat of one already told.
Monitor opens the speaker at any time. With Weather alerts off, or on another channel, nothing is silenced.
