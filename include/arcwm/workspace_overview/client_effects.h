#pragma once

#include <stdbool.h>
#include <stdint.h>

struct wlr_scene_buffer;
struct wlr_box;
struct wlr_scene_tree;
struct wlr_fbox;
struct Client;
struct wsov_live_effects;

static inline struct wsov_live_effects *
wsov_live_effects_create(struct wlr_scene_tree *tree, struct Client *c) {
	(void)tree; (void)c;
	return NULL;
}
static inline void wsov_live_effects_destroy(struct wsov_live_effects *fx) {
	(void)fx;
}
static inline void
wsov_live_effects_update(struct wsov_live_effects *fx, const struct wlr_box *box,
                         const struct wlr_box *clip, ...) {
	(void)fx; (void)box; (void)clip;
}
static inline void
wsov_live_effects_apply_surface(struct wsov_live_effects *fx,
                                struct wlr_scene_buffer *buf, ...) {
	(void)fx; (void)buf;
}
