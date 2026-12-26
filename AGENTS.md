<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 The sm00Z Authors -->

# Notes for coding agents

sm00Z is a receive-only scanner firmware for the Baofeng DM-32UV: board `dm32`, variant `scanner`. The tree is a fork of N2UGS Firmware, which is built on RadioFoundry, and
still holds the other radios and the documents of those projects. [README.md](README.md) has the build and the tests, [NOTICE](NOTICE) the sources and licenses.

## Rules

1. **sm00Z only listens.** Never add or turn on a way to transmit.
2. **No hardware.** Don't write to a radio, a USB port or a phone unless the person you work for asks for exactly that.
3. **Never commit** a voice codec, Baofeng's firmware, keys, backups, memory dumps, codeplugs of real areas or recordings.
4. **Made-up data only** in tests, documents and pictures: the names of the example codeplug.
5. **Licenses.** GPL-3.0-compatible code only, with its source named. Keep every existing license and copyright line. New files get the header of their neighbors.
6. **Say what you didn't test.**
7. US English. Short sentences for people who are new to radios.

## This repository

- **Generic first.** `core/` includes no board or platform header. Chip drivers are in `drivers/`, processor code in `platform/`, a radio's wiring in `boards/<radio>/`. A radio is named only
  in its own files (`tools/check_generic.py`).
- **`CONFIG_RX_ONLY` stays on** in the scanner variant. What helps a listener stays, what only a transmitter uses goes.
- **Memory is tight.** After a change run `make BOARD=dm32 VARIANT=scanner stack-check`: every work area keeps at least 100 bytes free after its margin. New screen buffers are `static`.
- **Flash reads are slow.** Never walk the whole codeplug for each row of a list: the watchdog restarts the radio.
- **New behavior gets a host test** in `tests/host`, a fix the test that would have caught it. New screens get a flow in `uiFlowTest`.
- **Texts** a user reads go through `TR()` ([translating](docs/dev/translating.md)); then run `python3 tools/i18n.py --sync`.
- **Menus and settings:** `sm00z/menu-settings.py` reads them for the CPS, whose `tools/check_radio_settings.mjs` compares both sides.
- **Documents:** the manual is `docs/sm00z/manual/`. After a change to it run `python3 sm00z/make-guides.py --editor` with the repository sm00z/cps in a folder `cps` beside this one.
