#include "arcwm/common/server.h"

#include "arcwm/ext-protocol/ext-workspace.h"
#include "arcwm/ext-protocol/tearing.h"
#include "arcwm/input/device.h"
#include "arcwm/input/keyboard.h"
#include "arcwm/input/pointer.h"
#include "arcwm/input/trackpad.h"
#include "arcwm/ipc/ipc.h"
#include "arcwm/manage/client.h"
#include "arcwm/manage/layer.h"
#include "arcwm/manage/misc.h"
#include "arcwm/manage/monitor.h"

struct ArcwmServer server = {
	.child_pid = -1,

	.enable_gaps = 1, /* enables gaps, used by togglegaps */
	.allow_frame_scheduling = true,
	.render_border = true,
	.tagmask =
		((1u << 9) - 1), /* default 9 tags; updated with config.tag_num */

	.key_mode =
		{
			.mode = {'d', 'e', 'f', 'a', 'u', 'l', 't', '\0'},
			.isdefault = true,
		},

	.print_status_listener = {.notify = handle_print_status},
	.cursor_axis_listener = {.notify = handle_cursor_axis},
	.cursor_button_listener = {.notify = handle_cursor_button},
	.cursor_frame_listener = {.notify = handle_cursor_frame},
	.cursor_motion_listener = {.notify = handle_cursor_motion},
	.cursor_motion_absolute_listener = {.notify =
											handle_cursor_motion_absolute},
	.gpu_reset_listener = {.notify = handle_renderer_lost},
	.layout_change_listener = {.notify = handle_output_layout_change},
	.new_input_device_listener = {.notify = handle_new_input_device},
	.new_virtual_keyboard_listener = {.notify = handle_new_virtual_keyboard},
	.new_pointer_constraint_listener = {.notify =
											handle_new_pointer_constraint},
	.new_output_listener = {.notify = handle_new_output},
	.new_xdg_toplevel_listener = {.notify = handle_new_xdg_toplevel},
	.new_xdg_popup_listener = {.notify = handle_new_xdg_popup},
	.new_xdg_decoration_listener = {.notify = handle_new_xdg_decoration},
	.new_layer_surface_listener = {.notify = handle_new_layer_surface},
	.output_manager_apply_listener = {.notify = handle_output_manager_apply},
	.output_manager_test_listener = {.notify = handle_output_manager_test},
	.output_power_manager_set_mode_listener =
		{.notify = handle_output_power_manager_set_mode},
	.tearing_new_object_listener = {.notify = handle_tearing_new_object},
	.ext_workspace_commit_listener = {.notify = handle_ext_commit},
	.ext_image_copy_capture_manager_new_session_listener =
		{.notify = handle_ext_image_copy_capture_new_session},
	.request_cursor_listener = {.notify = handle_request_set_cursor},
	.request_set_psel_listener = {.notify =
									  handle_request_set_primary_selection},
	.request_set_sel_listener = {.notify = handle_request_set_selection},
	.request_set_cursor_shape_listener = {.notify =
											  handle_request_set_cursor_shape},
	.request_start_drag_listener = {.notify = handle_request_start_drag},
	.start_drag_listener = {.notify = handle_start_drag},
	.new_session_lock_listener = {.notify = handle_new_session_lock},
	.drm_lease_request_listener = {.notify = handle_drm_lease_request},
	.keyboard_shortcuts_inhibit_new_inhibitor_listener =
		{.notify = handle_keyboard_shortcuts_inhibit_new_inhibitor},
	.last_cursor_surface_destroy_listener =
		{.notify = handle_last_cursor_surface_destroy},

#ifdef XWAYLAND
	.new_xwayland_surface_listener = {.notify = handle_new_xwayland_surface},
	.xwayland_ready_listener = {.notify = handle_xwayland_ready},
#endif
};
