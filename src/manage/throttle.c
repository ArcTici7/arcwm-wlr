/* Buffer pacing for windows with a max_fps window rule.
 *
 * While such a window is unfocused, or not on a visible tag, its commits that
 * carry a buffer are held and released max_fps times a second. A client that
 * ignores frame callbacks (immediate mode) then runs out of buffers and waits.
 * The focused, visible window and windows without the rule are never held. */
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <time.h>

#include <wlr/types/wlr_compositor.h>

#include "arcwm/common/server.h"
#include "arcwm/manage/client.h"
#include "arcwm/manage/monitor.h"
#include "arcwm/manage/throttle.h"

#define TICK_MS 4
#define MAX_HELD 16
#define MAX_FPS_CLAMP 1000

struct paced_surface {
	struct wlr_surface *surface;
	uint32_t held[MAX_HELD];
	int count;
	int64_t last_release_ns;
	struct wl_listener client_commit;
	struct wl_listener destroy;
	struct wl_list link;
};

static struct wl_list surfaces;
static struct wl_listener new_surface_listener;
static struct wl_event_source *timer;
static bool timer_armed;
static bool initialized;

static int64_t now_ns(void) {
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return (int64_t)t.tv_sec * 1000000000LL + t.tv_nsec;
}

static int64_t interval_ns(struct wlr_surface *surface) {
	struct wlr_surface *root = wlr_surface_get_root_surface(surface);
	Client *c = NULL;
	toplevel_from_wlr_surface(root, &c, NULL);
	if (!c || c->max_fps <= 0 || c->iskilling || !c->mon ||
		client_surface(c) != root)
		return 0;
	bool focused = server.selected_monitor && server.selected_monitor->sel == c;
	if (focused && VISIBLEON(c, c->mon))
		return 0;
	int32_t fps = c->max_fps > MAX_FPS_CLAMP ? MAX_FPS_CLAMP : c->max_fps;
	return 1000000000LL / fps;
}

static bool slot_open(const struct paced_surface *p, int64_t interval) {
	return now_ns() - p->last_release_ns >= interval - interval / 8;
}

static void release_oldest(struct paced_surface *p) {
	uint32_t seq = p->held[0];
	p->count--;
	for (int i = 0; i < p->count; i++)
		p->held[i] = p->held[i + 1];
	p->last_release_ns = now_ns();
	wlr_surface_unlock_cached(p->surface, seq);
}

static int throttle_handle_timer(void *data) {
	(void)data;
	bool waiting = false;
	struct paced_surface *p;
	wl_list_for_each(p, &surfaces, link) {
		if (p->count == 0)
			continue;
		int64_t interval = interval_ns(p->surface);
		if (interval == 0) {
			while (p->count > 0)
				release_oldest(p);
		} else if (slot_open(p, interval)) {
			release_oldest(p);
		}
		waiting = waiting || p->count > 0;
	}
	timer_armed = waiting;
	if (waiting && timer)
		wl_event_source_timer_update(timer, TICK_MS);
	return 0;
}

static void throttle_handle_client_commit(struct wl_listener *listener,
										  void *data) {
	(void)data;
	struct paced_surface *p = wl_container_of(listener, p, client_commit);
	struct wlr_surface *surface = p->surface;
	if (!(surface->pending.committed & WLR_SURFACE_STATE_BUFFER) ||
		!surface->pending.buffer)
		return;
	int64_t interval = interval_ns(surface);
	if (interval == 0)
		return;
	if (p->count == 0 && slot_open(p, interval)) {
		p->last_release_ns = now_ns();
		return;
	}
	if (p->count == MAX_HELD) {
		while (p->count > 0)
			release_oldest(p);
		return;
	}
	p->held[p->count++] = wlr_surface_lock_pending(surface);
	if (!timer_armed && timer) {
		timer_armed = true;
		wl_event_source_timer_update(timer, TICK_MS);
	}
}

static void forget(struct paced_surface *p) {
	wl_list_remove(&p->client_commit.link);
	wl_list_remove(&p->destroy.link);
	wl_list_remove(&p->link);
	free(p);
}

static void throttle_handle_destroy(struct wl_listener *listener, void *data) {
	(void)data;
	struct paced_surface *p = wl_container_of(listener, p, destroy);
	forget(p);
}

static void throttle_handle_new_surface(struct wl_listener *listener,
										void *data) {
	(void)listener;
	struct wlr_surface *surface = data;
	struct paced_surface *p = calloc(1, sizeof(*p));
	if (!p)
		return;
	p->surface = surface;
	p->client_commit.notify = throttle_handle_client_commit;
	wl_signal_add(&surface->events.client_commit, &p->client_commit);
	p->destroy.notify = throttle_handle_destroy;
	wl_signal_add(&surface->events.destroy, &p->destroy);
	wl_list_insert(&surfaces, &p->link);
}

void throttle_flush_client(Client *c) {
	if (!c || !initialized)
		return;
	struct wlr_surface *root = client_surface(c);
	if (!root)
		return;
	struct paced_surface *p;
	wl_list_for_each(p, &surfaces, link) {
		if (p->count > 0 && wlr_surface_get_root_surface(p->surface) == root) {
			while (p->count > 0)
				release_oldest(p);
		}
	}
}

void throttle_init(void) {
	if (initialized)
		return;
	wl_list_init(&surfaces);
	timer = wl_event_loop_add_timer(server.event_loop, throttle_handle_timer,
									NULL);
	new_surface_listener.notify = throttle_handle_new_surface;
	wl_signal_add(&server.compositor->events.new_surface,
				  &new_surface_listener);
	initialized = true;
}

void throttle_finish(void) {
	if (!initialized)
		return;
	struct paced_surface *p, *tmp;
	wl_list_for_each_safe(p, tmp, &surfaces, link) {
		while (p->count > 0)
			release_oldest(p);
		forget(p);
	}
	wl_list_remove(&new_surface_listener.link);
	if (timer) {
		wl_event_source_remove(timer);
		timer = NULL;
	}
	timer_armed = false;
	initialized = false;
}

int32_t throttle_held_count(void) {
	if (!initialized)
		return 0;
	int32_t total = 0;
	struct paced_surface *p;
	wl_list_for_each(p, &surfaces, link) {
		if (p->count > 0)
			total++;
	}
	return total;
}
