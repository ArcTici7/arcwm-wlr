#include "arcwm/layout/arrange.h"
#include "arcwm/animation/tag.h"
#include "arcwm/common/server.h"
#include "arcwm/dispatch/bind.h"
#include "arcwm/input/pointer.h"
#include "arcwm/ipc/ipc.h"
#include "arcwm/layout/dwindle.h"
#include "arcwm/layout/layout.h"
#include "arcwm/manage/client.h"
#include "arcwm/manage/misc.h"
#include "arcwm/manage/monitor.h"

void resize_tile_dwindle(Client *gc, bool isdrag, int32_t offsetx,
						 int32_t offsety, bool isvertical) {
	(void)isvertical;
	if (!isdrag) {
		dwindle_resize_client_step(gc->mon, gc, offsetx, offsety);
		return;
	}
	dwindle_resize_client(gc->mon, gc);
}

void resize_tile_client(Client *gc, bool isdrag, int32_t offsetx,
						int32_t offsety) {
	if (!gc || gc->isfullscreen || gc->ismaximizescreen || !gc->mon)
		return;
	/* Coalesce keyboard repeats and pointer motion to once per output frame. */
	if (gc->mon->last_resize_frame == gc->mon->frame_serial)
		return;
	gc->mon->last_resize_frame = gc->mon->frame_serial;
	gc->mon->resize_ignore_skip_frame = true;

	const Layout *current_layout =
		gc->mon->pertag->ltidxs[get_client_tag_idx(gc)];
	if (current_layout && current_layout->id == DWINDLE)
		resize_tile_dwindle(gc, isdrag, offsetx, offsety, true);
}

bool special_keep_bg_client(Monitor *m, Client *c) {
	return is_special_active(m) && !c->isminimized &&
		   ((m->pertag->prevtag > 0 &&
			 (c->tags & (1 << (m->pertag->prevtag - 1)))) ||
			(c->tags & (m->tagset[m->seltags ^ 1] & ~TAG0_MASK)));
}

void pre_calculate_before_arrange(Monitor *m, bool want_animation,
								  bool from_view, bool only_calculate) {
	Client *c = NULL;

	m->visible_clients = 0;
	m->visible_tiling_clients = 0;
	m->visible_scroll_tiling_clients = 0;
	m->visible_fake_tiling_clients = 0;
	m->hide_clients = 0;

	wl_list_for_each(c, &server.clients, link) {
		bool visible = VISIBLEON(c, m);

		if (!only_calculate && VISIBLEON(m->sel, m) && !ISFULLSCREEN(m->sel) &&
			!m->sel->isoverlay &&
			!(config.float_full_to_top && m->sel->isfloating) && visible &&
			ISFULLSCREEN(c) && !c->isoverlay) {
			clear_fullscreen_and_maximize_screen_state(c);
		}
		if (c->mon == m && (c->isglobal || c->isunglobal))
			c->tags = m->tagset[m->seltags];
		if (from_view && m->sel == NULL && c->isglobal && visible)
			client_focus(c, (FocusOpts){.lift = true});
		if (visible) {
			if (!c->isunglobal)
				m->visible_clients++;
			if (ISTILED(c))
				m->visible_tiling_clients++;
			if (ISFAKETILED(c))
				m->visible_fake_tiling_clients++;
		}
	}

	wl_list_for_each(c, &server.clients, link) {
		if (c->iskilling || c->mon != m)
			continue;

		if (VISIBLEON(c, m)) {
			if (!only_calculate)
				set_arrange_visible(m, c, want_animation);
		} else if (special_keep_bg_client(m, c)) {
			c->tag_visible = true;
			client_update_visibility(c);
			c->animation.running = false;
			c->animation.tagining = false;
			c->animation.tagouting = false;
		} else if (!only_calculate && c != server.grab_client) {
			set_arrange_hidden(m, c, want_animation);
		}

		if (!only_calculate) {
			client_sync_layer(c);
			if (c->ismaximizescreen && !c->animation.tagouted &&
				!c->animation.tagouting && VISIBLEON(c, m)) {
				reset_maximizescreen_size(c);
			}
		}
	}

	special_update_dim(m);
}

// remap tags through map; unmapped tags stay as-is.
uint32_t tag_remap_mask(uint32_t tags, const uint32_t *map) {
	uint32_t out = tags & ~server.tagmask;
	for (uint32_t i = 1; i <= (uint32_t)config.tag_num; i++) {
		if (tags & (1u << (i - 1)))
			out |= map[i] ? (1u << (map[i] - 1)) : (1u << (i - 1));
	}
	return out;
}

static void tag_gather_reset_slot(Monitor *m, uint32_t tag) {
	tag_slot_set_defaults(m, tag);
	m->pertag->no_hide[tag] = 0;
	m->pertag->no_render_border[tag] = 0;
	m->pertag->open_as_floating[tag] = 0;
	m->pertag->dwindle_root[tag] = NULL;
	m->pertag->scroller_state[tag] = NULL;
	m->pertag->tab_state[tag] = NULL;
	for (int32_t i = 0; i < config.tag_rules_count; i++) {
		const ConfigTagRule *tr = &config.tag_rules[i];
		if (tag_rule_matches_monitor(tr, m) &&
			(tr->id_wildcard || tr->id == (int32_t)tag))
			tag_rule_apply_to_slot(m, tr, tag);
	}
	m->pertag->ltidxs[tag] = m->pertag->config_ltidxs[tag];
}

