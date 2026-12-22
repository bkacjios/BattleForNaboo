// Native Linux build: blocks with locked pages behind them (RE_GUARD=1).
#pragma once
#include <stddef.h>
int linux_GuardOn(void);
void* linux_GuardAlloc(size_t bytes);
void linux_GuardFree(void* p);
void linux_ExplainAddress(const void* at);
