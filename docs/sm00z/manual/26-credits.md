<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 The sm00Z Authors -->

# 26. Credits and licenses

sm00Z is maintained by the sm00Z Authors. Most of it is other people's work, and it would not exist without them. Thank you.

## The firmware

| Project | By | What sm00Z has from it | License |
|---|---|---|---|
| [RadioFoundry](https://github.com/radiofoundry/radiofoundry) | The RadioFoundry Authors; maintainers N4NQV and KM4BA | The base of everything: the radio, DMR, P25, NXDN, System Fusion, the screens, the calculation of satellite orbits | MIT |
| [Open25-DM32](https://github.com/tylerwatt12/Open25-DM32) | tylerwatt12 | P25 on the DM-32UV | MIT (GPL-3.0 at first) |
| [NXDN-P25-DM32](https://github.com/donttellmeimcute/DM32-nxdn-p25) | lyra XE1POC | P25 and NXDN trunking, D-STAR, P25 callers' names and positions, the correction for simulcast, the receivers of boats and aircraft, the pager receiver sm00Z's grew from, message layouts of Capacity Plus, station names, parts of the SSTV receiver, reception fixes, and the ideas for MGRS and the spectrum | GPL-3.0-or-later |
| [RadioWorks](https://github.com/w2wfp/radioworks) | W2WFP | P25 Phase 2, message layouts of Capacity Plus, the FM radio page, the safe start, display styles, scan lists, audio settings, the RadioReference importer | MIT |
| [N2UGS Firmware](https://github.com/einsteine77/n2ugs-cps) | N2UGS | The version sm00Z was forked from: Connect Plus, MDC-1200, fire tones, the touch tone receiver, a faster M17 decoder, the APRS map, zone colors | GPL-3.0-or-later |
| [mbelib](https://github.com/szechyjs/mbelib) | The mbelib author | The basis of the P25 and D-STAR voice decoders | ISC |
| [DSD-FME](https://github.com/lwvmobile/dsd-fme) | The DSD author and others | The bit order of D-STAR's voice frames | ISC |
| [sdrtrunk](https://github.com/DSheirer/sdrtrunk) | Dennis Sheirer | The message layouts of Connect Plus and of some P25 messages | GPL-3.0-or-later |
| [Codec 2](https://github.com/drowe67/codec2) | David Rowe and others | M17 voice | LGPL-2.1 |
| KISS FFT | Mark Borgerding | Part of Codec 2 | BSD-3-Clause |
| [FreeRTOS](https://www.freertos.org) | Amazon.com and others | The real-time kernel | MIT |
| newlib | Its authors | The C library | Several free licenses |
| JetBrains Mono, Spleen | JetBrains; Frederic Cambus | Fonts on the radio | OFL-1.1; BSD-2-Clause |

## The programs

| Project | By | Used in | License |
|---|---|---|---|
| RadioFoundry's editor and flasher | The RadioFoundry Authors | CPS, Rescue, app | MIT |
| [N2UGS CPS](https://github.com/einsteine77/n2ugs-cps) | N2UGS | The CPS sm00Z was forked from, and its design | MIT |
| [DM32 Web CPS & Flasher](https://github.com/donttellmeimcute/dm32-web-cps-flasher) | lyra XE1POC | The start of the Android app | MIT |
| [WaveX](https://github.com/uv32-wavex/wavex-dm32) | uv32-wavex | The look of the WaveX display style, drawn with other code | GPL-3.0 |
| [usb-serial-for-android](https://github.com/mik3y/usb-serial-for-android) | mik3y | The app's cable driver | MIT |
| Electron, Chromium | Their authors | The Windows programs | MIT, BSD and others |
| GCC, GNU Binutils, newlib | Their authors | The compiler in sm00Z CPS for Windows (Build your own firmware) | GPL-3.0-or-later; BSD and others |
| AndroidX, Kotlin | Google; JetBrains | The app | Apache-2.0 |
| Figtree, Geist, Roboto | Their authors | Fonts | OFL-1.1 |
| [OpenStreetMap](https://www.openstreetmap.org/copyright) | Its contributors | The data of maps you build | ODbL |
| [CelesTrak](https://celestrak.org) | T.S. Kelso | The orbit data you load for satellites | Public data, its own terms |

## sm00Z's own part

Listen-only operation, site memory and roaming by signal, zone following, priorities as they work now, patched calls, recordings and the call log, the list of alerts, weather alerts, learned pager tones, quiet until paged, the passes and following of satellites, most of the SSTV receiver, the builder of your own firmware, the larger codeplug and its safe writes, Recovery and Rescue, the pages for them in the editor, and the Android app's further work: Copyright (c) 2026 The sm00Z Authors.

## The license of the whole

sm00Z as a whole is free software under the **GNU General Public License, version 3 or later**. You may use, study, share and change it. If you share it, changed or not, you must pass on the same rights, the license, the credits and the source code. Many files are under other compatible licenses, named at the top of each. The texts are in the folder `LICENSES` of the source. There is **no warranty**.

The source code of this version is in the release's folder **Source**.

## Not included

sm00Z contains no AMBE voice codec, no Baofeng firmware and no keys. DMR, NXDN, P25 Phase 2 and System Fusion DN voice use the codec that is already in your own radio.

## Names

sm00Z is not affiliated with or endorsed by Baofeng, Motorola Solutions, DVSI, RadioReference, or any project named here. Their names are used only to say what sm00Z works with or comes from. The projects named here don't support sm00Z: please don't take questions about it to them.
