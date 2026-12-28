#include "arcwm/ext-protocol/hdr.h"
#include "arcwm/common/log.h"
#include "arcwm/common/server.h"
#include "arcwm/manage/monitor.h"

static uint32_t output_formats_8bit[] = {
	DRM_FORMAT_XRGB8888, DRM_FORMAT_XBGR8888, DRM_FORMAT_RGBX8888,
	DRM_FORMAT_BGRX8888, DRM_FORMAT_ARGB8888, DRM_FORMAT_ABGR8888,
	DRM_FORMAT_RGBA8888, DRM_FORMAT_BGRA8888, DRM_FORMAT_RGB888,
	DRM_FORMAT_BGR888,
};

static uint32_t output_formats_10bit[] = {
	DRM_FORMAT_XRGB2101010, DRM_FORMAT_XBGR2101010, DRM_FORMAT_RGBX1010102,
	DRM_FORMAT_BGRX1010102, DRM_FORMAT_ARGB2101010, DRM_FORMAT_ABGR2101010,
	DRM_FORMAT_RGBA1010102, DRM_FORMAT_BGRA1010102,
};

bool output_set_render_format(Monitor *m, uint32_t candidates[], size_t count,
							  struct wlr_output_state *state) {
	for (size_t i = 0; i < count; i++) {
		struct wlr_output_state test_state = *state;
		wlr_output_state_set_render_format(&test_state, candidates[i]);
		if (wlr_output_test_state(m->wlr_output, &test_state)) {
			wlr_output_state_set_render_format(state, candidates[i]);
			return true;
		}
	}

	mango_error(true, WLR_DEBUG, "Failed to set render format");
	return false;
}

bool output_format_in_candidates(uint32_t format, uint32_t candidates[],
								 size_t count) {
	for (size_t i = 0; i < count; i++)
		if (candidates[i] == format)
			return true;
	return false;
}

enum render_bit_depth bit_depth_from_format(uint32_t render_format) {
	if (output_format_in_candidates(render_format, output_formats_10bit,
									ARRAY_SIZE(output_formats_10bit)))
		return MANGO_RENDER_BIT_DEPTH_10;
	if (output_format_in_candidates(render_format, output_formats_8bit,
									ARRAY_SIZE(output_formats_8bit)))
		return MANGO_RENDER_BIT_DEPTH_8;
	return MANGO_RENDER_BIT_DEPTH_DEFAULT;
}

bool output_supports_hdr(const Monitor *m, const char **reason) {
	(void)m;
	if (reason)
		*reason = "HDR removed in ArcWM";
	return false;
}

void output_enable_hdr(Monitor *m, struct wlr_output_state *os, bool enabled,
					   bool silent) {
	(void)os;
	(void)enabled;
	(void)silent;
	if (m)
		m->is_hdr_enabling = false;
}

/* Applies configured 8/10-bit SDR render format without enabling PQ/BT2020. */
void output_state_setup_hdr(Monitor *m, bool silent,
							struct wlr_output_state *state) {
	uint32_t render_format = m->wlr_output->render_format;
	enum render_bit_depth depth = config.hdr_depth;
	if (depth == MANGO_RENDER_BIT_DEPTH_DEFAULT)
		depth = bit_depth_from_format(render_format);

	if (depth == MANGO_RENDER_BIT_DEPTH_10 &&
		bit_depth_from_format(render_format) != depth) {
		if (!output_set_render_format(m, output_formats_10bit,
									  ARRAY_SIZE(output_formats_10bit),
									  state)) {
			if (!silent)
				mango_error(true, WLR_INFO,
							"No 10 bit color formats supported, falling back "
							"to 8 bit.");
			output_set_render_format(m, output_formats_8bit,
									 ARRAY_SIZE(output_formats_8bit), state);
		}
	} else if (depth != MANGO_RENDER_BIT_DEPTH_10) {
		output_set_render_format(m, output_formats_8bit,
								 ARRAY_SIZE(output_formats_8bit), state);
	}
	m->is_hdr_enabling = false;
}

bool togglehdr_output(Monitor *target, bool want) {
	(void)target;
	(void)want;
	return false;
}

int32_t toggle_hdr(const Arg *arg) {
	(void)arg;
	return 0;
}
