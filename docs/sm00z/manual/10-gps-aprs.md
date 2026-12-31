<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 The sm00Z Authors -->

# 10. GPS, APRS, satellites, boats and aircraft

## Position

**OK**, **6**, **2**. **Up** and **Down** change the page.

![Status](img/radio-gps-status.webp)
![Sky](img/radio-gps-sky.webp)
![Signal](img/radio-gps-signal.webp)
![Clock](img/radio-gps-clock.webp)

| Page | Shows |
|---|---|
| Status | The fix, position, speed, height and satellites. HDOP says how exact it is: up to 2 is good, over 5 is poor |
| Sky | Where the satellites are. Filled ones are used |
| Signal | A bar for each satellite |
| Clock | The time and date in UTC |

The first fix can take some minutes, and needs a clear view of the sky.

**Nearby repeaters:** hold **OK** on Position. It lists the nearest 16 channels that have a position, within 25 to 500 km (15 to 300 miles). It looks in the zone you are in. **Search scope** changes that to all zones, and **Scan nearby** goes through their frequencies.

## The clock

The time comes from GPS only. Until the first fix it shows `--:--`. In North America the time zone and daylight saving time come from your position. Elsewhere the radio only estimates the hour from the longitude, without daylight saving time. Set a fixed offset there, in the CPS under **Location & clock**, and change it when the clocks change.

## APRS

