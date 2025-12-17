/**
 * @file kap_profiler.c
 * @brief Profiling and instrumentation implementation
 */

#include "kap/kap_profiler.h"
#include "../util/kap_hash.h"
#include "../util/kap_time.h"
#include <inttypes.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int profiler_enabled = 0;
static kap_hash_table_t* allocation_table = NULL;
static pthread_mutex_t profiler_mutex = PTHREAD_MUTEX_INITIALIZER;

void kap_profiler_enable(void) {
    pthread_mutex_lock(&profiler_mutex);
    if (!profiler_enabled) {
        allocation_table = kap_hash_table_create(1009);
        profiler_enabled = 1;
    }
    pthread_mutex_unlock(&profiler_mutex);
}

void kap_profiler_disable(void) {
    pthread_mutex_lock(&profiler_mutex);
    profiler_enabled = 0;
    pthread_mutex_unlock(&profiler_mutex);
}

void kap_profiler_reset(void) {
    pthread_mutex_lock(&profiler_mutex);
    if (allocation_table) {
        kap_hash_table_destroy(allocation_table);
        allocation_table = NULL;
    }
    if (profiler_enabled) {
        allocation_table = kap_hash_table_create(1009);
    }
    pthread_mutex_unlock(&profiler_mutex);
}

void kap_profiler_record_alloc(void* ptr, size_t size, const char* file, int line) {
    if (!profiler_enabled || !ptr) {
        return;
    }

    pthread_mutex_lock(&profiler_mutex);
    if (allocation_table) {
        uint64_t timestamp = kap_time_now();
        kap_hash_table_insert(allocation_table, ptr, size, file, line, timestamp);
    }
    pthread_mutex_unlock(&profiler_mutex);
}

int kap_profiler_record_free(void* ptr, const char* file, int line) {
    if (!profiler_enabled || !ptr) {
        return 0;
    }

    pthread_mutex_lock(&profiler_mutex);
    int result = 0;
    if (allocation_table) {
        kap_allocation_record_t* rec = kap_hash_table_find(allocation_table, ptr);
        if (!rec) {
            fprintf(stderr, "ERROR: Freeing unknown pointer %p at %s:%d\n", ptr, file, line);
            result = -1;
        } else {
            if (kap_hash_table_remove(allocation_table, ptr) != 0) {
                fprintf(stderr, "ERROR: Double free detected for %p at %s:%d\n", ptr, file, line);
                result = -1;
            }
        }
    }
    pthread_mutex_unlock(&profiler_mutex);
    return result;
}

struct leak_iterate_data {
    FILE* out;
    size_t count;
};

static void leak_callback(kap_allocation_record_t* rec, void* user_data) {
    struct leak_iterate_data* data = (struct leak_iterate_data*)user_data;
    data->count++;
    fprintf(data->out, "LEAK: %zu bytes at %p allocated at %s:%d (timestamp: %" PRIu64 ")\n",
            rec->size, rec->ptr, rec->file ? rec->file : "<unknown>", rec->line, rec->timestamp);
}

void kap_profiler_dump_leaks(FILE* out) {
    if (!out) {
        return;
    }

    pthread_mutex_lock(&profiler_mutex);
    if (allocation_table) {
        struct leak_iterate_data data = {out, 0};
        kap_hash_table_iterate(allocation_table, leak_callback, &data);
        if (data.count > 0) {
            fprintf(out, "\nTotal leaks: %zu\n", data.count);
        } else {
            fprintf(out, "No leaks detected.\n");
        }
    }
    pthread_mutex_unlock(&profiler_mutex);
}

