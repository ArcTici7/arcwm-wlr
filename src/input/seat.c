#include "arcwm/input/seat.h"
#include "arcwm/common/server.h"
#include "arcwm/manage/client.h"
#include "arcwm/manage/monitor.h"
#include <wlr/types/wlr_input_method_v2.h>
#include <wlr/types/wlr_pointer_gestures_v1.h>
#include <wlr/types/wlr_relative_pointer_v1.h>
#include <wlr/types/wlr_seat.h>

void arcwm_seat_pointer_clear_focus(struct wlr_seat *seat) {
	if (seat)
		wlr_seat_pointer_clear_focus(seat);
}

void arcwm_seat_pointer_notify_clear_focus(struct wlr_seat *seat) {
	if (seat)
		wlr_seat_pointer_notify_clear_focus(seat);
}

void arcwm_seat_pointer_notify_enter(struct wlr_seat *seat,
									 struct wlr_surface *surface, double sx,
									 double sy) {
	if (!seat)
		return;

	wlr_seat_pointer_notify_enter(seat, surface, sx, sy);
}

void arcwm_seat_pointer_notify_motion(struct wlr_seat *seat, uint32_t time_msec,
									  double sx, double sy) {
	if (seat)
		wlr_seat_pointer_notify_motion(seat, time_msec, sx, sy);
}

uint32_t arcwm_seat_pointer_notify_button(struct wlr_seat *seat,
										  uint32_t time_msec, uint32_t button,
										  enum wl_pointer_button_state state) {
	if (!seat)
		return 0;
	return wlr_seat_pointer_notify_button(seat, time_msec, button, state);
}

void arcwm_seat_pointer_notify_axis(
	struct wlr_seat *seat, uint32_t time_msec, enum wl_pointer_axis orientation,
	double value, int32_t value_discrete, enum wl_pointer_axis_source source,
	enum wl_pointer_axis_relative_direction relative_direction) {
	if (seat)
		wlr_seat_pointer_notify_axis(seat, time_msec, orientation, value,
									 value_discrete, source,
									 relative_direction);
}

void arcwm_seat_pointer_notify_frame(struct wlr_seat *seat) {
	if (seat)
		wlr_seat_pointer_notify_frame(seat);
}

void arcwm_seat_pointer_warp(struct wlr_seat *seat, double sx, double sy) {
	if (seat)
		wlr_seat_pointer_warp(seat, sx, sy);
}

void arcwm_seat_keyboard_notify_clear_focus(struct wlr_seat *seat) {
	if (seat)
		wlr_seat_keyboard_notify_clear_focus(seat);
}

void arcwm_seat_keyboard_notify_enter(
	struct wlr_seat *seat, struct wlr_surface *surface,
	const uint32_t keycodes[], size_t num_keycodes,
	const struct wlr_keyboard_modifiers *modifiers) {
	if (seat)
		wlr_seat_keyboard_notify_enter(seat, surface, keycodes, num_keycodes,
									   modifiers);
}

void arcwm_seat_keyboard_enter(struct wlr_seat *seat,
							   struct wlr_surface *surface,
							   const uint32_t keycodes[], size_t num_keycodes,
							   const struct wlr_keyboard_modifiers *modifiers) {
	if (seat)
		wlr_seat_keyboard_enter(seat, surface, keycodes, num_keycodes,
								modifiers);
}

void arcwm_seat_keyboard_notify_key(struct wlr_seat *seat, uint32_t time_msec,
									uint32_t key, uint32_t state) {
	if (seat)
		wlr_seat_keyboard_notify_key(seat, time_msec, key, state);
}

void arcwm_seat_keyboard_notify_modifiers(
	struct wlr_seat *seat, const struct wlr_keyboard_modifiers *modifiers) {
	if (seat)
		wlr_seat_keyboard_notify_modifiers(seat, modifiers);
}

void arcwm_seat_keyboard_send_key(struct wlr_seat *seat, uint32_t time_msec,
								  uint32_t key, uint32_t state) {
	if (seat)
		wlr_seat_keyboard_send_key(seat, time_msec, key, state);
}

