#ifndef ___ARRANGE_H__
#define ___ARRANGE_H__

#include "arcwm/common/types.h"
#include <stdbool.h>
#include <stdint.h>

static inline void set_size_per(Monitor *m, Client *c, bool reset_proportion) {
	(void)m;
	(void)c;
	(void)reset_proportion;
}

void resize_tile_dwindle(Client *gc, bool isdrag, int32_t offsetx,
						 int32_t offsety, bool isvertical);
void resize_tile_client(Client *gc, bool isdrag, int32_t offsetx,
						int32_t offsety);
bool special_keep_bg_client(Monitor *m, Client *c);
void pre_calculate_before_arrange(Monitor *m, bool want_animation,
								  bool from_view, bool only_calculate);
uint32_t tag_remap_mask(uint32_t tags, const uint32_t *map);
void tag_gather_apply(Monitor *m);
void tag_gather_move_pertag(Monitor *m, uint32_t dst, uint32_t src);
void arrange(Monitor *m, bool want_animation, bool from_view);
bool special_handle_empty_view(Monitor *m, bool from_view);

#endif
