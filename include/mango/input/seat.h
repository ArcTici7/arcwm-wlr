#ifndef __INPUT_SEAT_H__
#define __INPUT_SEAT_H__

#include "mango/common/types.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <wayland-server-protocol.h>

struct wlr_seat_client;

/*
 * All physical-input notifications destined for clients are centralized here.
 * Modal compositor UI can reject them before they reach wlroots.
 */
void mango_seat_pointer_clear_focus(struct wlr_seat *seat);
void mango_seat_pointer_notify_clear_focus(struct wlr_seat *seat);
void mango_seat_pointer_notify_enter(struct wlr_seat *seat,
									 struct wlr_surface *surface, double sx,
									 double sy);
void mango_seat_pointer_notify_motion(struct wlr_seat *seat, uint32_t time_msec,
									  double sx, double sy);
uint32_t mango_seat_pointer_notify_button(struct wlr_seat *seat,
										  uint32_t time_msec, uint32_t button,
										  enum wl_pointer_button_state state);
void mango_seat_pointer_notify_axis(
	struct wlr_seat *seat, uint32_t time_msec, enum wl_pointer_axis orientation,
	double value, int32_t value_discrete, enum wl_pointer_axis_source source,
	enum wl_pointer_axis_relative_direction relative_direction);
void mango_seat_pointer_notify_frame(struct wlr_seat *seat);
void mango_seat_pointer_warp(struct wlr_seat *seat, double sx, double sy);

void mango_seat_keyboard_notify_clear_focus(struct wlr_seat *seat);
void mango_seat_keyboard_notify_enter(
	struct wlr_seat *seat, struct wlr_surface *surface,
	const uint32_t keycodes[], size_t num_keycodes,
	const struct wlr_keyboard_modifiers *modifiers);
void mango_seat_keyboard_enter(struct wlr_seat *seat,
							   struct wlr_surface *surface,
							   const uint32_t keycodes[], size_t num_keycodes,
							   const struct wlr_keyboard_modifiers *modifiers);
void mango_seat_keyboard_notify_key(struct wlr_seat *seat, uint32_t time_msec,
									uint32_t key, uint32_t state);
void mango_seat_keyboard_notify_modifiers(
	struct wlr_seat *seat, const struct wlr_keyboard_modifiers *modifiers);
void mango_seat_keyboard_send_key(struct wlr_seat *seat, uint32_t time_msec,
								  uint32_t key, uint32_t state);
void mango_seat_keyboard_send_modifiers(
	struct wlr_seat *seat, const struct wlr_keyboard_modifiers *modifiers);

uint32_t mango_seat_touch_notify_down(struct wlr_seat *seat,
									  struct wlr_surface *surface,
									  uint32_t time_msec, int32_t touch_id,
									  double sx, double sy);
uint32_t mango_seat_touch_notify_up(struct wlr_seat *seat, uint32_t time_msec,
									int32_t touch_id);
void mango_seat_touch_notify_motion(struct wlr_seat *seat, uint32_t time_msec,
									int32_t touch_id, double sx, double sy);
void mango_seat_touch_notify_cancel(struct wlr_seat *seat,
									struct wlr_seat_client *seat_client);
void mango_seat_touch_notify_frame(struct wlr_seat *seat);
void mango_seat_touch_notify_clear_focus(struct wlr_seat *seat,
										 uint32_t time_msec, int32_t touch_id);



void mango_pointer_gestures_send_swipe_begin(
	struct wlr_pointer_gestures_v1 *gestures, struct wlr_seat *seat,
	uint32_t time_msec, uint32_t fingers);
void mango_pointer_gestures_send_swipe_update(
	struct wlr_pointer_gestures_v1 *gestures, struct wlr_seat *seat,
	uint32_t time_msec, double dx, double dy);
void mango_pointer_gestures_send_swipe_end(
	struct wlr_pointer_gestures_v1 *gestures, struct wlr_seat *seat,
	uint32_t time_msec, bool cancelled);
void mango_pointer_gestures_send_pinch_begin(
	struct wlr_pointer_gestures_v1 *gestures, struct wlr_seat *seat,
	uint32_t time_msec, uint32_t fingers);
void mango_pointer_gestures_send_pinch_update(
	struct wlr_pointer_gestures_v1 *gestures, struct wlr_seat *seat,
	uint32_t time_msec, double dx, double dy, double scale, double rotation);
void mango_pointer_gestures_send_pinch_end(
	struct wlr_pointer_gestures_v1 *gestures, struct wlr_seat *seat,
	uint32_t time_msec, bool cancelled);
void mango_pointer_gestures_send_hold_begin(
	struct wlr_pointer_gestures_v1 *gestures, struct wlr_seat *seat,
	uint32_t time_msec, uint32_t fingers);
void mango_pointer_gestures_send_hold_end(
	struct wlr_pointer_gestures_v1 *gestures, struct wlr_seat *seat,
	uint32_t time_msec, bool cancelled);

void mango_relative_pointer_send_relative_motion(
	struct wlr_relative_pointer_manager_v1 *manager, struct wlr_seat *seat,
	uint64_t time_usec, double dx, double dy, double dx_unaccel,
	double dy_unaccel);

bool mango_input_method_keyboard_grab_send_key(
	struct wlr_input_method_keyboard_grab_v2 *keyboard_grab, uint32_t time,
	uint32_t key, uint32_t state);
bool mango_input_method_keyboard_grab_send_modifiers(
	struct wlr_input_method_keyboard_grab_v2 *keyboard_grab,
	struct wlr_keyboard_modifiers *modifiers);

#endif
