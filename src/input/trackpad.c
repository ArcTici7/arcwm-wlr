/* Trackpad detection and app-forwarded gestures (swipe / pinch / hold). */
#include "arcwm/input/trackpad.h"
#include "arcwm/common/server.h"
#include "arcwm/input/keyboard.h"
#include "arcwm/input/seat.h"
#include <wlr/backend/libinput.h>
#include <wlr/types/wlr_input_device.h>
#include <wlr/types/wlr_pointer.h>
#include <wlr/types/wlr_pointer_gestures_v1.h>

bool pointer_is_trackpad(struct wlr_pointer *pointer) {
	struct libinput_device *device;
	if (wlr_input_device_is_libinput(&pointer->base) &&
		(device = wlr_libinput_get_device_handle(&pointer->base))) {
		if (libinput_device_config_tap_get_finger_count(device) > 0)
			return true;
	}
	return false;
}

bool check_trackpad_disabled(struct wlr_pointer *pointer) {
	if (!config.disable_trackpad)
		return false;
	return pointer_is_trackpad(pointer);
}

bool trackpad_enabled(void) { return !config.disable_trackpad; }

bool trackpad_gesture_drag_active(void) { return false; }

bool pointer_process_trackpad_axis(const struct wlr_pointer_axis_event *event) {
	(void)event;
	return false;
}

int32_t pointer_process_swipe_end(struct wlr_pointer_swipe_end_event *event) {
	(void)event;
	return 0;
}

void handle_cursor_swipe_begin(struct wl_listener *listener, void *data) {
	(void)listener;
	struct wlr_pointer_swipe_begin_event *event = data;
	if (!trackpad_enabled())
		return;
	keyboard_cancel_pending_release_bind();
	mango_pointer_gestures_send_swipe_begin(
		server.pointer_gestures, server.seat, event->time_msec, event->fingers);
}

void handle_cursor_swipe_update(struct wl_listener *listener, void *data) {
	(void)listener;
	struct wlr_pointer_swipe_update_event *event = data;
	if (!trackpad_enabled())
		return;
	mango_pointer_gestures_send_swipe_update(server.pointer_gestures,
											 server.seat, event->time_msec,
											 event->dx, event->dy);
}

void handle_cursor_swipe_end(struct wl_listener *listener, void *data) {
	(void)listener;
	struct wlr_pointer_swipe_end_event *event = data;
	if (!trackpad_enabled())
		return;
	mango_pointer_gestures_send_swipe_end(server.pointer_gestures, server.seat,
										  event->time_msec, event->cancelled);
}

void handle_cursor_pinch_begin(struct wl_listener *listener, void *data) {
	(void)listener;
	struct wlr_pointer_pinch_begin_event *event = data;
	if (!trackpad_enabled())
		return;
	keyboard_cancel_pending_release_bind();
	mango_pointer_gestures_send_pinch_begin(
		server.pointer_gestures, server.seat, event->time_msec, event->fingers);
}

void handle_cursor_pinch_update(struct wl_listener *listener, void *data) {
	(void)listener;
	struct wlr_pointer_pinch_update_event *event = data;
	if (!trackpad_enabled())
		return;
	mango_pointer_gestures_send_pinch_update(
		server.pointer_gestures, server.seat, event->time_msec, event->dx,
		event->dy, event->scale, event->rotation);
}

void handle_cursor_pinch_end(struct wl_listener *listener, void *data) {
	(void)listener;
	struct wlr_pointer_pinch_end_event *event = data;
	if (!trackpad_enabled())
		return;
	mango_pointer_gestures_send_pinch_end(server.pointer_gestures, server.seat,
										  event->time_msec, event->cancelled);
}

void handle_cursor_hold_begin(struct wl_listener *listener, void *data) {
	(void)listener;
	struct wlr_pointer_hold_begin_event *event = data;
	if (!trackpad_enabled())
		return;
	keyboard_cancel_pending_release_bind();
	mango_pointer_gestures_send_hold_begin(server.pointer_gestures, server.seat,
										   event->time_msec, event->fingers);
}

void handle_cursor_hold_end(struct wl_listener *listener, void *data) {
	(void)listener;
	struct wlr_pointer_hold_end_event *event = data;
	if (!trackpad_enabled())
		return;
	mango_pointer_gestures_send_hold_end(server.pointer_gestures, server.seat,
										 event->time_msec, event->cancelled);
}
