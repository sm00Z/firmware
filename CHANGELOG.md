<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 The sm00Z Authors -->

# Changelog

What changed in each version of the sm00Z firmware, sm00Z CPS, sm00Z Rescue and the Android app, newest first. v3.6.9 is the first public version. The versions before
it were private, and their files are not published.

## v3.7.0 (2026-12-30)

The biggest update so far: more to listen to, an alert list, and a firmware you can put together yourself.

- P25 Phase 2 calls on trunked systems are heard, recorded and logged. Experimental.
- System Fusion (YSF) on ham repeaters, both kinds of voice. Motorola Capacity Plus, one site. Both experimental.
- Boats (AIS), aircraft's messages (ACARS) and pagers (POCSAG), each with a page under Tools. Experimental.
- An FM radio page with 20 presets, station names, texts and traffic news.
- Tools > Alerts keeps pages, P25 and DMR emergencies and US weather alerts. Each kind has its own sound, color and time on the screen.
- US weather alerts on the NOAA channels. After the update they are on for watches and warnings: Settings > Alerts. Experimental.
- Pages sent as touch tones, pages in digital voice, channels that stay quiet until their page, and pager tones the radio learns.
- One scan over several zones, P25 trunked channels in a scan, a spectrum page, and Monitor that opens a quiet P25 channel.
- FM and air band channels can be recorded. Off at first. Experimental.
- 10-codes, MGRS positions, miles and feet, a red theme for the night, softer key sounds, an APRS frequency of your own.
- A codeplug password for reading, writing or both. It replaces the CPS read PIN.
- A safe start after two crashes in a row, or by holding the lower side key while turning on.
- Build your own firmware: the CPS builds one with only the features you choose.
- sm00Z CPS: search everything, edit with one click, right-click menus, CHIRP files, RadioReference import of DMR trunked systems.
- Fixed: P25 calls announced while the radio is busy, or in packet form with their own channel numbers, are no longer missed.
- Fixed: clear DMR calls are no longer muted as encrypted, and a call on the other time slot is no longer played.
- Fixed: loud voices no longer close the FM squelch, and DCS opens sooner.
- Fixed: the codeplugs of two radios can no longer be mixed, and unsaved work is never replaced without asking.
- The radio's menus are in English and Spanish only. The CPS and the app keep all 12 languages.
- The APRS map follows the Units setting, metric at first. It always showed miles in the North America region.
- Lists from RadioReference and CHIRP bring in every mode the radio receives. AM, D-STAR, M17 and System Fusion channels were left out.
- The US cellular bands can no longer be tuned.
- Settings > Talk & listen is called Listening. The last 16 KB of the recordings' space now hold the list of boats.

## v3.6.10 (2026-12-27)

Better reception. The fixes come from RadioFoundry, the project sm00Z is built on.

- FM: on a channel with a tone, long transmissions no longer pull the receiver off frequency.
- DMR: strong signals no longer overload the receiver.
- P25 and NXDN: the start of a weak or disturbed call is found more often.
- P25 trunking: a dropout of up to 3 seconds no longer makes the radio search for the control channel. It was 1 second.
- DMR: a call that follows one cut off in the middle is no longer missed.
- DMR: a channel saved with the wide 25 kHz filter now works, and a disturbed call no longer raises a false emergency alert.
- P25 and NXDN: a channel that did not open at once is tried again every second.
- DMR Tier III: the radio remembers 16 neighbor sites. It was 4.
- RX past bands: the radio refuses what it cannot receive, 628 to 761 MHz and above 880 MHz. From 761 MHz up it hears better.
- Radios with the newer receiver chip: better P25 and NXDN reception. This was not tested on such a radio.
- A setting changed while the radio is very busy is no longer lost.
- sm00Z CPS and the app: What's new shows everything sm00Z can do on a first visit, and what changed after an update.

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
