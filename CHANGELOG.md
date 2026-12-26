<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 The sm00Z Authors -->

# Changelog

What changed in each version of the sm00Z firmware, sm00Z CPS, sm00Z Rescue and the Android app, newest first. v3.6.9 is the first public version. The versions before
it were private, and their files are not published.

## v3.6.9 (2026-12-26)

The first public version: firmware, sm00Z CPS, sm00Z Rescue and the Android app. Earlier versions were private.

- One version number for everything.
- sm00Z for Android: the CPS, the flasher, Recovery and the recordings on a phone or tablet.
- The CPS, sm00Z Rescue and the app are in 12 languages. The translations were not checked by native speakers.
- A safer first installation: a checked backup is required, and the flasher stops at a radio it doesn't know.
- A guided start for the first channels, and step-by-step help for a radio that won't start.
- The programs can look for a newer version, if you allow it.
- The flasher installs sm00Z. Any other firmware file can be picked by hand.
- Morse is read from beeps too, not only from taps.

## v2.0.3 (2026-12-24)

Private test: firmware v2.0.3, sm00Z CPS 2.0.3.

- DMR text messages are received and shown, never answered.
- Callers get names from the DMR ID database and the MDC units page.
- New under Tools, both experimental: Monitor Scan and Morse.
- A startup PIN. French and Italian menus. Memory readings in Diagnostics.
- System Fusion (YSF) and menu rows only a transmitter uses are removed.

## v2.0.2 (2026-12-24)

sm00Z CPS 2.0.2, sm00Z Rescue 0.3.0. The firmware is v2.0.1, unchanged.

- Recovery, the full backup and restore, is in the program's menu.
- Each radio has its own backup folder with a name. Older backups can be added.
- The forms offer only what a listen-only radio uses.
- A complete manual under Guides. New texts and pictures on every page.
- The programs no longer send statistics to N2UGS.

## v2.0.1 (2026-12-24)

Firmware v2.0.1, sm00Z CPS 2.0.1.

- The radio stays on the strongest P25 site. It compares the sites after power-on, goes back to one it lost for a moment, and looks for a stronger one between calls.

## v2.0 (2026-12-23)

Firmware v2.0, sm00Z CPS 2.0.0, sm00Z Rescue 0.2.0.

- P25 and DMR calls are recorded, about 3½ hours of P25. A call log keeps about 10,000 calls.
- The zone can follow the site you hear. P25 sites are remembered while the radio is off.
- Room for 4,000 channels, 500 zones and 10,000 contacts.
- Nearly every setting can be made in the editor.
- A cable pulled during a codeplug write does no harm: the old codeplug stays in use.
- Move my codeplug brings a v1.2 radio over with one button.
- sm00Z Rescue: a full backup and restore of the radio.

## v1.2 (2026-12-20)

Firmware v1.2, sm00Z CPS 1.2.0.

- The flasher installs sm00Z by default. Other firmware is in a menu and marked as not sm00Z.

## v1.1.1 (2026-12-20)

sm00Z CPS 1.1.1. The firmware is v1.1, unchanged.

- The Windows program starts even when its port is taken.

## v1.1 (2026-12-20)

Firmware v1.1, sm00Z CPS 1.1.0.

- Patched calls of Priority 1 talkgroups are followed.
- Home shows the frequency in use on a trunked channel.
- Every talk group can be turned on from the radio.
- Fixes from RadioWorks, RadioFoundry and lyra XE1POC, and faster loading of trunked channels.

## v1.0 (2026-12-18)

Firmware v1.0, sm00Z CPS 1.0.0. The first version.

- Receive only: every way to transmit is left out of the firmware.
- P25 Phase 1 trunking with priorities 1 to 3, lockouts and roaming between sites.
- An editor without transmit settings, with the RadioReference import for P25 systems.

## Before sm00Z

sm00Z started from N2UGS Firmware cp29 and N2UGS CPS. Their earlier history is in [N2UGS's repository](https://github.com/einsteine77/n2ugs-cps).
