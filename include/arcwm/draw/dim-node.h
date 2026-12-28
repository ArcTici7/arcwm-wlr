#ifndef ARCWM_DRAW_DIM_NODE_H
#define ARCWM_DRAW_DIM_NODE_H

#include <cairo.h>
#include <stdbool.h>
#include <stdint.h>
#include <wlr/types/wlr_buffer.h>

#if defined(__has_include) && __has_include(<scenefx/types/wlr_scene.h>)
#include <scenefx/types/wlr_scene.h>
#else
#include <wlr/types/wlr_scene.h>
#endif

struct arcwm_dim_buffer {
	struct wlr_buffer base;
	cairo_surface_t *surface;
};

typedef struct ArcwmDimNode {
	struct wlr_scene_buffer *scene_buffer;
	struct arcwm_dim_buffer *buffer;
	float color[4];
} ArcwmDimNode;

ArcwmDimNode *arcwm_dim_node_create(struct wlr_scene_tree *parent,
									const float color[4]);
void arcwm_dim_node_destroy(ArcwmDimNode *node);

void arcwm_dim_node_set_color(ArcwmDimNode *node, const float color[4]);
void arcwm_dim_node_set_radius(ArcwmDimNode *node, int32_t radius);
void arcwm_dim_node_set_box(ArcwmDimNode *node, int32_t x, int32_t y,
							int32_t width, int32_t height);
void arcwm_dim_node_set_enabled(ArcwmDimNode *node, bool enabled);

#endif