void tag_gather_move_pertag(Monitor *m, uint32_t dst, uint32_t src) {
	m->pertag->nmasters[dst] = m->pertag->nmasters[src];
	m->pertag->mfacts[dst] = m->pertag->mfacts[src];
	m->pertag->no_hide[dst] = m->pertag->no_hide[src];
	m->pertag->no_render_border[dst] = m->pertag->no_render_border[src];
	m->pertag->open_as_floating[dst] = m->pertag->open_as_floating[src];
	m->pertag->dwindle_root[dst] = m->pertag->dwindle_root[src];
	m->pertag->config_ltidxs[dst] = m->pertag->config_ltidxs[src];
	m->pertag->ltidxs[dst] = m->pertag->ltidxs[src];
	m->pertag->scroller_state[dst] = m->pertag->scroller_state[src];
	m->pertag->tab_state[dst] = m->pertag->tab_state[src];
	tag_gather_reset_slot(m, src);
}

void tag_gather_apply(Monitor *m) {
	Client *c;
	uint32_t occupied = 0;
	uint32_t map[tag_num_MAX + 1] = {0};
	uint32_t i, next = 1, k;
	bool changed = false;
	if (!m || m->iscleanuping)
		return;
	wl_list_for_each(c, &server.clients, link) {
		if (c->mon == m && !c->iskilling && !(c->tags & TAG0_MASK))
			occupied |= c->tags & server.tagmask;
	}
	occupied |= m->tagset[m->seltags] & server.tagmask;
	for (i = 1; i <= (uint32_t)config.tag_num; i++) {
		if (occupied & (1u << (i - 1))) {
			map[i] = next++;
			if (map[i] != i)
				changed = true;
		} else {
			map[i] = 0;
		}
	}
	if (!changed)
		return;
	wl_list_for_each(c, &server.clients, link) {
		if (c->mon != m || c->iskilling || (c->tags & TAG0_MASK))
			continue;
		c->tags = tag_remap_mask(c->tags, map);
	}
	m->tagset[m->seltags] = tag_remap_mask(m->tagset[m->seltags], map);
	m->tagset[m->seltags ^ 1] = tag_remap_mask(m->tagset[m->seltags ^ 1], map);
	m->ovbk_current_tagset = tag_remap_mask(m->ovbk_current_tagset, map);
	m->ovbk_prev_tagset = tag_remap_mask(m->ovbk_prev_tagset, map);
	if (m->pertag->curtag <= (uint32_t)config.tag_num && map[m->pertag->curtag])
		m->pertag->curtag = map[m->pertag->curtag];
	if (m->pertag->prevtag <= (uint32_t)config.tag_num &&
		map[m->pertag->prevtag])
		m->pertag->prevtag = map[m->pertag->prevtag];
	for (i = 1; i <= (uint32_t)config.tag_num; i++) {
		if (map[i] && map[i] != i)
			tag_gather_move_pertag(m, map[i], i);
	}
	k = next - 1;
	for (i = k + 1; i <= (uint32_t)config.tag_num; i++)
		tag_gather_reset_slot(m, i);
}

Layout layouts[1] = {
	{"DW", dwindle, "dwindle", DWINDLE},
};

bool special_handle_empty_view(Monitor *m, bool from_view) {
	if (!is_special_active(m)) {
		m->special_empty_view = false;
		return false;
	}
	if (special_has_clients(m)) {
		m->special_empty_view = false;
		return false;
	}
	if (from_view) {
		m->special_empty_view = true;
		return false;
	}
	if (!m->special_empty_view) {
		toggle_special_tag_mon(m);
		return true;
	}
	return false;
}

void arrange(Monitor *m, bool want_animation, bool from_view) {
	if (!m || m->iscleanuping || !m->wlr_output->enabled)
		return;
	if (!m->sel)
		m->sel = client_focus_top(m);
	if (special_handle_empty_view(m, from_view))
		return;

	pre_calculate_before_arrange(m, want_animation, from_view, false);

	bool is_tag0 = is_special_active(m);
	special_sync_top_layer(is_tag0);
	int32_t saved_oh = m->gappoh, saved_ov = m->gappov;
	int32_t saved_ih = m->gappih, saved_iv = m->gappiv;
	if (is_tag0) {
		m->gappoh = m->special_gappoh;
		m->gappov = m->special_gappov;
		m->gappih = m->special_gappih;
		m->gappiv = m->special_gappiv;
	}

	dwindle(m);

	if (is_tag0) {
		m->gappoh = saved_oh;
		m->gappov = saved_ov;
		m->gappih = saved_ih;
		m->gappiv = saved_iv;
	}
	if (config.tag_gather)
		tag_gather_apply(m);
	if (!server.start_drag_window)
		pointer_process_motion(0, NULL, 0, 0, 0, 0);
	printstatus(IPC_WATCH_ARRANGGE);
}
