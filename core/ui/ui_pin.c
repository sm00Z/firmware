// SPDX-License-Identifier: MIT
// Copyright (c) 2026 The RadioFoundry Authors
// Copyright (c) 2026 lyra XE1POC (changes)
#include "config.h"
#if CONFIG_STARTUP_PIN
#include "board.h"
#include "hal_time.h"
#include "input/input_engine.h"
#include "settings/settings.h"
#include "settings/settings_pin.h"
#include "storage/storage.h"
#include "ui_pin.h"
#include "ui_svc.h"

#define PIN_MAX_TRIES 3u
#define PIN_RETRY_MS 20000u

typedef enum { PIN_OLD, PIN_NEW, PIN_CONFIRM } pin_step_t;
typedef struct {
	uint32_t value;
	uint8_t digits;
} pin_input_t;
static struct {
	pin_input_t input;
	pin_step_t step;
	uint32_t next_pin;
	uint32_t deadline;
	uint8_t attempts;
	ui_pin_mode_t mode;
	bool opening_programming;
	bool use_read_pin;
	bool changing;	// a new codeplug password, from the list behind the old one
} menu;

static void pin_draw(const char *title, const pin_input_t *in, unsigned digits, const char *status)
{
	const font_t *f = ui_layout.medium;
	int w = gfx_width(), h = gfx_height();
	char mask[SETTINGS_PIN_DIGITS + 1];
	for (unsigned i = 0; i < digits; i++)
		mask[i] = i < in->digits ? '*' : '_';
	mask[digits] = 0;
	gfx_clear(ui_col.bg);
	ui_draw_title(f, 0, h / 5, w, NULL, title, ui_col.fg);
	gfx_text(f, (w - gfx_text_width(f, mask)) / 2, h / 2, mask, ui_col.fg);
	ui_draw_title(ui_layout.small, 0, h - ui_layout.small->h - 3, w, NULL, status, ui_col.dim);
}

static bool pin_digit(pin_input_t *in, uint8_t action, unsigned digits)
{
	if (action >= ACT_DIGIT_0 && action <= ACT_DIGIT_9) {
		if (in->digits < digits) {
			in->value = in->value * 10u + (action - ACT_DIGIT_0);
			in->digits++;
		}
		return true;
	}
	if (action == ACT_BACK && in->digits != 0) {
		in->value /= 10u;
		in->digits--;
		return true;
	}
	return false;
}

static bool wait_active(uint32_t now, uint32_t deadline)
{
	return deadline != 0 && (int32_t)(now - deadline) < 0;
}

static uint32_t delay_tries(uint8_t *attempts, uint32_t now)
{
	if (++*attempts < PIN_MAX_TRIES)
		return 0;
	*attempts = 0;
	return (now + PIN_RETRY_MS) | 1u;
}

static bool keypad_available(void)
{
	uint16_t digits = 0;
	bool have_ok = false, have_back = false;
	for (unsigned i = 0; i < board.keymap_len; i++) {
		uint8_t action = board.keymap[i].short_action;
		if (action >= ACT_DIGIT_0 && action <= ACT_DIGIT_9)
			digits |= (uint16_t)(1u << (action - ACT_DIGIT_0));
		have_ok |= action == ACT_SELECT;
		have_back |= action == ACT_BACK;
	}
	return digits == 0x3ffu && have_ok && have_back && board.display->width >= 96;
}

static uint8_t boot_action(uint32_t keys)
{
	if (keys == 0 || (keys & (keys - 1u)) != 0)
		return ACT_NONE;
	for (unsigned i = 0; i < board.keymap_len; i++) {
		if (keys == (1u << board.keymap[i].bit))
			return board.keymap[i].short_action;
	}
	return ACT_NONE;
}

static const char *digit_hint(unsigned digits)
{
	return digits == 4 ? TR(PIN_FOUR_HINT, "4 digits then OK") : TR(PIN_DIGIT_HINT, "6 digits then OK");
}

static void start_look(void)
{
#if CONFIG_UI_COLOR
	ui_theme_set((uint8_t)ui_svc_setting_get(UI_SET_THEME));
	ui_accent_set((uint8_t)ui_svc_setting_get(UI_SET_ACCENT));
#endif
	if (!lang_set(lang_find(ui_svc_setting_get(UI_SET_LANGUAGE))))
		lang_set(LANG_ENGLISH);
	ui_layout_init();
}

