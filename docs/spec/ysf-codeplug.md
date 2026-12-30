<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 The RadioFoundry Authors -->
<!-- Copyright (c) 2026 The sm00Z Authors (receive only) -->

# System Fusion in the codeplug

The stored records of System Fusion (YSF) channels, on the generic layer of [channel-modes.md](channel-modes.md). The
firmware's codec is `core/ysf/ysf_codeplug.c` (`CONFIG_YSF`). The radio core runs a channel of kind 6 where the build has
`CONFIG_YSF` and the board's air interface carries YSF ([ysf.md](ysf.md) 5); elsewhere the channel is shown and kept, never
received ([channel-modes.md](channel-modes.md) 6).

| Id | Kind | System type |
|---|---|---|
| 6 | YSF | none |

RadioFoundry's own codeplugs use id 103 for the same block.

## 2. Channel (kind 6)

The tag ([channel-modes.md](channel-modes.md) 2): no system. The parameter block:

| Offset | Size | Field |
|---|---|---|
| 0 | 1 | Transmit DG-ID, 0-99. Kept, not used: this firmware only receives |
| 1 | 1 | Receive DG-ID, 0-99; 0 = every DG-ID. Above 99 reads as 0 |
| 2 | 1 | Flags. Bit 0: a transmitter sends VW, else DN. Kept, not used |

A zeroed block, a shorter one or none hears every DG-ID. DN and VW are both received whatever the flag says.

The base record carries the name, the receive frequency and the scan skip as any channel; its mode is the safe stand-in
(DMR, receive only). Contact, group list, color code and timeslot are kept, not read.

### 2.1 Writing from the radio

The channel editor's Mode row makes a channel YSF; its DG-ID row (All, 1 to 99) is the receive DG-ID. Saving writes the base
record, then a tag of kind 6 with the block; the transmit DG-ID and the flags already stored stay.

## 3. Sharing

A zone share carries the channel's tag as it is ([zone-share.md](zone-share.md) 4.2).
