#include "arcwm/manage/client.h"
#include "arcwm/animation/client.h"
#include "arcwm/common/input-event-codes.h"
#include "arcwm/common/log.h"
#include "arcwm/common/scene_node.h"
#include "arcwm/common/server.h"
#include "arcwm/common/util.h"
#include "arcwm/dispatch/bind.h"
#include "arcwm/ext-protocol/foreign-toplevel.h"
#include "arcwm/ext-protocol/text-input.h"
#include "arcwm/input/keyboard.h"
#include "arcwm/input/pointer.h"
#include "arcwm/input/seat.h"
#include "arcwm/ipc/ipc.h"
#include "arcwm/layout/arrange.h"
#include "arcwm/layout/dwindle.h"
#include "arcwm/layout/layout.h"
#include "arcwm/manage/drag_drop.h"
#include "arcwm/manage/layer.h"
#include "arcwm/manage/misc.h"
#include "arcwm/manage/monitor.h"
#include "arcwm/manage/throttle.h"
#include "arcwm/manage/xwayland_primary.h"
#include <fcntl.h>
#include <scenefx/render/fx_renderer/fx_renderer.h>
#include <scenefx/types/fx/blur_data.h>
#include <scenefx/types/fx/clipped_region.h>
#include <scenefx/types/wlr_scene.h>
#include <unistd.h>
#include <wlr/types/wlr_alpha_modifier_v1.h>
#include <wlr/types/wlr_buffer.h>
#include <wlr/types/wlr_color_management_v1.h>
#include <wlr/types/wlr_color_representation_v1.h>
#include <wlr/types/wlr_compositor.h>
#include <wlr/types/wlr_cursor.h>
#include <wlr/types/wlr_ext_foreign_toplevel_list_v1.h>
#include <wlr/types/wlr_foreign_toplevel_management_v1.h>
#include <wlr/types/wlr_fractional_scale_v1.h>
#include <wlr/types/wlr_layer_shell_v1.h>
#include <wlr/types/wlr_linux_drm_syncobj_v1.h>
#include <wlr/types/wlr_pointer_constraints_v1.h>
#include <wlr/types/wlr_presentation_time.h>
#include <wlr/types/wlr_seat.h>
#include <wlr/types/wlr_subcompositor.h>
#include <wlr/types/wlr_xcursor_manager.h>
#include <wlr/types/wlr_xdg_activation_v1.h>
#include <wlr/types/wlr_xdg_decoration_v1.h>
#include <wlr/types/wlr_xdg_shell.h>
#include <wlr/util/transform.h>
#ifdef XWAYLAND
#include <X11/Xlib.h>
#include <wlr/xwayland.h>
#include <xcb/xcb_icccm.h>
#endif

static const char broken[] = "broken";

int32_t client_is_x11(Client *c) {
#ifdef XWAYLAND
	return c->type == X11;
#endif
	return 0;
}

struct wlr_surface *client_surface(Client *c) {
#ifdef XWAYLAND
	if (client_is_x11(c))
		return c->surface.xwayland->surface;
#endif
	return c->surface.xdg->surface;
}

bool client_stay_focused_blocks(Client *incoming) {
	Client *current =
		server.selected_monitor ? server.selected_monitor->sel : NULL;
	if (!incoming || !current || incoming == current || !current->stayfocused ||
		current->iskilling || !current->mon)
		return false;

	struct wlr_surface *surface = client_surface(current);
	return surface && surface->mapped && VISIBLEON(current, current->mon);
}

bool client_uses_transparent_rendering(Client *c) {
	struct wlr_surface *surface = client_surface(c);
	if (!surface) {
		return false;
	}

	/* Client-requested wp_alpha_modifier_v1 state. */
	if (wlr_alpha_modifier_v1_get_surface_state(surface) != NULL) {
		return true;
	}

	/* Clients such as kitty render transparency directly into an alpha buffer.
	 */
	return surface->buffer && !wlr_buffer_is_opaque(&surface->buffer->base);
}
int32_t toplevel_from_wlr_surface(struct wlr_surface *s, Client **pc,
								  LayerSurface **pl) {
	struct wlr_xdg_surface *xdg_surface, *tmp_xdg_surface;
	struct wlr_surface *root_surface;
	struct wlr_layer_surface_v1 *layer_surface;
	Client *c = NULL;
	LayerSurface *l = NULL;
	int32_t type = -1;
#ifdef XWAYLAND
	struct wlr_xwayland_surface *xsurface;
#endif

	if (!s)
		return -1;
	root_surface = wlr_surface_get_root_surface(s);

#ifdef XWAYLAND
	if ((xsurface = wlr_xwayland_surface_try_from_wlr_surface(root_surface))) {
		c = xsurface->data;
		type = c->type;
		goto end;
	}
#endif

	if ((layer_surface =
			 wlr_layer_surface_v1_try_from_wlr_surface(root_surface))) {
		l = layer_surface->data;
		type = LayerShell;
		goto end;
	}

	xdg_surface = wlr_xdg_surface_try_from_wlr_surface(root_surface);
	while (xdg_surface) {
		tmp_xdg_surface = NULL;
		switch (xdg_surface->role) {
		case WLR_XDG_SURFACE_ROLE_POPUP:
			if (!xdg_surface->popup || !xdg_surface->popup->parent)
				return -1;

			tmp_xdg_surface = wlr_xdg_surface_try_from_wlr_surface(
				xdg_surface->popup->parent);

			if (!tmp_xdg_surface)
				return toplevel_from_wlr_surface(xdg_surface->popup->parent, pc,
												 pl);

			xdg_surface = tmp_xdg_surface;
			break;
		case WLR_XDG_SURFACE_ROLE_TOPLEVEL:
			c = xdg_surface->data;
			type = c->type;
			goto end;
		case WLR_XDG_SURFACE_ROLE_NONE:
			return -1;
		}
	}

end:
	if (pl)
		*pl = l;
	if (pc)
		*pc = c;
	return type;
}
void client_activate_surface(struct wlr_surface *s, int32_t activated) {
	struct wlr_xdg_toplevel *toplevel;
#ifdef XWAYLAND
	struct wlr_xwayland_surface *xsurface;
	if ((xsurface = wlr_xwayland_surface_try_from_wlr_surface(s))) {
		if (activated && xsurface->minimized)
			wlr_xwayland_surface_set_minimized(xsurface, false);
		wlr_xwayland_surface_activate(xsurface, activated);
		return;
	}
#endif
	if ((toplevel = wlr_xdg_toplevel_try_from_wlr_surface(s)))
		wlr_xdg_toplevel_set_activated(toplevel, activated);
}

const char *client_get_appid(Client *c) {
#ifdef XWAYLAND
	if (client_is_x11(c))
		return c->surface.xwayland->class ? c->surface.xwayland->class
										  : "broken";
#endif
	return c->surface.xdg->toplevel->app_id ? c->surface.xdg->toplevel->app_id
											: "broken";
}

uint32_t get_client_tag_idx(const Client *c) {
	if (!c || (c->tags & TAG0_MASK))
		return 0;
	return get_tags_first_tag_num(c->tags);
}

int32_t client_get_pid(Client *c) {
	pid_t pid;
#ifdef XWAYLAND
	if (client_is_x11(c))
		return c->surface.xwayland->pid;
#endif
	wl_client_get_credentials(c->surface.xdg->client->client, &pid, NULL, NULL);
	return pid;
}
void client_get_clip(Client *c, struct wlr_box *clip) {
	*clip = (struct wlr_box){
		.x = 0,
		.y = 0,
		.width = c->geom.width - 2 * c->bw,
		.height = c->geom.height - 2 * c->bw,
	};

#ifdef XWAYLAND
	if (client_is_x11(c))
		return;
#endif

	clip->x = c->surface.xdg->geometry.x;
	clip->y = c->surface.xdg->geometry.y;
}

void client_surface_get_source_box(struct wlr_surface *surface,
								   const struct wlr_fbox *surface_box,
								   struct wlr_fbox *source_box) {
	const struct wlr_surface_state *state = &surface->current;
	wlr_surface_get_buffer_source_box(surface, source_box);
	if (wlr_fbox_empty(surface_box) || state->width <= 0 ||
		state->height <= 0) {
		return;
	}

	int buffer_width = state->buffer_width;
	int buffer_height = state->buffer_height;
	wlr_fbox_transform(source_box, source_box, state->transform, buffer_width,
					   buffer_height);
	wlr_output_transform_coords(state->transform, &buffer_width,
								&buffer_height);

	source_box->x += surface_box->x * source_box->width / state->width;
	source_box->y += surface_box->y * source_box->height / state->height;
	source_box->width *= surface_box->width / state->width;
	source_box->height *= surface_box->height / state->height;

	wlr_fbox_transform(source_box, source_box,
					   wlr_output_transform_invert(state->transform),
					   buffer_width, buffer_height);
}

void client_get_geometry(Client *c, struct wlr_box *geom) {
#ifdef XWAYLAND
	if (client_is_x11(c)) {
		/* Converts the X11 geometry back to logical coordinates. */
		struct wlr_box xgeo = {
			.x = c->surface.xwayland->x,
			.y = c->surface.xwayland->y,
			.width = c->surface.xwayland->width,
			.height = c->surface.xwayland->height,
		};
		xwayland_x11_to_logical(&xgeo, c->xwayland_scale);
		*geom = xgeo;
		return;
	}
#endif
	*geom = c->surface.xdg->geometry;
}

Client *client_get_parent(Client *c) {
	Client *p = NULL;
#ifdef XWAYLAND
	if (client_is_x11(c)) {
		if (c->surface.xwayland->parent)
			toplevel_from_wlr_surface(c->surface.xwayland->parent->surface, &p,
									  NULL);
		return p;
	}
#endif
	if (c->surface.xdg->toplevel->parent)
		toplevel_from_wlr_surface(
			c->surface.xdg->toplevel->parent->base->surface, &p, NULL);
	return p;
}

#ifdef XWAYLAND
static bool client_is_transient_descendant(Client *client, Client *ancestor) {
	if (!client || !ancestor || client == ancestor || !client_is_x11(client) ||
		!client_is_x11(ancestor))
		return false;

	if (client->surface.xwayland->parent == ancestor->surface.xwayland)
		return true;

	for (size_t depth = 0; depth < 4; depth++) {
		Client *parent = client_get_parent(client);
		if (!parent || parent == client)
			return false;
		if (parent == ancestor)
			return true;
		client = parent;
	}
	return false;
}
#endif

int32_t client_has_children(Client *c) {
#ifdef XWAYLAND
	if (client_is_x11(c))
		return !wl_list_empty(&c->surface.xwayland->children);
#endif
	/* surface.xdg->link is never empty because it always contains at least the
	 * surface itself. */
	return wl_list_length(&c->surface.xdg->link) > 1;
}

const char *client_get_title(Client *c) {
#ifdef XWAYLAND
	if (client_is_x11(c))
		return c->surface.xwayland->title ? c->surface.xwayland->title
										  : "broken";
#endif
	return c->surface.xdg->toplevel->title ? c->surface.xdg->toplevel->title
										   : "broken";
}
int32_t client_is_float_type(Client *c) {
	struct wlr_xdg_toplevel *toplevel;
	struct wlr_xdg_toplevel_state state;

#ifdef XWAYLAND
	if (client_is_x11(c)) {
		struct wlr_xwayland_surface *surface = c->surface.xwayland;
		xcb_size_hints_t *size_hints = surface->size_hints;

		if (!size_hints)
			return 0;

		if (surface->modal)
			return 1;

		if (wlr_xwayland_surface_has_window_type(
				surface, WLR_XWAYLAND_NET_WM_WINDOW_TYPE_DIALOG) ||
			wlr_xwayland_surface_has_window_type(
				surface, WLR_XWAYLAND_NET_WM_WINDOW_TYPE_SPLASH) ||
			wlr_xwayland_surface_has_window_type(
				surface, WLR_XWAYLAND_NET_WM_WINDOW_TYPE_TOOLBAR) ||
			wlr_xwayland_surface_has_window_type(
				surface, WLR_XWAYLAND_NET_WM_WINDOW_TYPE_UTILITY)) {
			return 1;
		}

		return size_hints && size_hints->min_width > 0 &&
			   size_hints->min_height > 0 &&
			   (size_hints->max_width == size_hints->min_width ||
				size_hints->max_height == size_hints->min_height);
	}
#endif

	toplevel = c->surface.xdg->toplevel;
	state = toplevel->current;
	return toplevel->parent || (state.min_width != 0 && state.min_height != 0 &&
								(state.min_width == state.max_width ||
								 state.min_height == state.max_height));
}
int32_t client_is_rendered_on_mon(Client *c, Monitor *m) {
	/* This is needed for when you don't want to check formal assignment,
	 * but rather actual displaying of the pixels.
	 * Usually VISIBLEON suffices and is also faster. */
	struct wlr_surface_output *s;
	int32_t unused_lx, unused_ly;
	if (!wlr_scene_node_coords(&c->scene->node, &unused_lx, &unused_ly))
		return 0;
	wl_list_for_each(s, &client_surface(c)->current_outputs,
					 link) if (s->output == m->wlr_output) return 1;
	return 0;
}

