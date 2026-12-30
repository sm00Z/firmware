# SPDX-License-Identifier: MIT
## title: Scanner
## summary: A receive-only monitor: transmit-side, data and network features left out, every receive mode kept.
##
## Scanner fork (make VARIANT=scanner). Variants only turn features off; the board's own limits still apply.
## Kept: P25 (trunked and conventional), DMR receive and Tier III following, NXDN, FM/AM, weather and
## broadcast FM, fire tones, MDC-1200, DMR emergency alerts and replay, GPS, APRS receive and the APRS map.

# The radio never transmits (CONFIG_RX_ONLY): PTT and every automatic transmission are refused
CONFIG_RX_ONLY ?= y
# sm00Z: M17, D-STAR and System Fusion voice, experimental (none was heard on a real network yet)
CONFIG_M17 ?= y
CONFIG_DSTAR ?= y
CONFIG_YSF ?= y
# MDC-1200 decode is part of the scanner build (set on the command line the build would report preset=custom)
CONFIG_MDC1200 ?= y
# Auto in the VFO's mode cycle: the VFO finds FM, DMR, P25 or NXDN by itself
CONFIG_VFO_AUTO ?= y
# sm00Z: DMR text messages (and Motorola's format) are received: those to the talk groups heard, or to the radio's DMR
# ID. Nothing answers them (CONFIG_RX_ONLY). Presence registration and location replies are left out: they only transmit
CONFIG_DMR_SMS ?= y
CONFIG_DMR_TMS ?= y
CONFIG_DMR_ARS ?= n
CONFIG_DMR_LRRP ?= n
# Tier III access (registration, call requests) and its data: a listen-only follower stays
CONFIG_DMR_TRUNK_TX ?= n
CONFIG_DMR_TRUNK_SUPL ?= n
CONFIG_DMR_TRUNK_GW ?= n
# IP over DMR and the radio's network services on the USB link
CONFIG_DMR_IP_GATEWAY ?= n
CONFIG_DMR_UDP_COMPRESS ?= n
CONFIG_NET_TCP ?= n
CONFIG_NET_KISS ?= n
CONFIG_NET_PPP ?= n
CONFIG_MDNS ?= n
CONFIG_TFTP ?= n
CONFIG_TFTP_IDDB ?= n
CONFIG_DMR_CONTROL_STATION ?= n
CONFIG_SNMP ?= n
# Zone sharing over the air, the single frequency repeater, the APRS iGate: they transmit
CONFIG_ZONE_SHARE ?= n
CONFIG_SFR ?= n
CONFIG_APRS_IGATE ?= n
# sm00Z: the crash report sent over DMR to a contact (the crash screen and crash log stay)
CONFIG_CRASH_REPORT ?= n
# DTMF dialing, the FM tone burst and roger beep: only a transmitter sends them
CONFIG_FM_TX_TONES ?= n
CONFIG_DTMF ?= n
# sm00Z: names for DMR IDs and MDC-1200 units, from the lists the editor writes
CONFIG_IDDB_COMPACT ?= y
# sm00Z: a PIN at power-on (off until one is set)
CONFIG_STARTUP_PIN ?= y
CONFIG_CODEPLUG_LOCK ?= y
# sm00Z: a DMR channel that hears everything on its frequency
CONFIG_CHANNEL_HEAR_ALL ?= y
# sm00Z, experimental: Tools > Monitor Scan (sweeps a band for signals) and Tools > Morse (reads a carrier keyed on and off)
CONFIG_MONITOR_SCAN ?= y
CONFIG_CW ?= y
# Encryption: no keys to hear with
CONFIG_P25_DES ?= n
CONFIG_AIR_AES ?= n
CONFIG_DMR_PRIVACY ?= n
CONFIG_NXDN_SCRAMBLER ?= n
# sm00Z: the codeplug store, on the part of the data chip only the stock firmware uses (docs/spec/codeplug-store.md)
CONFIG_CPSTORE ?= y
# sm00Z: the sites heard are remembered (docs/spec/p25-sites.md)
CONFIG_P25_SITES ?= y
# ... and the zone follows the site received (docs/spec/p25-zone-follow.md)
CONFIG_P25_ZONE_FOLLOW ?= y
# sm00Z: P25 and DMR calls recorded on the data chip, and played (docs/spec/call-recording.md)
CONFIG_CALL_RECORD ?= y
# sm00Z: P25 Phase 2 voice channels (docs/spec/p25-phase2.md), and a P25 caller's name and position where the radio heard
# sends them (docs/spec/p25.md 4.1, 4.2)
CONFIG_P25_PHASE2 ?= y
CONFIG_P25_GPS ?= y
CONFIG_P25_ALIAS ?= y
# Settings > Display > Units: metric or miles, mph and feet
CONFIG_UNITS ?= y
CONFIG_DIGITAL_RX_AUTO ?= y
CONFIG_LATCH_KEYS ?= y
CONFIG_WEAK_UHF ?= y
CONFIG_KEY_SOUND ?= y
CONFIG_SCAN_P25T ?= y
CONFIG_MONITOR_DMR ?= y
CONFIG_SCAN_THOROUGH ?= y
CONFIG_SCAN_ZONES ?= y
CONFIG_NXDN_RX_FILTER ?= y
CONFIG_DMR_CAPPLUS ?= y
CONFIG_FIRE_VOICE ?= y
CONFIG_DTMF_PAGES ?= $(if $(filter n,$(CONFIG_FIRE_TONES) $(CONFIG_MDC1200)),n,y)
CONFIG_RDS_EXTRA ?= $(if $(filter n,$(CONFIG_BCAST_FM)),n,y)
CONFIG_DTMF_VOICE ?= $(if $(filter n,$(CONFIG_DTMF_PAGES) $(CONFIG_DMR) $(CONFIG_W2_AUDIO)),n,y)
CONFIG_SPECTRUM ?= $(if $(filter n,$(CONFIG_MONITOR_SCAN)),n,y)
CONFIG_APRS_OWN ?= $(if $(filter n,$(CONFIG_APRS_RX)),n,y)
CONFIG_THEME_RED ?= $(if $(filter n,$(CONFIG_UI_COLOR)),n,y)
CONFIG_GPS_MGRS ?= $(if $(filter n,$(CONFIG_GPS_UTM)),n,y)
CONFIG_CALLER_FULL ?= $(if $(filter n,$(CONFIG_DMR)),n,y)
CONFIG_TONE_LEARN ?= $(if $(filter n,$(CONFIG_FIRE_TONES)),n,y)
CONFIG_ALERTS ?= y
CONFIG_TEN_CODES ?= y
CONFIG_PAGERS ?= y
CONFIG_AIS ?= y
CONFIG_ACARS ?= y
CONFIG_FM_RECORD ?= y
CONFIG_WEATHER ?= $(if $(filter n,$(CONFIG_ALERTS)),n,y)
# The name on the radio (About, the start screen): sm00Z, built on N2UGS Firmware and RadioFoundry (their notices kept)
MCU_DEFS += -DRFOUNDRY_BRAND_SM00Z=1
