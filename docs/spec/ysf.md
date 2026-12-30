<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 The RadioFoundry Authors -->
<!-- Copyright (c) 2026 The sm00Z Authors (receive only) -->

# System Fusion (YSF, C4FM), received

System Fusion's digital voice (C4FM, DN and VW) on the air interface ([air-interface.md](air-interface.md)): frames, calls
and the radio core's YSF mode. Switch: `CONFIG_YSF` ([build-config.md](../build-config.md)); it needs `CONFIG_P25`,
`CONFIG_DMR` and `CONFIG_SUBTONE`. The codeplug's records: [ysf-codeplug.md](ysf-codeplug.md). Everything on the air, with
the published standard, what it leaves out and what was measured: [ysf-air.md](ysf-air.md) and [ysf-app.md](ysf-app.md).

The frame codec, the call layer, the engine and the receive options are RadioFoundry's. **This firmware only receives:** no
part of it sends a frame, has a callsign or makes a radio ID. The frame builder in `ysf_call.c` is compiled into the host
tests alone (`YSF_HOST_TEST`), as the far end.

| Part | State |
|---|---|
| Frame codec: sync, FICH, header and terminator channels, DCH, VCH, VW voice frames, CSD3 (2, 3) | host tested |
| The call layer and the engine (4, 5): header and late entry, the DG-ID squelch | host tested |
| The radio core: mode, scan, Monitor Scan, the VFO's search, dual watch, pages, Home (5) | host tested |
| The receive options against noise, a narrowed band, tones and codes (5.4) | measured with simulated signals |
| V/D mode 1 (3.6) | received, host tested, not heard on air by RadioFoundry either |
| On air | not checked with this firmware |
| Rooms, Group Monitor, news, messages, pictures | not received (8) |

## 1. On air

| Item | Value |
|---|---|
| Channel | 12.5 kHz |
| Modulation | 4-level FSK, 4800 symbols/s (9600 bit/s) |
| Deviation | ±2700 Hz outer, ±900 Hz inner |
| Pulse | root raised cosine, roll-off 0.2 |
| Dibits | the air interface's: `01` +3, `00` +1, `10` -1, `11` -3 |
| Timing | continuous, 100 ms frames |

Bits are numbered from the most significant bit of a frame's first byte; a symbol is two bits, the first the higher.
Frame buffers hold the bits as they go on air, which is also the air interface's packed dibits.

## 2. The frame

One frame is 480 symbols (960 bits, 120 bytes, 100 ms):

| Symbols | Bytes | Part |
|---|---|---|
| 0-19 | 0-4 | Sync, `D4 71 C9 63 4D` |
| 20-119 | 5-29 | FICH (3.1) |
| 120-479 | 30-119 | Payload: five blocks of 72 symbols (144 bits) |

What a payload block holds depends on the FICH:

| Frame | Each block |
|---|---|
| Header, terminator | 36 symbols of CSD1, then 36 of CSD2 (3.2) |
| Communications, DN (DT 2) | 20 symbols of the DCH (3.2), then 52 of one VCH (3.4) |
| Communications, V/D mode 1 (DT 0) | 36 symbols of the DCH (3.6), then 36 of one voice frame |
| Communications, VW (DT 3) | one full-rate voice frame (3.5); in the first one, CSD3 over blocks 0-2 and voice in 3 and 4 |

## 3. Channels

### 3.1 FICH

