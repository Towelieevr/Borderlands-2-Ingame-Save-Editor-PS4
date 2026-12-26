#pragma once
#include <stdint.h>
#include <stdbool.h>

bool kb_open(const char* title, int64_t current);
bool kb_active(void);
int  kb_poll(int64_t* out);
