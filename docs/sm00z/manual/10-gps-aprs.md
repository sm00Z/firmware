<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 The sm00Z Authors -->

# 10. GPS, clock, APRS and the map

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
| **2** | Frequency | Your region. North America is 144.39 MHz |
| **3** | KISS on USB | Passes heard packets to a program on a computer |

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
