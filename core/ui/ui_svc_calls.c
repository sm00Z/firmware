// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The sm00Z Authors
// The UI's side of the calls recorded and the call history (ui_svc.h): reads go to the stores, what writes the flash is a job
// of the housekeeping task
#include "config.h"
#if CONFIG_CALL_RECORD
#include "ui/ui_svc.h"
#include "app/task_stack.h"
#include "storage/storage.h"
#include "storage/callhist.h"
#include "radio/alert_sound.h"
#include "hal_time.h"
#include "radio/radio.h"
#include "board.h"
#include "fmt.h"
#if CONFIG_CPSTORE
#include "codeplug/cpstore.h"
#endif

static struct { callrec_ref_t r; uint8_t op; } job;
static volatile uint8_t done, result;

bool ui_svc_rec_prev(callrec_ref_t *r, callrec_info_t *i) { return callrec_prev(r, i); }
void ui_svc_rec_play(const callrec_ref_t *r, const callrec_info_t *i) { radio_rec_play(r, i); }
void ui_svc_rec_play_last(void) { radio_rec_play_last(); }
void ui_svc_rec_stop(void) { radio_rec_stop(); }
void ui_svc_rec_view(radio_rec_view_t *v) { radio_rec_view(v); }
void ui_svc_rec_stats(callrec_stats_t *s) { callrec_stats(s); }

static void run(void *ctx)
{
	(void)ctx;
	bool ok = job.op == UI_REC_DELETE ? callrec_delete(&job.r) : callrec_lock(&job.r, job.op == UI_REC_LOCK);
	result = ok;
	done++;
}

bool ui_svc_rec_op(uint8_t op, const callrec_ref_t *r)
{
	job.op = op;
	job.r = *r;
	return storage_job_post(run, NULL);
}

uint8_t ui_svc_rec_done(bool *ok)
{
	*ok = result != 0;
	return done;
}

uint32_t ui_svc_hist_last(uint32_t *count)
{
	*count = callhist_count();
	return callhist_last();
}
bool ui_svc_hist_get(uint32_t n, callrec_info_t *i) { return callhist_get(n, i); }
void ui_svc_hist_clear(void) { callhist_clear(); }

#if CONFIG_ALERTS
bool ui_svc_alert_add(alert_t *a)
{
	a->time = radio_rec_time(hal_millis());
	a->tz = radio_rec_tz();
	return alertlog_add(a);
}
uint32_t ui_svc_alert_last(uint32_t *count)
{
	*count = alertlog_count();
	return alertlog_last();
}
bool ui_svc_alert_get(uint32_t n, alert_t *a) { return alertlog_get(n, a); }
void ui_svc_alert_clear(void) { alertlog_clear(); }
void ui_svc_alert_try(uint8_t kind, uint8_t sound) { radio_req_beep(ALERT_REQ_TRY(kind, sound)); }
#endif

// The least free since power-on, in bytes: the RTOS pool, the interrupts' stack, then each task's stack
static bool memory_line(uint8_t i, sbuf_t *b)
{
#if CONFIG_TASK_STACKS
	task_stack_t t;
	uint32_t now, least;
	if (i == 0) {
		task_stack_heap(&now, &least);
		sb_str(b, "least free: pool ");
		sb_u32(b, least, 1);
		return true;
	}
	if (i == 1) {
		sb_str(b, "stack irq ");
		if (task_stack_irq(&least))
			sb_u32(b, least, 1);
		return true;
	}
	if (!task_stack_one(i - 2u, &t))
		return false;
	sb_str(b, "stack ");
	sb_str(b, t.name);
	sb_chr(b, ' ');
	sb_u32(b, t.free_bytes, 1);
	return true;
#else
	(void)i;
	(void)b;
	return false;
#endif
}

// Erase counts are of the most worn sector, about: each area is written round and round. The chip is rated for 100,000
bool ui_svc_storage_line(uint8_t i, char *buf, uint8_t len)
{
	callrec_stats_t s;
	storage_stats_t st;
	sbuf_t b;
	sb_init(&b, buf, len);
	switch (i) {
	case 0:
		callrec_stats(&s);
		sb_str(&b, "calls ");
		sb_u32(&b, s.sectors * 4u, 1);
		sb_str(&b, "KB erased ");
		sb_u32(&b, s.lap, 1);
		sb_chr(&b, 'x');
		return true;
	case 1:
		callrec_stats(&s);
		sb_str(&b, "lock ");
		sb_u32(&b, s.locked * 4u, 1);
		sb_str(&b, "KB bad ");
		sb_u32(&b, s.bad, 1);
		sb_str(&b, " lost ");
		sb_u32(&b, s.lost, 1);
		return true;
	case 2: {
		uint32_t slots = board.flash != NULL && board.flash->map != NULL ? board.flash->map->history_size / 32u : 0;
		sb_str(&b, "log ");
		sb_u32(&b, callhist_count(), 1);
		sb_str(&b, " erased ");
		sb_u32(&b, slots != 0 ? callhist_last() / slots : 0, 1);
		sb_chr(&b, 'x');
		return true;
	}
#if CONFIG_CPSTORE
	case 3:
		sb_str(&b, "codeplug erased ");
		sb_u32(&b, (cpstore_seq() + 1u) / 2u, 1);	// two copies, in turn
		sb_chr(&b, 'x');
		return true;
#endif
	case CONFIG_CPSTORE ? 4 : 3:
		storage_get_stats(&st);
		sb_str(&b, "flash errors ");
		sb_u32(&b, st.errors, 1);
		return true;
	default:
		return memory_line((uint8_t)(i - (CONFIG_CPSTORE ? 5u : 4u)), &b);
	}
}
#endif
