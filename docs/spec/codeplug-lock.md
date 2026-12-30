<!-- SPDX-License-Identifier: GPL-3.0-or-later -->
<!-- Copyright (c) 2026 The sm00Z Authors -->
# The codeplug password

`CONFIG_CODEPLUG_LOCK` (needs `CONFIG_STARTUP_PIN` and `CONFIG_CPS_FAST`): six digits a computer has to send before it may
read the codeplug, write it, or either. The owner sets it on the radio: Settings > My radio > Codeplug password. It is the
"CPS read PIN" of earlier builds, which covered reading; a radio that has one keeps it, now covering both.

## 1. What it covers

| `settings_t.cp_lock` | Reading | Writing |
|---|---|---|
| 0 (an older record) or 3 | asks | asks |
| 1 | asks | free |
| 2 | free | asks |

Reading: the fast protocol's SUMS and READ, the recordings and the call log, the open-firmware protocol's `R`. Writing: every
other request that changes something, a recording's lock or removal included. Every other debug link command (memory, keys,
screenshots, the hand-over to the loader) needs both.

Always answered: PING, VERSION, INFO_CHIP, STORAGE INFO, the fast protocol's INFO, STATUS and ABORT, and the open-firmware
protocol's `C`, which restarts the radio. A firmware update takes that way and never needs the password.

The CPS compares with the radio before a write, so with 1 its writes ask too.

## 2. On the wire

VERSION has `cp_lock=` (the table above) while a password is set, and `programming_locked=1` while the radio isn't open.

The fast protocol's request 10 (`CPSF_OP_PIN_READ`: six ASCII digits, then INFO, SUMS, READ or a request for the
recordings) with the right digits opens the radio for everything, until it had no request for 60 s
(`SETTINGS_UNLOCK_MS`). A change of the password or what it covers, and any PIN screen on the radio, closes it at once.
Three wrong ones: the next 20 s are refused, whatever they hold.

The CPS keeps the digits while its connection is open and sends them again when the radio has closed.

## 3. Forgotten: the factory reset

With a password or the programming lock set, Settings > Advanced > Factory reset also erases what they protected, and says so
before. The order makes it safe against a power cut at any place (`settingsTest`):

1. `SETTINGS_LOCK_WIPE` is saved in `cp_lock`, and the radio restarts.
2. Before anything reads the codeplug, `storage_wipe` erases both copies of the store, the open-firmware codeplug with the ID
   database and the map, the native area, the recordings, the call log, the alerts and the site memory. The settings, the
   journal and the calibration stay. Up to 3 minutes, with a bar.
3. The settings go back to the defaults, and the password with them.

A power cut before 3 begins at 2 again. A sector that can't be erased: the password stays, and the radio starts as before.

## 4. What it doesn't do

The flash isn't encrypted. A loader started by the chip's boot ROM, which a cable and the power switch are enough for, copies
the whole memory whatever the firmware says.
