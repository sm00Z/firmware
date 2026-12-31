<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 The sm00Z Authors -->

# sm00Z: every feature

**Receive-only scanner firmware for the Baofeng DM-32UV, with its programs for Windows and Android**

sm00Z is a fork of N2UGS Firmware and N2UGS CPS, built on RadioFoundry, Open25-DM32 (tylerwatt12), NXDN-P25-DM32 (lyra XE1POC) and RadioWorks (W2WFP).
It turns the DM-32UV into a listen-only monitor for P25 trunked systems on VHF and UHF, Phase 1 and Phase 2, and for conventional channels.

**Experimental** means: tested on a computer, not yet confirmed on real signals.
The ready-made firmware has everything below, except satellites, SSTV pictures and the debugging log. These three are only in a firmware you put together with [Build your own firmware](#17-build-your-own-firmware).
What changed in each version is in the changelog.

---

## 1. Receive-only by design

- **Nothing transmits.** Every transmit path is compiled out: PTT, talk permit, TX timeout, mic, signaling and PTT tones, DMR/P25/NXDN/M17 IDs, ARS and IP gateway.
- **No message sending.** The text composer, canned replies, DMR text send and APRS message send are removed. Received DMR and APRS messages show and can be deleted.
- **Names of callers:** contacts, ID ranges, the DMR ID database and talker alias.
- **Receive-only menus.** In Contacts, OK opens what you can do with a contact (priority, lock out, record its calls) instead of calling it. In Recent, OK opens the talk group's actions and # the caller's.

## 2. Frequencies and modes received

- **Made for** 136 to 174 and 400 to 480 MHz. Also FM broadcast (66 to 108, up to 88 MHz in narrow FM), the air band (108 to 136), 220 to 230 and 240 to 270 MHz.
- **RX past bands** (Settings > Advanced, off at first, experimental) adds 16 to 65, 174 to 400, 480 to 628, 761 to 824 and 849 to 869 MHz.
- **700 and 800 MHz are experimental.** Turn on RX past bands, and the radio tunes 761 to 824 and 849 to 869 MHz. It isn't made for these bands, so reception may be weak. No real system has been confirmed yet.
- **Weak UHF boost** (off at first, experimental): more gain from 600 to 900 MHz.
- **P25 Phase 1:** conventional and **trunked**. Includes the IMBE vocoder and emergency flag decode.
- **P25 Phase 2:** voice on trunked systems whose control channel is Phase 1, played, recorded and logged. Experimental.
- **DMR** (Tier II): voice, text messages, talker alias, GPS, emergency, roaming. **Hear everything** plays every talk group on a channel.
- **DMR trunking:** Tier III, Connect Plus, and Motorola Capacity Plus of one site (experimental).
- **NXDN:** conventional, 6.25 and 12.5 kHz. **Trunked** Type-C systems are experimental: they follow a site that announces each call's frequency.
- **M17, D-STAR:** experimental.
- **System Fusion (YSF):** both kinds of voice, DN and VW, the caller's name and position, DG-ID. Experimental.
- **FM:** sub-audible tones, tone scan, MDC1200 and fire tone decode.
- **AM:** air band.
- **Broadcast FM:** a page of its own with 20 presets, station names, texts and traffic news (RDS).
- **Pagers** (POCSAG), **boats** (AIS) and **aircraft's messages** (ACARS), each on its own page under Tools, and heard only while that page is open. Experimental.
- **Satellites:** the passes of up to 10 over the next 24 hours, worked out by the radio. It follows one with its shifting frequency, and can remind you before a pass. Experimental, only in a firmware of your own.
- **SSTV pictures,** in 10 formats, from an FM channel or a satellite. The last 10 stay on the radio. Experimental, only in a firmware of your own.
- **APRS:** receive over AFSK and DMR. The map, station list and GPS sky view all work.

## 3. P25 trunking

### Following systems
- **Control channels:** up to 250 per system, a plain frequency list.
- **Compact hunt lists:** statewide roaming systems can hold many sites as plain frequencies. The radio learns each site's neighbors over the air.
- **Lenient system identity** for listen-only systems.
  - Identity holds on any block.
  - A system-identity mismatch makes the radio hunt again.
- **Alternate-format trunking packets decoded:** network, RFSS and adjacent-site status.
- **Calls announced while the radio is busy** are remembered and taken when it is free.
- **Repeaters on several frequency plans:** calls in packet form, with their own channel numbers, are followed.
- **Simulcast correction:** a filter that adapts to the signal takes echoes out.
- **Roaming by signal level:** see below. Learned sites are refreshed per site, with up to 16 learned per system.
- **Hold after call:** 0, 1, 2, 3, 5 or 10 seconds, set per system. During it the radio follows no other call.
- **Wait for reply:** off, or 1 or 2.5 seconds on the call's frequency. Off takes new calls sooner.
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
  lost for a moment is looked at again after 10 seconds, and a move that turns out wrong is taken back at once. On a weak site (below -95 dBm
  for 4 seconds) it compares up to 6 others at once and goes to a clearly stronger one right away.
- **What it costs.** Each look takes about a quarter of a second, about 37 seconds an hour in the simulation. A call that starts in that moment can
  begin a little late, and a very short one can be missed. There is no look during a call or in the 3 seconds after.

### Talk groups
- **Talk groups followed per trunked channel:** up to 512, from its own receive list and up to 4 more. Or every talk group.
- **Talk group priority:** Priority 1, 2 and 3.
  - A higher-priority call takes over from a lower one.
  - Priority 1 calls are never interrupted.
- **Talk group lockout:** a locked-out talk group is skipped.
- **Hold talk group,** a key function: only this talk group is heard until you press it again.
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

## 4. Recordings, the call log and alerts

### Recordings

- **What it does.** Saves the P25 and DMR calls you hear, with the time, talk group, caller and site. When the space is full, the
  oldest calls make room. Each transmission is one recording. P25 Phase 2 calls are recorded too. Encrypted calls aren't, nor are NXDN, M17, D-STAR and System Fusion.
- **FM and air band channels** can be recorded, with a share of the space you choose. Off at first. Experimental.
- **How much fits.** About 3½ hours of P25 talk, or 5 hours of DMR. With a full APRS map on the radio, about 2½ and 4 hours.
- **Play it on the radio:** OK, **6** Tools, **3** Recordings, then OK on a call. **#** opens it, to lock or delete it.
- **Replay call,** a function for any side key, plays the newest recording. Pressed again, it stops.
- **What is recorded:** Settings > Listening > **Record calls**.

  | Choice | Records |
  |---|---|
  | All (default) | every P25 and DMR call played |
  | Priority only | P25 talk groups with a priority |
  | Manual | the talk groups you choose, and every emergency call |
  | Off | nothing. The call log goes on |

- **Choosing talk groups for Manual:** on the radio, **Record its calls** (in WaveX: Record calls) in a talk group's menu. In the editor, the **What to
  record** page. A choice counts in every zone.
- **Locked calls** are never overwritten. They can take up to half the space. **Priority 1 calls** stay one round longer than others.
- **While a recording plays,** only a Priority 1 call interrupts. Other calls are recorded silently.
- **What you hear comes first.** If the chip is ever too slow, the recording loses a piece, never the live call.
- **On the computer:** the editor's **Recordings** page plays calls, saves them as WAV files named by date and talk group, and locks
  or deletes them.

### Call log

- About the last 10,000 calls are kept while the radio is off, recorded or not. **OK**, **3** Recent opens it.
  So does typing **2 2 5 5** on Home and choosing **Call log**.
- The editor saves the log as a CSV file, which opens in Excel.

### Alerts

- **A list of alerts** (Tools > Alerts): pages, P25 and DMR emergencies and weather alerts, kept while the radio is off. A recorded call plays from it.
- **Each kind its own way:** how long it shows (15 seconds to 10 minutes, until closed, or not at all), its color, its sound, and a reminder every
  30 seconds, 1 or 5 minutes. Three sounds of your own come from the CPS.
- **US weather alerts:** the coded messages on the seven NOAA channels, while the radio is on one. All, watches and warnings (default), warnings only, or off.
  Up to 10 counties. The channel can stay silent until an alert. Experimental.
- **Pages:** two-tone, one long tone, and touch tones, on FM. In P25, DMR and NXDN voice: experimental.
- **Quiet until paged:** a channel stays silent until its page, then plays for 30 seconds or until a key.
- **Learned pager tones:** the radio keeps the tones it hears, and a name makes them a department. Off at first.

## 5. Home screen

- **On a P25 trunked channel**, the screen shows:
  - **The frequency in use:** "CC 155.4750" on the control channel, "VC …" during a call.
  - **Chips:** the site (SITE 1-39, FINDING, ROAMING, CONTROL or NO SITE), the call's priority (P1 red, P2 orange, P3 yellow), its phase (PHASE 1 or PHASE 2) and the signal in dBm.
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
| A P25 trunked channel **looking for its system** (no control channel yet, or lost) | **Amber**, steady |
| An **emergency** call (P25, DMR or NXDN) or a **fire tone page** | **Red, flashing** (¼ s on, ¼ s off) until 15 s after the last of it. This overrides everything else. |
| PTT pressed | Red and green for half a second. Nothing is sent |
| Settings > Display > Status LEDs > Scan amber | Also a short amber blink while scanning |
| Settings > Display > Status LEDs > Off | All off |

## 7. Scanning and listening

- **Zone and channel scanning**, with two priority channels per scan list.
- **Several zones in one scan:** 8 sets of up to 32 zones.
- **P25 trunked channels in a scan,** if you turn it on.
- **Frequency scan:** fast, or thorough for weak signals.
- **Scan skip,** a key function: leaves a channel out until the scan ends.
- **Monitor,** held or switched on and off with a key. It also opens the speaker on a quiet P25 channel.
- **Dual watch** of two channels that aren't trunked.
- **VFO:** tune any frequency by hand, copy a channel to it, save it as a channel, and scan a range you set.
- **VFO auto-detect:** finds FM, DMR, P25, NXDN, M17, D-STAR or System Fusion on a frequency by itself.
  - P25 is tried first and recognized by its frame headers, control channels included.
  - It can be turned on at power-up.
- **Recordings and Replay call:** see section 4.
- **Call log:** save a talk group or caller as a contact, set priority or lock out.
- **Emergency alerts:** P25 emergency calls raise an alert (and the LED above).
- **Fire tone decode:** see Alerts in section 4. A page also triggers the LED alert.
- **Spectrum:** the signals around a frequency, 125 kHz to 1.5 MHz wide, with the last 32 sweeps below.
- **10-codes** and what Code 1, 2 and 3 mean, looked up on the radio. Your area's own come from the CPS.
- **Search** in Contacts and lists: T9 letters, word starts and ID numbers.
- **Monitor Scan** (experimental): goes through a band, stops on signals, says what they are and saves them as channels.
- **Morse** (experimental): reads Morse from a signal switched on and off, such as someone tapping the transmit button, and from beeps sent as sound, such as a repeater's ID.
- **RSSI graph** (Tools: the signal over time) and **S meter**.
- **Tone search:** finds the CTCSS or DCS tone of an FM signal.
- **Nearby repeaters:** the nearest 16 channels that have a position.

## 8. Audio

- **Speaker EQ:** Flat, Warm, Bass boost, Clear voice, Bright, Low cut.
  - It applies to digital voice (P25, DMR) right away and is kept through power-off.
  - **Warm** is recommended for a less tinny sound.
  - Where: Settings > Audio, the first row.
- **Receive sensitivity:** Normal, Medium, Low or Local, to keep weak signals silent.
- **Digital receive level:** a fixed step, Auto up for quiet talkers, or Auto level for all.
- **Key sounds:** click, soft beep or beep, with their own pitch and volume, silent during calls if you like.

## 9. On-radio editing

- **Channel editor**, including air band AM channels. Every channel saves receive-only. A few rows that only matter to a transmitter remain (Own ID, TX contact, and Direct mode on DMR).
- **Zone editor.**
- **Contact editor.**
- **Programmable keys,** with only the functions a listen-only radio has.
- **Codeplug password:** six digits that protect reading, writing or both. A factory reset takes it off and erases the codeplug with it.
- **Startup PIN:** off until you set it. It keeps people from using the radio casually. It doesn't protect against someone with a cable and a computer. To remove a forgotten one, restore a full backup made before it was set.
- **Programming lock:** with a startup PIN set, a computer can read and write only after **Unlock programming** on the radio.
- **Radio settings** read from the codeplug, so the editor and the radio agree. A setting left as **Radio's own** isn't touched.

## 10. Clock, GPS and position

- **GPS clock,** set automatically. In North America with your position's time zone and daylight saving. Elsewhere the hour is estimated from your position, without daylight saving: set a fixed offset in the CPS.
- **GPS:** sky view, UTM and MGRS coordinates, APRS map.
- **Metric or imperial** units.
- **APRS:** a frequency of your own beside the region's, and its sound can be muted. A list of the stations heard, and weather balloons (iMet).

## 11. Display and look

- **Four display styles:** WaveX, Standard, Tactical and Modern, with smooth and large letters. A Simple Home, and a bright and a dark mode.
- **sm00Z name and start screen:** a small radio with headphones, and the name. About and the start screen show the version.
- **Four themes,** one of them red on black for the night.
- English and Spanish.

## 12. Reliability and diagnostics

- **Watchdog, crash log and crash screen.** (The crash report, which sends, is left out.)
- **Safe start:** after two crashes in a row the radio starts on a plain frequency. Or hold the lower side key while turning it on.
- **Battery warnings:** the first at 15%, or at the level you set (5 to 30%), then at each lower step of 25, 15, 10 and 5%.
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
| Sets of zones to scan | 8, of up to 32 zones |
| Fire tone departments | 255, and 32 for a channel |
| Learned pager tones | 16 |
| Broadcast FM presets | 20 |
| 10-codes of your own | 60 |
| Your own pagers | 32 |
| Weather alert places | 10 |
| Satellites (a firmware of your own) | 10 |
| SSTV pictures kept (a firmware of your own) | 10, or 7 with the biggest APRS map |

## 14. How long the memory chips last

**In short: longer than the radio.** With 8 hours of talk recorded every single day, the busiest part of the chip lasts about
120 years by its rating, or 47 in the worst case below.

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
| Call log | 9,728 calls for one erase | nearly 1 billion calls: 266 years at 10,000 calls a day |
| Remembered sites | 16 places in turn, at most every 10 minutes | 120 years with 6 hours of new sites every day |
| Settings, last zone and channel | 128 saves for one erase | 12 million changes: 70 years at 500 a day |
| Codeplug written from the computer | two copies in turn | 200,000 writes |
| Codeplug edited on the radio | the same block for the same item | 100,000 edits of one item: 27 years at 10 a day |
| Program chip | only when firmware is installed | 100,000 installs |

### See it on your radio

**Tools > 7 Diagnostics,** at the end of the list:

| Line | Means |
|---|---|
| `calls 8332KB erased 12x` | space for recordings, and rounds so far. The rating is 100,000 |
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

- **Windows desktop program** with an installer. It includes the whole site, so the flasher and guides work offline.
  - Picks the radio's USB port itself.
  - Runs as a single instance.
- **Layout:** Radio · Memory · Talk groups · Trunking · APRS · Calls · Check.
- **Radio pages:** Sound, Display, Buttons & keys, Listening (with VFO auto-detect), Alerts, Scanning, Power, Location & clock (with time zone), Start screen & name. No transmit settings anywhere.
- **Room:** 4,000 channels, 500 zones, 10,000 contacts, 100 scan lists, 250 receive lists of 256.
- **Trunking group:**
  - **Systems:** the control channel and compact hunt list editor, with a warning above the radio's limit;
  - **Talk groups followed** per channel;
  - **Priorities:** priority and lockout table with Priority 1 listed first, plus the timings (defaults 150 / 5000 / 250 ms, look from 50 ms).
- **Talk groups** listed under their network, grouped by the number their names start with. A receive list holds up to 256.
- **Scan lists:**
  - a Priority column;
  - "Make it priority 1/2" buttons;
  - one picker per priority;
  - a warning when P1 and P2 are the same.
- **Check > Room:** codeplug space use. **Problems** links straight to the page to fix, and warns about two contacts with the same ID.
- **Fire Tones** (with a chart of the Quick Call II tones, and the tones the radio learned), **ID Ranges**, **MDC units** and **DMR ID Database** pages.
- **What to record, Recordings** and **APRS Map** pages. On the Alerts and Listening pages: alert sounds of your own, weather counties, pagers and 10-codes.
- **Edits in the table itself:** one click opens a cell, a right-click has copy, paste, duplicate and delete.
- **Search:** channels, talk groups, zones, systems, settings and pages from one box (Ctrl+K).
- **Unsaved work** is never replaced without asking, and the codeplugs of two radios are never mixed.
- **Imports:** RadioReference pages (P25 and DMR systems, by category), CHIRP lists and UV-5R images, tables from CSV files, qdmr files (FM and DMR), and Baofeng's own codeplugs. A CSV table with fewer rows asks before it removes anything.
- **Removed:** DTMF contacts, WIRES-X rooms, and warnings that don't apply to a receive-only radio.
- **Converts older naming** automatically.
- **Flasher:** shows the sm00Z radio screens. Install and Update put on the sm00Z firmware that comes with the CPS. Any other firmware file can be picked by hand.
- **Recovery:** full backup, check and restore of the whole radio, a named folder for each radio, older backups added. sm00Z Rescue is the same on its own.
- **Android app:** the CPS, the flasher, Recovery and the recordings on a phone or tablet with Android 10 or later and a USB adapter (chapter 21 of the [manual](manual/)).
- **12 languages:** the CPS, sm00Z Rescue and the app. The translations were not checked by native speakers.
- **A cable pulled during a codeplug write does no harm:** a new codeplug is written beside the one in use and takes over only once it's complete and checked.
- **Byte-identical round trip:** reading a codeplug and writing it back changes nothing.

## 17. Build your own firmware

- **Choose what goes in,** in the CPS under Flasher. The Windows program builds the firmware on your computer, in a few seconds to a few minutes, depending on the computer.
- **Four starting points:** All-round, Public safety and business, Ham radio, Small and simple. A build code holds your choices.
- **It shows what fits:** the page estimates program space and memory as you choose. What is sure not to fit can't be chosen. If the finished firmware is too big after all, it says what to turn off.
- **The CPS follows:** what the firmware on the radio can't use is marked in the codeplug.
- **Without the Windows program** GitHub can build it for you.
- **Satellites and SSTV pictures:** choices only here. Both are experimental.
- **Debugging log:** a choice only here. It keeps what a P25 trunked system announced and what the radio did, without sound.

---

## Known limits

- **The volume knob can't wake the screen or show the volume.** The knob is wired to the audio amplifier, not the processor (confirmed with the knob test build).
- **Speaker EQ** applies to digital voice only, not to FM or AM.
- **A single search key** (e.g. 0) can match hundreds of contacts; the list shows the first 128. A second key narrows it.
- **Zone following follows coverage, not county lines.** Near a line the stronger site may be the neighbor's.
- **A listen-only radio can't make a site carry a talk group.** A far county's calls may not be on the site you hear.
- **DMR roaming** uses zones 1 to 80 only. A contact can name zones 1 to 255 only.
- **Private DMR texts between other people** are not shown.
- **The US cellular bands,** 824 to 849 and 869 to 894 MHz, can't be tuned.
- **P25 Phase 2** needs a better signal than Phase 1. Systems with a Phase 2 control channel aren't followed.
- **M17 voice** sounds rougher than it could.
- **Not yet confirmed on hardware:**
  - P25 Phase 2, System Fusion, M17, D-STAR and Capacity Plus;
  - weather alerts, pagers, boats and aircraft;
  - satellites and SSTV pictures;
  - reception past the radio's bands, 700 and 800 MHz trunked systems, and Weak UHF boost;
  - pages in digital voice, learned pager tones, and recording of FM and air band channels;
  - Monitor Scan and Morse;
  - received DMR text messages, and names from the DMR ID database and for MDC units;
  - Recovery in the Windows program, and leaving in the middle of a job;
  - zone following while driving;
  - "Priority / lock out" from the call log.
