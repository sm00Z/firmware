<!-- SPDX-License-Identifier: GPL-3.0-or-later -->
<!-- Copyright (c) 2026 The sm00Z Authors -->

# Pages and quiet until paged

A channel can listen for up to 32 departments' pages: two tones, or one long tone (`core/mdc/firetone.h`, by N2UGS; the
codeplug area is described there). A page beeps, takes the screen and flashes the status LED.

Its screen, how long it is shown and its color are those of every alert ([alerts.md](alerts.md) 5).

## 1. Where pages are heard

| Channel | Switch | Audio |
|---|---|---|
| FM | `CONFIG_FIRE_TONES` | the receive audio, as MDC-1200 reads it |
| P25, conventional and trunked | `CONFIG_FIRE_VOICE` | the decoded voice (`voice_audio_tap`), at 8 kHz, before the speaker's gate and EQ |
| DMR and NXDN, conventional and trunked; P25 Phase 2 calls | `CONFIG_DTMF_VOICE` | none: touch tones only, read from the voice frames (section 3) |

A moving scan listens for none; it does once it stops on a signal. A recording played back is not listened to.

**P25.** The vocoder rebuilds a tone within about 1.4 % of its pitch, inside the decoder's 1.5 %. In a simulation of
the Phase 1 vocoder, clean reception, 59 of 60 pairs of Quick Call II tones were read and none as a pair 3 % away. Not
checked: weak signals, Phase 2 voice, real pages.

The audio callback runs the decoder there, above the radio task: it owns the decoder's state while the tap is set, and
the radio task takes it back before it loads another channel's departments.

## 2. Quiet until paged

Each watching channel's record has a byte for its speaker: 0 heard as any other channel (the default), 1
(`FIRETONE_MUTE_TIMED`) quiet until paged and again 30 s after, not while the call that is on lasts, 2
(`FIRETONE_MUTE_LATCH`) quiet until paged, then heard until a key is pressed.

The view's `fire.mute`:

| Value | Meaning |
|---|---|
| `RADIO_FIRE_OFF` | not quiet |
| `RADIO_FIRE_WAITS` | the speaker is off; what is received shows, with "Quiet until paged". A recording played there is heard |
| `RADIO_FIRE_OPEN`, `RADIO_FIRE_OPEN_KEY` | a page opened it, for a time or until a key |
| `RADIO_FIRE_PASS` | waits, but this digital call is heard, or Monitor opened the speaker |

- Monitor opens the speaker at any time. On a digital channel the key opens it together with hearing every talk group
  (`fire_key`), and a second press shuts both. Another channel makes this one quiet again.
- A DMR or NXDN channel is quiet only with a department paged by touch tones: with two-tone ones alone nothing could open
  it, and it is heard as any other. A private call to the radio's own DMR ID is heard as well.
- On a trunked channel only its own talk group is quiet: a priority talk group it follows is heard, and so is every
  emergency call. A channel that follows every group is quiet for all of them but emergencies.
- When the decoder can't run on the channel, the channel is heard: never silent for good.
- Calls are recorded as always: a call that was silent can be played later.
- Settings > Audio > Quiet until paged (`UI_SET_FIRE_QUIET`, on unless turned off) turned off makes every channel heard.
  Pages are still told.

## 3. Pages sent as touch tones (`CONFIG_DTMF_PAGES`)

A department can be paged by 1 to 8 touch tones instead: the same table and watch lists, the digits in the tones' place
(`FIRETONE_DTMF_MARK`, `core/mdc/firetone.h`). It gives the same screen, sound and quiet until paged. The receiver
(`core/dtmf/dtmf_rx.c`, by N2UGS) reads the FM receive audio beside MDC-1200, in the memory APRS lends.

| Rule | |
|---|---|
| A digit | about 40 ms of tone, then about 40 ms without |
| A page | the whole string equals the code; the string ends 600 ms after its last digit. "12345" doesn't page "1234" |
| P25 Phase 1 voice | not listened to: the vocoder doesn't keep two tones at once. A P25 channel with such departments only is heard as any other |
| A weather channel | the weather decoder has the memory: touch tones aren't read there, and don't keep it quiet |

