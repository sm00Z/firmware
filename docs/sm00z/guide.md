<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 The sm00Z Authors -->

# sm00Z guide

How to use a Baofeng DM-32UV with sm00Z v3.8.0, on the radio and in the editor. sm00Z only listens: nothing on it transmits.
Leave PTT alone: it sends nothing, but it stops a scan and the call you hear. This is the short version. The [sm00Z Manual](manual/) explains everything.

To install it, see the [install and update guide](install.md). Every feature is in the
[feature list](features.md).

## The keys

| Key | Press | Hold |
|---|---|---|
| **OK** (green) | Home: open the menu. In lists: open or choose | Save or make permanent |
| **Back** (red) | Back one step | Home |
| **Up**, **Down** | Home: next or previous channel. In lists: move | Repeat |
| **\*** | Quick settings | Home: lock the keys. Anywhere: unlock them |
| **#** | In lists: more actions. Home: the last caller | Home: pick the talk group to hear |
| **0** to **9** | Home: find a channel, zone, contact or setting. In the VFO: type a frequency. In menus: choose that row. In lists: search | Typing a name: the digit itself |
| **SK1** (below PTT) | Monitor | – |
| **SK2** (lower) | The other side, in dual watch | Dual watch |
| **P1**, **P2** | Home: previous zone, next zone. In menus: left, right | Home: the same |
| Channel knob | Next or previous channel | – |

The menu (**OK** on Home): **1** Contacts, **2** Messages, **3** Recent, **4** Zones, **5** Channels, **6** Tools,
**7** Settings, **8** Systems, **9** Priority, **0** FM radio.

## Buttons you can change

SK1, SK2, P1 and P2 each have a job for a press and one for a hold. Set them in the editor (**Buttons & keys**) or on the
radio (**Settings > Keys**). P1 and P2 do theirs on the Home screen only. In menus they stay left and right.

| Function | What it does |
|---|---|
| Default | The key's own job, from the table above |
| Nothing | Turns the key off |
| Monitor | FM: opens the squelch while held. Digital: hear every talk group on the channel, on or off. Press only, on SK1 or SK2 |
| Pick talk group | Trunked channel: the list of its talk groups, to hear only one. DMR channel: choose the talk group |
| Next zone, Prev zone | Changes the zone |
| Scan | Starts or stops the scan |
| Scan: list / zone | Scans the channel's scan list, or every channel of the zone |
| Key lock | Locks or unlocks the keys |
| Home zone | Goes to the codeplug's first zone |
| VFO/Channel | Goes to the VFO and back |
| Copy to VFO | Copies the channel to the VFO |
| Dual watch | Listens on two channels in turn, on or off |
| A/B | With dual watch on: changes which of the two is selected |
| TG name / number | Which one Home shows first |
| Replay call | Plays the newest recording, or stops it |
| Night mode | Dim red or green screen, on or off |
| Bright / Dark mode | Light or dark theme |
| APRS Map | Opens or closes the map. Without a map written from the editor it shows rings with the stations |
| Resume zone follow | After you picked a zone by hand: lets the radio follow the site again |
| Hold talk group | During a call: hears only that talk group. Again: all of them |
| Scan skip | Leaves the channel a scan stopped on out, until the scan ends |
| Monitor toggle | Monitor on, and off with the next press |

Power level, Emergency, Call back, Tone burst and WIRES-X are gone from both lists: they need a transmitter, or aren't in this
firmware. A key that had one now does its default job.

## Listening to a trunked system

1. Choose your county's zone and its **All** channel, or a roaming channel that has every site.
2. The radio looks for a site. **FINDING** turns into **SITE** and a number.
3. Home shows the talk group, who is talking, the call's priority and the signal.

