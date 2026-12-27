#ifndef __OVERVIEW_OVERVIEW_H__
#define __OVERVIEW_OVERVIEW_H__ 1

#include "arcwm/common/types.h"
#include "arcwm/dispatch/bind.h"
#include <scenefx/types/fx/clipped_region.h>
#include <stdbool.h>
#include <stdint.h>

static inline bool mango_overview_blocks_client_input_on(const Monitor *m) { (void)m; return false; }
static inline void mango_overview_input_barrier_begin(Monitor *m) { (void)m; }
static inline void mango_overview_input_barrier_end(Monitor *m) { (void)m; }
static inline uint32_t want_restore_fullscreen(Client *target_client) { (void)target_client; return 0; }
static inline void handle_overview_card_surface_commit(struct wl_listener *listener, void *data) { (void)listener; (void)data; }
static inline void handle_overview_card_surface_destroy(struct wl_listener *listener, void *data) { (void)listener; (void)data; }
static inline void overview_card_surface_add(struct wlr_surface *surface, int sx, int sy, void *data) { (void)surface; (void)sx; (void)sy; (void)data; }
static inline void overview_layout_card(Client *c) { (void)c; }
static inline void overview_update_jump_label(Client *c) { (void)c; }
static inline void overview_destroy_card(Client *c) { (void)c; }
static inline void overview_card_set_corner_radii(Client *c, struct fx_corner_radii corners) { (void)c; (void)corners; }
static inline void overview_backup_surface(Client *c) { (void)c; }
static inline void overview_backup(Client *c) { (void)c; }
static inline void overview_restore(Client *c, const Arg *arg) { (void)c; (void)arg; }

#endif