Four octets of fields, a CRC-16 (3.2) over them, as four 12-bit words each in an extended Golay(24,12) code (the
generator `0xC75`, systematic, the overall parity bit last: the code DMR's voice frames use for their first word).
The 96 bits and four zero tail bits go through the convolutional code (3.2), and the 200 coded bits are interleaved
as a data channel of 5 columns, into symbols 20-119 in order.

| Octet | Bits | Field |
|---|---|---|
| 0 | 7-6 | FI: 0 header, 1 communications, 2 terminator, 3 test |
| 0 | 5-4 | CS: callsign information. Every radio heard sends 2 |
| 0 | 3-2 | CM: call mode. 1 with a destination of `*****` and the radio ID (4.2) |
| 0 | 1-0 | BN: block number (data mode) |
| 1 | 7-6 | BT: block total (data mode) |
| 1 | 5-3 | FN: frame number in the DCH cycle |
| 1 | 2-0 | FT: the cycle's last FN. We send 6 in DN: FN 0-6, or 7 with a position (5.6) |
| 2 | 6 | DEV: narrow deviation. 0 |
| 2 | 5-3 | MR: message route. 0 direct (radios also send it to a repeater), 1 from a repeater with its uplink idle, 2 with it busy |
| 2 | 2 | VoIP |
| 2 | 1-0 | DT: 0 V/D mode 1, 1 data at full rate, 2 V/D mode 2 (DN), 3 voice at full rate (VW) |
| 3 | 7 | SQL: 0 the squelch code (the DG-ID) is enabled, 1 disabled, by the standard. Every radio heard sends 0 |
| 3 | 6-0 | DG-ID, 0-127 (radios use 0-99) |

A receiver takes a frame only when all four Golay words decode and the CRC holds: that also confirms the 20-symbol
sync, which turns up in noise and payload.

### 3.2 Data channels: CRC, code, interleaving

The header's two long channels (CSD1, CSD2) and the DN data channel (DCH) are coded alike:

1. The content (20 bytes for a CSD, 10 for the DCH) is whitened (3.3).
2. A CRC-16 over the whitened bytes is appended, high byte first: polynomial x^16 + x^12 + x^5 + 1, the register
   cleared at the start, the result inverted. Its check value over the ASCII "123456789" is `0xCE3C`.
3. Four zero tail bits follow, and the whole goes through the convolutional code: rate 1/2, constraint length 5,
   G1 = 1 + D^3 + D^4, G2 = 1 + D + D^2 + D^4 (the code NXDN uses; `core/fec/conv.c`), G1's bit first.
4. The coded bits are interleaved two at a time (a dibit): coded dibit i goes to channel position
   (i mod c) x 20 + i / c, where c is the channel's column count.
5. The channel's positions are spread over the five payload blocks, 4 x c symbols in each, at the channel's offset in
   the block.

| Channel | Content | Input bits (with CRC and tail) | Columns | In each block |
|---|---|---|---|---|
| FICH | 4 octets | 48 + 48 Golay parity + 4 | 5 | (symbols 20-119 instead) |
| CSD1 | destination, source (10 bytes each) | 160 + 16 + 4 | 9 | symbols 0-35 |
| CSD2 | downlink, uplink | 160 + 16 + 4 | 9 | symbols 36-71 |
| DCH | 10 bytes, by FN (4.1) | 80 + 16 + 4 | 5 | symbols 0-19 |

The decoder is the shared soft-decision Viterbi decoder. A received symbol's soft value gives its two bits: the first
from its sign, the second from its size against the level between inner and outer.

### 3.3 Whitening

The content of the CSD, the DCH and the VCH is XORed with one sequence, from its first bit for each channel: the
outputs of x^9 + x^5 + 1, each the XOR of the outputs 5 and 9 before it, the first nine being 1 0 0 1 0 0 1 1 1. Its
first 160 bits:

```
93 D7 51 21 9C 2F 6C D0 EF 0F F8 3D F1 73 20 94 ED 1E 7C D8
```

### 3.4 Voice channel (VCH)

A VCH carries one 20 ms frame of the AMBE+2 vocoder at 2450 bit/s: 49 parameter bits, in the order DMR's voice
frames carry them (parameter bits 0-11 first; `core/dmr/ambe/ambeFec.h`). The same 49 bits go in both systems: only the
protection around them differs.

1. Parameter bits 0-26, each sent three times in a row (81 bits), then bits 27-48 once (22 bits), then a zero bit:
   104 bits.
2. Whitened (3.3).
3. Interleaved 26 rows by 4 columns: bit i goes to position (i mod 26) x 4 + i / 26.

Received, each of the 27 repeated bits is the sign of the sum of its three copies' soft values (the whitening
undone by turning a copy's sign); bits 27-48 have no protection. The 49 bits then go to the DMR side's voice path in
its 72-bit frame (`ambeFecEncode`), which carries them without loss either way.

### 3.5 VW

A VW voice frame is 20 ms of the full-rate vocoder (7200 bit/s with its code, the vocoder of P25 Phase 1): 88 bits, in
144 on air by P25's code ([p25.md](p25.md), `core/fec/imbe_frame.c`; the words, scrambling and interleaving are in
[ysf-air.md](ysf-air.md) 8). It is not whitened. The code never refuses a frame: it says how many bits it corrected,
and the decoder repeats the last good frame where that is too many ([p25.md](p25.md) 5).

CSD3 (the four remarks, 20 bytes: spaces, the radio ID last) is coded as a CSD (3.2), in one piece over symbols 0-179
of the payload; the next 36 symbols are zero bits.

### 3.6 V/D mode 1

