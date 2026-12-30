<!-- SPDX-License-Identifier: GPL-3.0-or-later -->
<!-- Copyright (c) 2026 The sm00Z Authors -->
# Boats (AIS)

`CONFIG_AIS`: Tools > Boats lists the boats, shore stations and sea marks heard on the two marine data channels, and shows
them on a radar. Receive only. Tested with made-up signals, not yet with real boats: the page says "experimental". Not for
navigation: the list is incomplete and its positions can be old.

## 1. The signal

ITU-R M.1371: 161.975 and 162.025 MHz, 25 kHz, 9600 bit/s GMSK, NRZI (a change for each 0), HDLC frames: 24 alternating
bits, a flag, the message with its 16-bit check, a 0 put after five 1s, a flag. A boat sends on the two channels in turn,
every 2 to 10 s under way and every 3 minutes at anchor; its name every 6 minutes.

| Message | From | What is read |
|---|---|---|
| 1, 2, 3 | Ship (class A) | Position, speed, course, status |
| 4 | Shore station | Position |
| 5 | Ship | Name, call sign, type, destination |
| 18, 19 | Small boat (class B) | Position, speed, course; 19 also the name and type |
| 21 | Sea mark | Name, position |
| 24 | Small boat | Name; or type and call sign |

## 2. The receiver (`core/ais/ais_rx.h`)

From lyra XE1POC's DM32-nxdn-p25. It takes the discriminator's audio at 32 kHz, looks for the last 8 training bits and the
flag at five sampling instants of a bit, and takes the level between the two frequencies from them, so neither an offset nor
the audio's sign matters. A frame with a wrong check is dropped. In `tests/host/aisTest.c` it reads all positions at a
carrier 16 dB over the noise, two of three at 12 dB, and two minutes of noise give no message.

## 3. In the radio

| Part | How |
|---|---|
| Audio | `hal_afsk_t.rx_flat(32000)`: all of a 25 kHz channel, off the speaker. Where a board can't, the page says so |
| Memory | The APRS demodulator's, as for the pagers: the receiver and 24 stations. MDC-1200, two-tone pages, weather alerts and APRS wait meanwhile |
| Channels | 161.975 MHz first, then the other every 10 s, never in the middle of a message |
| The radio's own channel | Any, of any mode, or a VFO or a scan (which ends where it began). It is put back when the page closes, or before any other request but a sound or the volume. It is never saved |
| Battery saving | Waits, as does automatic power off |

`RREQ_HEARD` starts, stops and clears. `view.heard` is `RADIO_LIST_START` until whatever had the audio has let go of it; after 3 s
it is `RADIO_LIST_REFUSED`.

## 4. The list

The station heard last is first; a 25th takes the place of the one not heard for longest. It is kept from one time to the
next as the radio has it in memory (`core/storage/heardlog.c`), with `CONFIG_CALL_RECORD`:

| | |
|---|---|
| Where | `hal_flash_map_t.heard_addr`: two sectors for each kind of list, used in turn. Boats have the first two, aircraft the next two |
| When | As the page closes, and every 5 minutes while it is open, at a change of channel |
| The older one | Erased in the background, so keeping the list takes the time of writing 1.8 KB. The head is written last: a power cut leaves the list before |
| Read back | As the page opens. With the time known from the GPS both times, the ages are right and boats heard more than 12 hours ago are left out. Else they are "earlier", and the first to give up their place |

## 5. The screens

- The list: the name, or the number (MMSI) until the name is heard, with the distance and direction, or how long ago it was
  heard without our position. OK opens one, 1 the radar, # twice clears the list.
- One boat: what is known of it, speed in knots and in the units in use.
- The radar: our position in the middle, without one the boat heard last. It fits all of them until a zoom key is pressed.
  A line shows where a moving boat is heading. Blue is a ship, green a small boat, orange a sea mark, gray a shore station
  or a boat not heard for half an hour. The drawing is shared with the APRS map (`core/ui/ui_radar.c`).
