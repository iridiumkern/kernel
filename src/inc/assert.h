#pragma once

#ifdef __cplusplus
extern "C" {
#endif

#include <panic.h>

#define assert(expr)                                                \
    do {                                                            \
        if (!(expr)) {                                              \
            kpanic("assert failed: %s (%s:%d)\n",                   \
                   #expr, __FILE__, __LINE__);                      \
        }                                                           \
    } while (0)

#ifdef __cplusplus
}
#endif