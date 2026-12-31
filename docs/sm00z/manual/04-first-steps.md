<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 The sm00Z Authors -->

# 4. First steps

## Your first channels

New to this, or no codeplug file? The page **Get your first channels** opens after a first installation. It's also in the codeplug editor, at the top of the menu, while the codeplug has no channels.

![Get your first channels](img/cps-first.webp)

1. Click **Read from Radio** first. Writing replaces every channel on the radio, so channels you want to keep must be in the editor.
2. Open one of the five ways. You can use more than one.
3. Click **Write to Radio** at the bottom, and once more in the window that opens.
4. On the radio, press **P1** or **P2** until your zone shows.

| Way | What it does |
|---|---|
| Keep my Baofeng channels | Reads what the installer brought over, or opens the backup it made |
| Paste a RadioReference page | A county, agency or trunked system at once ([chapter 18](18-cps-import.md#from-radioreference)) |
| Search for active frequencies | Sets a range that the radio then searches, below |
| Type in frequencies | One line for each. 136 to 174 and 400 to 480 MHz |
| Add the weather channels | NOAA's seven, for the US. They talk all day, so they show at once whether the radio receives |

Everything becomes receive only. **Undo** takes back the last step.

**Canada** switched its Weatheradio off in March 2026. Near the border you may hear US stations.

### Search for active frequencies

1. Choose a range and click **Use This Range**, then **Write to Radio**. Turn the radio off and on.
2. On Home, type a frequency inside the range, such as **1 5 6 0 0 0** for 156.000. **OK** on **Tune VFO to**.
3. Press **OK**, **6**, **1**. The radio searches and stops when it hears something. **Back** ends the search.
4. To stay on a signal press **#**, **2**. The radio then finds out what kind of signal it is, as long as someone is sending (**Use This Range** turned this on).
5. Write down the frequency and the kind. The radio doesn't save it as a channel: enter it under **Type in frequencies**. Or use [Monitor Scan](09-scan-vfo.md#monitor-scan-find-signals-you-dont-know), which can save it.

## Put your codeplug on the radio

A **codeplug** is the file with your channels, talk groups and settings. No file yet? Start with [your first channels](#your-first-channels). [Chapter 24](24-your-area.md) shows a full layout for your area.

1. Turn the radio on and connect the cable.
2. In the CPS click **Codeplug editor**. If the radio already has channels you want to keep, click **Read from Radio** first, then **Save**.
3. Click **Open File** and choose your codeplug file.
4. Click **Write to Radio**. A summary opens. If it says that channels on the radio aren't in your codeplug, they will be removed. Click **Write to Radio** in it.

**You should see** "now holds this codeplug". The radio uses it at once.

## Hear a trunked system

This is for a codeplug laid out as in [chapter 24](24-your-area.md#the-layout), with a zone for each county.

1. On Home press **P2** (next zone) or **P1** (previous zone) until your county shows.
2. The channel **All** plays every talk group the county's sites carry. **Local** plays the county's own. The arrows or the top knob change between them.
3. The radio says **FINDING**, then **SITE** and a number, usually within 10 seconds.
4. Wait for a call. Set the volume with the knob.

No site after a minute? Go outside or higher up, or choose a roaming zone, which tries every site.

## Seven things to try

| Try | Keys |
|---|---|
| Play a call again | **OK**, **6**, **3**, then **OK** on a call |
| Hear only one talk group | Hold **#**, choose it, **OK** |
| Go back to all of them | Hold **#**, **All talkgroups**, **OK** |
| Find something by name | On Home, type its first letters with the digit keys |
| Make it louder or quieter at night | **\***, **9** changes the brightness; the knob the volume |
| Lock the keys | Hold **\***. Hold **\*** again to unlock |
| Listen to a broadcast station | **OK**, **0**, then type it: 981 is 98.1 MHz |

## Good habits

- Click **Read from Radio** before you change a codeplug. Otherwise you can overwrite what you changed on the radio.
- **Save** a file after you change something.
- Make a full backup before each firmware update.
- Use the editor that came with your firmware. Older editors drop newer settings.
