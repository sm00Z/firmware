<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 The sm00Z Authors -->

# sm00Z: every feature

**Receive-only scanner firmware for the Baofeng DM-32UV, with its programs for Windows and Android**

sm00Z is a fork of N2UGS Firmware and N2UGS CPS, built on RadioFoundry, Open25-DM32 (tylerwatt12), NXDN-P25-DM32 (lyra XE1POC) and RadioWorks (W2WFP).
It turns the DM-32UV into a listen-only monitor for P25 Phase I trunked systems on VHF and UHF, and for conventional channels.
What changed in each version is in the changelog.

---

## 1. Receive-only by design

- **Nothing transmits.** Every transmit path is compiled out: PTT, talk permit, TX timeout, mic, signaling and PTT tones, DMR/P25/NXDN/M17 IDs, ARS and IP gateway.
- **No message sending.** The text composer, canned replies, DMR text send and APRS message send are removed. Received DMR and APRS messages show and can be deleted.
- **Names of callers:** contacts, ID ranges, the DMR ID database and talker alias.
- **Receive-only menus.** In Contacts and Recent, OK listens to the talk group; # opens its actions (priority, lock out, save as contact) instead of "call".

## 2. Modes received

- **P25 Phase I:** conventional and **trunked**. Includes the IMBE vocoder and emergency flag decode.
- **DMR** (Tier II): voice, text messages, talker alias, GPS, emergency, roaming.
- **NXDN, M17, D-STAR.**
- **FM:** sub-audible tones, tone scan, MDC1200 and fire tone decode.
- **AM:** air band.
- **Broadcast FM.**
- **APRS:** receive over AFSK and DMR. The map, station list and GPS sky view all work.

## 3. P25 trunking

### Following systems
- **Control channels:** up to 250 per system, a plain frequency list.
- **Compact hunt lists:** statewide roaming systems can hold many sites as plain frequencies. The radio learns each site's neighbors over the air.
- **Lenient system identity** for listen-only systems.
  - Identity holds on any block.
  - A system-identity mismatch makes the radio hunt again.
- **Alternate-format trunking packets decoded:** network, RFSS and adjacent-site status.
- **Roaming by signal level:** see below. Learned sites are refreshed per site, with up to 16 learned per system.
- **Hold after call:** 0, 1, 2, 3, 5 or 10 seconds, set per system.
- **Contact names shared across systems** on the same network.

### Finding and staying on a site

- **Zone following.** The radio goes to the zone of the county whose site it receives. Set it in Systems > **Zone follow** or in the
  editor: Off, Power-on (default), or Driving. In Driving it also changes later, after hearing another county for 30 seconds.
- **A zone picked by hand stays** and uses only that county's sites. Out of range, Home says "No Cedar site here".
- **Resume following** (first row of Zones, or a side key) hands the choice back to the radio. So does turning it off and on.
- **Remembered sites.** Up to 255 sites and neighbors are kept while the radio is off. The last one heard is tried first.
  Systems > **Remember sites** turns it off. Hold OK there to forget them all.
- **Quicker search.** Each frequency is tried once a pass, silent ones are left after 0.16 s, and a fair first site is compared
  with the others before the radio settles.
- **Emergency alerts name the caller** as soon as the call sends its ID. "No ID sent" replaces a caller of 0.
- **The strongest site.** At power-on the first site found is compared with up to 6 others. While on a site the radio looks at one other every
  25 seconds, or every 60 at -75 dBm or stronger, and moves only when that one is over 6 dB stronger, twice, 3 seconds apart. A site
  lost for a moment is looked at again after 10 seconds, and a move that turns out wrong is taken back at once.
- **What it costs.** Each look takes about a quarter of a second, about 37 seconds an hour in the simulation. A call that starts in that moment can
  begin a little late, and a very short one can be missed. There is no look during a call or in the 3 seconds after.

### Talk groups
- **Talk groups followed per trunked channel:** any number. A channel can follow extra shared receive lists as well as its own.
- **Talk group priority:** Priority 1, 2 and 3.
  - A higher-priority call takes over from a lower one.
  - Priority 1 calls are never interrupted.
- **Talk group lockout:** a locked-out talk group is never played.
- **Patched calls** (dispatcher patches and simulselects) of Priority 1 talk groups the channel follows are followed
  as those talk groups, at Priority 1. Up to 4 patches are remembered; protected supergroup calls are never played.
- **MDC-1200 units** and **DMR callers** have names too: from the MDC units page, and from the DMR ID database, which the CPS fills from RadioID.net.
- **Every talk group** on or off from the radio, at the end of a trunked channel's Talkgroups list.
- **Priority timing.** Defaults are set to interrupt as little as possible:
  - **Wait for a better call:** 150 ms after a grant.
  - **Check for a higher call:** every 5 s, or never.
  - **Look for:** 250 ms each check. The minimum is 50 ms.