The standard ([ysf-air.md](ysf-air.md) 9.4) gives each block 72 bits
of the DCH and one 72-bit voice frame.

| Channel | Rule |
|---|---|
| DCH | 20 bytes a frame, coded and placed as a header's CSD1 (3.2): symbols 0-35 of each block. By FN: 0 CSD1 (destination, source), 1 CSD2 (downlink, uplink), 2 CSD3 (the remarks, the radio ID last), 3 to 7 data in 20-byte units; FT 2 without data |
| Voice | Symbols 36-71 of each block: the AMBE+2 half-rate frame with the codec's own code (49 bits and 23), taken to be the DMR side's 72-bit frame as it is (`core/dmr/ambe/ambeFec.h`), not whitened: the standard whitens only DN's voice (3.4). It goes to the DMR side's voice path unchanged; its code is decoded only to count |

The standard says no more on the voice frame's layout, and no capture has it yet. `ysf.vd1_bits` and `ysf.vd1_bad`
tell on air: a strong V/D mode 1 signal with many would say the layout differs.

## 4. A DN or VW call

### 4.1 The transmission

| Part | Frames | Contents |
|---|---|---|
| Preamble | 100 ms | `0x77` (+3 -3 +3 -3): the receivers' level and timing reference |
| Header | 1 | FI 0, FN 0; CSD1 = destination and source, CSD2 = downlink and uplink |
| Communications | as long as PTT is held | FI 1, DT 2, FN 0, 1 ... 6, 0, 1 ... (with a position to 7); the DCH by FN, five VCH |
| Terminator | 1 | FI 2; the header's channels again |

The DCH cycle:

| FN | DCH content (10 bytes) |
|---|---|
| 0 | destination |
| 1 | source: the callsign, space padded |
| 2 | downlink: spaces |
| 3 | uplink: spaces |
| 4 | remarks 1-2: spaces |
| 5 | remarks 3-4: five spaces and the radio ID |
| 6 | the fixed block of 4.2 (FT 6) |
| 6, 7 | with a position: its message, 20 bytes (FT 7) |

A VW transmission differs in the frames between header and terminator (which carry DT 3, FN 0, FT 0):

| Frame | FN / FT | Contents |
|---|---|---|
| First | 0 / 1 | CSD3, two voice frames |
| Second | 1 / 1 | five voice frames |
| The rest | 0 / 0 | five voice frames |

### 4.2 The fields as commercial handhelds send them

A commercial portable's destination is `*****` and its radio ID (`*****K7Q2Z`), said by the FICH's CM = 1; the radio ID
comes again in remarks 3-4 (DCH FN 5: five spaces and the ID), for a receiver that missed the header. FN 6 is the radio's
data message ([ysf-app.md](ysf-app.md) 2), or, with FN 7, its position (5.6).

Received, the caller's radio ID comes from a destination that starts with `*****`, or from the last five characters of
remarks 3-4, whichever arrives first; five characters that aren't all letters (either case) or digits are no radio ID.

### 4.3 Receive

| Event | What the call layer does |
|---|---|
| Header | A new call (one already running ends: its terminator was lost); the callsigns from CSD1 |
| Communications frame, no call | A late entry: the call starts, its fields come from the DCH as the FNs pass |
| Communications frame | The DG-ID, DT and MR from the FICH; the DCH by FN (DN's or V/D mode 1's: 3.6); five voice frames if DT is 0, 2 or 3, else none (shown as not DN voice). A sender may switch between V/D mode 1 and 2 in a call: the call goes on, each frame read by its own DT. A VW frame with FN 0 and FT 1 is the first: CSD3 and two voice frames |
| A frame whose FICH fails | Taken as the communications frame due, for up to three in a row: its DCH as the next FN, its voice played. In VW it holds CSD3 only straight after the header: its place must not be taken by DN's count |
| Terminator | The callsigns from its CSD1 if none are known (a VW call joined late: nothing between the first frame and the terminator names the caller), then the call ends |
| Test frame (FI 3), any DT | Ignored: no call starts and its payload is not read; whether a frame whose FICH fails is placed stays as before it. Four in a row (400 ms) end a call, as a lost signal does |
| 400 ms without a sync | The call ends |

## 5. The radio core

