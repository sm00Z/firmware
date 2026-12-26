#!/bin/bash
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 The sm00Z Authors
# Builds the sm00Z screen simulator (receive-only, WaveX styles, P25 trunking, audio settings) as tests/host/out/uiSimW.
# Render a screen:  tests/host/out/uiSimW --geom 240x320i10x5 --script "style:wavex ok 8" --out shot.png --scale 2
# Script tokens: ok, up, down, digits, wait:<ms>, lockkey, gpson, am, amstored:<n>,
#   calls:<n> (that many calls heard and recorded), recordings, calllog (those screens), replaykey, recprio,
#   p25t:<state>,<tg>,<rfss>,<site>[,<prio>,<src>[,<nac hex>]]   (state 2 = on the control channel, 3 = in a call)
set -e
cd "$(dirname "$0")/../tests/host"
make -s uiFlowTest >/dev/null   # generates out/gen (translation keys) the simulator needs
mkdir -p out
cc -DCONFIG_CALL_RECORD=1 -DCONFIG_CPSTORE=1 -DCONFIG_P25_SITES=1 -DCONFIG_P25_ZONE_FOLLOW=1 -DCONFIG_P25=1 -DCONFIG_P25_TRUNK=1 -DCONFIG_NXDN=1 -DCONFIG_RX_ONLY=1 -DCONFIG_FM_TX_TONES=0 -DCONFIG_VFO_AUTO=1 -DCONFIG_W2_STYLES=1 -DCONFIG_W2_AUDIO=1 -DCONFIG_MONITOR_SCAN=1 -DCONFIG_CW=1 -DCONFIG_STARTUP_PIN=1 -DCONFIG_LANG_IT=1 -DCONFIG_LANG_FR=1 -DCONFIG_CRASH_REPORT=0 -std=gnu99 -Wall -Wextra -Wno-unused-parameter -Wshadow -g   -I../../core -I../../hal -I. -Iout/gen '-DGFX_FB_BYTES=(320u*320u*2u)' -DGFX_MAX_ROWS=320 -DCONFIG_FONT_XL=1 -DFONT_BOTH -DGFX_INDEXED=1 -DGFX_FIT_TRACE -DCONFIG_RSSI_GRAPH=1  -o out/uiSimW uiSim.c ../../core/ui/gfx.c ../../core/ui/fonts.c ../../core/ui/fmt.c ../../core/ui/i18n.c ../../core/ui/ui_screens.c ../../core/ui/ui_w2_styles.c ../../core/ui/ui_svc_stub.c ../../core/ui/ui_app.c ../../core/ui/ui_menus.c ../../core/ui/ui_find.c ../../core/ui/ui_aprs.c ../../core/ui/ui_aprs_map.c ../../core/aprs/aprs_map.c ../../core/ui/ui_position.c ../../core/ui/ui_gps.c ../../core/ui/ui_rssi.c ../../core/ui/ui_dual.c ../../core/ui/ui_trunk.c ../../core/ui/ui_calls.c ../../core/p25/p25_zfollow.c ../../core/radio/tones.c ../../core/codeplug/codeplug_talk.c ../../core/codeplug/zone_edit.c ../../core/codeplug/zone_shift.c ../../core/radio/radio_am.c ../../core/radio/radio_bcast.c ../../core/ui/ui_pin.c sim/sim_pin.c sim/ui_sim.c sim/ui_png.c ../../core/ui/cjk_font.c ../../core/ui/cjk_font_data.c -lz -lm
echo "built tests/host/out/uiSimW"