### Managing trunking on the radio itself (Hub tiles 8 and 9)
- **Systems:** list the systems, add a new system, and per system:
  - rename it;
  - control channels: type the MHz (1509725 = 150.9725), OK to hunt one first, hold OK to remove;
  - hold after call;
  - its priorities;
  - **Add channel here:** creates a trunked channel for the system, following every talk group;
  - delete the system (its channels become plain receive channels).
- **Priority:** the three timings, then each system's talk groups. Set Priority 1/2/3, Lock out or No priority, or type a new TG number.
- **Priority / lock out from anywhere:** from Contacts, the call log or a talk group's actions. If you're not on a trunked channel, the radio asks which system first.
- **Same storage as the editor**, so reading the radio back into the editor shows every change made on the radio.
- **Fast:** each page reads the codeplug in one or two passes (about 3,600 flash reads with a statewide codeplug).

## 4. Recordings and the call log

### Recordings

- **What it does.** Saves the P25 and DMR calls you hear, with the time, talk group, caller and site. When the space is full, the
  oldest calls make room. Each transmission is one recording. FM and AM are not recorded, nor are encrypted calls.
- **How much fits.** About 3½ hours of P25 talk, or 5 hours of DMR. With a full APRS map on the radio, about 2½ and 4 hours.
- **Play it on the radio:** OK, **6** Tools, **3** Recordings, then OK on a call. **#** opens it, to lock or delete it.
- **Replay call,** a function for any side key, plays the newest recording. Pressed again, it stops.
- **What is recorded:** Settings > Talk & listen > **Record calls**.

  | Choice | Records |
  |---|---|
  | All (default) | every P25 and DMR call played |
  | Priority only | P25 talk groups with a priority |
  | Manual | the talk groups you choose, and every emergency call |
  | Off | nothing. The call log goes on |

- **Choosing talk groups for Manual:** on the radio, **Record its calls** in a talk group's menu. In the editor, the **What to
  record** page. A choice counts in every zone.
- **Locked calls** are never overwritten. They can take up to half the space. **Priority 1 calls** stay one round longer than others.
- **While a recording plays,** only a Priority 1 call interrupts. Other calls are recorded silently.
- **What you hear comes first.** If the chip is ever too slow, the recording loses a piece, never the live call.
- **On the computer:** the editor's **Recordings** page plays calls, saves them as WAV files named by date and talk group, and locks
  or deletes them.

### Call log

- About the last 10,000 calls are kept while the radio is off, recorded or not. Type **2 2 5 5** on Home and choose **Call log**. **OK**, **3** opens it
  too, until a DMR call is heard: from then on that key shows the last DMR callers.
- The editor saves the log as a CSV file, which opens in Excel.

## 5. Home screen

- **On a P25 trunked channel**, the screen shows:
  - **The frequency in use:** "CC 155.4750" on the control channel, "VC …" during a call.
  - **Chips:** the site (SITE 1-39, FINDING, ROAMING, CONTROL or NO SITE), the call's priority (P1 red, P2 orange, P3 yellow) and the signal in dBm; a purple **PATCH** chip on a patched call.
  - **A patched call:** the talk group's name, with "TG 201  PATCH 6001" under it (classic style: "Patch 6001 TG 201").
  - **During a call:** the talk group in large type, with its TG number and the talker's name or ID.
  - **Between calls:** "Listening" and the system's NAC.
    - The NAC is read from the control channel, so it shows as soon as the radio locks on and updates after roaming.
  - **Zone card's bottom line:** the last talker's **contact name** if it's in your contacts, otherwise "ID 1234567".
- **Time since the last call**, at the right of the zone card ("43s ago", "2m ago", "1h ago").
  - It counts from the end of the call.
  - It resets when you change channel, but not when a scan moves between channels.
- **Status bar:**
  - key lock is a padlock right after the clock;
  - no SITE text on a trunked Home, because the card shows the site;
  - menus show the tower icon alone.
- **A P25 channel set to any NAC (F7E)** shows the NAC heard.
- **Other channels** show channel, squelch, mode and the S meter as before.

## 6. Status LED (top of the radio)

| What's happening | LED |
|---|---|
| A call coming in | Green |
| A **Priority 1** call on a trunked channel | **Red**, in place of green |
| A trunked channel **looking for its system** (no control channel yet, or lost) | **Amber**, steady |
| An **emergency** call (P25, DMR or NXDN) or a **fire tone page** | **Red, flashing** (¼ s on, ¼ s off) until 15 s after the last of it. This overrides everything else. |
| Settings > Status LEDs > Off | All off |

## 7. Scanning and listening

- **Zone and channel scanning**, with two priority channels per scan list.
- **Dual watch.**
- **VFO auto-detect:** finds FM, DMR, P25, NXDN, M17 or D-STAR on a frequency by itself.
  - P25 is tried first and recognized by its frame headers, control channels included.
  - It can be turned on at power-up.