#if CONFIG_CODEPLUG_LOCK
// A factory reset of a radio with a protected codeplug: a line and a bar, drawn for every percent
static uint8_t wipe_shown;

static void wipe_step(uint32_t done, uint32_t total)
{
	uint8_t percent = (uint8_t)(done * 100u / total);
	hal_delay_ms(1);		// the watchdog's feed, and the other tasks' turn
	if (percent == wipe_shown)
		return;
	wipe_shown = percent;
	int w = gfx_width(), h = gfx_height(), bar = w * 3 / 4, tall = h / 16;
	gfx_frame_begin();
	gfx_clear(ui_col.bg);
	ui_draw_title(ui_layout.medium, 0, h / 5, w, NULL, TR(CPLOCK_ERASING, "Erasing codeplug"), ui_col.fg);
	gfx_rect((w - bar) / 2, h / 2, bar, tall, ui_col.fg);
	gfx_fill((w - bar) / 2, h / 2, bar * percent / 100, tall, ui_col.fg);
	ui_draw_title(ui_layout.small, 0, h - ui_layout.small->h - 3, w, NULL, TR(CPLOCK_KEEP_ON, "Keep the radio on"), ui_col.dim);
	gfx_flush();
}
#endif

void ui_pin_startup(void)
{
	settings_pin_boot();
	bool display = false;
#if CONFIG_CODEPLUG_LOCK
	if (settings_wipe_pending()) {
		display = gfx_init(board.display);
		start_look();
		wipe_shown = 101;
		(void)settings_wipe_end(storage_wipe(wipe_step));
		settings_pin_boot();
	}
#endif
	if (!settings_pin_enabled())
		return;
	display = display || gfx_init(board.display);
	start_look();
	unsigned digits = settings_startup_digits();
	pin_input_t in = { 0 };
	uint8_t attempts = 0;
	uint32_t retry = 0, stable = board.input->scan(), previous = stable;
	bool redraw = true, invalid = false, was_waiting = false;
	for (;;) {
		if (!board.power->switch_on()) {
			board.display->set_backlight(0);
			board.power->latch(false);
			while (!board.power->switch_on())
				hal_delay_ms(100);
			board.power->latch(true);
			board.display->set_backlight(100);
			in = (pin_input_t){ 0 };
			redraw = true;
		}
		uint32_t now = hal_millis();
		bool waiting = wait_active(now, retry);
		uint32_t raw = board.input->scan();
		if (raw == previous && raw != stable) {
			uint8_t action = stable == 0 ? boot_action(raw) : ACT_NONE;
			stable = raw;
			if (!waiting && pin_digit(&in, action, digits)) {
				invalid = false;
				redraw = true;
			} else if (!waiting && action == ACT_SELECT && in.digits == digits) {
				bool unlock = settings_pin_matches(in.value);
				in = (pin_input_t){ 0 };
				if (unlock)
					return;
				retry = delay_tries(&attempts, now);
				invalid = true;
				redraw = true;
			}
		}
		previous = raw;
		if (display && (redraw || waiting != was_waiting)) {
			gfx_frame_begin();
			pin_draw(TR(PIN_ENTER_STARTUP, "Enter startup PIN"), &in, digits, wait_active(now, retry) ?
				TR(PIN_RETRY_LATER, "Wait before retrying") : invalid ? TR(PIN_WRONG, "Incorrect PIN") :
				digit_hint(digits));
			gfx_flush();
		}
		redraw = false;
		was_waiting = waiting;
		hal_delay_ms(INPUT_SCAN_MS);
	}
}

