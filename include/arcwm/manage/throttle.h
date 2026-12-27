#pragma once

#include "arcwm/common/types.h"

void throttle_init(void);
void throttle_flush_client(Client *c);
int32_t throttle_held_count(void);
void throttle_finish(void);