**In digital voice (`CONFIG_DTMF_VOICE`, `core/dtmf/ambe_digits.c`).** The AMBE+2 vocoder of DMR, NXDN and P25 Phase 2
sends a touch tone as a frame of its own, with the digit in it (TIA-102.BABA-1, chapter 7). Nothing is measured in the
audio, so a digit is right or not there.

| Bits of the 49 | |
|---|---|
| 0-5 | all 1: a tone frame |
| 12-19 | the tone: 128 to 143 are the digits 0-9, A-D, `*`, `#` |
| 20-23 | bits 12-15 again |

- Only bits the Golay code protects are read. In the test all of 100 pages came through with 2 wrong bits of 72 in every
  frame, 92 with 4; three hours of pure errors gave no string of two digits or more.
- One good frame is a digit. A good frame without a tone ends it; a lost or damaged one doesn't. The string ends after 30
  frames (600 ms) without a digit, or with the call.
- Every call the radio plays is read, whatever its talk group, before the speaker's gate. A call it doesn't play
  (encrypted, another talk group) isn't, nor a recording.
- It works only where the console or radio sends such frames. One that sends the tones' sound through the vocoder isn't
  understood.

Not checked with a real network's pages.

## 4. Tones learned (`CONFIG_TONE_LEARN`)

With Settings > Audio > Learn pager tones on (`UI_SET_TONE_LEARN`, off at first; also the first row of Tools > Learned
tones), the radio keeps the pages it hears on any FM or P25 channel that nobody entered, and touch tones in DMR and NXDN calls too. The fire tones' decoder gives
each block's pitch to the learner too (`core/mdc/tonelearn.c`); touch tones come from the same receiver as in 3.

| Kind | What counts |
|---|---|
| Two tones | A for 0.4 to 3.9 s and B for at least 0.8 s right after it, with up to 0.2 s between them |
| A single tone | at least 4 s, at most 25 s |
| Touch tones | 2 to 8 digits in one string. On FM, and in digital voice as in 3 |

- Pages in a row are told apart. A short tone ahead of a page isn't taken for its A. Alert tones up to 2.5 s, sirens,
  music, speech and noise gave none in the tests.
- Not learned: the departments the channel listens for already, the weather channels, AM, and anything while a scan
  moves, a recording plays, or APRS, Tools > Pagers, the boats or the aircraft have the receiver.
- In P25 the pitch is the vocoder's, within about 1.4 % (`LEARNED_F_VOICE`). It is kept as heard: the same page heard
  again comes out the same. The CPS names the nearest standard tones, as a guess.
- The tones don't say whose they are. The owner names them.

**What is kept** (`core/codeplug/learned_tones.c`): codeplug key 0x810B, up to 16 records of 24 bytes, little endian.

| Bytes | |
|---|---|
| 0-5 | tone A, tone B (0.1 Hz), their lengths (0.1 s), as a department's (`core/mdc/firetone.h`); touch tones too |
| 6 | 1: tones measured in P25 voice; never for touch tones, which are exact |
| 7 | times heard, 255 at most |
| 8-9 | the channel it was heard on, 0 the VFO |
| 10-12, 13 | the talk group (digital), 0 none; 0 |
| 14-23 | the name, 0 padded; empty: not named |

- The same page on the same channel is one record; its longest tones are kept. It is written the first three times, then
  every tenth page, for the flash's sake: up to nine are lost when the radio is turned off.
- Full, a new one takes the place of the unnamed one heard least. With 16 names nothing more is learned.
- One with a name is an alert on its channel, as a department of the table is, learning on or off, after the table's own
  and up to 32 together. One heard on the VFO isn't an alert.
- The fire tones' table isn't touched: it has one checksum over all of it, and a power cut while the radio wrote it would
  lose every department. The CPS can move a learned one into the table.
- The radio core leaves a page in one place (`radio_learned_tone`) and the UI task has it stored as a storage job. While
  the codeplug is another program's, nothing is kept.

Not checked with a real network's pages.

Tests: `toneLearnTest`, `dtmfRxTest`, `fireToneTest`, `aprsRadioFireTest`, `aprsRadioFireDtmfTest` (FM), `radioCoreTestP25Page` (P25, through the real vocoder; DMR and Phase 2 touch tones, quiet, Monitor), `ambeDigitsTest`, `uiFlowTestMdc`, `uiFlowTestStore`.
