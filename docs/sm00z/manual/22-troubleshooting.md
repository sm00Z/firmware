<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 The sm00Z Authors -->

# 22. Troubleshooting

## Let the flasher find out

If the radio doesn't start, or isn't right after an installation, use **Flasher**, **Troubleshooting**. It works the same in the Android app.

1. **Say what you see.** From "no screen, no light" to "I want to go back".
2. **Try the simple things** it names, such as a charged battery. Often that is all.
3. **Let it check the radio.** Connect the cable and follow the screen. **The check only reads.** It takes between half a minute and three minutes.
4. **Follow the repair it recommends.** The other ways are below it.
5. **Not fixed?** Open **Troubleshooting** again, as long as the program is still open. It asks whether the last repair helped, and goes on with the next one.

![The check found an installation that stopped half way](img/cps-fix.webp)

| It looks at | What it can find |
|---|---|
| Start-up area | Whether this is a DM-32UV that the flasher knows. If not, it offers nothing that writes to the radio |
| Firmware | Complete, only a part, none, another version, Baofeng's, or another project's |
| Voice codec | Whether DMR calls can have sound |
| Factory calibration | Whether it is still there. Only a full backup of the same radio can bring it back |

| Repair | What it does |
|---|---|
| Restart the radio | Starts what is on it. Changes nothing |
| Install sm00Z | Makes a backup, then writes sm00Z. Channels, settings and calibration stay |
| Recovery | Puts a full backup back: firmware, channels and settings ([chapter 20](20-recovery.md)) |
| Baofeng's firmware | From the first backup or from Baofeng's file. Not in the Android app |
| Baofeng's update mode | When the check can't reach the radio. Only for a radio that was backed up on the same computer. Not in the Android app |
| Write your channels again | When only channels or settings are wrong |
| Problem report | When nothing helped ([chapter 19](19-flasher.md#report-a-problem)) |

If the radio doesn't connect at all, choose **Go on without it**. The page then lists what to try with the cable and the battery.

## Connecting

| What you see | What to do |
|---|---|
| The radio isn't found | Is it on, with the plug pushed all the way in? Another USB port, not a hub. Turn the radio off and on |
| "The radio's serial port is in use", or no port in the list | Another radio program is open. Close it, or end it in Task Manager |
| No port at all | Unplug the cable and plug it in again. Look in Windows Device Manager under **Ports**. A mark there means that the cable's driver is missing |
| It worked, then stopped | Turn the radio off and on. A worn cable often causes this: try another |
| A backup or an installation fails again and again | Cables with a CH340 chip can be unreliable. Try one with an FTDI, CP210x or PL2303 chip |
| Recovery doesn't find the radio | The order matters: radio **off**, cable in, click, then radio **on** |

## Installing and updating

| What you see | What to do |
|---|---|
| "The radio has restarted but does not respond" after the update | Turn the radio off and on, wait for Home, click **Check Again**. If the knob does nothing, take the battery out for a few seconds |
| It stopped half way, or the screen stays dark | Leave the cable in and click **Try Again**. If that fails, use **Flasher**, **Troubleshooting**. The bootloader is still there |
| White or dark screen at every start | **Flasher**, **Troubleshooting**, and choose what you see |
| "PC Loader Connected" | The radio waits in update mode. Go on with the job, or use **Radio Stuck in Update Mode** |
| "The codeplug was not moved" | The radio still uses the one it has. Check the cable and click **Move my codeplug** again |
| No channels after the update | Open your saved codeplug and write it |
| Nothing helps | Restore your full backup with [Recovery](20-recovery.md) |

## Hearing nothing

| What you see | What to do |
|---|---|
| **FINDING** for minutes | You may be out of range. Go outside or higher, or try a roaming channel, if your codeplug has one |
| **No … site here** | You picked that zone by hand. **Zones > Resume following**, or another zone |
| **SITE** shows, but no calls | It may be quiet. Hold **#**: is **All talkgroups** chosen? Is the channel **Local**, with few talk groups? Try **All** |
| A talk group never plays | It may be encrypted, locked out, or not carried by this site |
| A call shows, but is silent | **ENC** means encrypted. Otherwise turn the volume up, and look at **Receive sensitivity** (Normal) |
| "No codec: voice off" on DMR | Install the firmware again with the CPS |
| "Other TG: not played" on DMR | Press **SK1** for digital monitor |
| An FM channel is silent | Is the tone right? Hold **SK1**: if you hear the signal, the tone is wrong |
| "Quiet until paged" | The channel waits for its page. **SK1** opens the speaker |
| "Out of tuning range" | The frequency is outside the radio's bands. From 16 to 65, 174 to 400, 480 to 628, 761 to 824 and 849 to 869 MHz, turn on **Settings > Advanced > RX past bands** (experimental). Others can't be received |
| "Phase 2: too weak" | Phase 2 needs a better signal than Phase 1. Try another place or antenna |
| A YSF channel is silent | Is its DG-ID 0? Any other number plays only calls with that number |
| Calls are chopped | A weak signal, or priority looks: set **Check every** to a longer time |

## The recordings and the clock

| What you see | What to do |
|---|---|
| "Nothing recorded yet" | **Settings > Listening > Record calls** |
| "Not now: scan or signal on this channel" | Stop the scan, or wait for the call to end. On an air band, NXDN, M17, D-STAR or System Fusion channel, go to a P25, DMR or FM channel first |
| Recordings without a time | GPS had no fix yet. Go outside for some minutes |
| "Half the space is locked" | Unlock or delete locked calls |
| `--:--` for a clock | The same: it needs GPS |

## Messages on the radio

| Message | Means, and what to do |
|---|---|
| Keys locked: hold \* to unlock | Hold **\*** |
| NO TX, This channel is RX only | Normal. You pressed PTT, and sm00Z only listens |
| Not in this build | That function isn't in sm00Z |
| No item with that number | Use the arrows, or another number |
| No calls heard yet | No call with a radio ID has been heard since the call log was last cleared |
| Speed dial N unavailable | Press the digit shortly to search |
| Turn on dual watch first | **SK2** changes sides only in dual watch |
| Empty zone | Add a channel, or pick another zone |
| Not in any zone: add it to one to use it | Put the channel in a zone |
| RX is outside the radio's bands | Type another frequency, or turn on **RX past bands** ([chapter 6](06-menus.md#the-vfo)) |
| F7F is for repeaters | Use F7E to hear any NAC |
| Zone full | A zone holds 80 channels |
| Couldn't save: try again, Busy saving | Wait some seconds and repeat |
| … for now only | It works until power-off, but wasn't saved |
| Zone following is off: Hub > Systems | Turn it on in **Systems > Zone follow** |
| No trunked system in the codeplug | Write a codeplug that has one |
| Stopped: Priority 1 call | Play the recording again after the call |
| Couldn't: it may be gone | It was recorded over |
| Save it as a contact first | **Record its calls** needs a contact |
| Counts when Record calls is Manual | Your choice is kept, but isn't used yet |
| No GPS, or it is off | **Settings > Location > GPS** |
| Map damaged: radar | Write the map again with the CPS |
| This channel is not a repeater site | DMR roaming needs a repeater's channel |
| Battery 15%: charge soon | Charge it. The next warning comes one step lower |
| Go to a quiet FM channel first | Morse and pagers need one |
| Stopped. OK listens again | Something else needed the receiver. Press **OK** |
| Not possible now. OK tries again | Stop the scan or dual watch, or wait for the call to end, and press **OK** |
| Sweep couldn't start | Monitor Scan needs a quiet channel that isn't trunked or in the air band, and no scan |
| Can't watch that channel | Dual watch doesn't take trunked channels |
| Can't play it: no voice codec | Install the firmware again with the CPS |
| Learned tones are full | Name or delete some: the radio keeps 16 |
| Switching off in 1 min | Any key keeps it on |
| Another firmware's codeplug? | Cancel, and write a codeplug with the CPS |
| DMR modem off | Turn the radio off and on |

## The radio keeps crashing

After two crashes in a row the radio starts on a plain VFO frequency instead of the channel it was on: a **safe start**. Your channels are all there. Go to another one, and look at **Settings > Advanced > Crash log**.

You can ask for a safe start too: hold **SK2**, without PTT, while you turn the radio on.

## Diagnostics

**OK**, **6**, **7**. **\*** shows the next page. Take a photo of it when you ask for help.

| Line | Means |
|---|---|
| rx -95dBm nz 12 open | Signal, noise and squelch |
| P25T HUNT, CC, VOICE | Trunking: searching, on a control channel, in a call. Then the frequency in kHz and the NAC |
| W, S, site | Network, system and site. The first two are your network's WACN and system ID |
| blk, crc | Good and damaged blocks. Many damaged ones mean a weak signal |
| lvl, sv, rm | The site's signal, looks for a better site, moves |
| bat | Battery voltage |
| flash, codec | The memory chip, and whether the DMR codec is there |
| calls 8332KB erased 12x | Space for recordings, and how often it has gone round ([chapter 23](23-limits.md)) |
| lock, bad, lost | Locked space, worn-out space, voice lost. **bad** and **lost** should stay 0 |
| log, codeplug | Calls in the call log, and how often the log's and the codeplug's places were written over |
| flash errors | Should stay 0 |
| least free: pool | The least memory the radio's shared pool ever had free since it was turned on, in bytes. It should stay above 2048 |
| stack … | The same for each job's own work area, such as radio or ui. It should stay above 100 |

**Settings > Advanced > Crash log** says "No crash recorded." when all is well.

## The debugging log

For finding out why a P25 trunked call was missed or late. The ready-made firmware doesn't have it: it is a choice in [Build your own firmware](19-flasher.md#build-your-own-firmware), under Everyday use.

1. On the radio turn on **Settings > Advanced > Debugging log**.
2. Listen until it happens. The log holds about 4,000 entries, some hours on a busy system, then the oldest go.
3. In the CPS open **Recordings**, get the list, and click **Save the debugging log** at the bottom.

It holds what the system announced and what the radio did, with times. **There is no sound in it, but there are talk groups and radio IDs.** Read it before you give it to anyone.

## Asking for help

Write down what you did, what you expected and what you saw, with the exact words. Add the version (**About**), a photo of Diagnostics, and the file of **Report a Problem** if the flasher was involved. Open a new issue at github.com/sm00z/cps/issues with it. Issues are public. The makers of the original projects don't support sm00Z, so please don't ask them. **Never send a full backup:** it holds software you may not share.