| Item | Rule |
|---|---|
| Mode | `RADIO_MODE_YSF` (4): the board stays in its digital mode with its DMR stack stopped, as for P25 and NXDN. Offered where the board's air interface fits the profile (`radio_ysf_fits`) |
| Channels | A stored channel of kind 6 runs with its own receive DG-ID ([ysf-codeplug.md](ysf-codeplug.md)). The VFO, and a channel in YSF for now, hear every DG-ID |
| Memory | One air mode runs at a time, so the engine and the receive options' memory lie in memory another mode owns: P25's (`radio_p25_ysf_mem`) and the shared block of P25 or NXDN. In a build where the DMR vocoder lends P25's memory (one without call recordings) the engine has a block of its own, because DN's voice runs that vocoder at the same time |
| Voice | DN's through the DMR side's voice path, VW's through the full-rate one (5.5) |
| Scan, dual watch | As NXDN: a stop holds on a call it would play |
| Monitor Scan, the VFO's search | YSF is one of the modes tried. VW's call is heard at the search too |
| Pages | Touch tones and pager tones are looked for in DN's voice. A channel quiet until paged stays quiet for a VW call: no page is found in it |
| Recordings | A YSF call isn't recorded, as NXDN, M17 and D-STAR |

### 5.1 The DG-ID squelch

| Receive DG-ID | Played |
|---|---|
| 0 ("All") | every DN and VW call, whatever its DG-ID |
| 1-99 | DN and VW calls with that DG-ID only; the rest show as "Other DG-ID: not played" |

Monitor (hear all) plays every call, at once, also in the middle of one. The FM squelch doesn't gate YSF: a call starts on
the frame sync and a good FICH, so a weak signal is decoded whatever the squelch level, and noise never plays. The CTCSS or
DCS a repeater sends under C4FM is taken out (5.4). A data call shows as one from its callsign, with nothing to play.

### 5.3 Debug link

The `core` view names the mode (`ysf`), and op 31 with mode 4 sets it ([debuglink.md](debuglink.md)). There is no section of its
own; the counters are `radio_ysf_stats()`, for the host tests.

### 5.4 Receive through a repeater

A repeater's chain can cut the upper band of the 4FSK, and some repeaters send a CTCSS tone under C4FM
([ysf-air.md](ysf-air.md) 10). YSF's profile asks the soft modem for its equalizer, tone notch and DCS remover
(`AIR_RX_EQ | AIR_RX_TONE | AIR_RX_DCS`; `CONFIG_AIR_RX_ADAPT`, on with `CONFIG_YSF`), and the engine lends their memory for
its session. A board whose provider receives with its own demodulator ignores them. The soft modem's receive filter for YSF
is the pulse's own root raised cosine (roll-off 0.2) in place of a short average.

Simulated signals through the soft modem (`ysfSignalTest`, `airSoftmodemTestAdapt`), DN unless said:

| Signal | Before | With the option |
|---|---|---|
| Weak: noise 1200 against ±2700 Hz, frames heard | DN 64 %, VW 85 % | matched filter: DN 87 %, VW 96 % (about 1.8 dB) |
| Band narrowed to 2400 Hz, frames heard | 52 % | equalizer: 98.7 % |
| CTCSS 69.3 Hz under it, symbol errors | 1.48 % | notch: 1.12 % |
| CTCSS 127.3 Hz, symbol errors | 0.65 % | notch: 0.27 % |
| DCS, symbol errors | 17.7 % | remover: 7.1 % |

### 5.5 DN and VW

A call's DT says which vocoder plays it. Each path owns the PCM stream while it runs, so one is on at a time; the radio task
hands the stream over:

| When | What |
|---|---|
| The channel is taken | DN's path on |
| A call's header, or its first frame when joined late, is of the other kind | The stream moves at the radio task's next tick. The header comes 100 ms before the first voice, so nothing is lost; of a call joined late, the first frame's voice (100 ms) is |

### 5.6 Positions in DN calls

The message is [ysf-app.md](ysf-app.md) 3's (`core/ysf/ysf_pos.c`). VW carries none.

| | Rule |
|---|---|
| Received | FN 6 and the FN 7 after it, whole by the end and the sum, kinds `0x62` and `0x64` in voice, after an FN 1 (whose it is) in the same cycle. Either lost: the next cycle (800 ms). Another callsign inside a call (the last call's end was lost) drops the position |
| Shown | The distance and direction from the radio's own position, while the call is on. Without a position of its own nothing is shown |

The resolution is 0.01 minute (about 19 m).

## 6. The radio ID

Five letters and digits a System Fusion radio sends beside its callsign. It is read (4.2) and shown nowhere. This firmware has none.

## 8. Scope

Not received: Group Monitor, news, voice messages and pictures, room commands and their replies (they show as a data call),
the narrow deviation of FICH DEV 1 ([ysf-air.md](ysf-air.md) 2), which no radio was seen to send.