- **Recordings and Replay call:** see section 4.
- **Call log:** save a talk group or caller as a contact, set priority or lock out.
- **Emergency alerts:** P25 emergency calls raise an alert (and the LED above).
- **Fire tone decode:** two-tone pages, which also trigger the LED alert.
- **Search** in Contacts and lists: T9 letters, word starts and ID numbers.
- **Monitor Scan** (experimental): goes through a band, stops on signals, says what they are and saves them as channels.
- **Morse** (experimental): reads Morse from a signal switched on and off, such as someone tapping the transmit button, and from beeps sent as sound, such as a repeater's ID.
- **Signal graph** and **S meter**.

## 8. Audio

- **Speaker EQ:** Flat, Warm, Bass boost, Clear voice, Bright, Low cut.
  - It applies to digital voice (P25, DMR) right away and is kept through power-off.
  - **Warm** is recommended for a less tinny sound.
  - Where: Settings > Audio, the row before the last.
- **Receive sensitivity** setting.
- **Digital receive level trim.**

## 9. On-radio editing

- **Channel editor**, including air band AM channels. Every channel saves receive-only. A few rows that only matter to a transmitter remain (Own ID, Direct mode, Talk permit beeps, Talker alias).
- **Zone editor.**
- **Contact editor.**
- **Programmable keys,** with only the functions a listen-only radio has.
- **Startup PIN:** off until you set it. A forgotten one can only be removed with a full backup made before it was set.
- **Radio settings** read from the codeplug, so the editor and the radio agree. A setting left as **Radio's own** isn't touched.

## 10. Clock, GPS and position

- **GPS clock** in your position's time zone, with daylight saving, set automatically.
- **GPS:** sky view, UTM coordinates, APRS map.

## 11. Display and look

- **WaveX style** (W2 styles) on the 240×320 color screen, anti-aliased fonts and large fonts.
- **sm00Z name and start screen:** a small radio with headphones, and the name. About and the start screen show the version.
- English, Spanish, French and Italian.

## 12. Reliability and diagnostics

- **Watchdog, crash log and crash screen.** (The crash report, which sends, is left out.)
- **Diagnostics page** (Tools > Diagnostics): DMR and P25 trunking lines, roaming and priority state, and the least free memory.
- **Fast codeplug transfer:** skips blank blocks, sends only changed blocks, compressed, with power-cut safe writes.
- **Calibration kept** when flashing.
- Every task's stack memory is checked at build time, so a release can't ship with a screen that overruns it.

## 13. What fits

| | Limit |
|---|---|
| Channels | 4,000 |
| Zones | 500 |
| Contacts | 10,000 |
| Receive lists | 250 of 256 |
| Scan lists | 100 |
| Trunked systems | 128 |
| Control channels in a system | 250 |
| Talk groups with a priority, in a system | 256 |
| Locked-out talk groups, in a system | 128 |
| Talk groups a trunked channel follows | 512 |

## 14. How long the memory chips last

**In short: longer than the radio.** With 8 hours of talk recorded every single day, the busiest part of the chip lasts more than
100 years by its rating.

Flash memory wears a little each time a block is erased. Reading, listening and leaving the radio on don't wear it. Both kinds of
data chip found in this radio (GigaDevice and Puya) are rated for **100,000 erases of each block**, and for keeping data **20 years**.

### Recordings, which wear it most

Recordings go round the whole area, so every block wears alike. One round is one erase: about 3½ hours of P25 talk. These years were
measured with the radio's own recording code on a simulated chip that counts erases (P25, 5-second transmissions):

| Talk recorded, every day of the year | Normal | With a full APRS map | Map, and half the space locked |
|---|---|---|---|
| 24 hours, never a pause | 40 years | 30 years | 15 years |
| 8 hours | 120 years | 90 years | 47 years |
| 2 hours | over 400 years | over 300 years | about 190 years |

- It counts talk, not hours switched on. A channel that is busy a quarter of the time gives 2 hours of talk in 8 hours.
- Very short transmissions wear it about 15% faster. DMR wears it about 30% slower than P25.
- **To wear it less:** Record calls on Priority only, Manual or Off, and unlock calls you no longer need.

### Everything else

| What | Goes round | Lasts about |
|---|---|---|
| Call log | 10,240 calls for one erase | 1 billion calls: 280 years at 10,000 calls a day |
| Remembered sites | 16 places in turn, at most every 10 minutes | 120 years with 6 hours of new sites every day |
| Settings, last zone and channel | 128 saves for one erase | 12 million changes: 70 years at 500 a day |
| Codeplug written from the computer | two copies in turn | 200,000 writes |
| Codeplug edited on the radio | the same block for the same item | 100,000 edits of one item: 27 years at 10 a day |
| Program chip | only when firmware is installed | 100,000 installs |

