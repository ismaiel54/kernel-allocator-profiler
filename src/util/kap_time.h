/**
 * @file kap_time.h
 * @brief Monotonic timestamp/counter utilities
 */

#ifndef KAP_TIME_H
#define KAP_TIME_H

#include <stdint.h>

/**
 * @brief Get monotonic counter value
 * @return Counter value (monotonically increasing)
 */
uint64_t kap_time_now(void);

#endif /* KAP_TIME_H */

