/**
 * @file kap_time.c
 * @brief Monotonic timestamp/counter implementation
 */

#include "../util/kap_time.h"
#include <time.h>

uint64_t kap_time_now(void) {
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0) {
        return 0;
    }
    return (uint64_t)ts.tv_sec * 1000000000ULL + (uint64_t)ts.tv_nsec;
}

