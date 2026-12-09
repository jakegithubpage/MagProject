#pragma once

#include <stdbool.h>

void maglock_init(void);
void maglock_set_locked(bool locked);
bool maglock_is_locked(void);