**Priorities.** A Priority 1 call interrupts lower ones and turns the light red. Set them in **Priority** (menu, **9**), or from a call in the
[call log](#the-call-log): **OK** on it, **Priority / lock out**. In the editor: **Priorities**.

**Only one talk group.** Hold **#**, choose it, press **OK**. Choose **All talkgroups** to hear everything again.

**The strongest site.** The radio compares the sites when it starts and keeps looking for a stronger one between calls, so it goes back
by itself after a dropout. It needs a clearly stronger signal (over 6 dB), twice while the site it has is still good. That keeps it from jumping between two alike.

**Zone following.** The radio goes to the zone of the county whose site it hears. Set it in **Systems > Zone follow**:

| Setting | What it does |
|---|---|
| Off | You choose the zone |
| Power-on (default) | Once, a few seconds after it finds the first site |
| Driving | Also later, when it hears another county's site for 30 seconds |

A zone you pick by hand stays, and uses only that county's sites. **Zones > Resume following** goes back to automatic. So does
turning the radio off and on.

## Recordings

The radio records the P25 and DMR calls it plays. When it's full, it records over the oldest.

- **Play:** **OK**, **6** Tools, **3** Recordings, then **OK** on one. **#** opens it, to lock or delete it.
- **FM and air band channels** (experimental) are recorded only after you give them space and choose them ([manual](manual/), chapter 8).
- **What is recorded:** **Settings > Listening > Record calls**: All, Priority only, Manual, Off.
- **Manual:** you choose the talk groups, in the editor's **What to record**, or on the radio with **Record its calls** (in WaveX: Record calls)
  in a talk group's menu. Emergency calls are always recorded.
- **On the computer:** the editor's **Recordings** page plays them, saves them as WAV files, and saves the call log.

### The call log

About the last 10,000 P25 and DMR calls, recorded or not. **To open it:** **OK**, **3** Recent, or type **2 2 5 5** on Home.
**OK** on a call opens the talk group's actions, **#** the caller's.

**#** on Home opens the actions of the caller on the air now, P25 or DMR, or of the newest one in the call log with a radio ID.

### Text messages

DMR text messages to the channel's talk group, its RX group list or your radio's own DMR ID are shown and kept under **OK**, **2** Messages:
the last 4, until the radio is turned off. The radio never answers them.

## Alerts

**OK**, **6** Tools, **4** Alerts lists pages, P25 and DMR emergencies and US weather alerts. Each kind has its own sound, color and time on the screen, in
**Settings > Alerts**.

- **Weather alerts are on** for watches and warnings. They are heard only while the radio is on a NOAA weather channel. To turn them off:
  **Settings > Alerts > Weather alerts**.
- **Pages:** set your departments up in the editor, on **Fire Tones**. A channel can stay quiet until its page comes. Don't know the tones? Turn on
  **Settings > Audio > Learn pager tones**.

## More to listen to

| What | Where |
|---|---|
| Broadcast FM, with presets | **OK**, **0** |
| Pagers, Boats, Aircraft (experimental) | **OK**, **6** Tools. Heard only while their page is open |
| Satellites, SSTV pictures (experimental, only in a [firmware of your own](#a-firmware-of-your-own)) | **OK**, **6** Tools |
| The signals around a frequency | Tools, **Spectrum** |
| An unknown signal | Tools, **Monitor Scan** |
| Several zones in one scan | Tools, **Scan settings**, **Zones to Scan** |
| What 10-50 means | Tools, **5** 10-codes |

## Changing things with the editor

1. **Read from Radio.** Always do this first, so changes you made on the radio aren't lost.
2. Change what you want. **Problems** lists anything that isn't right.
3. **Save** a file on the computer. That's your copy.
4. **Write to Radio.** The radio uses it at once, without a restart.

The radio keeps working with the old codeplug until the new one is complete, so a pulled cable does no harm.

### Settings: the editor's or the radio's own

Nearly every setting can be made in the editor. Most start as **Radio's own** or **Not set**:

| In the editor | What happens when you write |
|---|---|
| Radio's own / Not set | The radio keeps whatever is set on it |
| A value | The radio takes it when you write. You can still change it on the radio. The next write that changes any of these settings sets all the values chosen here again |

Some are kept in the codeplug itself: **Display style**, the **buttons**, **Zone following**, **Remember P25 sites**, the priority timings and
the zones to scan. The radio writes its own changes into it, so read the radio before you write, and they stay as you had them.
**Home screen layout**, **Scan display**, **Clock time zone**, **VFO auto-detect at power up** and the color and brightness of **Night mode**
can only be set in the editor.

### Every setting in the editor

<!-- settings: written by sm00z/cps/tools/check_radio_settings.mjs --guide -->

**Sound**

| Setting | Choices |
|---|---|
| Speaker EQ | Flat, Clear voice, Bright, Bass boost, Warm, Low cut (digital voice only) |
| Call end tone | On, Off |
| Battery warning tone | On, Off |
| Key tones | On, Off |
| Key sound | Click, Soft beep, Beep |
| Key pitch | Low, Medium, High |
| Key volume | 0 to 10 |
| Keys in calls | On, Off |
| Tone volume | 0 to 10 |
| Scan stop tone | On, Off |
| Message / alert tones | On, Off |
| Digital RX level | Normal, Auto up, Auto level, or +12 to -18 dB |
| Quiet until paged | On, Off |
| Learn pager tones | On, Off |

**Display**

| Setting | Choices |
|---|---|
| Display style | Standard, Tactical, Modern, WaveX, and what it shows |
| Mode | Bright, Dark |
| Home screen layout | Standard, Simple |
| Night mode | Red or green, and how bright |
| Brightness | 10 to 100% |
| Backlight Dim/Off | 5 s / 20 s to Never |
| Theme | Dark, Light, High contrast, Red on black |
| Highlight color | Default, or one of 7 colors |
| Filled status bar | On, Off |
| Home text color | Default, or one of 7 colors |
| Large text | On, Off |
| Hint row | On, Off |
| Talkgroup name first | On, Off |
| Zone name on Home | On, Off |
| Scan channel number | On, Off |
| Hide second watch pane | On, Off |
| Units | Metric, Imperial |
| Status LEDs | Default, Amber while scanning, Off |
| Language | English, Español |

**Buttons & keys**

| Setting | Choices |
|---|---|
| SK1, SK2, P1, P2 | Press and hold (see above) |
| Up/Down on Home | Channel, Zone, Pick talk group |
| Auto key lock | Off, 30 s, 1 min, 5 min |
| Long press time | 400 to 1200 ms |
| Key repeat | 60 to 300 ms |

**Listening**

| Setting | Choices |
|---|---|
| Zone following | Off, At power-on, While driving |
| Remember P25 sites | On, Off |
| VFO auto-detect at power up | On, Off |
| Receive sensitivity | Normal, Medium, Low, Local |
| Default squelch | 0 to 9 |
| Monitor by default | On, Off |
| Record calls | All, Priority only, Manual, Off |
| Space for FM/AM | 0 to 100% |
| Wait for reply | Off, 1 s, 2.5 s |
| Show talker alias | On, Off |
| VFO step | Auto to 100 kHz |
| FM broadcast step | 200 kHz, 100 kHz |
| Dual watch delay | 0.5 s, 1 s, 1.5 s, 2 s, 3 s, 5 s |
| RX past bands | On, Off |
| Weak UHF boost | On, Off |
| APRS region | North America (144.39) to Brazil (145.57) |
| APRS frequency of your own | MHz, 0 for the region’s |
| Mute APRS sound | On, Off |
| DMR roaming: look for sites | Synced, Per site, Off |
| DMR roaming: beacon every | None to 10 min |
| DMR roaming: beacon length | 1 s to 10 s |
| Reply window | 0 to 30 s |

**Alerts**

| Setting | Choices |
|---|---|
| Show pages | Until closed, 15 s to 10 min, Off |
| Page sound | Standard, Off, 6 others, or 3 of your own |
| Page color | Default, or one of 10 colors |
| Show emergencies | Until closed, 15 s to 10 min, Off |
| Emergency tone | On, Off |
| Emergency sound | Standard, Off, 6 others, or 3 of your own |
| Emergency color | Default, or one of 10 colors |
| List all emergencies | On, Off |
| Weather alerts | Watches and warnings, All, Warnings only, Off |
| Quiet weather channel | On, Off |
| Show weather | Until closed, 15 s to 10 min, Off |
| Weather sound | Standard, Off, 6 others, or 3 of your own |
| Weather color | Default, or one of 10 colors |
| Show my pagers | Until closed, 15 s to 10 min, Off |
| Pager sound | Standard, Off, 6 others, or 3 of your own |
| Pager color | Default, or one of 10 colors |
| Repeat sound | Off, 30 s, 1 min, 5 min |

**Scanning**

| Setting | Choices |
|---|---|
| Scan display | Still, or each channel |
| Empty-channel dwell | 25 ms to 500 ms |
| Resume after call | 0 s to 10 s |
| P25 trunked in scan | On, Off |
| Frequency scan | Fast, Thorough |
| Monitor finds DMR systems | On, Off |
| VFO scan from | MHz, 0 for the whole band |
| VFO scan to | MHz, 0 for the whole band |

**Power**

| Setting | Choices |
|---|---|
| Battery saver | On, Off |
| Auto power off | Off, 30 min, 1 h, 2 h |
| Low battery warning | 5 to 30% |

**Location & clock**

| Setting | Choices |
|---|---|
| Clock time zone | Automatic, or a fixed offset |
| GPS | On, Off |
| Position source | Auto, GPS, Computer, Fixed |
| Fixed latitude | Degrees |
| Fixed longitude | Degrees |
| Position format | Degrees, Deg min sec, Grid, UTM, MGRS |

<!-- /settings -->

**Only on the radio:** the volume (the knob isn't readable by the firmware) the frequency trim (**Settings > Advanced**),
which belongs to one radio and must not be copied to another, and the startup PIN, codeplug password and Programming lock (**Settings > My radio**).

Rows that only matter to a transmitter, such as Talk permit tone, TX timeout and Mic gain, are in neither the radio's menus nor the editor.

## A firmware of your own

**Flasher > Build your own firmware**: check the features you want, and the Windows program makes the firmware. Most people don't need it: the ready-made one
has nearly everything. Satellites, SSTV pictures and the debugging log are only in a firmware of your own. Chapter 19 of the [manual](manual/) explains it.

## Recovery and full backup

Click **Recovery** at the top of sm00Z CPS. It saves everything on the radio (firmware, codeplug, settings, recordings and factory
calibration) and can restore it, even when the firmware doesn't start. The bootloader is saved too, but never written. **sm00Z Rescue** is the same page as a program of its own.
Both use the same backups, so use whichever you like.

| Button | What it does | Changes the radio? |
|---|---|---|
| Back up | Saves both memory chips. Up to about 25 minutes | No |
| Check | Compares the radio with a backup | No |
| Restore | Writes only what differs. With nothing different, there is nothing to restore, and it says so | Yes, after you confirm |

**Your radios.** Each radio has its own folder. Click **Rename** to call it something you know, such as Radio 1: the folder gets that name.

**Add older backups.** Pick a folder, and every full backup in it is found, matched to its radio and copied in. The originals stay
where they are. Backups of the firmware alone are listed as left out: they can't restore a whole radio.

**Backups folder.** Backups go to `Documents\sm00Z Backups`. **Change folder** picks another place, such as a USB drive, and offers to
copy the backups you have.

Copy your backups to a second drive now and then. They may be the only copy of a radio's factory calibration.

## The light on top

| Light | Means |
|---|---|
| Green | A call |
| Red | A Priority 1 call |
| Amber | A P25 trunked channel is looking for its system |
| Flashing red | An emergency call or a fire tone page, until 15 seconds after it |
| Short amber blink | Scanning, if Status LEDs is set to Scan amber |
| Fast red and green | For half a second: PTT was pressed, nothing is sent. Without end: the PTT line is stuck, turn the radio off and on |

## How long the memory lasts

The radio's data chip is rated for 100,000 erases of each block. Only writing wears it: listening, reading and leaving the radio on
don't. Everything the radio saves by itself goes round its area, so no block wears faster than the others.

Recordings wear it most. By the rating:

| Talk recorded, every day of the year | Normal | With a full APRS map | Map, and half the space locked |
|---|---|---|---|
| 24 hours, never a pause | 40 years | 30 years | 15 years |
| 8 hours | 120 years | 90 years | 47 years |
| 2 hours | over 400 years | over 300 years | about 190 years |

It counts talk, not hours switched on. Settings, the call log, remembered sites and codeplug writes last far longer than any radio.

**See it on your radio:** Tools, **7** Diagnostics, at the end. `erased 12x` means 12 of the 100,000. "bad" is worn-out space, and "lost"
is pieces of voice not saved. Both should stay 0. A block that wears out is skipped, and recording goes on.

**To wear it less:** set Record calls to Priority only, Manual or Off, and unlock calls you no longer need.

The chip also promises to keep data for 20 years. The settings and codeplug are fresh each time they are written, but the factory
calibration never is. Keep a [full backup](#recovery-and-full-backup) on two drives.

The [feature list](features.md) explains where these numbers come from.

## Good habits

- Make a [full backup](#recovery-and-full-backup) before each firmware update.
- Use the editor that came with the firmware. Older editors drop newer settings.