void arcwm_seat_keyboard_send_modifiers(
	struct wlr_seat *seat, const struct wlr_keyboard_modifiers *modifiers) {
	if (seat)
		wlr_seat_keyboard_send_modifiers(seat, modifiers);
}

void arcwm_pointer_gestures_send_swipe_begin(
	struct wlr_pointer_gestures_v1 *gestures, struct wlr_seat *seat,
	uint32_t time_msec, uint32_t fingers) {
	if (gestures)
		wlr_pointer_gestures_v1_send_swipe_begin(gestures, seat, time_msec,
												 fingers);
}

void arcwm_pointer_gestures_send_swipe_update(
	struct wlr_pointer_gestures_v1 *gestures, struct wlr_seat *seat,
	uint32_t time_msec, double dx, double dy) {
	if (gestures)
		wlr_pointer_gestures_v1_send_swipe_update(gestures, seat, time_msec, dx,
												  dy);
}

void arcwm_pointer_gestures_send_swipe_end(
	struct wlr_pointer_gestures_v1 *gestures, struct wlr_seat *seat,
	uint32_t time_msec, bool cancelled) {
	if (gestures)
		wlr_pointer_gestures_v1_send_swipe_end(gestures, seat, time_msec,
											   cancelled);
}

void arcwm_pointer_gestures_send_pinch_begin(
	struct wlr_pointer_gestures_v1 *gestures, struct wlr_seat *seat,
	uint32_t time_msec, uint32_t fingers) {
	if (gestures)
		wlr_pointer_gestures_v1_send_pinch_begin(gestures, seat, time_msec,
												 fingers);
}

void arcwm_pointer_gestures_send_pinch_update(
	struct wlr_pointer_gestures_v1 *gestures, struct wlr_seat *seat,
	uint32_t time_msec, double dx, double dy, double scale, double rotation) {
	if (gestures)
		wlr_pointer_gestures_v1_send_pinch_update(gestures, seat, time_msec, dx,
												  dy, scale, rotation);
}

void arcwm_pointer_gestures_send_pinch_end(
	struct wlr_pointer_gestures_v1 *gestures, struct wlr_seat *seat,
	uint32_t time_msec, bool cancelled) {
	if (gestures)
		wlr_pointer_gestures_v1_send_pinch_end(gestures, seat, time_msec,
											   cancelled);
}

void arcwm_pointer_gestures_send_hold_begin(
	struct wlr_pointer_gestures_v1 *gestures, struct wlr_seat *seat,
	uint32_t time_msec, uint32_t fingers) {
	if (gestures)
		wlr_pointer_gestures_v1_send_hold_begin(gestures, seat, time_msec,
												fingers);
}

void arcwm_pointer_gestures_send_hold_end(
	struct wlr_pointer_gestures_v1 *gestures, struct wlr_seat *seat,
	uint32_t time_msec, bool cancelled) {
	if (gestures)
		wlr_pointer_gestures_v1_send_hold_end(gestures, seat, time_msec,
											  cancelled);
}

void arcwm_relative_pointer_send_relative_motion(
	struct wlr_relative_pointer_manager_v1 *manager, struct wlr_seat *seat,
	uint64_t time_usec, double dx, double dy, double dx_unaccel,
	double dy_unaccel) {
	if (manager)
		wlr_relative_pointer_manager_v1_send_relative_motion(
			manager, seat, time_usec, dx, dy, dx_unaccel, dy_unaccel);
}

bool arcwm_input_method_keyboard_grab_send_key(
	struct wlr_input_method_keyboard_grab_v2 *keyboard_grab, uint32_t time,
	uint32_t key, uint32_t state) {
	if (!keyboard_grab)
		return false;
	wlr_input_method_keyboard_grab_v2_send_key(keyboard_grab, time, key, state);
	return true;
}

bool arcwm_input_method_keyboard_grab_send_modifiers(
	struct wlr_input_method_keyboard_grab_v2 *keyboard_grab,
	struct wlr_keyboard_modifiers *modifiers) {
	if (!keyboard_grab)
		return false;
	wlr_input_method_keyboard_grab_v2_send_modifiers(keyboard_grab, modifiers);
	return true;
}
