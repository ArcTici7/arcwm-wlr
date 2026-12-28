#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

struct Monitor;

enum arcwm_scanout_reason {
	SCANOUT_OK = 0,
	SCANOUT_NO_FULLSCREEN,
	SCANOUT_COLOR_TRANSFORM,
	SCANOUT_NOT_POSSIBLE,
	SCANOUT_COMMIT_FAILED,
};

struct arcwm_gaming_status {
	bool direct_scanout_active;
	enum arcwm_scanout_reason scanout_reason;
	bool tearing_requested;
	bool tearing_presented;
	uint64_t scanout_frames;
	uint64_t composed_frames;
	uint64_t tearing_frames;
};

void arcwm_gaming_update_output(struct Monitor *m, bool committed,
								bool direct_scanout, bool tearing_requested,
								bool tearing_presented);
void arcwm_gaming_remove_output(struct Monitor *m);
int arctl_format_gaming_json(struct Monitor *m, char *buf, size_t len);