void ui_pin_menu(ui_pin_mode_t mode)
{
	if (ui_key_is_injected())
		return;
	bool read_mode = mode == UI_PIN_CODEPLUG;
	menu.use_read_pin = read_mode || (mode == UI_PIN_PROGRAMMING_ACCESS && !settings_programming_protected() && settings_read_pin_enabled());
	bool configured = menu.use_read_pin ? settings_read_pin_enabled() : settings_pin_enabled();
	if (!settings_pin_can_store() || !keypad_available()) {
		ui_toast(TR(PIN_UNAVAILABLE, "PIN setup unavailable"));
		return;
	}
	if (mode != UI_PIN_CHANGE && mode != UI_PIN_CODEPLUG && !configured) {
		ui_toast(menu.use_read_pin ? TR(CPLOCK_OFF, "Codeplug password off") : TR(PIN_NOT_SET, "Startup PIN is off"));
		return;
	}
	if (mode == UI_PIN_PROGRAMMING_ACCESS) {
		if (!settings_programming_protected() && !settings_read_pin_enabled()) {
			ui_toast(TR(PIN_CPS_PROTECTION_OFF, "Programming lock is off"));
			return;
		}
	}
	menu.mode = mode;
	menu.opening_programming = !settings_programming_allowed();
	menu.step = configured ? PIN_OLD : PIN_NEW;
	menu.changing = false;
	menu.input = (pin_input_t){ 0 };
	menu.next_pin = 0;
	ui_push(SCR_PIN, 0);
	settings_pin_prompt(true);
}

static uint8_t menu_digits(void)
{
	return menu.use_read_pin ? 6 : menu.step == PIN_OLD ? settings_startup_digits() : 4;
}

static void menu_draw(void)
{
	const char *title = menu.step == PIN_NEW ? (menu.use_read_pin ? TR(CPLOCK_NEW, "New codeplug password") : TR(PIN_ENTER_NEW, "New startup PIN")) :
		menu.step == PIN_CONFIRM ? (menu.use_read_pin ? TR(CPLOCK_AGAIN, "Repeat the password") : TR(PIN_ENTER_AGAIN, "Repeat new PIN")) :
		menu.use_read_pin ? TR(CPLOCK_TITLE, "Codeplug password") :
		menu.mode == UI_PIN_PROGRAMMING_ACCESS ? (!menu.opening_programming ?
			TR(PIN_CPS_RELOCK, "PIN to relock programming") : TR(PIN_CPS_ENTER, "PIN for programming")) :
		menu.mode == UI_PIN_PROGRAMMING_SETUP ? (settings_programming_protected() ?
			TR(PIN_CPS_DISABLE, "PIN to remove lock") : TR(PIN_CPS_ENABLE, "PIN to lock programming")) :
		TR(PIN_ENTER_CURRENT, "Enter current PIN");
	const char *status = wait_active(hal_millis(), menu.deadline) ?
		TR(PIN_RETRY_LATER, "Wait before retrying") : digit_hint(menu_digits());
	pin_draw(title, &menu.input, menu_digits(), status);
	ui_draw_banner(&ui_st);
}

static void menu_leave(void)
{
	menu.input = (pin_input_t){ 0 };
	menu.next_pin = 0;
	settings_pin_prompt(false);
}

