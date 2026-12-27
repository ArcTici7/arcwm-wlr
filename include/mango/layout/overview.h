#ifndef __LAYOUT_OVERVIEW_H__
#define __LAYOUT_OVERVIEW_H__ 1

#include "mango/common/types.h"
#include <scenefx/types/fx/clipped_region.h>
#include <stdbool.h>
#include <stdint.h>

typedef struct { float x, y, w, h; } OvPlacedRect;
typedef struct { float x, y; } OvPoint;
typedef struct { Client *c; float orig_w; float orig_h; float area; } OvLayoutItem;

static inline int compare_layout_items(const void *a, const void *b) { (void)a; (void)b; return 0; }
static inline bool try_place(OvPlacedRect *placed, int placed_cnt, float w, float h, float gap, float avail_w, float avail_h, OvPlacedRect *out, OvPoint *cands, OvPoint *feas) {
	(void)placed; (void)placed_cnt; (void)w; (void)h; (void)gap; (void)avail_w; (void)avail_h; (void)out; (void)cands; (void)feas;
	return false;
}
static inline void overview_scale(Monitor *m) { (void)m; }
static inline void overview_layout_column(Monitor *m, Client **items, int cnt, float x, float top, float col_w, float col_h, float gap) {
	(void)m; (void)items; (void)cnt; (void)x; (void)top; (void)col_w; (void)col_h; (void)gap;
}
static inline void overview_scale_tab(Monitor *m) { (void)m; }
static inline void create_jump_hints(Monitor *m) { (void)m; }
static inline void begin_jump_mode(Monitor *m) { (void)m; }
static inline void finish_jump_mode(Monitor *m) { (void)m; }
static inline void overview(Monitor *m) { (void)m; }

#endif
