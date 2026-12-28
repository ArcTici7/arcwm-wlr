#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

struct Monitor;

enum arcwm_scanout_reason {
	SCANOUT_OK = 0,
	SCANOUT_NO_FULLSCREEN,
	SCANOUT_OVERLAY_OR_LAYER_ACTIVE,
	SCANOUT_SCENEFX_EFFECT_ACTIVE,
	SCANOUT_BUFFER_INCOMPATIBLE,
	SCANOUT_SOFTWARE_CURSOR,
	SCANOUT_COMMIT_FAILED,
};

struct arcwm_gaming_status {
	bool direct_scanout_active;
	enum arcwm_scanout_reason scanout_reason;
	bool tearing_requested;
	bool tearing_allowed;
	bool tearing_presented;
	uint64_t scanout_frames;
	uint64_t composed_frames;
	uint64_t tearing_frames;
	int32_t focused_max_fps;
	int32_t held_surface_count;
};

void arcwm_gaming_update_output(struct Monitor *m, bool direct_scanout,
								bool tearing_requested, bool tearing_presented,
								enum arcwm_scanout_reason reason);
void arcwm_gaming_remove_output(struct Monitor *m);
const char *arcwm_scanout_reason_str(enum arcwm_scanout_reason reason);
int arctl_format_gaming_json(struct Monitor *m, char *buf, size_t len);
