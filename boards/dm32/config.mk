# SPDX-License-Identifier: MIT
# Copyright (c) 2026 The RadioFoundry Authors
# DM-32UV feature defaults (config/features.mk lists them all). 880 KB of code space before the codec slot, so RAM is
# the limit: 211,456 B below the codec's RAM window (boards/dm32/memory.ld, docs/spec/hardware-dm32.md 17.1), the
# The RTOS heap is included in that region (freertos_board.h). The codec's encoder and decoder share a state block
# (platform/hrc7000/vocoder.c), which P25 borrows while it runs.
# The programming cable's UART0 carries the host link and PPP (platform/hrc7000/config.mk).
# The 240x320 panel at full resolution in 16 colors (display_dm32.c, board.mk). The 16x32 font is the large class's
# channel name; text is anti-aliased, and lists and labels are one size up (9x18)
CONFIG_DSTAR ?= y
CONFIG_FONT_XL ?= y
# sm00Z: the call recordings take its memory and its place
CONFIG_DMR_REPLAY ?= $(if $(filter y,$(CONFIG_CALL_RECORD)),n,$(CONFIG_DMR))
# The default image omits the single-frequency repeater to save main RAM.
CONFIG_SFR ?= n
CONFIG_FONT_AA ?= y
# FONT_BIG needs FONT_AA: off with it
CONFIG_FONT_BIG ?= $(CONFIG_FONT_AA)
# The bezel hides the panel's edges, in panel pixels: text 6 px from the left or right edge was still clipped on the
# radio, so 10 px left and right (the 8 px measured on the right leaves no more 8 px columns), 5 px top and bottom
CONFIG_DISPLAY_INSET_LEFT ?= 10
CONFIG_DISPLAY_INSET_RIGHT ?= 10
CONFIG_DISPLAY_INSET_TOP ?= 5
CONFIG_DISPLAY_INSET_BOTTOM ?= 5
# The FD6818 has a configurable receive tone detector.
CONFIG_TONE_SCAN ?= $(CONFIG_SUBTONE)
# The frame buffer holds only the safe area inside those insets, 4 bits a pixel with each row rounded up to whole bytes:
# 220 x 310, 34,100 B at the defaults instead of the whole panel's 38,400. Nothing is drawn in the insets; the panel's
# own memory keeps their background. It is worked out here rather than written in board.mk because board.mk is read
# before this file, so a fixed number there fitted only the default insets: larger ones wasted RAM and smaller ones
# failed display_dm32.c's build-time check. tools/boards.py reads the number from MCU_DEFS, so it must be a literal
DM32_FB_BYTES := $(shell echo $$(( (240 - $(CONFIG_DISPLAY_INSET_LEFT) - $(CONFIG_DISPLAY_INSET_RIGHT) + 1) / 2 * \
	(320 - $(CONFIG_DISPLAY_INSET_TOP) - $(CONFIG_DISPLAY_INSET_BOTTOM)) )))
MCU_DEFS += -DGFX_FB_BYTES=$(DM32_FB_BYTES)u
# VOX reads the microphone level through hal_power_t.mic_level, which this board doesn't have yet
CONFIG_VOX ?= n
# The speaker amplifier has an analog knob; decoded digital voice can be quieter before the amplifier.
CONFIG_DIGITAL_RX_TRIM ?= $(CONFIG_DMR)
# Extended reception is an explicit owner choice in Tools > RX past bands, never the default on a first start or reset
CONFIG_RX_EXT_ON ?= n
CONFIG_RSSI_GRAPH ?= y
# Conventional P25 DES-OFB is available when both of its dependencies are enabled.
CONFIG_P25_DES ?= $(if $(and $(filter y,$(CONFIG_P25)),$(filter y,$(CONFIG_AIR_AES))),y,n)
CONFIG_NXDN_SCRAMBLER ?= $(CONFIG_NXDN)
# Keep two simultaneous TCP connections and omit optional IP services in the default DM-32UV image.
TCP_CONNS ?= 2
CONFIG_STARTUP_PIN ?= y
CONFIG_NET_HTTP ?= n
CONFIG_NET_WEBCTL ?= n
CONFIG_NET_RIGCTL ?= n
CONFIG_NET_USRP ?= n
CONFIG_SNMP ?= n
CONFIG_NET_APRSIS ?= n
BOARD_UNSUPPORTED += NAND_STORAGE	# the data flash is SPI NOR, GD25Q128 class (docs/spec/hardware-dm32.md 10)
# What the hardware can do but this radio's driver or glue doesn't yet (docs/build-config.md, "Unsupported, not
# written, unconfirmed"): off by default, and off in ci's maximal configuration too
BOARD_NOT_WRITTEN += VOX	# no hal_power_t.mic_level hook yet
BOARD_NOT_WRITTEN += AUDIO_PROBE	# no board.audio_tap yet
# W2WFP display styles (docs/spec/w2wfp.md 30): Home as Tactical or Future, in Bright or Dark mode
CONFIG_W2_STYLES ?= y
# W2WFP (Will, 2026-11-29): no MMDVM hotspot mode or split duplex repeater: unused here, and they cost about 34 KB of
# flash and 12 KB of RAM that new features need
CONFIG_HOTSPOT ?= n
# W2WFP audio (docs/spec/w2wfp.md 36): EQ styles and receive sensitivity
CONFIG_W2_AUDIO ?= y
# N2UGS: link time optimization. The files the linker script places in SRAM by name (.ramfunc: the slot engine, the BS
# outbound, the DMR glue), the platform's (file-scope assembly, RAM code) and Codec 2's fixed decoder stay out of it, so
# their placement is exactly as without it. Inlining is held to small stack frame growth: unbounded, it took the start, dmr
# and UI tasks past make stack-check's margin. -fno-jump-tables: switches as compare chains, no tables in flash
LTO ?= 1
LTO_EXCLUDE ?= drivers/modem/hrc7000/hrc7000_dmr.c drivers/modem/hrc7000/hrc7000_bs.c platform/hrc7000/dmr_glue.c \
	core/codec2/codec2_fixed_3200.c $(wildcard platform/hrc7000/*.c)
OPT ?= -Os --param=large-stack-frame=96 --param=large-stack-frame-growth=50 $(if $(filter 1,$(LTO)),-fipa-pta) -fno-jump-tables