### See it on your radio

**Tools > 7 Diagnostics,** at the end of the list:

| Line | Means |
|---|---|
| `calls 8348KB erased 12x` | space for recordings, and rounds so far. The rating is 100,000 |
| `lock 0KB bad 0 lost 0` | space locked, worn-out space, and pieces of voice lost. "bad" and "lost" should stay 0 |
| `log 5210 erased 0x` | calls in the log, and its rounds |
| `codeplug erased 3x` | about how often each copy was written |
| `flash errors 0` | should stay 0 |

To work out your own figure, read "erased" twice, 30 days apart. 100,000 divided by the difference is the months it lasts.

### If a block does wear out

A block that fails is skipped, and recording goes on with 4 KB less. It is counted under "bad". The rating is a promise, not a limit:
most blocks last longer.

**The 20 years** are for data that is never written again, such as the factory calibration and the bootloader. A full backup with sm00Z
Rescue, kept on two drives, is the safeguard for that.

## 15. The example codeplug (sm00Z-Example)

- **For looking around:** a trunked network of four counties and a roaming channel, conventional FM, P25 and DMR channels, priorities,
  talk groups followed and a scan list. Its names, identities and frequencies are made up, so it follows nothing real.
- **The seven NOAA weather channels** in it are real.
- **Your own codeplug** comes from the editor: import your system's page from RadioReference, or enter it by hand. The
  [manual](manual/) shows both.

## 16. sm00Z CPS, sm00Z Rescue and the Android app

- **Windows desktop program,** portable or installer. It includes the whole site, so the flasher and guides work offline.
  - Picks the radio's USB port itself.
  - Runs as a single instance.
- **Layout:** Radio · Memory · Talk groups · Trunking · APRS · Check.
- **Radio pages:** Sound, Display, Buttons & keys, Listening (with VFO auto-detect), Scanning, Power, Location & clock (with time zone), Start screen & name. No transmit settings anywhere.
- **Room:** 4,000 channels, 500 zones, 10,000 contacts, 100 scan lists, 250 receive lists of 256.
- **Trunking group:**
  - **Systems:** the control channel and compact hunt list editor, with a warning above the radio's limit;
  - **Talk groups followed** per channel;
  - **Priorities:** priority and lockout table with Priority 1 listed first, plus the timings (defaults 150 / 5000 / 250 ms, look from 50 ms).
- **Talk groups** listed under their network, grouped by the number their names start with. Receive lists can be any length, with a smart limit.
- **Scan lists:**
  - a Priority column;
  - "Make it priority 1/2" buttons;
  - one picker per priority;
  - a warning when P1 and P2 are the same.
- **Check > Room:** codeplug space use. **Problems** links straight to the page to fix, and warns about two contacts with the same ID.
- **MDC units** and **DMR ID Database** pages.
- **Removed:** DTMF contacts, WIRES-X rooms, System Fusion, and warnings that don't apply to a receive-only radio.
- **Converts older naming** automatically.
- **Flasher:** shows the sm00Z radio screens. Install and Update put on the sm00Z firmware that comes with the CPS. Any other firmware file can be picked by hand.
- **Recovery:** full backup, check and restore of the whole radio, a named folder for each radio, older backups added. sm00Z Rescue is the same on its own.
- **Android app:** the CPS, the flasher, Recovery and the recordings on a phone or tablet with Android 10 or later and a USB adapter (chapter 21 of the [manual](manual/)).
- **12 languages:** the CPS, sm00Z Rescue and the app. The translations were not checked by native speakers.
- **A cable pulled during a codeplug write does no harm:** a new codeplug is written beside the one in use and takes over only once it's complete and checked.
- **Byte-identical round trip:** reading a codeplug and writing it back changes nothing.

---

## Known limits

- **The volume knob can't wake the screen or show the volume.** The knob is wired to the audio amplifier, not the processor (confirmed with the knob test build).
- **Speaker EQ** applies to digital voice only, not to FM or AM.
- **A single search key** (e.g. 0) can match hundreds of contacts; the list shows the first 128. A second key narrows it.
- **Zone following follows coverage, not county lines.** Near a line the stronger site may be the neighbor's.
- **A listen-only radio can't make a site carry a talk group.** A far county's calls may not be on the site you hear.
- **DMR roaming** uses zones 1 to 80 only. A contact can name zones 1 to 255 only.
- **Private DMR texts between other people** are not shown.
- **The newest words** are in English in every language.
- **Not yet confirmed on hardware:**
  - Monitor Scan and Morse;
  - received DMR text messages, and names from the DMR ID database and for MDC units;
  - French and Italian on the radio;
  - Recovery in the Windows program, and leaving in the middle of a job;
  - zone following while driving;
  - "Set priority" from the call log.
