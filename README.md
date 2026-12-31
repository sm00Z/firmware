# sm00Z Scanner — receive-only firmware for the Baofeng DM-32UV

sm00Z Scanner turns the Baofeng DM-32UV into a **listen-only scanner** for **P25 trunked systems** on VHF and
UHF, Phase 1 (Phase 2 is experimental), and for conventional channels. It follows trunked systems, plays talk groups by priority, and lets you manage systems and
priorities right on the radio. **Nothing transmits**: every transmit path is removed from the build.

- **Download:** firmware, sm00Z CPS, sm00Z Rescue and the Android app are on the [Releases](https://github.com/sm00z/firmware/releases) page
- **Installing or updating, step by step:** [the install and update guide](docs/sm00z/install.md)
- **What it does:** [every feature](docs/sm00z/features.md)
- **Using it:** [the sm00Z Manual](docs/sm00z/manual/) explains everything, [the sm00Z guide](docs/sm00z/guide.md) is the short version
- **What changed in each version:** [CHANGELOG.md](CHANGELOG.md)
- **Who made it:** [NOTICE](NOTICE) names every project sm00Z is built from, with its license

| Repository | Holds |
|---|---|
| sm00z/firmware | This one: the radio's firmware, the manual and the guides |
| sm00z/cps | sm00Z CPS, the Windows program that installs the firmware and edits the codeplug, and sm00Z Rescue |
| sm00z/android | The Android app |
| sm00z/scanner | The website |

**After installing sm00Z the radio can't transmit,** not even in an emergency. Make a full backup first: it is the way back.

## Highlights

- **P25 trunking:** control channel hunting and roaming by signal level across a network's sites, talk groups followed per channel, Priority 1/2/3 and lockout, least-intrusive priority
  timing; patched calls (dispatcher patches and simulselects) of Priority 1 talk groups followed and marked PATCH.
- **On the radio:** add and edit systems, control channels and talk group priorities; set priority or lock out from
  Contacts, Recent or any call.
- **Call recording:** the P25 and DMR calls you hear, and FM and air band channels if you choose them, all of them or the talk groups you choose, played on the radio or saved on the
  computer; a call log of about 10,000 calls.
- **Zone following:** the radio goes to the zone of the site it hears.
- **Room:** 4,000 channels, 500 zones, 10,000 contacts, and codeplug writes that survive a pulled cable.
- **Home screen:** the talk group in large type, the talker's name, the site, the call's priority, the NAC, the
  last talker and the time since the last call.
- **Status LED:** red for a Priority 1 call, amber while finding the system, flashing red for an emergency call or a
  fire tone page.
- Also receives DMR with Tier III and Connect Plus, NXDN, FM (with MDC-1200 and fire tone decode), broadcast FM, AM air band and APRS.
  Experimental: Capacity Plus, M17, D-STAR, System Fusion, pagers, boats (AIS), aircraft's messages (ACARS), US weather alerts,
  and reception on 700 and 800 MHz. Satellites and SSTV pictures (experimental) come only in a firmware of your own.
- **Alerts:** pages, emergencies and US weather alerts in one list, each kind with its own sound and color.
- **A firmware of your own:** choose the features in sm00Z CPS, and it builds the image.

## Installing

Follow [the install and update guide](docs/sm00z/install.md). In short: open sm00Z CPS, make a full backup with **Recovery**, then **Flasher > Install**, or **Update** over an
older sm00Z. The firmware is inside the program: no file to pick. The radio keeps its calibration.

## Building

```sh
git submodule update --init                       # once after cloning
export PATH=$HOME/toolchains/csky-elf/bin:$PATH  # C-SKY GCC, see docs/dev/building.md
make BOARD=dm32 VARIANT=scanner
make BOARD=dm32 VARIANT=scanner stack-check
sm00z/release.sh v3.8.0 dist                      # a release: image, .json and checksums
python3 sm00z/make-source.py v3.8.0 dist          # its complete source, the kernel included
```

## Testing

Host tests need only a C compiler: `cd tests/host && make -s <name> && ./<name>`.

| Tests | What they cover |
|---|---|
| `uiFlowTest`, `uiFlowTestMenus`, `uiFlowTestStore`, `uiSignalToolsTest`, `keyassignRxTest` | Screens, menus and keys |
| `uiFlowTestScanner` | The screens as a listen-only radio has them. It counts the removed transmit flows as failures: `python3 sm00z/check-scanner-ui.py` compares them with the expected ones and must report 0 new |
| `radioCoreTestP25T`, `radioCoreTestP25TRx`, `radioCoreTestP25TStore`, `radioCoreTestRec`, `radioCoreTestMonitorCw`, `radioCoreTestW2` | The radio's core: trunking, recording, Monitor Scan and Morse |
| `p25TrunkTest`, `p25CodeplugTest`, `p25SitesTest`, `p25ZoneFollowTest`, `p25ZonesTest` | P25 trunking, sites and zones |
| `cpstoreTest`, `cpstoreUseTest`, `cpstoreFullTest`, `cpstoreOldTest`, `cpstoreSendTest`, `codeplugKvTest` | The codeplug's store, with power cuts at every step |
| `callhistTest`, `callrecTest`, `callrecTestFm`, `alertlogTest`, `tracelogTest` | The call log, the recordings, the alerts and the debugging log |
| `p25p2Test`, `radioCoreTestP25T2`, `ysfTest`, `ysfSignalTest`, `radioCoreTestModes`, `t3CapTest` | P25 Phase 2, System Fusion, all modes in one build, Capacity Plus |
| `sameTest`, `aisTest`, `acarsTest`, `fireToneTest`, `dtmfRxTest`, `ambeDigitsTest`, `toneLearnTest` | Weather alerts, boats, aircraft and pages |
| `tests/emulator/run.py` | The finished image itself, on an emulated processor ([README](tests/emulator/README.md)) |
| `mbeTest`, `mbeTestCosTab`, `cwToneTest`, `aprsRadioCwTest`, `tzTest` | Voice decoding, Morse, time zones |

`roamTest`, `nxdnEngineTest`, `gfxSplashTest` and `splitDuplexTest` fail, and `gfxTest`, `gfxTestZh`, `uiFlowTestDstar`, `uiFlowTestNxdnScrambler` and `uiFlowTestReplay` don't build. That is known.

`sm00z/sim-build.sh` builds the screen simulator, and `sm00z/make-screens.py` draws the manual's radio pictures with it.

## Credits and license

sm00Z is maintained by the sm00Z Authors. Most of it is the work of others, and it would not exist without them:

| Project | By | What sm00Z has from it |
|---|---|---|
| [RadioFoundry](https://github.com/radiofoundry/radiofoundry) | The RadioFoundry Authors (maintainers N4NQV and KM4BA) | The firmware everything is built on |
| [Open25-DM32](https://github.com/tylerwatt12/Open25-DM32) | tylerwatt12 | P25 on the DM-32UV |
| [NXDN-P25-DM32](https://github.com/donttellmeimcute/DM32-nxdn-p25) | lyra XE1POC | P25 and NXDN trunking, D-STAR, simulcast correction, AIS, ACARS and RDS |
| [RadioWorks](https://github.com/w2wfp/radioworks) | W2WFP | P25 Phase 2, the FM radio page, display styles, scan lists, audio settings |
| [N2UGS firmware](https://github.com/einsteine77/n2ugs-cps) | N2UGS | The version sm00Z was forked from: Connect Plus, MDC-1200, fire tones, the APRS map |

Also mbelib, DSD-FME, Codec 2, FreeRTOS and newlib. [NOTICE](NOTICE) lists them all. Upstream's README is kept as
[README-upstream.md](README-upstream.md).

sm00Z as a whole is licensed under the **GNU General Public License, version 3 or later** ([LICENSE](LICENSE)). Many files are under other
compatible licenses, much of RadioFoundry under MIT. Each names its own in its SPDX header; the texts are in [LICENSES](LICENSES). The
complete source of each release is the tag of the same name. There is no warranty.

sm00Z contains no AMBE codec and no Baofeng firmware. It is not affiliated with or endorsed by Baofeng, Motorola Solutions, DVSI,
RadioReference, or any project named here, and those projects don't support it. Listen only where receiving these
transmissions is legal for you.

sm00Z is developed with the help of AI coding tools.
