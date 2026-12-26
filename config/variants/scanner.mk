# SPDX-License-Identifier: MIT
## title: Scanner
## summary: A receive-only monitor: transmit-side, data and network features left out, every receive mode kept.
##
## Scanner fork (make VARIANT=scanner). Variants only turn features off; the board's own limits still apply.
## Kept: P25 (trunked and conventional), DMR receive and Tier III following, NXDN, M17, D-STAR, FM/AM, weather and
## broadcast FM, fire tones, MDC-1200, DMR emergency alerts and replay, GPS, APRS receive and the APRS map.

# The radio never transmits (CONFIG_RX_ONLY): PTT and every automatic transmission are refused
CONFIG_RX_ONLY ?= y
# sm00Z: M17 and MDC-1200 decode are part of the scanner build (they used to be set on the command line, which made
# the build report preset=custom; now it reports scanner, as the editor's flasher expects)
CONFIG_M17 ?= y
CONFIG_MDC1200 ?= y
# Auto in the VFO's mode cycle: the VFO finds FM, DMR, P25, NXDN, M17 or D-STAR by itself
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
# sm00Z, experimental: Tools > Monitor Scan (sweeps a band for signals) and Tools > Morse (reads a carrier keyed on and off)
CONFIG_MONITOR_SCAN ?= y
CONFIG_CW ?= y
# sm00Z: the menus in Italian and French too (Spanish and English are in every build)
CONFIG_LANG_IT ?= y
CONFIG_LANG_FR ?= y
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
# The name on the radio (About, the start screen): sm00Z, built on N2UGS Firmware and RadioFoundry (their notices kept)
MCU_DEFS += -DRFOUNDRY_BRAND_SM00Z=1