int32_t client_is_unmanaged(Client *c) {
#ifdef XWAYLAND
	if (client_is_x11(c))
		return c->surface.xwayland->override_redirect;
#endif
	return 0;
}
void client_notify_enter(struct wlr_surface *s, struct wlr_keyboard *kb) {
	if (!kb) {
		mango_seat_keyboard_notify_enter(server.seat, s, NULL, 0, NULL);
		return;
	}

	size_t num_keys = 0;
	uint32_t keys[WLR_KEYBOARD_KEYS_CAP];
	/* Skip keys consumed by keybindings; they were never sent to clients. */
	for (size_t i = 0; i < kb->num_keycodes && num_keys < WLR_KEYBOARD_KEYS_CAP;
		 i++) {
		if (!keyboard_is_bound_key(kb->keycodes[i] + 8))
			keys[num_keys++] = kb->keycodes[i];
	}
	mango_seat_keyboard_notify_enter(server.seat, s, keys, num_keys,
									 &kb->modifiers);
}

void client_send_close(Client *c) {
	if (!c)
		return;
#ifdef XWAYLAND
	if (client_is_x11(c)) {
		if (c->surface.xwayland)
			wlr_xwayland_surface_close(c->surface.xwayland);
		return;
	}
#endif
	if (c->surface.xdg && c->surface.xdg->toplevel)
		wlr_xdg_toplevel_send_close(c->surface.xdg->toplevel);
}
void client_set_border_color(Client *c, const float color[4]) {
	wlr_scene_rect_set_color(c->border, color);
}

void client_set_state_colors(Client *c, const float border_color[4],
							 const float dim_color[4]) {
	client_set_border_color(c, border_color);

	if (c->dim_node) {
		mango_dim_node_set_color(c->dim_node, dim_color);
	}
}

static void client_notify_fullscreen(Client *c, int32_t fullscreen) {
#ifdef XWAYLAND
	if (client_is_x11(c)) {
		wlr_xwayland_surface_set_fullscreen(c->surface.xwayland, fullscreen);
		return;
	}
#endif
	if (c->surface.xdg->toplevel->scheduled.fullscreen == (bool)fullscreen)
		return;

	wlr_xdg_toplevel_set_fullscreen(c->surface.xdg->toplevel, fullscreen);
}

void client_set_scale(struct wlr_surface *s, float scale) {
	wlr_fractional_scale_v1_notify_scale(s, scale);
	wlr_surface_set_preferred_buffer_scale(s, (int32_t)ceilf(scale));
}

/*
 * Clips the XWayland root surface via source_box.
 *
 * The X11 buffer is physical (apps render 1:1) while clip is mango logical
 * visibility. wlr_scene_subsurface_tree_set_clip would treat clip as surface
 * logical coordinates (XWayland state width/height is actually physical) and
 * scale up the content. Instead clip xwl_root_buffer directly with source_box +
 * dest_size: source_box uses physical coordinates (logical clip *
 * xwayland_scale) to sample 1:1, dest_size uses logical coordinates so display
 * stays logically scaled, and the buffer node is moved to the clip origin so
 * visible content stays at its on-screen position when the window overflows to
 * the left instead of spilling off-screen.
 *
 * A whole visible window uses xwayland_device_source_box instead, so the
 * sampled size matches the device-pixel box wlroots draws and a fractional
 * scale cannot stretch the buffer by one pixel.
 */
#ifdef XWAYLAND
/*
 * Device-pixel size wlroots draws a logical box into: wlr_scene rounds both
 * edges of the box separately (scale_box), so with fractional scaling the drawn
 * size is not round(size * scale) but depends on where the box sits on the
 * output.
 */
static int32_t xwayland_device_length(int32_t length, int32_t offset,
									  float scale) {
	return (int32_t)roundf((float)(offset + length) * scale) -
		   (int32_t)roundf((float)offset * scale);
}

/*
 * Source box (buffer pixels) that maps 1:1 onto the device-pixel box wlroots
 * draws for the logical box at (dest_x, dest_y) sized dest_w x dest_h; (win_x,
 * win_y) is the buffer's own logical origin.
 *
 * Sampling round(size * scale) pixels into a per-edge rounded device box
 * stretches the buffer by one pixel and blurs text at fractional scales. Using
 * the scene's own rounding keeps X11 content pixel-exact; the source box may
 * then overhang the buffer by that pixel, which samples the edge pixel again
 * instead of interpolating it.
 */
static void xwayland_device_source_box(Client *c, int32_t win_x, int32_t win_y,
									   int32_t dest_x, int32_t dest_y,
									   int32_t dest_w, int32_t dest_h,
									   struct wlr_fbox *src) {
	float scale = c->xwayland_scale > 0.f ? c->xwayland_scale : 1.f;
	int32_t mon_x = c->mon ? c->mon->m.x : 0;
	int32_t mon_y = c->mon ? c->mon->m.y : 0;

	src->x = (float)((int32_t)roundf((float)(dest_x - mon_x) * scale) -
					 (int32_t)roundf((float)(win_x - mon_x) * scale));
	src->y = (float)((int32_t)roundf((float)(dest_y - mon_y) * scale) -
					 (int32_t)roundf((float)(win_y - mon_y) * scale));
	src->width = (float)xwayland_device_length(dest_w, dest_x - mon_x, scale);
	src->height = (float)xwayland_device_length(dest_h, dest_y - mon_y, scale);
}
#endif

void client_update_xwayland_clip(Client *c, struct wlr_box *clip) {
#ifdef XWAYLAND
	if (!c->xwl_root_buffer || !c->xwl_root_buffer->buffer)
		return;
	struct wlr_buffer *buf = c->xwl_root_buffer->buffer;
	float scale = c->xwayland_scale > 0.f ? c->xwayland_scale : 1.f;

	/* Records the clip state so it can be restored after a surface commit. */
	c->xwl_clip = *clip;
	c->xwl_clip_active = true;

	if (clip->width <= 0 || clip->height <= 0)
		return;

	/* Buffer origin (client area) and its logical size. */
	int32_t win_x = c->geom.x + (int32_t)c->bw;
	int32_t win_y = c->geom.y + (int32_t)c->bw;
	int32_t inner_w = c->geom.width - 2 * (int32_t)c->bw;
	int32_t inner_h = c->geom.height - 2 * (int32_t)c->bw;
	int32_t current_w = c->animation.current.width - 2 * (int32_t)c->bw;
	int32_t current_h = c->animation.current.height - 2 * (int32_t)c->bw;

	/*
	 * Whole window visible: sample it exactly as the scene draws it, so a
	 * fractional scale cannot stretch the buffer by one pixel. When the scene
	 * draws the window one pixel wider or taller than the buffer, nearest
	 * filtering repeats a pixel instead of interpolating it (sampling outside
	 * the buffer is not allowed). A buffer that did not keep up with the window
	 * (mid-resize) is scaled instead.
	 */
	struct wlr_fbox src;
	bool nearest = false;
	bool device_aligned = clip->x == 0 && clip->y == 0 &&
						  clip->width == inner_w && clip->height == inner_h;
	if (device_aligned) {
		struct wlr_fbox dev;
		xwayland_device_source_box(c, win_x, win_y, win_x, win_y, inner_w,
								   inner_h, &dev);
		/*
		 * Cropping to the drawn box is 1:1 whatever the buffer size is, so a
		 * bigger buffer is always cropped (it may hold a stale or hint-clamped
		 * size). Only a smaller buffer needs nearest filtering to repeat a
		 * pixel, and only for rounding; a stale small buffer is scaled instead.
		 */
		bool overhang =
			dev.width > (float)buf->width || dev.height > (float)buf->height;
		if (dev.width <= 0.f || dev.height <= 0.f ||
			(overhang && (dev.width - (float)buf->width > 2.f ||
						  dev.height - (float)buf->height > 2.f))) {
			device_aligned = false;
		} else {
			nearest = overhang;
			src = (struct wlr_fbox){
				.x = dev.x,
				.y = dev.y,
				.width = MANGO_MIN(dev.width, (float)buf->width - dev.x),
				.height = MANGO_MIN(dev.height, (float)buf->height - dev.y),
			};
		}
	}

	if (!device_aligned) {
		src = (struct wlr_fbox){
			.x = (float)clip->x * scale,
			.y = (float)clip->y * scale,
			.width = (float)clip->width * scale,
			.height = (float)clip->height * scale,
		};
		if (client_animation_needs_scale(c) && current_w > 0 && current_h > 0) {
			src = (struct wlr_fbox){
				.x = (double)clip->x * buf->width / current_w,
				.y = (double)clip->y * buf->height / current_h,
				.width = (double)clip->width * buf->width / current_w,
				.height = (double)clip->height * buf->height / current_h,
			};
		}
		/* Clamps to the physical buffer bounds to prevent out-of-range
		 * sampling. */
		if (src.x < 0.f)
			src.x = 0.f;
		if (src.y < 0.f)
			src.y = 0.f;
		if (src.x + src.width > buf->width)
			src.width = buf->width - src.x;
		if (src.y + src.height > buf->height)
			src.height = buf->height - src.y;
		/*
		 * When the clip origin is beyond the buffer, src.width/height can
		 * become negative; guard against invalid source boxes so
		 * wlr_scene_buffer does not misbehave.
		 */
		if (src.width < 0.f)
			src.width = 0.f;
		if (src.height < 0.f)
			src.height = 0.f;
	}

	wlr_scene_buffer_set_source_box(c->xwl_root_buffer, &src);
	wlr_scene_buffer_set_filter_mode(c->xwl_root_buffer,
									 nearest ? WLR_SCALE_FILTER_NEAREST
											 : WLR_SCALE_FILTER_BILINEAR);
	wlr_scene_buffer_set_dest_size(c->xwl_root_buffer, clip->width,
								   clip->height);
	/* Moves the buffer node to the clip origin so visible content stays at its
	 * original on-screen position. */
	wlr_scene_node_set_position(&c->xwl_root_buffer->node, clip->x, clip->y);
#endif
}
/* Syncs the dest_size (logical size) of the XWayland root surface. */
void client_update_xwayland_dest_size(Client *c) {
#ifdef XWAYLAND
	if (!c->xwl_root_buffer || !c->xwl_root_buffer->buffer)
		return;
	/*
	 * While source_box clipping is active, restore the clip after surface
	 * commit so a still window is not forced back to full size once the
	 * animation ends.
	 */
	if (c->xwl_clip_active) {
		client_update_xwayland_clip(c, &c->xwl_clip);
		return;
	}
	struct wlr_buffer *buf = c->xwl_root_buffer->buffer;
	float scale = c->xwayland_scale > 0.f ? c->xwayland_scale : 1.f;
	int32_t w, h;
	if (client_is_unmanaged(c)) {
		w = (int32_t)roundf(buf->width / scale);
		h = (int32_t)roundf(buf->height / scale);
	} else {
		struct wlr_box cur = c->animation.current;
		w = cur.width - 2 * (int32_t)c->bw;
		h = cur.height - 2 * (int32_t)c->bw;
	}
	if (w > 0 && h > 0) {
		wlr_scene_buffer_set_dest_size(c->xwl_root_buffer, w, h);
		/* Restores full-buffer sampling and the origin; clears leftover clip
		 * state. */
		struct wlr_fbox full = {
			.x = 0,
			.y = 0,
			.width = buf->width,
			.height = buf->height,
		};
		wlr_scene_buffer_set_source_box(c->xwl_root_buffer, &full);
		wlr_scene_node_set_position(&c->xwl_root_buffer->node, 0, 0);
	}
#endif
}
uint32_t client_set_size(Client *c, uint32_t width, uint32_t height,
						 bool force_configure) {
#ifdef XWAYLAND
	if (client_is_x11(c)) {
		struct wlr_xwayland_surface *surface = c->surface.xwayland;

		/* Configure uses physical sizes (see client_get_x11_geometry). */
		struct wlr_box xgeo;
		client_get_x11_geometry(c, &xgeo);
		int32_t xw = xgeo.width;
		int32_t xh = xgeo.height;
		int32_t xx = xgeo.x;
		int32_t xy = xgeo.y;

		xcb_size_hints_t *size_hints = surface->size_hints;
		int32_t width = xw;
		int32_t height = xh;

		if (size_hints && xw < (int32_t)size_hints->min_width)
			width = size_hints->min_width;
		if (size_hints && xh < (int32_t)size_hints->min_height)
			height = size_hints->min_height;

		/*
		 * Skip an identical repeat: arrange reflows the same box many times
		 * while a window is opening. A client ConfigureRequest bypasses this,
		 * it must be answered even when the box is unchanged.
		 */
		if (!force_configure && c->xwl_req_valid && c->xwl_req_x == xx &&
			c->xwl_req_y == xy && c->xwl_req_w == width &&
			c->xwl_req_h == height) {
			return 0;
		}

		c->xwl_req_valid = true;
		c->xwl_req_x = xx;
		c->xwl_req_y = xy;
		c->xwl_req_w = width;
		c->xwl_req_h = height;
		wlr_xwayland_surface_configure(c->surface.xwayland, xx, xy, width,
									   height);
		return 1;
	}
#endif
	if ((int32_t)width == c->surface.xdg->toplevel->current.width &&
		(int32_t)height == c->surface.xdg->toplevel->current.height)
		return 0;

	return wlr_xdg_toplevel_set_size(c->surface.xdg->toplevel, (int32_t)width,
									 (int32_t)height);
}

