#ifndef __LAYOUT_LAYOUT_H__
#define __LAYOUT_LAYOUT_H__ 1

#include "arcwm/common/types.h"
#include "arcwm/layout/dwindle.h"
#include "arcwm/layout/horizontal.h"
#include "arcwm/layout/overview.h"
#include "arcwm/layout/scroll.h"
#include "arcwm/layout/tag_ratio.h"
#include "arcwm/layout/vertical.h"
#include <stdbool.h>
#include <stdint.h>

/* layout(s) */
typedef struct Layout {
	const char *symbol;
	void (*arrange)(Monitor *);
	const char *name;
	uint32_t id;
} Layout;

extern Layout overviewlayout;

enum {
	TILE,
	SCROLLER,
	GRID,
	MONOCLE,
	DECK,
	CENTER_TILE,
	VERTICAL_SCROLLER,
	VERTICAL_TILE,
	VERTICAL_GRID,
	VERTICAL_DECK,
	RIGHT_TILE,
	DWINDLE,
	FAIR,
	VERTICAL_FAIR,
};

extern Layout layouts[1];

#endif
