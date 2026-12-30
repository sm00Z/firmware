<!-- SPDX-License-Identifier: GPL-3.0-or-later -->
<!-- Copyright (c) 2026 The sm00Z Authors -->
# Debugging log

What a P25 trunked system sent and what the radio did with it, kept on the data flash: to find out afterwards why a call was missed
or joined late. `CONFIG_TRACE_LOG`, not in the ready-made firmware. Settings > Advanced > Debugging log turns it on; it is off until
then. No sound is in it. Talk groups and radio IDs are.

| | |
|---|---|
| Code | `core/storage/tracelog.c` (the log), `core/p25/p25_follow.c` (what goes in) |
| Space | 128 KB from the end of the recordings' area (`trace_addr`, `trace_size` in the board's flash map): about 4,000 entries |
| Lasts | about 4 hours on a site with 500 calls an hour; the oldest 4 KB goes first |
| Cost | see [build-config.md](../build-config.md) |
| Needs | `CONFIG_P25_TRUNK`, `CONFIG_CALL_RECORD`, `CONFIG_CPS_FAST` |

## 1. Entries

A ring of sectors as the call log's (`core/storage/evring.h`), 32 bytes an entry: a number that counts up, a checksum, and 24 bytes:

| Bytes | |
|---|---|
| 4 | the radio's clock, ms since it was turned on |
| 1 | what it is, below |
| 1 | the signal, -dBm; 0 not known |
| 18 | its data |

Numbers are little endian. Octets of a message are as they were received.

| | What | Data |
|---|---|---|
| 1 | the log begins | UTC (4, 0 not known), entries lost before (2) |
| 2 | every 10 minutes | the same |
| 16 | a control channel's block | its 10 octets without the check and the "last block" bit, NAC (2) |
| 17 | a control channel's packet | its header's 10 octets, its data's 8 |
| 18 | the receiver is tuned | Hz (4), group or unit (4), what for (1): 0 control channel, 1 a group's call, 2 a call between radios, 3 our own, 4 a look at another site's control channel (a quarter second; whether it is stronger) |
| 19 | a call not followed | group (2), why (1): 1 encrypted, 2 a channel with slots, 3 its channel identifier not known, 4 out of range |
| 20 | a voice channel left | group (2), why (1): 0 the call was over, 1 encrypted, 2 for another call, 3 no voice at a look for a priority, 4 another group's, 5 silent |
| 21 | what a voice channel carried | NAC (2), how many in a row (2), kind (1): the data unit ID, LDU2 as LDU1; 64 and more: Phase 2's slot events (`P25_FOLLOW_SLOT_*`), the first one's clock (4) |
| 22 | every minute | blocks read (4), damaged (4), since the start |

A kind this list doesn't have is shown as it is by the CPS. A new protocol's entries get a range of their own.

What a site says all day is written once: a block that isn't about a call is compared with the 48 latest different ones. Calls
(opcodes 0 to 6, and a patch's) are written every time, and a call that goes on (opcodes 2, 3 and 6, repeated a few times a second)
once in 8 s. A call not followed is written when its group or the reason changes, as its
announcement is repeated twice a second.

## 2. Writing

The radio task puts an entry into a queue of 32 (`tracelog_put`), the housekeeping task writes it. While a call is recorded or heard,
nothing is erased ahead unless the sector is full. What finds the queue full is counted, and the next time entry says how many. A
restart loses what is queued, no more; an entry cut by a power-off is skipped.

## 3. Reading

The CPS reads it on the Recordings tab ([call-recording.md](call-recording.md) 9: requests 38 TRACE and 37 SET 4) and saves a text
file, one line an entry: time, signal, what it is. The words for blocks and packets are those of `tests/emulator/air.c`, which reads
the same site from a USB receiver, so the two can be laid side by side. It is cleared from the CPS only, or by a factory reset.

## 4. Tests

| Test | Covers |
|---|---|
| `tracelogTest` | the store: order, what is written once, a full queue, clearing, 59 power cuts |
| `radioCoreTestRec` | a call from its announcement to the way back (`trace_first_call`), and the computer's requests |
| `cpsSimCalls` with the editor's `tools/check_calls.mjs` | the CPS's code against this |
| the editor's `sm00z/qa/trace.mjs` | the page, with a radio that keeps a log and one that doesn't |
