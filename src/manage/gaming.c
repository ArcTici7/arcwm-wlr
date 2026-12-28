#include "arcwm/manage/gaming.h"
#include "arcwm/common/server.h"
#include "arcwm/manage/client.h"
#include "arcwm/manage/monitor.h"
#include "arcwm/manage/throttle.h"
#include <stdio.h>
#include <string.h>
#include "arcwm/config/parse.h"

#define MAX_GAMING_OUTPUTS 16

struct gaming_slot {
	struct Monitor *mon;
	struct arcwm_gaming_status status;
};

static struct gaming_slot g_slots[MAX_GAMING_OUTPUTS];

static struct arcwm_gaming_status *slot_for(struct Monitor *m) {
	if (!m)
		return NULL;
	int free_idx = -1;
	for (int i = 0; i < MAX_GAMING_OUTPUTS; i++) {
		if (g_slots[i].mon == m)
			return &g_slots[i].status;
		if (free_idx < 0 && !g_slots[i].mon)
			free_idx = i;
	}
	if (free_idx >= 0) {
		g_slots[free_idx].mon = m;
		memset(&g_slots[free_idx].status, 0, sizeof(g_slots[free_idx].status));
		return &g_slots[free_idx].status;
	}
	return NULL;
}

static const char *scanout_reason_str(enum arcwm_scanout_reason reason) {
	switch (reason) {
	case SCANOUT_OK:
		return "ok";
	case SCANOUT_NO_FULLSCREEN:
		return "no_fullscreen";
	case SCANOUT_COLOR_TRANSFORM:
		return "color_transform";
	case SCANOUT_NOT_POSSIBLE:
		return "not_possible";
	case SCANOUT_COMMIT_FAILED:
		return "commit_failed";
	}
	return "unknown";
}

/* Runs on every frame: only record what happened. */
void arcwm_gaming_update_output(struct Monitor *m, bool committed,
								bool direct_scanout, bool tearing_requested,
								bool tearing_presented) {
	struct arcwm_gaming_status *st = slot_for(m);
	if (!st)
		return;

	st->direct_scanout_active = direct_scanout;
	st->tearing_requested = tearing_requested;
	st->tearing_presented = tearing_presented;

	if (!committed)
		st->scanout_reason = SCANOUT_COMMIT_FAILED;
	else if (direct_scanout)
		st->scanout_reason = SCANOUT_OK;
	else if (!m->sel || !m->sel->isfullscreen)
		st->scanout_reason = SCANOUT_NO_FULLSCREEN;
	else if (m->icc_transform)
		st->scanout_reason = SCANOUT_COLOR_TRANSFORM;
	else
		st->scanout_reason = SCANOUT_NOT_POSSIBLE;

	if (!committed)
		return;
	if (direct_scanout)
		st->scanout_frames++;
	else
		st->composed_frames++;
	if (tearing_presented)
		st->tearing_frames++;
}

void arcwm_gaming_remove_output(struct Monitor *m) {
	if (!m)
		return;
	for (int i = 0; i < MAX_GAMING_OUTPUTS; i++) {
		if (g_slots[i].mon == m) {
			memset(&g_slots[i], 0, sizeof(g_slots[i]));
			return;
		}
	}
}

int arctl_format_gaming_json(struct Monitor *m, char *buf, size_t len) {
	if (!m || !buf || len == 0)
		return -1;
	struct arcwm_gaming_status *st = slot_for(m);
	if (!st)
		return -1;
	int32_t focused_max_fps =
		(m->sel && m->sel->max_fps > 0) ? m->sel->max_fps : 0;
	const char *out_name =
		(m->wlr_output && m->wlr_output->name) ? m->wlr_output->name : "unknown";
	return snprintf(
		buf, len,
		"{\"output\":\"%s\",\"direct_scanout\":%s,\"scanout_reason\":\"%s\","
		"\"tearing_requested\":%s,\"tearing_allowed\":%s,\"tearing_presented\":%s,"
		"\"scanout_frames\":%llu,\"composed_frames\":%llu,\"tearing_frames\":%llu,"
		"\"focused_max_fps\":%d,\"held_surface_count\":%d}\n",
		out_name,
		st->direct_scanout_active ? "true" : "false",
		scanout_reason_str(st->scanout_reason),
		st->tearing_requested ? "true" : "false",
		config.allow_tearing ? "true" : "false",
		st->tearing_presented ? "true" : "false",
		(unsigned long long)st->scanout_frames,
		(unsigned long long)st->composed_frames,
		(unsigned long long)st->tearing_frames,
		focused_max_fps,
		throttle_held_count());
}
