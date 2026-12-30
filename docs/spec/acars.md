<!-- SPDX-License-Identifier: GPL-3.0-or-later -->
<!-- Copyright (c) 2026 The sm00Z Authors -->
# Aircraft's messages (ACARS)

`CONFIG_ACARS`: Tools > Aircraft lists the short text messages between aircraft and the ground: positions, gates, times,
reports of the aircraft's own systems, link tests. Receive only. Tested with made-up signals and a short sample from a
radio, not yet with live traffic: the page says "experimental". Much of today's traffic has moved to other systems
(VDL Mode 2, satellites), which this doesn't receive.

## 1. The signal

ARINC 618: AM in the air band, 2400 bit/s MSK in the audio: half a cycle of 1200 Hz where the bit changes, a whole one of
2400 Hz where it doesn't. A block is 128 ones, the bit sync, `SYN SYN SOH`, then 7-bit characters with odd parity: the mode, the
aircraft's registration (7), the acknowledgment, the label (2), the block's own character, `STX`, the text (220 at most),
`ETX` or `ETB`, and a 16-bit check. A message from an aircraft (its block is a number) begins with a number of 4 and the flight
of 6 characters.

The channels, in the order key 1 goes through them. Which are in use differs by region and changes:

| MHz | Used |
|---|---|
| 131.550 | The first one, in most of the world |
| 130.025, 129.125, 130.450, 131.125 | North America |
| 131.725, 131.525, 131.825 | Europe |
| 131.450 | Japan |

## 2. The receiver (`core/acars/acars_rx.h`)

By lyra XE1POC (DM32-nxdn-p25). It takes AM's audio at 8 kHz and compares each bit with the one before at five phases; the best
one at the sync is followed. A block with one wrong parity or a wrong check is dropped, so nothing wrong is shown. In
`tests/host/acarsTest.c` it reads everything at a signal 12 dB over the noise and 25 of 40 at 10 dB; ten minutes of noise give
no message.

## 3. In the radio

The page works as the boats' ([ais.md](ais.md) 3), with one session for both (`heard_*` in `core/radio/radio_sm.c`):

| Part | How |
|---|---|
| Audio | `hal_afsk_t.rx_flat(8000)` on an AM channel: AM's own audio, off the speaker |
| Memory | The APRS demodulator's: the receiver and 1,740 bytes of messages, 7 of the longest or 40 short ones |
| Channel | One, the user's pick (key 1), kept with the list. The radio's own comes back when the page closes |
| Needs | A board that receives AM (`CAP_AM_RX`); else the tool isn't there |

## 4. The list

The latest is first and the oldest make room. A message that says the same as one in the list (aircraft repeat what isn't acknowledged)
is counted and moves to the front. Acknowledgments without a text are left out. It is kept as the boats' list is
([ais.md](ais.md) 4), for 12 hours at most.

## 5. The screens

- The list: the flight, or the aircraft's registration, or "Ground" for a message to all, and the text's beginning. OK opens it, 1 goes to the next
  channel, # twice clears the list.
- One message: the registration, the flight, how long ago, how many times; the channel and label; the text.