APRS is a network on which stations send their position, weather or short notes. The radio hears it and shows the stations while it is on the APRS frequency: a channel or the VFO there, or **Tracking** in the [APRS Map](#aprs-map). On other channels it collects nothing. It never sends.

**OK**, **6**, **8** opens it.

| Key | Row | Does |
|---|---|---|
| **1** | Stations heard | The last 12, with distance, speed and course |
| **2** | Frequency | Your region. North America is 144.39 MHz. Hold **OK** to type one of your own, such as 145.825 for satellites |
| **3** | Mute APRS sound | The speaker stays silent on that frequency. Packets are still read |
| **4** | KISS on USB | Passes heard packets to a program on a computer |

## APRS Map

**Tools > APRS Map**.

![APRS stations without a map](img/radio-aprs-radar.webp)

| Choice | Does |
|---|---|
| **1** Tracking | Tunes to the APRS frequency and shows the stations. Leaving it puts your channel back |
| **2** My position | Shows where you are and leaves the channel alone |

| Key | Does |
|---|---|
| **Up**, **Down** | Closer, farther |
| **2**, **4**, **6**, **8** | Moves the map |
| **5** | Centers on you |

The red dot is you. The streets come from a map that you build in the CPS ([chapter 17](17-cps-calls-map.md#aprs-map)). Without one you see rings with distances. A map takes up to 2 MB of the space for recordings.

## Weather balloons

*Experimental.* A receive-only FM channel between 400.15 and 406 MHz can show the data of iMet weather balloons (InterMet iMet-1 and iMet-4, not the common RS41): **Tools > APRS**, hold **OK** on **Stations heard**, **Weather sonde**.

## Satellites

*Experimental. Not in the ready-made firmware: check **Satellites** in [Build your own firmware](19-flasher.md#build-your-own-firmware).*

**Tools > Satellites** lists when the space station and other satellites pass over you in the next 24 hours. The radio works the passes out itself. For that it needs:

1. **Your satellites and their orbit data,** from the CPS or the app ([chapter 17](17-cps-calls-map.md#satellites)). The data stays good for about 14 days. After 30 days the radio no longer uses it.
2. **The time,** from GPS.
3. **Your position,** from GPS, or a fixed one from **Settings > Location**.

![The next passes](img/radio-satellites.webp)
![Before a pass](img/radio-satellite.webp)
![During a pass](img/radio-satellite-now.webp)

The list says how long until each pass, and how high it comes: 0° is the horizon, 90° is straight above you. The higher, the better you hear it. Low passes are gray.

| Key | Does |
|---|---|
| **OK** on a pass | Opens it: its path across the sky with north at the top, when it rises, is highest and sets |
| **OK** again | Follows the satellite. Before it rises, the radio waits on your channel and changes over by itself |
| **#** on a pass | The satellite's next frequency, if it has more than one. Up to 4 |
| **1** while it is followed | [SSTV pictures](#sstv-pictures) on that frequency |
| **Back** | Ends it. Your channel comes back, as it does when the satellite has set |

While it follows, the radio moves its frequency along: a satellite coming toward you is heard a little too high, one going away too low. It follows no other calls meanwhile. A satellite is silent when nobody sends through it, so a pass without a sound is no fault.

**Go outside,** away from buildings, and hold the antenna across the direction of the satellite, not pointed at it.

### Pass reminder

**#** in the list, or **Settings > Alerts > Pass reminder**. It never changes your channel, and its sound waits for a call to end, for a minute at most.

![Pass reminder](img/radio-pass-reminder.webp)

| Row | Choices |
|---|---|
| Reminder | Off (default), On |
| Before the pass | 1 to 30 minutes. Default: 5 |
| Passes above | All, or 10° to 70°. Default: 20°. Lower ones are gray in the list |
| Which satellites | Each one on or off |
| Show passes, Pass sound, Pass color | As for the [other alerts](08-recordings.md#alerts). The color is blue at first |

## SSTV pictures

*Experimental. Not in the ready-made firmware: check **SSTV pictures** in [Build your own firmware](19-flasher.md#build-your-own-firmware).*

Slow-scan television sends a still picture as sound, in half a minute to four and a half minutes. Radio amateurs use it, and at times the space station. **Tools > SSTV pictures** draws a picture line by line, in color, and keeps it. The radio listens for pictures only while this page is open.

![A picture coming in](img/radio-sstv.webp)
![The saved pictures](img/radio-sstv-list.webp)
![One of them](img/radio-sstv-picture.webp)

**Where it listens:** on the FM channel you're on, or on the satellite you follow. From any other channel it goes to 437.550 MHz, a frequency of the space station, and comes back when you leave the page.

During a pass the frequency sinks from about 437.560 to 437.540 MHz. The easiest way is to follow the space station under **Satellites**, press **#** until it says "pictures", and then **1**: the radio then moves along by itself.

| Key | Does |
|---|---|
| **#** | The next of the space station's frequencies, if the radio left your channel: 437.550, 437.545, 437.540, 145.800, 437.560 and 437.555 MHz |
| **OK** | Stops listening, and starts again |
| **1** | The saved pictures |
| **OK** on one | Shows it. **Up** and **Down** go to the next |
| **#** twice | Deletes it |

- **Formats:** PD90, PD120, PD180, Robot 36, Robot 72, Martin 1 and 2, Scottie 1, 2 and DX.
- **The last 10 pictures stay,** also while the radio is off. A new one takes the place of the oldest. With the biggest APRS map on the radio only 7 fit. A picture of which less than a quarter came isn't kept.
- **They take 1.3 MB of the space for recordings.** Recordings in that part are gone once this firmware is on the radio. Save the ones you want first.
- While the page is open, FM calls aren't recorded, and a call the radio takes ends the picture.
- The CPS and the app save the pictures as PNG files ([chapter 17](17-cps-calls-map.md#sstv-pictures)).

## Boats

*Experimental. Not for navigation: the list is incomplete and can be old.*

Ships and many small boats send their position by radio (AIS). **Tools > Boats** tunes to the two marine channels, 161.975 and 162.025 MHz, and lists the last 24. Your own channel comes back when you leave.

![Boats](img/radio-boats.webp)

![The radar](img/radio-boats-radar.webp)

| Key | Does |
|---|---|
| **OK** | Everything known about one boat |
| **1** | The radar: you in the middle, the boats around you. A line shows where one is heading |
| **#** twice | Clears the list |

The distance and direction need your position from GPS. The list stays for 12 hours, also while the radio is off.

## Aircraft

*Experimental.*

**Tools > Aircraft** lists short text messages between aircraft and the ground (ACARS), such as positions, gates and times. It isn't a map of aircraft.

![Aircraft](img/radio-planes.webp)

| Key | Does |
|---|---|
| **1** | The next of the 9 channels. 131.550 MHz is the first. It is remembered |
| **OK** | The whole message |
| **#** twice | Clears the list |

Much of today's traffic uses other systems that this radio can't receive, so it can stay quiet for a long time.