void client_set_minimized(Client *c, bool minimize_window) {
#ifdef XWAYLAND
	if (client_is_x11(c)) {
		wlr_xwayland_surface_set_minimized(c->surface.xwayland,
										   minimize_window);
		return;
	}
#endif

	return;
}

void client_set_maximized(Client *c, bool maximized) {
	struct wlr_xdg_toplevel *toplevel;

#ifdef XWAYLAND
	if (client_is_x11(c)) {
		wlr_xwayland_surface_set_maximized(c->surface.xwayland, maximized,
										   maximized);
		return;
	}
#endif
	toplevel = c->surface.xdg->toplevel;
	wlr_xdg_toplevel_set_maximized(toplevel, maximized);
	return;
}

void client_set_tiled(Client *c, uint32_t edges) {
	struct wlr_xdg_toplevel *toplevel;
#ifdef XWAYLAND
	if (client_is_x11(c) && c->force_fakemaximize) {
		wlr_xwayland_surface_set_maximized(c->surface.xwayland,
										   edges != WLR_EDGE_NONE,
										   edges != WLR_EDGE_NONE);
		return;
	}
#endif

	toplevel = c->surface.xdg->toplevel;

	if (wl_resource_get_version(c->surface.xdg->toplevel->resource) >=
		XDG_TOPLEVEL_STATE_TILED_RIGHT_SINCE_VERSION) {
		wlr_xdg_toplevel_set_tiled(c->surface.xdg->toplevel, edges);
	}

	if (c->force_fakemaximize) {
		wlr_xdg_toplevel_set_maximized(toplevel, edges != WLR_EDGE_NONE);
	}
}

void client_sync_tiled_hint(Client *c) {
	if (!c)
		return;

	if (!c->isfloating || c->force_tiled_state) {
		client_set_tiled(c, WLR_EDGE_TOP | WLR_EDGE_BOTTOM | WLR_EDGE_LEFT |
								WLR_EDGE_RIGHT);
	} else {
		client_set_tiled(c, WLR_EDGE_NONE);
	}
}

int32_t client_should_ignore_focus(Client *c) {
#ifdef XWAYLAND
	if (client_is_x11(c)) {
		struct wlr_xwayland_surface *surface = c->surface.xwayland;
		if (!surface->hints)
			return 0;
		return !surface->hints->input;
	}
#endif
	return 0;
}

enum client_focus_mode {
	CLIENT_FOCUS_NEVER,
	CLIENT_FOCUS_ALWAYS,
};

static enum client_focus_mode client_get_focus_mode(Client *c) {
#ifdef XWAYLAND
	if (c && client_is_x11(c) && !client_is_unmanaged(c)) {
		struct wlr_xwayland_surface *surface = c->surface.xwayland;
		switch (wlr_xwayland_surface_icccm_input_model(surface)) {
		case WLR_ICCCM_INPUT_MODEL_PASSIVE:
		case WLR_ICCCM_INPUT_MODEL_LOCAL:
			return CLIENT_FOCUS_ALWAYS;
		case WLR_ICCCM_INPUT_MODEL_GLOBAL:
			if (!wlr_xwayland_surface_has_window_type(
					surface, WLR_XWAYLAND_NET_WM_WINDOW_TYPE_NORMAL) &&
				!wlr_xwayland_surface_has_window_type(
					surface, WLR_XWAYLAND_NET_WM_WINDOW_TYPE_DIALOG))
				return CLIENT_FOCUS_NEVER;
			if (!client_is_float_type(c))
				return CLIENT_FOCUS_ALWAYS;
			return client_should_ignore_focus(c) ? CLIENT_FOCUS_NEVER
												 : CLIENT_FOCUS_ALWAYS;
		case WLR_ICCCM_INPUT_MODEL_NONE:
			return CLIENT_FOCUS_NEVER;
		}
	}
#endif
	return CLIENT_FOCUS_ALWAYS;
}

int32_t client_is_x11_popup(Client *c) {

#ifdef XWAYLAND
	if (client_is_x11(c)) {
		struct wlr_xwayland_surface *surface = c->surface.xwayland;
		// Handles window types that do not need focus.
		const uint32_t no_focus_types[] = {
			WLR_XWAYLAND_NET_WM_WINDOW_TYPE_COMBO,
			WLR_XWAYLAND_NET_WM_WINDOW_TYPE_DND,
			WLR_XWAYLAND_NET_WM_WINDOW_TYPE_DROPDOWN_MENU,
			WLR_XWAYLAND_NET_WM_WINDOW_TYPE_MENU,
			WLR_XWAYLAND_NET_WM_WINDOW_TYPE_NOTIFICATION,
			WLR_XWAYLAND_NET_WM_WINDOW_TYPE_POPUP_MENU,
			WLR_XWAYLAND_NET_WM_WINDOW_TYPE_SPLASH,
			WLR_XWAYLAND_NET_WM_WINDOW_TYPE_TOOLTIP,
			WLR_XWAYLAND_NET_WM_WINDOW_TYPE_UTILITY};
		// Checks whether the window type must block focus.
		for (size_t i = 0;
			 i < sizeof(no_focus_types) / sizeof(no_focus_types[0]); ++i) {
			if (wlr_xwayland_surface_has_window_type(surface,
													 no_focus_types[i])) {
				return 1;
			}
		}
	}
#endif
	return 0;
}

int32_t client_should_global(Client *c) {

#ifdef XWAYLAND
	if (client_is_x11(c)) {
		struct wlr_xwayland_surface *surface = c->surface.xwayland;

		if (surface->sticky)
			return 1;
	}
#endif
	return 0;
}

int32_t client_should_overtop(Client *c) {

#ifdef XWAYLAND
	if (client_is_x11(c)) {
		struct wlr_xwayland_surface *surface = c->surface.xwayland;
		if (surface->above)
			return 1;
	}
#endif
	return 0;
}

int32_t client_wants_focus(Client *c) {
#ifdef XWAYLAND
	return client_is_unmanaged(c) &&
		   wlr_xwayland_surface_override_redirect_wants_focus(
			   c->surface.xwayland) &&
		   wlr_xwayland_surface_icccm_input_model(c->surface.xwayland) !=
			   WLR_ICCCM_INPUT_MODEL_NONE;
#endif
	return 0;
}

int32_t client_wants_fullscreen(Client *c) {
#ifdef XWAYLAND
	if (client_is_x11(c))
		return c->surface.xwayland->fullscreen;
#endif
	return c->surface.xdg->toplevel->requested.fullscreen;
}

static void client_move_to_requested_fullscreen_output(Client *c) {
	if (!c || client_is_x11(c) || !c->surface.xdg ||
		!c->surface.xdg->toplevel || !client_surface(c)->mapped || !c->mon)
		return;

	if (!client_wants_fullscreen(c))
		return;

	if (c->isfullscreen)
		return;

	struct wlr_output *output =
		c->surface.xdg->toplevel->requested.fullscreen_output;
	if (!output || output == c->mon->wlr_output)
		return;

	Monitor *m = output->data;
	if (!m)
		return;

	client_set_monitor(c, m, c->tags, false);
}

bool client_request_minimize(Client *c, void *data) {

#ifdef XWAYLAND
	if (client_is_x11(c)) {
		struct wlr_xwayland_minimize_event *event = data;
		return event->minimize;
	}
#endif

	return c->surface.xdg->toplevel->requested.minimized;
}

bool client_request_maximize(Client *c, void *data) {
#ifdef XWAYLAND
	if (client_is_x11(c)) {
		struct wlr_xwayland_surface *surface = c->surface.xwayland;
		return surface->maximized_vert || surface->maximized_horz;
	}
#endif

	return c->surface.xdg->toplevel->requested.maximized;
}

void client_set_size_bound(Client *c) {
	struct wlr_xdg_toplevel *toplevel;
	struct wlr_xdg_toplevel_state state;

#ifdef XWAYLAND
	if (client_is_x11(c)) {
		struct wlr_xwayland_surface *surface = c->surface.xwayland;
		xcb_size_hints_t *size_hints = surface->size_hints;

		if (!size_hints)
			return;

		/* size_hints are X11 physical sizes; convert back to logical before
		 * comparing. */
		float scale = c->xwayland_scale > 0.f ? c->xwayland_scale : 1.f;
		int32_t min_w = (int32_t)roundf(size_hints->min_width / scale);
		int32_t min_h = (int32_t)roundf(size_hints->min_height / scale);
		int32_t max_w = (int32_t)roundf(size_hints->max_width / scale);
		int32_t max_h = (int32_t)roundf(size_hints->max_height / scale);

		if ((uint32_t)c->geom.width - 2 * c->bw < (uint32_t)min_w && min_w > 0)
			c->geom.width = min_w + 2 * c->bw;
		if ((uint32_t)c->geom.height - 2 * c->bw < (uint32_t)min_h && min_h > 0)
			c->geom.height = min_h + 2 * c->bw;
		if ((uint32_t)c->geom.width - 2 * c->bw > (uint32_t)max_w && max_w > 0)
			c->geom.width = max_w + 2 * c->bw;
		if ((uint32_t)c->geom.height - 2 * c->bw > (uint32_t)max_h && max_h > 0)
			c->geom.height = max_h + 2 * c->bw;
		return;
	}
#endif

	toplevel = c->surface.xdg->toplevel;
	state = toplevel->current;
	if ((uint32_t)c->geom.width - 2 * c->bw < state.min_width &&
		state.min_width > 0) {
		c->geom.width = state.min_width + 2 * c->bw;
	}
	if ((uint32_t)c->geom.height - 2 * c->bw < state.min_height &&
		state.min_height > 0) {
		c->geom.height = state.min_height + 2 * c->bw;
	}
	if ((uint32_t)c->geom.width - 2 * c->bw > state.max_width &&
		state.max_width > 0) {
		c->geom.width = state.max_width + 2 * c->bw;
	}
	if ((uint32_t)c->geom.height - 2 * c->bw > state.max_height &&
		state.max_height > 0) {
		c->geom.height = state.max_height + 2 * c->bw;
	}
}

