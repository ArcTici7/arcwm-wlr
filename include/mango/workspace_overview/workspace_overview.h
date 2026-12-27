#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "mango/common/types.h"

struct wlr_pointer_axis_event;
struct wlr_pointer_button_event;
struct wlr_scene_tree;

static inline bool workspace_overview_is_active(void) { return false; }
static inline bool workspace_overview_is_active_on(const Monitor *m) { (void)m; return false; }
static inline bool workspace_overview_is_closing_on(const Monitor *m) { (void)m; return false; }
static inline bool workspace_overview_is_capturing_layout_on(const Monitor *m) { (void)m; return false; }
static inline bool workspace_overview_pointer_is_pressed(void) { return false; }

static inline int32_t toggle_workspace_overview(const Arg *arg) { (void)arg; return 0; }
static inline int32_t enter_workspace_overview(const Arg *arg) { (void)arg; return 0; }
static inline int32_t leave_workspace_overview(const Arg *arg) { (void)arg; return 0; }
static inline bool workspace_overview_gesture_begin(Monitor *m, bool closing) { (void)m; (void)closing; return false; }
static inline void workspace_overview_gesture_set_progress(Monitor *m, double progress) { (void)m; (void)progress; }
static inline void workspace_overview_gesture_finish(Monitor *m, bool closing) { (void)m; (void)closing; }
static inline void workspace_overview_gesture_cancel(Monitor *m, bool closing) { (void)m; (void)closing; }

static inline bool workspace_overview_handle_button(const struct wlr_pointer_button_event *event) { (void)event; return false; }
static inline bool workspace_overview_handle_axis(const struct wlr_pointer_axis_event *event) { (void)event; return false; }
static inline void workspace_overview_handle_motion(double x, double y) { (void)x; (void)y; }
static inline bool workspace_overview_handle_key(uint32_t sym) { (void)sym; return false; }
static inline void workspace_overview_handle_normal_drag_motion(double x, double y) { (void)x; (void)y; }
static inline bool workspace_overview_handle_normal_drag_release(Client *c, double x, double y) { (void)c; (void)x; (void)y; return false; }

static inline void workspace_overview_client_commit(Client *c) { (void)c; }
static inline void workspace_overview_client_frame(Client *c) { (void)c; }
static inline void workspace_overview_layers_changed(LayerSurface *layer) { (void)layer; }
static inline void workspace_overview_refresh_capture_shields(void) {}
static inline struct wlr_scene_tree *workspace_overview_layer_fadeout_parent(LayerSurface *layer) { (void)layer; return NULL; }
static inline void workspace_overview_client_added(Client *c) { (void)c; }
static inline void workspace_overview_client_removed(Client *c) { (void)c; }
static inline void workspace_overview_client_replaced(Client *old_c, Client *new_c) { (void)old_c; (void)new_c; }
static inline void workspace_overview_client_tags_changed(Client *c) { (void)c; }
static inline void workspace_overview_client_title_changed(Client *c) { (void)c; }
static inline void workspace_overview_client_stack_changed(Client *c) { (void)c; }
static inline void workspace_overview_layout_changed(Monitor *m) { (void)m; }
static inline bool workspace_overview_active_workspace_will_empty(Client *c) { (void)c; return false; }
static inline void workspace_overview_client_unmapped(Client *c, Monitor *m, bool emptied) { (void)c; (void)m; (void)emptied; }
static inline void workspace_overview_monitor_destroy(Monitor *m) { (void)m; }
static inline void workspace_overview_monitor_changed(Monitor *m) { (void)m; }
static inline void workspace_overview_reload(void) {}
static inline void workspace_overview_prepare_output_frame(Monitor *m) { (void)m; }