static bool menu_key(const input_event_t *ev)
{
	if (ev->gesture != GESTURE_PRESS)
		return false;
	if (wait_active(hal_millis(), menu.deadline))
		return ev->action != ACT_BACK;
	if (pin_digit(&menu.input, ev->action, menu_digits()))
		return true;
	if (ev->action != ACT_SELECT)
		return false;
	if (menu.input.digits != menu_digits()) {
		ui_toast(digit_hint(menu_digits()));
		return true;
	}
	uint32_t pin = menu.input.value;
	menu.input = (pin_input_t){ 0 };
	switch (menu.step) {
	case PIN_OLD:
#if CONFIG_CODEPLUG_LOCK
		if (!(menu.use_read_pin ? settings_read_pin_matches(pin) : settings_pin_matches(pin))) {
#else
		if (!settings_pin_matches(pin)) {
#endif
			menu.deadline = delay_tries(&menu.attempts, hal_millis());
			ui_toast(TR(PIN_WRONG, "Incorrect PIN"));
			break;
		}
		menu.attempts = 0;
		switch (menu.mode) {
		case UI_PIN_CODEPLUG:
#if CONFIG_CODEPLUG_LOCK
			ui_pop();
			ui_push(SCR_CPLOCK, 0);
#endif
			break;
		case UI_PIN_REMOVE:
			settings_pin_clear();
			ui_pop();
			ui_toast(TR(PIN_NOT_SET, "Startup PIN is off"));
			break;
		case UI_PIN_PROGRAMMING_SETUP: {
			bool on = !settings_programming_protected();
			settings_programming_protect(on);
			ui_pop();
			ui_toast(on ? TR(PIN_CPS_LOCKED, "Programming locked") :
				 TR(PIN_CPS_PROTECTION_OFF, "Programming lock is off"));
			break;
		}
		case UI_PIN_PROGRAMMING_ACCESS: {
			bool open = menu.opening_programming;
			settings_programming_grant(open);
			ui_pop();
			ui_toast(open ? TR(PIN_CPS_UNLOCKED, "Programming unlocked") : TR(PIN_CPS_LOCKED, "Programming locked"));
			break;
		}
		case UI_PIN_CHANGE:
			menu.step = PIN_NEW;
			break;
		}
		break;
	case PIN_NEW:
		menu.next_pin = pin;
		menu.step = PIN_CONFIRM;
		break;
	case PIN_CONFIRM:
		if (pin != menu.next_pin) {
			menu.next_pin = 0;
			menu.step = PIN_NEW;
			ui_toast(TR(PIN_MISMATCH, "PINs do not match"));
			break;
		}
#if CONFIG_CODEPLUG_LOCK
		if (menu.use_read_pin) {
			settings_read_pin_set(pin, hal_micros());
			ui_pop();
			if (!menu.changing)
				ui_push(SCR_CPLOCK, 0);	// what it covers
			ui_toast(TR(CPLOCK_ON, "Codeplug password on"));
			break;
		}
#endif
		settings_pin_set(pin, hal_micros(), 4);
		ui_pop();
		ui_toast(TR(PIN_SET, "Startup PIN is on"));
		break;
	}
	return true;
}

const ui_scr_def_t ui_pin_screen = {
	.name = "local-pin", .flags = SF_NO_STRIP, .draw = menu_draw, .key = menu_key, .leave = menu_leave,
};

#if CONFIG_CODEPLUG_LOCK
// Settings > My radio > Codeplug password, once the password was given: what it covers, a new one, or none
enum { LOCK_NEW = 3, LOCK_REMOVE, LOCK_ROWS };
static const uint8_t lock_rows[LOCK_NEW] = { SETTINGS_LOCK_BOTH, SETTINGS_LOCK_READ, SETTINGS_LOCK_WRITE };

static uint16_t lock_count(void) { return LOCK_ROWS; }

static void lock_item(uint16_t i, ui_item_t *it)
{
	const char *label = i == 0 ? TR(CPLOCK_BOTH, "Read and write") : i == 1 ? TR(CPLOCK_READ, "Reading only") :
		i == 2 ? TR(CPLOCK_WRITE, "Writing only") : i == LOCK_NEW ? TR(CPLOCK_CHANGE, "New password") :
		TR(CPLOCK_REMOVE, "Remove password");
	str_copy(it->label, sizeof it->label, label);
	if (i < LOCK_NEW && lock_rows[i] == settings_lock_what())
		str_copy(it->value, sizeof it->value, TR(VALUE_ON, "On"));
}

static void lock_select(uint16_t i, bool hold)
{
	(void)hold;
	if (ui_key_is_injected())
		return;
	if (i < LOCK_NEW) {
		settings_lock_cover(lock_rows[i]);
		return;
	}
	ui_pop();
	if (i == LOCK_NEW) {
		ui_pin_menu(UI_PIN_CODEPLUG);
		menu.step = PIN_NEW;
		menu.changing = true;
	} else {
		settings_read_pin_clear();
		ui_toast(TR(CPLOCK_OFF, "Codeplug password off"));
	}
}

static const char *lock_body(void) { return TR(CPLOCK_BODY, "A computer needs the password for:"); }

const ui_scr_def_t ui_cplock_screen = {
	.name = "cplock", .flags = SF_LIST, .prefix = TRN(CPLOCK_TITLE, "Codeplug password"), .body = lock_body,
	.count = lock_count, .item = lock_item, .select = lock_select,
};
#endif
#endif
