<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 The sm00Z Authors -->

# 10. GPS, APRS, boats and aircraft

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

**Nearby repeaters:** hold **OK** on Position. It lists channels of the codeplug that have a position, within 25 to 500 km.

## The clock

The time comes from GPS only. Until the first fix it shows `--:--`. The time zone and daylight saving time come from your position, or from a fixed offset set in the CPS under **Location & clock**.

## APRS

APRS is a network on which stations send their position, weather or short notes. The radio hears it and shows the stations. It never sends.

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

An FM channel between 400.15 and 406 MHz can show the data of RS41 weather balloons: **Tools > APRS**, hold **OK** on **Stations heard**, **Weather sonde**.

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
