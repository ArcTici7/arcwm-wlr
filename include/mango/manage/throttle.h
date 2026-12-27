#pragma once

#include "mango/common/types.h"

void throttle_init(void);
void throttle_flush_client(Client *c);
void throttle_finish(void);
