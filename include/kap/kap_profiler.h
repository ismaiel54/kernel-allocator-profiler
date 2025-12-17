/**
 * @file kap_profiler.h
 * @brief Public API for kernel allocator profiler instrumentation
 */

#ifndef KAP_PROFILER_H
#define KAP_PROFILER_H

#include <stdio.h>

/**
 * @brief Enable profiling instrumentation
 */
void kap_profiler_enable(void);

/**
 * @brief Disable profiling instrumentation
 */
void kap_profiler_disable(void);

/**
 * @brief Dump leak report to output stream
 * @param out Output stream (e.g., stdout, stderr)
 */
void kap_profiler_dump_leaks(FILE* out);

/**
 * @brief Reset profiler state (clear all tracked allocations)
 */
void kap_profiler_reset(void);

/**
 * @brief Dump lifetime statistics
 * @param out Output stream
 * @param top_n Number of top allocations to show (0 for all)
 */
void kap_profiler_dump_lifetimes(FILE* out, size_t top_n);

/**
 * @brief Dump heap state to file
 * @param out Output stream
 */
void kap_profiler_dump_heap(FILE* out);

/**
 * @brief Dump flamegraph-style output
 * @param out Output stream
 */
void kap_profiler_dump_flamegraph(FILE* out);

/**
 * @brief Record an allocation
 * @param ptr Pointer to allocated memory
 * @param size Size in bytes
 * @param file Source file name
 * @param line Line number
 */
void kap_profiler_record_alloc(void* ptr, size_t size, const char* file, int line);

/**
 * @brief Record a free operation
 * @param ptr Pointer to freed memory
 * @param file Source file name
 * @param line Line number
 * @return 0 on success, -1 on error (e.g., double free)
 */
int kap_profiler_record_free(void* ptr, const char* file, int line);

/**
 * @brief Convenience macros that automatically capture file/line
 */
#define KAP_MALLOC(alloc, sz) \
    kap_malloc(alloc, sz)

#define KAP_FREE(alloc, ptr) \
    kap_free(alloc, ptr)

#define KAP_CALLOC(alloc, n, sz) \
    kap_calloc(alloc, n, sz)

#define KAP_REALLOC(alloc, ptr, sz) \
    kap_realloc(alloc, ptr, sz)

#endif /* KAP_PROFILER_H */

