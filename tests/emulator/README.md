<!-- SPDX-License-Identifier: GPL-3.0-or-later -->
<!-- Copyright (c) 2026 The sm00Z Authors -->

# Emulator: the real firmware image without a radio

The host tests compile the firmware's sources for the computer. The emulator runs the finished image instead, the file that is flashed:
its tasks, interrupts, timing, cache and flash times included. It finds what only shows there: calls joined late, a screen that holds the
radio up, a restart after a power cut.

```sh
make BOARD=dm32 VARIANT=scanner -j$(nproc)
(cd ../sm00Z-editor && node tools/data_memory.mjs example.bin /tmp/radio.bin)      # a codeplug as a radio's data memory
tests/emulator/run.py --memory /tmp/radio.bin
```

The last line of a run says how many calls were missed and joined late. The exit code is 1 when the firmware restarted or crashed.

| File | What it is |
|---|---|
| `run.py` | Builds the programs, makes the site and its signals, runs the image, counts the calls. `--help` lists the options |
| `emu.c` | The processor, its cache, and the parts of the chip and the board the scanner uses. Its options are at the top of the file |
| `listing.py` | Decodes the image for `emu.c`, with the toolchain's `objdump` |
| `site.c` | A made-up P25 Phase 1 trunked site as symbols, from the firmware's own encoders |
| `fusion.c` | System Fusion calls on one channel as symbols, from the frame builder of the host tests |
| `signal.c` | Symbols to the samples the RF chip gives, with noise, echo, fading and a duller or flatter sound path |
| `picture.c` | SSTV pictures as those samples |
| `arith.c`, `arith.py` | The emulator's own test: the same sums on the computer and on the emulated processor must give the same. Run it after any change to `emu.c`, with a build's ELF file: it names each instruction form that build uses and the test doesn't |
| `air.c` | Reads a recording of a real control channel, made with a USB receiver: its messages, and samples for `emu.c` |

Useful runs:

| For | Line |
|---|---|
| Voice long after its announcement | `--lead 2000 --pre 1` |
| Calls announced in packets with both channels | `--packets 1`, or `2` for packets and single blocks |
| Weak calls on a radio with a flat sound path | `--snr 7 --rolloff 0` |
| System Fusion, both voices, with a tone under them (a memory made with `data_memory.mjs … --fusion`) | `--fusion both --tone 127.3` |
| A variable of the firmware as it changes | `watch=adapt_view+2,2` |
| Random keys (they change the channel too: only restarts count) | `--runs 8 --seconds 240 monkey=1:5:0.35` |
| Power cuts inside flash writes | `cutw=8,40,1` |
| Pictures of the display | `shot=20:/tmp/home.ppm` |

An SSTV picture, for a firmware with `CONFIG_SSTV` (`run.py` leaves the programs and `image.dis` in its folder):

```sh
picture robot36.s16 20 3                                     # 14 seconds of a carrier, then the picture
emu image.dis image.bin radio.bin 60 key=3:green key=4:6 key=5:down ... key=9.4:green trace=1 \
    437550000:robot36.s16 shot=35:half.ppm shot=58:end.ppm    # Tools > SSTV pictures; the keys down to it depend on the features
```

`trace=1` ends with each task's share of the processor: 71 % idle during a Robot 36 picture.

## A real site

A made-up site only sends what its author thought of. A recording shows what a real one sends. With an RTL-SDR, tuned 100 kHz below
the control channel so that the receiver's own middle isn't on it (150.9 MHz here, for a channel on 151.0):

```sh
rtl_sdr -f 150900000 -s 960000 -g 30 -n $((960000*600)) site.iq
air site.iq 960000 100000 > messages.txt                     # the summary says how many Hz the receiver is off
air site.iq 960000 100468 samples.s16 300 > messages.txt     # ... taken out; samples from 300 seconds on
emu image.dis image.bin radio.bin 60 trace=2 151000000:samples.s16
```

`trace=2` prints every frequency the firmware tunes to: compare the times with those of the announcements in `messages.txt`. Do this
whenever a message is read that no recording has shown yet: the tests and the made-up site can share the code's mistake. A setting can
be turned on with `poke=T,ADDR,VALUE,1`, its address from the image's `.elf`.

Recordings are of real systems. They never go into the project, and nowhere else.

## What it can't say

- DMR and NXDN calls, and System Fusion's DN calls, are received and shown, but silent: their voice decoder is the maker's code and isn't in this project.
- The RF side is made up. How strong a signal must be on a real antenna, and what a real chip does near its limits, only a radio shows.
- GPS and USB aren't there. A codeplug transfer is tested by `tests/host/cpsSim*`.
- Times are close, not exact: the cache's size and what a miss costs were fitted to figures read on a radio.

Data memories hold a codeplug. Never commit one, and never commit one of a real area anywhere (SM00Z.md).
