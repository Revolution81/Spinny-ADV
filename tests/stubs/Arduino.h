#pragma once
#include <stdint.h>
#include <cstring>
#include <cstdio>
inline size_t strlcpy(char* out, const char* in, size_t n) {
    return snprintf(out, n, "%s", in);
}
