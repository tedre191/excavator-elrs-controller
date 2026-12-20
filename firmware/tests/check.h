/* The smallest possible test framework: CHECK(something that must be true) */
#ifndef CHECK_H
#define CHECK_H

#include <stdio.h>

extern int checks_done;
extern int checks_failed;

#define CHECK(condition)                                              \
    do {                                                              \
        checks_done++;                                                \
        if (!(condition)) {                                           \
            checks_failed++;                                          \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition); \
        }                                                             \
    } while (0)

#endif