bool check_hit_no_border(Client *c) {
	bool hit_no_border = false;

	if (!c->mon)
		return false;

	if (c->tags <= 0)
		return false;

	if (!server.render_border) {
		hit_no_border = true;
	}

	if (c->mon && !c->mon->isoverview &&
		c->mon->pertag->no_render_border[get_client_tag_idx(c)]) {
		hit_no_border = true;
	}

	if (config.no_border_when_single && c && c->mon &&
		((ISSCROLLTILED(c) && c->mon->visible_fake_tiling_clients == 1) ||
		 c->mon->visible_clients == 1)) {
		hit_no_border = true;
	}

	if (config.monocle_no_border && ISFAKETILED(c) && !c->mon->isoverview &&
		is_monocle_layout(c->mon)) {
		hit_no_border = true;
	}
	return hit_no_border;
}

Client *get_client_by_id_or_title(const char *arg_id, const char *arg_title) {
	Client *target_client = NULL;
	const char *appid, *title;
	Client *c = NULL;
	wl_list_for_each(c, &server.clients, link) {
		if (!config.scratchpad_cross_monitor &&
			c->mon != server.selected_monitor) {
			continue;
		}

		if (c->dim_node) {
			mango_dim_node_destroy(c->dim_node);
			c->dim_node = NULL;
		}

		if (c->image_capture_scene) {
			wlr_scene_node_destroy(&c->image_capture_scene->tree.node);
			c->image_capture_scene = NULL;
			c->image_capture_tree = NULL;
			c->image_capture_scene_surface = NULL;
			c->image_capture_source = NULL;
		}

		init_client_properties(c);

		if (c->type == XDGShell)
			client_cleanup_wayland_surface_scaling(c);
		wlr_scene_node_destroy(&c->scene->node);
		/* This must run after client_set_monitor() and the generic focus
		 * cleanup.
		 */
		printstatus(IPC_WATCH_ARRANGGE);
		pointer_process_motion(0, NULL, 0, 0, 0, 0);
	}

	void handle_client_destroy(struct wl_listener * listener, void *data) {
		/* Called when the xdg_toplevel is destroyed. */
		Client *c = wl_container_of(listener, c, destroy);
		client_drag_card_cancel(c);
		wl_list_remove(&c->destroy.link);
		wl_list_remove(&c->set_title.link);
		wl_list_remove(&c->fullscreen.link);
		wl_list_remove(&c->maximize.link);
		wl_list_remove(&c->minimize.link);
#ifdef XWAYLAND
		if (c->type != XDGShell) {
			wl_list_remove(&c->activate.link);
			wl_list_remove(&c->associate.link);
			wl_list_remove(&c->configure.link);
			wl_list_remove(&c->dissociate.link);
			wl_list_remove(&c->set_hints.link);
		} else
#endif
		{
			wl_list_remove(&c->commit.link);
			wl_list_remove(&c->map.link);
			wl_list_remove(&c->unmap.link);
		}
		/*
		 * Decoration listeners are attached to deco->events; wlroots tears down
		 * decorations around the toplevel, so remove the listeners when the
		 * client/toplevel is destroyed.
		 */
		if (c->decoration) {
			wl_list_remove(&c->destroy_decoration.link);
			wl_list_remove(&c->set_decoration_mode.link);
		}
		pointer_client_destroyed(c);
		client_tag_states_remove(c);
		free(c);
	}

	void handle_client_request_fullscreen(struct wl_listener * listener,
										  void *data) {
		Client *c = wl_container_of(listener, c, fullscreen);

		if (!c || c->iskilling || client_is_parked(c))
			return;

		client_move_to_requested_fullscreen_output(c);
		client_set_fullscreen(c, client_wants_fullscreen(c), true);
	}

	void handle_client_request_maximize(struct wl_listener * listener,
										void *data) {

		Client *c = wl_container_of(listener, c, maximize);

		if (!c || !c->mon || c->iskilling || c->ignore_maximize ||
			client_is_parked(c))
			return;

		if (!client_is_x11(c) && !c->surface.xdg->initialized) {
			return;
		}

		if (client_request_maximize(c, data)) {
			client_set_maximize_screen(c, 1, true);
		} else {
			client_set_maximize_screen(c, 0, true);
		}
	}

	void handle_client_request_minimize(struct wl_listener * listener,
										void *data) {
		(void)listener;
		(void)data;
	}

	void handle_client_set_title(struct wl_listener * listener, void *data) {
		Client *c = wl_container_of(listener, c, set_title);

		if (!c || c->iskilling)
			return;

		const char *title = client_get_title(c);

		struct wayland_string wayland_title;
		const char *clamped_title = wayland_string_set(&wayland_title, title);
		if (c->foreign_toplevel)
			wlr_foreign_toplevel_handle_v1_set_title(c->foreign_toplevel,
													 clamped_title);
		if (c->ext_foreign_toplevel) {
			wlr_ext_foreign_toplevel_handle_v1_update_state(
				c->ext_foreign_toplevel,
				&(struct wlr_ext_foreign_toplevel_handle_v1_state){
					.title = clamped_title,
					.app_id = c->ext_foreign_toplevel->app_id,
				});
		}
		if (c == client_focus_top(c->mon))
			printstatus(IPC_WATCH_ARRANGGE);
	}

	void handle_client_activation_request(struct wl_listener * listener,
										  void *data) {
		struct wlr_xdg_activation_v1_request_activate_event *event = data;
		Client *c = NULL;
		toplevel_from_wlr_surface(event->surface, &c, NULL);

		if (!c || !c->foreign_toplevel)
			return;

		if (client_stay_focused_blocks(c)) {
			if (c != client_focus_top(server.selected_monitor)) {
				c->isurgent = 1;
				if (client_surface(c)->mapped)
					client_update_border_color(c);
			}
			return;
		}

		if (config.focus_on_activate && !c->istagsilent &&
			c != server.selected_monitor->sel) {
			if (c->tags & TAG0_MASK) {
				if (is_special_active(c->mon)) {
					client_focus(c, (FocusOpts){.lift = true});
				} else {
					toggle_special_tag_mon(c->mon);
				}
				return;
			}
			client_active(c);
		} else if (c != client_focus_top(server.selected_monitor)) {
			c->isurgent = 1;
			if (client_surface(c)->mapped)
				client_update_border_color(c);
			printstatus(IPC_WATCH_ARRANGGE);
		}
	}

	void pending_kill_client(Client * c) {
		if (!c || c->iskilling)
			return;
		client_send_close(c);
	}

	bool client_blur_uses_wallpaper(Client * c) {
		if (!c)
			return false;
		return config.blur_optimized ||
			   blur_layer_on_wallpaper(client_target_layer(c));
	}

	void client_sync_blur_optimized(Client * c) {
		if (!c || !c->blur)
			return;
		wlr_scene_blur_set_should_only_blur_bottom_layer(
			c->blur, client_blur_uses_wallpaper(c));
	}

	void iter_xdg_scene_buffers(struct wlr_scene_buffer * buffer, int32_t sx,
								int32_t sy, void *user_data) {
		Client *c = user_data;

		struct wlr_scene_surface *scene_surface =
			wlr_scene_surface_try_from_buffer(buffer);
		if (!scene_surface) {
			return;
		}

		struct wlr_surface *surface = scene_surface->surface;
		/* we dont blur subsurfaces */
		if (wlr_subsurface_try_from_wlr_surface(surface) != NULL)
			return;

		if (config.blur && c && !c->no_blur) {
			client_sync_blur_optimized(c);
		}
	}

	void scene_buffer_apply_opacity(struct wlr_scene_buffer * buffer,
									int32_t sx, int32_t sy, void *data) {
		wlr_scene_buffer_set_opacity(buffer, *(double *)data);
	}

	void client_set_opacity(Client * c, double opacity) {
		opacity = CLAMP_FLOAT(opacity, 0.0f, 1.0f);
		wlr_scene_node_for_each_buffer(&c->scene_surface->node,
									   scene_buffer_apply_opacity, &opacity);
	}

	void client_ensure_constraint(Client * c) {
		if (!c || !client_surface(c)) {
			return;
		}
		struct wlr_pointer_constraint_v1 *constraint;
		wl_list_for_each(constraint, &server.pointer_constraints->constraints,
						 link) {
			if (constraint->surface == client_surface(c)) {
				pointer_constrain_cursor(constraint);
				break;
			}
		}
	}

	static void end_xdg_popup_grab(void) {
		if (!server.xdg_shell || !server.seat ||
			wl_list_empty(&server.xdg_shell->popup_grabs))
			return;

		struct wlr_xdg_popup_grab *grab =
			wl_container_of(server.xdg_shell->popup_grabs.next, grab, link);
		if (grab->seat != server.seat)
			return;

		if (server.seat->pointer_state.grab == &grab->pointer_grab)
			wlr_seat_pointer_end_grab(server.seat);
		if (server.seat->keyboard_state.grab == &grab->keyboard_grab)
			wlr_seat_keyboard_end_grab(server.seat);
		if (server.seat->touch_state.grab == &grab->touch_grab)
			wlr_seat_touch_end_grab(server.seat);
	}

	void client_focus(Client * c, FocusOpts opts) {
		Client *last_focus_client = NULL;
		Monitor *um = NULL;

		struct wlr_surface *old_keyboard_focus_surface =
			server.seat->keyboard_state.focused_surface;

		if (server.session_locked)
			return;

		if (c && c->iskilling)
			return;

		struct wlr_surface *surface = c ? client_surface(c) : NULL;
		if (c && (!surface || !surface->mapped))
			return;

		if (c && c->no_focus)
			return;

		if (client_get_focus_mode(c) == CLIENT_FOCUS_NEVER)
			return;

#ifdef XWAYLAND
		if (opts.sloppy) {
			Client *focused =
				server.selected_monitor ? server.selected_monitor->sel : NULL;
			if (client_is_transient_descendant(focused, c))
				return;
		}

#endif

		if (c && opts.lift)
			client_raise_group(c);

		if (c && client_surface(c) == old_keyboard_focus_surface &&
			server.selected_monitor && server.selected_monitor->sel) {
			client_ensure_constraint(c);
			return;
		}

		if (server.selected_monitor && server.selected_monitor->sel &&
			server.selected_monitor->sel != c &&
			server.selected_monitor->sel->foreign_toplevel) {
			wlr_foreign_toplevel_handle_v1_set_activated(
				server.selected_monitor->sel->foreign_toplevel, false);
		}

		last_focus_client =
			server.selected_monitor ? server.selected_monitor->sel : NULL;
		struct wlr_surface *focused_surface =
			server.seat->pointer_state.focused_surface;
		Client *focused_client = NULL;
		LayerSurface *focused_layer = NULL;
		toplevel_from_wlr_surface(focused_surface, &focused_client,
								  &focused_layer);
		if ((c && focused_layer) ||
			(!focused_layer && (!c || focused_client != c)))
			end_xdg_popup_grab();

		if (c && !c->iskilling && !client_is_unmanaged(c) && c->mon) {

			set_selected_monitor(c->mon);
			server.selected_monitor->prevsel = server.selected_monitor->sel;
			server.selected_monitor->sel = c;
			throttle_flush_client(c);
			c->isfocusing = true;

			check_vrr_enable(c);

			if (last_focus_client && !last_focus_client->iskilling &&
				last_focus_client != c) {
				last_focus_client->isfocusing = false;
				client_set_unfocused_opacity_animation(last_focus_client);
			}

			client_set_focused_opacity_animation(c);

			// decide whether need to re-arrange

			// change focus link position
			wl_list_remove(&c->flink);
			wl_list_insert(&server.focus_stack, &c->flink);

			// change border color
			c->isurgent = 0;
		}

		// update other monitor focus disappear
		wl_list_for_each(um, &server.monitors, link) {
			if (um->wlr_output->enabled && um != server.selected_monitor &&
				um->sel && !um->sel->iskilling && um->sel->isfocusing) {

				um->sel->isfocusing = false;
				client_set_unfocused_opacity_animation(um->sel);

				if (um->sel->foreign_toplevel) {
					wlr_foreign_toplevel_handle_v1_set_activated(
						um->sel->foreign_toplevel, false);
				}
			}
		}

		if (c && !c->iskilling && c->foreign_toplevel)
			wlr_foreign_toplevel_handle_v1_set_activated(c->foreign_toplevel,
														 true);

		/* Deactivate old client if focus is changing */
		if (old_keyboard_focus_surface &&
			(!c || client_surface(c) != old_keyboard_focus_surface)) {
			/* If an exclusive_focus layer is focused, don't focus or activate
			 * the client, but only update its position in focus_stack to render
			 * its border with focuscolor and focus it after the exclusive_focus
			 * layer is closed. */
			Client *w = NULL;
			LayerSurface *l = NULL;
			int32_t type =
				toplevel_from_wlr_surface(old_keyboard_focus_surface, &w, &l);
			if (type == LayerShell && l->scene->node.enabled &&
				l->layer_surface->current.layer >=
					ZWLR_LAYER_SHELL_V1_LAYER_TOP &&
				l == server.exclusive_focus) {
				return;
			} else if (w && w == server.exclusive_focus &&
					   client_wants_focus(w)) {
				return;
				/* Don't deactivate old_keyboard_focus_surface client if the new
				 * one wants focus, as this causes issues with winecfg and
				 * probably other clients */
			} else if (w && !client_is_unmanaged(w) &&
					   (!c || !client_wants_focus(c))) {
				client_activate_surface(old_keyboard_focus_surface, 0);
			}
		}
		printstatus(IPC_WATCH_ARRANGGE);

		if (!c) {

			if (server.selected_monitor && server.selected_monitor->sel &&
				(!VISIBLEON(server.selected_monitor->sel,
							server.selected_monitor) ||
				 server.selected_monitor->sel->iskilling ||
				 !client_surface(server.selected_monitor->sel)->mapped)) {
				server.selected_monitor->sel->isfocusing = false;
				client_set_unfocused_opacity_animation(
					server.selected_monitor->sel);
				server.selected_monitor->sel = NULL;
			}

			// clear text input focus state
			mango_im_relay_set_focus(server.input_method_relay, NULL);
			mango_seat_keyboard_notify_clear_focus(server.seat);
			check_vrr_enable(c);
			if (server.active_constraint) {
				pointer_constrain_cursor(NULL);
			}
			pointer_check_confine_client();
			return;
		}

		/* Change cursor surface */
		pointer_process_motion(0, NULL, 0, 0, 0, 0);

		/* Have a client, so focus its top-level wlr_surface */
		client_notify_enter(client_surface(c),
							wlr_seat_get_keyboard(server.seat));

		/* Set text input focus after keyboard enter, matching sway. This avoids
		 * clients such as kitty issuing a second enable which clears the cursor
		 * rectangle before the position is updated. */
		mango_im_relay_set_focus(server.input_method_relay, client_surface(c));

		/* Activate the new client */
		client_activate_surface(client_surface(c), 1);

		if (server.active_constraint &&
			server.active_constraint->surface != client_surface(c)) {
			pointer_constrain_cursor(NULL);
		}

		if (!server.active_constraint && !opts.sloppy && config.warpcursor &&
			config.cursor_open_warp && c->is_pending_open_animation) {
			pointer_warp_to_client(c);
		}

		client_ensure_constraint(c);

		pointer_check_confine_client();
	}

	void client_active(Client * c) {
		uint32_t target;

		if (client_is_unmanaged(c)) {
			client_focus(c, (FocusOpts){.lift = true});
			return;
		}

		if (!c->mon)
			return;

		target = get_tags_first_tag(c->tags);
		client_view_on_monitor(&(Arg){.ui = target}, true, c->mon, true);
		client_focus(c, (FocusOpts){.lift = true});
	}

	void client_view_on_monitor(const Arg *arg, bool want_animation, Monitor *m,
								bool changefocus) {
		uint32_t i, tmptag;

		if (!m)
			return;

		if (arg->ui == 0) {
			return;
		}

		if (arg->ui == UINT32_MAX) {
			if (m->tagset[0] != m->tagset[1]) {
				m->pertag->prevtag =
					get_tags_first_tag_num(m->tagset[m->seltags]);
				m->seltags ^= 1; /* toggle sel tagset */
				m->pertag->curtag =
					get_tags_first_tag_num(m->tagset[m->seltags]);
				goto toggleseltags;
			} else {
				return;
			}
		}

		if ((m->tagset[m->seltags] & arg->ui & (TAGMASK | TAG0_MASK)) != 0) {
			want_animation = false;
		}

		m->seltags ^= 1; /* toggle sel tagset */

		if (arg->ui & (TAGMASK | TAG0_MASK)) {
			m->tagset[m->seltags] = arg->ui & (TAGMASK | TAG0_MASK);
			tmptag = m->pertag->curtag;

			if (arg->ui & TAG0_MASK)
				m->pertag->curtag = 0;
			else {
				for (i = 0; !(arg->ui & 1 << i) &&
							i < (uint32_t)config.tag_num && arg->ui != 0;
					 i++)
					;
				m->pertag->curtag = i >= (uint32_t)config.tag_num
										? (uint32_t)config.tag_num
										: i + 1;
			}

			m->pertag->prevtag =
				tmptag == m->pertag->curtag ? m->pertag->prevtag : tmptag;
		} else {
			tmptag = m->pertag->prevtag;
			m->pertag->prevtag = m->pertag->curtag;
			m->pertag->curtag = tmptag;
		}

	toggleseltags:

		if (changefocus)
			client_focus(client_focus_top(m), (FocusOpts){.lift = true});
		arrange(m, want_animation, true);
		printstatus(IPC_WATCH_ARRANGGE);
	}

	void client_switch_view(const Arg *arg, bool want_animation) {
		Monitor *m = NULL;
		if (arg->i) {
			client_view_on_monitor(arg, want_animation, server.selected_monitor,
								   true);
			wl_list_for_each(m, &server.monitors, link) {
				if (!m->wlr_output->enabled || m == server.selected_monitor)
					continue;
				// only arrange, not change monitor focus
				client_view_on_monitor(arg, want_animation, m, false);
			}
		} else {
			client_view_on_monitor(arg, want_animation, server.selected_monitor,
								   true);
		}
	}

	void tag_client(const Arg *arg, Client *target_client) {
		if (target_client && (arg->ui & (TAGMASK | TAG0_MASK))) {
			target_client->tags =
				(arg->ui & TAG0_MASK) ? TAG0_MASK : (arg->ui & TAGMASK);
			client_reparent_group(target_client);
			if (arg->ui & TAG0_MASK) {
				arrange(target_client->mon, false, false);
			}
			client_switch_view(&(Arg){.ui = arg->ui, .i = arg->i}, true);
		} else {
			client_switch_view(arg, true);
		}

		client_focus(target_client, (FocusOpts){.lift = true});
		printstatus(IPC_WATCH_ARRANGGE);
	}

	void client_set_monitor(Client * c, Monitor * m, uint32_t newtags,
							bool focus) {
		Monitor *oldmon = c->mon;

		if (oldmon == m)
			return;

		if (oldmon && oldmon->sel == c) {
			oldmon->sel = NULL;
		}

		if (oldmon && oldmon->prevsel == c) {
			oldmon->prevsel = NULL;
		}

		c->mon = m;

		/* Scene graph sends surface leave/enter events on move and resize */
		if (oldmon)
			arrange(oldmon, false, false);

		if (client_is_parked(c))
			return;

		if (m) {
			/* Make sure window actually overlaps with the monitor */
			reset_foreign_tolevel(c, oldmon, m);
			resize(c, c->geom, (ResizeOpts){.interact = 0});
			client_reset_mon_tags(c, m, newtags);
			check_match_tag_floating_rule(c, m);
			client_set_floating(c, c->isfloating, false);
			client_set_fullscreen(c, c->isfullscreen,
								  true); /* This will call arrange(c->mon) */
		}

		if (focus) {
			client_focus(c, (FocusOpts){.lift = true});
		}
	}

	static void client_adapt_geometry_to_monitor(Client * c, Monitor * oldmon) {
		if (!c || !c->mon || !oldmon || oldmon->w.width <= 0 ||
			oldmon->w.height <= 0 || c->mon->w.width <= 0 ||
			c->mon->w.height <= 0) {
			return;
		}

		c->float_geom.width = (int32_t)((int64_t)c->float_geom.width *
										c->mon->w.width / oldmon->w.width);
		c->float_geom.height = (int32_t)((int64_t)c->float_geom.height *
										 c->mon->w.height / oldmon->w.height);
		c->float_geom = client_center_geometry(c, c->mon, c->float_geom, 0, 0);
	}

	bool client_set_monitor_adapted(Client * c, Monitor * m, uint32_t newtags,
									bool focus) {
		if (!c || !m || !c->mon || c->mon == m) {
			return false;
		}

		Monitor *oldmon = c->mon;
		client_set_monitor(c, m, newtags, focus);
		if (c->mon != m) {
			return false;
		}

		client_update_oldmonname_record(c, m);
		client_adapt_geometry_to_monitor(c, oldmon);
		if (c->isfloating) {
			c->geom = c->float_geom;
		}
		return true;
	}

	void client_change_mon(Client * c, Monitor * m) {
		client_set_monitor(c, m, c->tags, true);
		if (c->isfloating) {
			c->float_geom = c->geom =
				client_center_geometry(c, c->mon, c->geom, 0, 0);
		}
	}

	void view_insert_shift_tags(Monitor * m, uint32_t target) {
		Client *c;
		uint32_t map[tag_num_MAX + 1] = {0};
		uint32_t i;

		if (!m || target < 1 || target >= (uint32_t)config.tag_num)
			return;

		if (get_tag_status((uint32_t)config.tag_num, m))
			return;

		for (i = 1; i <= (uint32_t)config.tag_num; i++) {
			if (i < target)
				map[i] = i;
			else if (i < (uint32_t)config.tag_num)
				map[i] = i + 1;
			else
				map[i] = i;
		}

		wl_list_for_each(c, &server.clients, link) {
			if (c->mon != m || c->iskilling)
				continue;
			c->tags = tag_remap_mask(c->tags, map);
		}

		m->tagset[m->seltags] = tag_remap_mask(m->tagset[m->seltags], map);
		m->tagset[m->seltags ^ 1] =
			tag_remap_mask(m->tagset[m->seltags ^ 1], map);
		m->ovbk_current_tagset = tag_remap_mask(m->ovbk_current_tagset, map);
		m->ovbk_prev_tagset = tag_remap_mask(m->ovbk_prev_tagset, map);

		if (m->pertag->curtag <= (uint32_t)config.tag_num &&
			map[m->pertag->curtag])
			m->pertag->curtag = map[m->pertag->curtag];
		if (m->pertag->prevtag <= (uint32_t)config.tag_num &&
			map[m->pertag->prevtag])
			m->pertag->prevtag = map[m->pertag->prevtag];

		for (i = (uint32_t)config.tag_num - 1; i >= target; i--) {
			tag_gather_move_pertag(m, i + 1, i);
		}
	}

	static void client_set_floating_internal(
		Client * c, int32_t floating, bool want_animation, bool rearrange) {

		struct wlr_box target_box;
		c->isfloating = floating;
		bool window_size_outofrange = false;

		if (!c || !c->mon || !client_surface(c)->mapped || c->iskilling)
			return;

		target_box = c->geom;

		if (floating == 1 && c != server.grab_client) {

			if (c->isfullscreen) {
				client_pending_fullscreen_state(c, 0);
				client_notify_fullscreen(c, 0);
			}

			client_pending_maximized_state(c, 0);

			// Recomputes the centered coordinates.
			if (!client_is_x11(c) && !c->iscustompos)
				target_box =
					client_center_geometry(c, c->mon, target_box, 0, 0);
			else
				target_box = c->geom;

			// restore to the memeroy geom
			if (c->float_geom.width > 0 && c->float_geom.height > 0) {
				if (c->mon &&
					c->float_geom.width >= c->mon->w.width - config.gappoh) {
					c->float_geom.width = c->mon->w.width * 0.9;
					window_size_outofrange = true;
				}
				if (c->mon &&
					c->float_geom.height >= c->mon->w.height - config.gappov) {
					c->float_geom.height = c->mon->w.height * 0.9;
					window_size_outofrange = true;
				}
				if (window_size_outofrange) {
					c->float_geom =
						client_center_geometry(c, c->mon, c->float_geom, 0, 0);
				}
				resize(c, c->float_geom, (ResizeOpts){.interact = 0});
			} else {
				resize(c, target_box, (ResizeOpts){.interact = 0});
			}

		} else if (!c->isfloating || c != server.grab_client) {
			c->is_in_scratchpad = 0;
			c->isnamedscratchpad = 0;
		}

		client_reparent_group(c);

		if (!c->force_fakemaximize)
			client_set_maximized(c, false);

		client_sync_tiled_hint(c);

		if (rearrange)
			arrange(c->mon, want_animation, false);

		if (!c->isfloating) {
			c->old_master_inner_per = c->master_inner_per;
			c->old_stack_inner_per = c->stack_inner_per;
		}

		client_update_border_color(c);
		printstatus(IPC_WATCH_ARRANGGE);
	}

	void client_set_floating(Client * c, int32_t floating,
							 bool want_animation) {
		client_set_floating_internal(c, floating, want_animation, true);
	}

	void client_set_fullscreen(Client * c, int32_t fullscreen,
							   bool rearrange) // Uses the custom fullscreen
											   // proxy for its own fullscreen.
	{

		if (!c || !c->mon || !client_surface(c)->mapped || c->iskilling ||
			c == server.grab_client)
			return;

		c->isfullscreen = fullscreen;

		client_notify_fullscreen(c, fullscreen);
		client_pending_fullscreen_state(c, fullscreen);

		if (fullscreen) {
			if (c->ismaximizescreen && !c->force_fakemaximize) {
				client_set_maximized(c, false);
			}

			client_pending_maximized_state(c, 0);
			c->isfakefullscreen = 0;

			c->bw = 0;
			resize(c, c->mon->m, (ResizeOpts){.interact = 1});

		} else {
			c->bw = c->no_border ? 0 : config.borderpx;
			if (c->isfloating)
				client_set_floating_internal(c, 1, false, false);
		}

		client_reparent_group(c);
		if (fullscreen)
			client_raise_group(c);
		check_vrr_enable(c);

		if (rearrange)
			arrange(c->mon, false, false);
	}

	void client_set_fake_fullscreen(Client * c, int32_t fakefullscreen) {
		(void)fakefullscreen;
		if (c)
			c->isfakefullscreen = 0;
	}

	static void maximize_screen_gaps(Client * c, int32_t *gappoh,
									 int32_t *gappov) {
		*gappoh = config.gappoh;
		*gappov = config.gappov;
	}

	void client_set_maximize_screen(Client * c, int32_t maximizescreen,
									bool rearrange) {
		struct wlr_box maximizescreen_box;
		int32_t gappoh, gappov;
		if (!c || !c->mon || !client_surface(c)->mapped || c->iskilling ||
			c == server.grab_client)
			return;

		client_pending_maximized_state(c, maximizescreen);

		if (maximizescreen) {
			if (c->isfullscreen) {
				client_pending_fullscreen_state(c, 0);
				client_notify_fullscreen(c, 0);
			}

			maximize_screen_gaps(c, &gappoh, &gappov);

			maximizescreen_box.x = c->mon->w.x + gappoh;
			maximizescreen_box.y = c->mon->w.y + gappov;
			maximizescreen_box.width = c->mon->w.width - 2 * gappoh;
			maximizescreen_box.height = c->mon->w.height - 2 * gappov;

			resize(c, maximizescreen_box, (ResizeOpts){.interact = 0});
		} else {
			c->bw = c->no_border ? 0 : config.borderpx;
			if (c->isfloating)
				client_set_floating_internal(c, 1, false, false);
		}

		client_reparent_group(c);

		if (!c->force_fakemaximize && !c->ismaximizescreen) {
			client_set_maximized(c, false);
		} else if (!c->force_fakemaximize && c->ismaximizescreen) {
			client_set_maximized(c, true);
		}

		if (rearrange)
			arrange(c->mon, false, false);
	}

	void reset_maximizescreen_size(Client * c) {
		struct wlr_box geom;
		int32_t gappoh, gappov;

		/* Scroller positions maximized clients together with their stack.
		 * Resetting them here would overwrite that geometry before the layout
		 * runs. */
		if (!c || !c->mon)
			return;

		maximize_screen_gaps(c, &gappoh, &gappov);

		geom.x = c->mon->w.x + gappoh;
		geom.y = c->mon->w.y + gappov;
		geom.width = c->mon->w.width - 2 * gappoh;
		geom.height = c->mon->w.height - 2 * gappov;

		resize(c, geom, (ResizeOpts){.interact = 0});
	}

	void clear_visible_fullscreen_and_maximize_screen_state(Monitor * m) {
		Client *fc = NULL;
		wl_list_for_each(fc, &server.clients, link) {
			if (fc && VISIBLEON(fc, m) && ISFULLSCREEN(fc)) {
				clear_fullscreen_and_maximize_screen_state(fc);
			}
		}
	}

	void clear_fullscreen_and_maximize_screen_state(Client * c) {
		if (c->isfullscreen) {
			client_set_fullscreen(c, false, false);
		}

		if (c->ismaximizescreen) {
			client_set_maximize_screen(c, 0, false);
		}
	}

	void client_pending_fullscreen_state(Client * c, int32_t isfullscreen) {
		c->isfullscreen = isfullscreen;

		if (c->foreign_toplevel && !c->iskilling)
			wlr_foreign_toplevel_handle_v1_set_fullscreen(c->foreign_toplevel,
														  isfullscreen);
	}

	void client_pending_maximized_state(Client * c, int32_t ismaximized) {
		c->ismaximizescreen = ismaximized;
		if (c->foreign_toplevel && !c->iskilling)
			wlr_foreign_toplevel_handle_v1_set_maximized(c->foreign_toplevel,
														 ismaximized);
	}

	void client_update_border_color(Client * c) {
		if (!c || !c->mon)
			return;

		float *border_color = get_border_color(c);
		float *dim_color = get_dim_color(c);
		memcpy(c->opacity_animation.target_border_color, border_color,
			   sizeof(c->opacity_animation.target_border_color));
		memcpy(c->opacity_animation.target_dim_color, dim_color,
			   sizeof(c->opacity_animation.target_dim_color));
		client_set_state_colors(c, border_color, dim_color);
	}

	void client_add_dim_node(Client * c) {
		c->dim_node =
			mango_dim_node_create(c->scene_surface, config.dim_unfocused_color);
		if (!c->dim_node) {
			return;
		}

		mango_dim_node_set_enabled(c->dim_node, false);
	}

	void client_exchange(Client * c1, Client * c2) {
		if (c1 == NULL || c2 == NULL ||
			(!config.exchange_cross_monitor && c1->mon != c2->mon)) {
			return;
		}

		Monitor *m1 = c1->mon;
		Monitor *m2 = c2->mon;
		const Layout *layout1 = m1->pertag->ltidxs[get_client_tag_idx(c1)];
		const Layout *layout2 = m2->pertag->ltidxs[get_client_tag_idx(c2)];

		if (layout1->id == DWINDLE && layout2->id == DWINDLE) {
			dwindle_swap_clients(c1, c2);
			return;
		}

		client_swap_layout_properties(c1, c2);

		wl_list_swap(&c1->link, &c2->link);

		if (m1 != m2) {
			client_swap_monitors_and_tags(c1, c2);
		}

		finish_exchange_arrange_and_focus(c1, c2, m1, m2);
	}

	bool client_is_parked(Client * c) { return c && wl_list_empty(&c->link); }

	static int32_t monitor_move_direction(const Monitor *from,
										  const Monitor *to) {
		if (!from || !to || from == to)
			return UNDIR;

		int64_t dx = ((int64_t)to->m.x + to->m.width / 2) -
					 ((int64_t)from->m.x + from->m.width / 2);
		int64_t dy = ((int64_t)to->m.y + to->m.height / 2) -
					 ((int64_t)from->m.y + from->m.height / 2);
		int64_t adx = dx < 0 ? -dx : dx;
		int64_t ady = dy < 0 ? -dy : dy;

		if (!adx && !ady)
			return UNDIR;
		if (adx >= ady)
			return dx > 0 ? RIGHT : LEFT;
		return dy > 0 ? DOWN : UP;
	}

	static void client_reassign_monitor(Client * c, Monitor * m) {
		Monitor *old_mon = c->mon;

		if (!old_mon || !m || old_mon == m)
			return;

		if (old_mon->sel == c)
			old_mon->sel = NULL;
		if (old_mon->prevsel == c)
			old_mon->prevsel = NULL;

		c->mon = m;
		if (!VISIBLEON(c, m))
			client_reset_mon_tags(c, m, 0);
		m->sel = c;
		set_selected_monitor(m);
	}

	bool client_jump_to_monitor(Client * c, Monitor * m, int32_t dir) {
		if (!c || !c->mon || !m || c->mon == m)
			return false;
		if (!config.exchange_cross_monitor ||
			monitor_move_direction(c->mon, m) != dir)
			return false;

		Monitor *old_mon = c->mon;
		client_reassign_monitor(c, m);

		arrange(old_mon, false, false);
		arrange(m, false, false);
		return true;
	}

	void client_move_to_monitor(Client * c, Client * target, int32_t dir) {
		if (!c || !c->mon || !target || !target->mon || c == target)
			return;

		Monitor *src_mon = c->mon;
		Monitor *dst_mon = target->mon;

		if (src_mon == dst_mon || !config.exchange_cross_monitor ||
			monitor_move_direction(src_mon, dst_mon) != dir)
			return;

		const Layout *layout = dst_mon->pertag->ltidxs[get_mon_curtag(dst_mon)];

		if (layout->id == DWINDLE) {
			dwindle_move_next_to(c, target, config.dwindle_split_ratio, dir);
			return;
		}

		bool insert_before = (dir == RIGHT || dir == UP);

		client_reassign_monitor(c, dst_mon);

		if (insert_before) {
			wl_list_safe_reinsert_prev(&target->link, &c->link);
		} else {
			wl_list_safe_reinsert_next(&target->link, &c->link);
		}

		arrange(src_mon, false, false);
		arrange(dst_mon, false, false);
	}

	void client_update_oldmonname_record(Client * c, Monitor * m) {
		if (!c || c->iskilling || !client_surface(c)->mapped)
			return;
		memset(c->oldmonname, 0, sizeof(c->oldmonname));
		strncpy(c->oldmonname, m->wlr_output->name, sizeof(c->oldmonname) - 1);
		c->oldmonname[sizeof(c->oldmonname) - 1] = '\0';
	}

	void client_set_bounds(Client * c, struct wlr_box * bbox) {
		/* set minimum possible */
		c->geom.width = MANGO_MAX(1 + 2 * (int32_t)c->bw, c->geom.width);
		c->geom.height = MANGO_MAX(1 + 2 * (int32_t)c->bw, c->geom.height);

		if (c->geom.x >= bbox->x + bbox->width)
			c->geom.x = bbox->x + bbox->width - c->geom.width;
		if (c->geom.y >= bbox->y + bbox->height)
			c->geom.y = bbox->y + bbox->height - c->geom.height;
		if (c->geom.x + c->geom.width <= bbox->x)
			c->geom.x = bbox->x;
		if (c->geom.y + c->geom.height <= bbox->y)
			c->geom.y = bbox->y;
	}

	void client_swap_layout_properties(Client * c1, Client * c2) {
		// grid property swap
		double grid_col_per = c1->grid_col_per;
		double grid_row_per = c1->grid_row_per;
		int32_t grid_col_idx = c1->grid_col_idx;
		int32_t grid_row_idx = c1->grid_row_idx;

		c1->grid_col_per = c2->grid_col_per;
		c1->grid_row_per = c2->grid_row_per;
		c1->grid_col_idx = c2->grid_col_idx;
		c1->grid_row_idx = c2->grid_row_idx;

		c2->grid_col_per = grid_col_per;
		c2->grid_row_per = grid_row_per;
		c2->grid_col_idx = grid_col_idx;
		c2->grid_row_idx = grid_row_idx;

		// master / stack property swap
		double master_inner_per = c1->master_inner_per;
		double master_mfact_per = c1->master_mfact_per;
		double stack_inner_per = c1->stack_inner_per;
		double master_size_weight = c1->master_size_weight;
		double stack_size_weight = c1->stack_size_weight;

		c1->master_inner_per = c2->master_inner_per;
		c1->master_mfact_per = c2->master_mfact_per;
		c1->stack_inner_per = c2->stack_inner_per;
		c1->master_size_weight = c2->master_size_weight;
		c1->stack_size_weight = c2->stack_size_weight;

		c2->master_inner_per = master_inner_per;
		c2->master_mfact_per = master_mfact_per;
		c2->stack_inner_per = stack_inner_per;
		c2->master_size_weight = master_size_weight;
		c2->stack_size_weight = stack_size_weight;
	}

	void client_swap_monitors_and_tags(Client * c1, Client * c2) {
		Monitor *tmp_mon = c2->mon;
		uint32_t tmp_tags = c2->tags;
		c2->mon = c1->mon;
		c1->mon = tmp_mon;
		c2->tags = c1->tags;
		c1->tags = tmp_tags;
	}

	void finish_exchange_arrange_and_focus(Client * c1, Client * c2,
										   Monitor * m1, Monitor * m2) {
		if (m1 != m2) {
			arrange(c1->mon, false, false);
			arrange(c2->mon, false, false);
		} else {
			arrange(c1->mon, false, false);
		}

		wl_list_safe_reinsert_next(&c1->flink, &c2->flink);

		if (config.warpcursor)
			pointer_warp_to_client(c1);
	}

	void client_tile_resize(Client * c, struct wlr_box geo, int32_t interact) {
		if (!ISFAKETILED(c) || !c->mon)
			return;

		if (!c->isfullscreen && !c->ismaximizescreen)
			resize(c, geo, (ResizeOpts){.interact = interact});
	}

	uint32_t generate_client_id(void) { return ++server.next_client_id; }

	bool client_should_visible(Client * c) {
		if (!c || !c->scene || c->is_clip_to_hide)
			return false;

		if (c->drag_card_tree)
			return false;

		if (c->snapshot_temp_visible)
			return true;

		if (c->iskilling)
			return false;

		if (c->animation.tagouting)
			return true;

		return c->tag_visible;
	}

	static void client_update_input_penetration(Client * c) {
		mango_scene_node_set_ignore_hit(&c->scene->node,
										c->animation.tagouting);
	}

	void client_update_visibility(Client * c) {
		if (!c || !c->scene)
			return;

		client_update_input_penetration(c);

		bool show = client_should_visible(c);

		if (c->scene->node.enabled != show)
			wlr_scene_node_set_enabled(&c->scene->node, show);

		bool surface_show = !c->is_surface_hidden;

		if (c->scene_surface && c->scene_surface->node.enabled != surface_show)
			wlr_scene_node_set_enabled(&c->scene_surface->node, surface_show);
	}

	void client_pending_force_kill(Client * c) {
		if (!c)
			return;
		kill(c->pid, SIGKILL);
	}

	uint32_t client_target_layer(Client * c) {
		bool special_overlay = (c->tags & TAG0_MASK);

		if (c->isoverlay)
			return special_overlay ? LyrSpecialOverlay : LyrOverlay;

		if (config.float_full_to_top) {
			if (special_overlay)
				return c->isfloating || c->isfullscreen ? LyrTop
					   : c->ismaximizescreen			? LyrSpecialMaximize
														: LyrSpecialTile;

			if (is_special_active(c->mon))
				return c->isfullscreen		 ? LyrFullscreen
					   : c->isfloating		 ? LyrFloat
					   : c->ismaximizescreen ? LyrMaximize
											 : LyrTile;

			return c->isfloating || c->isfullscreen ? LyrTop
				   : c->ismaximizescreen			? LyrMaximize
													: LyrTile;
		}

		if (special_overlay)
			return c->isfullscreen		 ? LyrSpecialFullscreen
				   : c->isfloating		 ? LyrSpecialFloat
				   : c->ismaximizescreen ? LyrSpecialMaximize
										 : LyrSpecialTile;

		return c->isfullscreen		 ? LyrFullscreen
			   : c->isfloating		 ? LyrFloat
			   : c->ismaximizescreen ? LyrMaximize
									 : LyrTile;
	}

	// sync client scene to its target layer
	void client_sync_layer(Client * c) {
		if (!c || !c->scene || !c->mon)
			return;
		client_update_input_penetration(c);
		if (c->scene->node.parent != server.layers[client_target_layer(c)])
			client_reparent_group(c);
		client_sync_blur_optimized(c);
	}

	static void client_raise_transient_children(Client * c) {
		if (!c || !c->scene || !c->scene->node.parent)
			return;

#ifdef XWAYLAND
		if (client_is_x11(c)) {
			struct wlr_xwayland_surface *surface;
			wl_list_for_each_reverse(surface, &c->surface.xwayland->children,
									 parent_link) {
				Client *child = surface->data;
				if (!child || !child->scene ||
					child->scene->node.parent != c->scene->node.parent ||
					client_get_parent(child) != c)
					continue;

				struct wlr_surface *child_surface = client_surface(child);
				if (child_surface && child_surface->mapped) {
					if (child->group_bar)
						wlr_scene_node_raise_to_top(
							&child->group_bar->scene->node);
					wlr_scene_node_raise_to_top(&child->scene->node);
					client_raise_transient_children(child);
				}
			}
			return;
		}
#endif

		struct wlr_xdg_surface *xdg_surface;
		wl_list_for_each_reverse(xdg_surface, &c->surface.xdg->client->surfaces,
								 link) {
			if (xdg_surface->role != WLR_XDG_SURFACE_ROLE_TOPLEVEL)
				continue;

			Client *child = xdg_surface->data;
			if (!child || !child->scene ||
				child->scene->node.parent != c->scene->node.parent ||
				client_get_parent(child) != c)
				continue;

			struct wlr_surface *surface = client_surface(child);
			if (surface && surface->mapped) {
				wlr_scene_node_raise_to_top(&child->scene->node);
				client_raise_transient_children(child);
			}
		}
	}

	void client_raise_group(Client * c) {
		if (!c || !c->mon || !c->scene)
			return;
		wlr_scene_node_raise_to_top(&c->scene->node);
		client_raise_transient_children(c);
	}

	void client_reparent_group(Client * c) {
		if (!c || !c->mon || !c->scene)
			return;
		wlr_scene_node_reparent(&c->scene->node,
								server.layers[client_target_layer(c)]);
		client_sync_blur_optimized(c);
	}

	void client_set_group_mon(Client * c, Monitor * m) {
		if (c && !client_is_parked(c))
			client_change_mon(c, m);
	}

	void client_set_group_config(Client * c) {
		if (!c)
			return;
		client_set_drop_area_color(c);
		wlr_scene_rect_set_color(c->splitindicator[0], config.splitcolor);
		wlr_scene_rect_set_color(c->splitindicator[1], config.splitcolor);
	}

	void mango_surface_frame_done(struct wlr_surface * surface, int sx, int sy,
								  void *data) {
		wlr_surface_send_frame_done(surface, data);
	}
	// Feeds frame callbacks to all surfaces (including subsurfaces) of hidden
	// windows so clients keep rendering in overview previews (stops frame
	// callback throttling). wlr_scene_node_for_each_buffer cannot walk the
	// original scene_surface tree: after snapshotting it is disabled, and
	// scenefx skips disabled nodes (wlr_scene.c
	// scene_node_for_each_scene_buffer), so no surface gets fed and ordinary
	// windows stall without frame callbacks.
	void client_send_frame_done(Client * c, const struct timespec *now) {
		struct wlr_surface *s = client_surface(c);
		if (!s)
			return;
		wlr_surface_for_each_surface(s, mango_surface_frame_done, (void *)now);
	}

	bool client_force_render(Client * c) {
		if (!c || !c->mon || c->iskilling || !client_surface(c)->mapped ||
			c->scene->node.enabled)
			return false;

		struct timespec now;
		clock_gettime(CLOCK_MONOTONIC, &now);

		client_send_frame_done(c, &now);
		return true;
	}
/*
 * Gets the monitor of the current XWayland client (falls back to the selected
 * monitor when not bound yet).
 */
#ifdef XWAYLAND
	Monitor *xwayland_monitor(Client * c) {
		Monitor *m = c ? c->mon : NULL;
		if (!m)
			m = server.selected_monitor;
		return m;
	}

	/* X11 coordinate scale relative to logical coordinates: monitor scale with
	 * fzs, otherwise 1. */
	float xwayland_client_scale(Client * c) {
		if (config.xwayland_ignore_scale) {
			Monitor *m = xwayland_monitor(c);
			/* Uses a float scale so windows display exactly 1:1. */
			return m ? m->wlr_output->scale : 1.0f;
		}
		return 1.0f;
	}

	/* Tells X11 clients at which resolution to render. */
	float xwayland_preferred_scale(Client * c) {
		if (config.xwayland_ignore_scale)
			return 1.0f;
		Monitor *m = xwayland_monitor(c);
		return m ? m->wlr_output->scale : 1.0f;
	}

	/* Updates the XWayland scale and notifies the client. */
	void xwayland_apply_scale(Client * c) {
		if (!client_is_x11(c) || !client_surface(c))
			return;
		c->xwayland_scale = xwayland_client_scale(c);
		client_set_scale(client_surface(c), xwayland_preferred_scale(c));
	}

	/*
	 * X11 (XWayland) coordinates start at the top-left corner of the output
	 * layout. XWayland places its outputs at the positions it is told, so the
	 * X11 screen carries no dead space above or left of the layout and the root
	 * origin matches the top-left monitor, which is what X11 clients assume.
	 */
	void xwayland_screen_origin(int32_t *x, int32_t *y) {
		*x = server.scene_geometry.x;
		*y = server.scene_geometry.y;
	}

	/* Wayland logical coordinates -> X11 physical coordinates. */
	void xwayland_logical_to_x11(struct wlr_box * box, float scale) {
		if (scale <= 0.f)
			scale = 1.f;
		int32_t ox, oy;
		xwayland_screen_origin(&ox, &oy);
		box->x = (int32_t)roundf((box->x - ox) * scale);
		box->y = (int32_t)roundf((box->y - oy) * scale);
		box->width = (int32_t)roundf(box->width * scale);
		box->height = (int32_t)roundf(box->height * scale);
	}

	/* X11 physical coordinates -> Wayland logical coordinates. */
	void xwayland_x11_to_logical(struct wlr_box * box, float scale) {
		if (scale <= 0.f)
			scale = 1.f;
		int32_t ox, oy;
		xwayland_screen_origin(&ox, &oy);
		box->x = (int32_t)roundf(box->x / scale) + ox;
		box->y = (int32_t)roundf(box->y / scale) + oy;
		box->width = (int32_t)roundf(box->width / scale);
		box->height = (int32_t)roundf(box->height / scale);
	}

	/* X11 (physical) geometry a client window is configured with. Fullscreen
	 * X11 windows take the output's physical (rotation-aware) resolution: the
	 * truncated layout box scaled back (2560 / 1.5 -> 1706 -> 2559) is 1px
	 * short of it. */
	void client_get_x11_geometry(Client * c, struct wlr_box * xgeo) {
		if (config.xwayland_ignore_scale && c->isfullscreen && c->mon &&
			!client_is_unmanaged(c)) {
			/* Fullscreen: the window is exactly the output, so configure it
			 * with the physical resolution. */
			int32_t width, height, ox, oy;
			wlr_output_transformed_resolution(c->mon->wlr_output, &width,
											  &height);
			xwayland_screen_origin(&ox, &oy);
			xgeo->x = (int32_t)roundf((c->mon->m.x - ox) * c->xwayland_scale);
			xgeo->y = (int32_t)roundf((c->mon->m.y - oy) * c->xwayland_scale);
			xgeo->width = width;
			xgeo->height = height;
		} else {
			/* Others (non-fullscreen, xwayland_ignore_scale off, unmanaged):
			 * logical geometry -> physical coordinates, X11 renders 1:1. */
			xgeo->x = c->geom.x + (int32_t)c->bw;
			xgeo->y = c->geom.y + (int32_t)c->bw;
			xgeo->width = c->geom.width - 2 * (int32_t)c->bw;
			xgeo->height = c->geom.height - 2 * (int32_t)c->bw;
			xwayland_logical_to_x11(xgeo, c->xwayland_scale);
		}
	}

	void fix_xwayland_coordinate(struct wlr_box * geom) {
		if (!server.selected_monitor)
			return;

		// 1. If the window is already inside the currently active monitor,
		// return.
		if (geom->x >= server.selected_monitor->m.x &&
			geom->x <= server.selected_monitor->m.x +
						   server.selected_monitor->m.width &&
			geom->y >= server.selected_monitor->m.y &&
			geom->y <= server.selected_monitor->m.y +
						   server.selected_monitor->m.height)
			return;

		geom->x = server.selected_monitor->m.x +
				  (server.selected_monitor->m.width - geom->width) / 2;
		geom->y = server.selected_monitor->m.y +
				  (server.selected_monitor->m.height - geom->height) / 2;
	}

	void handle_xwayland_surface_request_activate(struct wl_listener * listener,
												  void *data) {
		Client *c = wl_container_of(listener, c, activate);
		bool need_arrange = false;

		if (!c || c->iskilling || !c->mon || !c->foreign_toplevel ||
			client_is_unmanaged(c))
			return;

		if (client_stay_focused_blocks(c)) {
			if (c != client_focus_top(server.selected_monitor)) {
				c->isurgent = 1;
				if (client_surface(c)->mapped)
					client_update_border_color(c);
			}
			return;
		}

		if (c->tags & TAG0_MASK) {
			if (is_special_active(c->mon)) {
				client_focus(c, (FocusOpts){.lift = true});
			} else {
				toggle_special_tag_mon(c->mon);
			}
			return;
		}

		if (config.focus_on_activate && !c->istagsilent &&
			c != server.selected_monitor->sel) {
			if (!(c->mon == server.selected_monitor &&
				  c->tags & c->mon->tagset[c->mon->seltags]))
				client_view_on_monitor(&(Arg){.ui = c->tags}, true, c->mon,
									   true);
			client_focus(c, (FocusOpts){.lift = true});
			need_arrange = true;
		} else if (c != client_focus_top(server.selected_monitor)) {
			c->isurgent = 1;
			if (client_surface(c)->mapped)
				client_update_border_color(c);
		}

		if (need_arrange) {
			arrange(c->mon, false, false);
		}

		printstatus(IPC_WATCH_ARRANGGE);
	}

	void handle_xwayland_surface_request_configure(
		struct wl_listener * listener, void *data) {
		Client *c = wl_container_of(listener, c, configure);
		if (!c)
			return;
		struct wlr_xwayland_surface_configure_event *event = data;
		struct wlr_box new_geo;
		new_geo.x = event->x;
		new_geo.y = event->y;
		new_geo.width = event->width;
		new_geo.height = event->height;
		/* event is in X11 physical sizes; convert back to Wayland logical
		 * coordinates. */
		xwayland_x11_to_logical(&new_geo, c->xwayland_scale);
		fix_xwayland_coordinate(&new_geo);

		if (!client_surface(c) || !client_surface(c)->mapped) {
			struct wlr_box xgeo = new_geo;
			xwayland_logical_to_x11(&xgeo, c->xwayland_scale);
			wlr_xwayland_surface_configure(c->surface.xwayland, xgeo.x, xgeo.y,
										   xgeo.width, xgeo.height);
			return;
		}

		/* The client is parked (e.g. it unmapped itself and is about to be
		 * re-mapped). Its configure request must still be answered above, but
		 * there is nothing to lay out until it is mapped again. */
		if (client_is_parked(c))
			return;

		if (client_is_unmanaged(c)) {
			struct wlr_box xgeo = new_geo;
			xwayland_logical_to_x11(&xgeo, c->xwayland_scale);
			wlr_scene_node_set_position(&c->scene->node, new_geo.x, new_geo.y);
			wlr_xwayland_surface_configure(c->surface.xwayland, xgeo.x, xgeo.y,
										   xgeo.width, xgeo.height);
			return;
		}

		/*
		 * The request must be answered even when the assigned box did not
		 * change, so force this resize and drop the dedup record in case it
		 * never reaches client_set_size().
		 */
		c->xwl_req_valid = false;

		if (c->isfloating && c != server.grab_client) {
			new_geo.x = new_geo.x - c->bw;
			new_geo.y = new_geo.y - c->bw;
			new_geo.width = new_geo.width + c->bw * 2;
			new_geo.height = new_geo.height + c->bw * 2;
			fix_xwayland_coordinate(&new_geo);

			resize(c,
				   (struct wlr_box){.x = new_geo.x,
									.y = new_geo.y,
									.width = new_geo.width,
									.height = new_geo.height},
				   (ResizeOpts){.force_configure = true});
		} else {
			/* The layout ignores the request; answer with the box it assigned
			 * and re-run arrange. */
			resize(c, c->geom, (ResizeOpts){.force_configure = true});
			arrange(c->mon, false, false);
		}
	}

	void handle_new_xwayland_surface(struct wl_listener * listener,
									 void *data) {
		struct wlr_xwayland_surface *xsurface = data;
		Client *c = NULL;

		/* Allocate a Client for this surface */
		c = xsurface->data = ecalloc(1, sizeof(*c));
		c->animation_type_open = ANIM_TYPE_UNSET;
		c->animation_type_close = ANIM_TYPE_UNSET;
		c->surface.xwayland = xsurface;
		c->type = X11;
		/* Listen to the various events it can emit */
		LISTEN(&xsurface->events.associate, &c->associate,
			   handle_xwayland_surface_associate);
		LISTEN(&xsurface->events.destroy, &c->destroy, handle_client_destroy);
		LISTEN(&xsurface->events.dissociate, &c->dissociate,
			   handle_xwayland_surface_dissociate);
		LISTEN(&xsurface->events.request_activate, &c->activate,
			   handle_xwayland_surface_request_activate);
		LISTEN(&xsurface->events.request_configure, &c->configure,
			   handle_xwayland_surface_request_configure);
		LISTEN(&xsurface->events.request_fullscreen, &c->fullscreen,
			   handle_client_request_fullscreen);
		LISTEN(&xsurface->events.set_hints, &c->set_hints,
			   handle_xwayland_surface_set_hints);
		LISTEN(&xsurface->events.set_title, &c->set_title,
			   handle_client_set_title);
		LISTEN(&xsurface->events.request_maximize, &c->maximize,
			   handle_client_request_maximize);
		LISTEN(&xsurface->events.request_minimize, &c->minimize,
			   handle_client_request_minimize);
	}

	void handle_xwayland_surface_commit(struct wl_listener * listener,
										void *data) {
		Client *c = wl_container_of(listener, c, commmitx11);
		struct wlr_surface_state *state =
			&c->surface.xwayland->surface->current;

		/* Overview card nodes are independent scene_surfaces that auto-update
		 * on commit. */

		/* Compares the acked X11 geometry with the one mango configured. */
		struct wlr_box xgeo;
		client_get_x11_geometry(c, &xgeo);

		if (xgeo.width == (int32_t)state->width &&
			xgeo.height == (int32_t)state->height &&
			(int32_t)c->surface.xwayland->x == xgeo.x &&
			(int32_t)c->surface.xwayland->y == xgeo.y) {
			c->configure_serial = 0;
		}

		/* After scene processing, force the root surface to display its logical
		 * size. */
		client_update_xwayland_dest_size(c);
	}

	void handle_xwayland_surface_associate(struct wl_listener * listener,
										   void *data) {
		Client *c = wl_container_of(listener, c, associate);
		struct wlr_surface *surface = client_surface(c);

		LISTEN(&surface->events.map, &c->map, handle_client_map);
		LISTEN(&surface->events.unmap, &c->unmap, handle_client_unmap);

		/* Workaround a race in the upstream wlroots xwm.
		 * TODO(wlroots): remove the workaround.
		 * See:
		 * https://gitlab.freedesktop.org/wlroots/wlroots/-/merge_requests/5479
		 */
		if (wlr_surface_has_buffer(surface)) {
			wlr_surface_map(surface);
		}
	}

	void handle_xwayland_surface_dissociate(struct wl_listener * listener,
											void *data) {
		Client *c = wl_container_of(listener, c, dissociate);
		wl_list_remove(&c->map.link);
		wl_list_remove(&c->unmap.link);
		c->xwl_root_buffer = NULL;
		c->xwl_clip_active = false;
	}

	void handle_xwayland_surface_set_hints(struct wl_listener * listener,
										   void *data) {
		Client *c = wl_container_of(listener, c, set_hints);
		struct wlr_surface *surface = client_surface(c);
		if (c == client_focus_top(server.selected_monitor) || !c ||
			!c->surface.xwayland->hints)
			return;

		c->isurgent =
			xcb_icccm_wm_hints_get_urgency(c->surface.xwayland->hints);
		printstatus(IPC_WATCH_ARRANGGE);

		if (c->isurgent && surface && surface->mapped)
			client_update_border_color(c);
	}

	void handle_xwayland_ready(struct wl_listener * listener, void *data) {
		struct wlr_xcursor *xcursor;

		/* assign the one and only seat */
		wlr_xwayland_set_seat(server.xwayland, server.seat);

		xwayland_primary_init();

		/* The default cursor is loaded at the monitor scale to avoid upscaling
		 * under HiDPI. */
		float cursor_scale =
			server.selected_monitor &&
					server.selected_monitor->wlr_output->scale > 0.f
				? server.selected_monitor->wlr_output->scale
				: 1.f;
		if ((xcursor = wlr_xcursor_manager_get_xcursor(
				 server.cursor_manager, "default", cursor_scale))) {
			struct wlr_xcursor_image *image = xcursor->images[0];
			struct wlr_buffer *buffer = wlr_xcursor_image_get_buffer(image);
			wlr_xwayland_set_cursor(server.xwayland, buffer,
									xcursor->images[0]->hotspot_x,
									xcursor->images[0]->hotspot_y);
		}

		/* xwayland can't auto sync the keymap, so we do it manually
		  and we need to wait the xwayland completely inited
		 */
		wl_event_source_timer_update(server.sync_keymap, 500);
	}

	void handle_xwayland_surface_set_geometry(struct wl_listener * listener,
											  void *data) {
		Client *c = wl_container_of(listener, c, set_geometry);
		struct wlr_box geo = {
			.x = c->surface.xwayland->x,
			.y = c->surface.xwayland->y,
			.width = c->surface.xwayland->width,
			.height = c->surface.xwayland->height,
		};
		/* xwayland->x/y are X11 physical sizes; convert back to Wayland logical
		 * coordinates. */
		xwayland_x11_to_logical(&geo, c->xwayland_scale);
		wlr_scene_node_set_position(&c->scene->node, geo.x, geo.y);
	}

#endif
