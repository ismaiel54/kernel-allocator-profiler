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

#ifdef KAP_ENABLE_STACKS
#if defined(__linux__) || defined(__APPLE__)
#include <execinfo.h>
#define KAP_STACKS_AVAILABLE 1
#else
#define KAP_STACKS_AVAILABLE 0
#endif
#else
#define KAP_STACKS_AVAILABLE 0
#endif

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
        
#if KAP_STACKS_AVAILABLE
        kap_allocation_record_t* rec = kap_hash_table_find(allocation_table, ptr);
        if (rec) {
            rec->stack_depth = backtrace(rec->stack_trace, 16);
        }
#endif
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
            uint64_t free_time = kap_time_now();
            rec->free_timestamp = free_time;
            if (rec->alloc_timestamp > 0) {
                rec->lifetime = free_time - rec->alloc_timestamp;
            }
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
            rec->size, rec->ptr, rec->file ? rec->file : "<unknown>", rec->line, rec->alloc_timestamp);
}

static void heap_callback(kap_allocation_record_t* rec, void* user_data) {
    FILE* fout = (FILE*)user_data;
    const char* kind = "UNKNOWN";
    
    typedef struct {
        uint32_t magic;
        uint8_t alloc_kind;
    } header_check_t;
    
    header_check_t* hdr = (header_check_t*)((char*)rec->ptr - sizeof(uint32_t) - sizeof(uint8_t));
    if (hdr->magic == 0xCAFEBABE && hdr->alloc_kind == 0x02) {
        kind = "SLAB";
    } else if (hdr->magic == 0xDEADBEEF) {
        kind = "BUDDY";
    }

    fprintf(fout, "{\"ptr\":\"%p\",\"size\":%zu,\"kind\":\"%s\",\"thread_id\":%lu,\"file\":\"%s\",\"line\":%d}\n",
            rec->ptr, rec->size, kind, (unsigned long)rec->thread_id,
            rec->file ? rec->file : "<unknown>", rec->line);
}

#if KAP_STACKS_AVAILABLE
static void flamegraph_callback(kap_allocation_record_t* rec, void* user_data) {
    FILE* fout = (FILE*)user_data;
    if (rec->stack_depth > 0) {
        char** symbols = backtrace_symbols(rec->stack_trace, rec->stack_depth);
        if (symbols) {
            for (int i = 0; i < rec->stack_depth - 1; i++) {
                fprintf(fout, "%s;", symbols[i]);
            }
            if (rec->stack_depth > 0) {
                fprintf(fout, "%s", symbols[rec->stack_depth - 1]);
            }
            fprintf(fout, " %zu\n", rec->size);
            free(symbols);
        }
    }
}
#endif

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


struct lifetime_entry {
    kap_allocation_record_t* rec;
    uint64_t lifetime;
};

static size_t lifetime_collect_idx = 0;
static struct lifetime_entry* lifetime_collect_entries = NULL;

static void collect_all_lifetimes(kap_allocation_record_t* rec, void* user_data) {
    size_t* max_count = (size_t*)user_data;
    if (lifetime_collect_idx < *max_count && lifetime_collect_entries) {
        lifetime_collect_entries[lifetime_collect_idx].rec = rec;
        lifetime_collect_entries[lifetime_collect_idx].lifetime = rec->lifetime;
        lifetime_collect_idx++;
    }
}

static int compare_lifetimes(const void* a, const void* b) {
    const struct lifetime_entry* ea = (const struct lifetime_entry*)a;
    const struct lifetime_entry* eb = (const struct lifetime_entry*)b;
    if (ea->lifetime > eb->lifetime) return -1;
    if (ea->lifetime < eb->lifetime) return 1;
    return 0;
}

void kap_profiler_dump_lifetimes(FILE* out, size_t top_n) {
    if (!out || !allocation_table) {
        return;
    }

    pthread_mutex_lock(&profiler_mutex);

    size_t count = allocation_table->entry_count;
    if (count == 0) {
        pthread_mutex_unlock(&profiler_mutex);
        return;
    }

    struct lifetime_entry* entries = malloc(count * sizeof(struct lifetime_entry));
    if (!entries) {
        pthread_mutex_unlock(&profiler_mutex);
        return;
    }

    lifetime_collect_idx = 0;
    lifetime_collect_entries = entries;
    kap_hash_table_iterate(allocation_table, collect_all_lifetimes, &count);

    if (count > 0) {
        qsort(entries, count, sizeof(struct lifetime_entry), compare_lifetimes);
        size_t show = (top_n == 0 || top_n > count) ? count : top_n;
        fprintf(out, "=== Lifetime Statistics (Top %zu) ===\n", show);
        for (size_t i = 0; i < show; i++) {
            kap_allocation_record_t* rec = entries[i].rec;
            fprintf(out, "Lifetime: %" PRIu64 " ns, Size: %zu bytes, %s:%d\n",
                    rec->lifetime, rec->size,
                    rec->file ? rec->file : "<unknown>", rec->line);
        }
    }

    free(entries);
    pthread_mutex_unlock(&profiler_mutex);
}

void kap_profiler_dump_heap(FILE* out) {
    if (!out || !allocation_table) {
        return;
    }

    pthread_mutex_lock(&profiler_mutex);

    fprintf(out, "{\"type\":\"header\",\"total_allocations\":%zu}\n", allocation_table->entry_count);

    kap_hash_table_iterate(allocation_table, heap_callback, out);
    pthread_mutex_unlock(&profiler_mutex);
}

void kap_profiler_dump_flamegraph(FILE* out) {
    if (!out || !allocation_table) {
        return;
    }

#if !KAP_STACKS_AVAILABLE
    fprintf(out, "# Stack capture disabled (compile with KAP_ENABLE_STACKS=1)\n");
    return;
#endif

    pthread_mutex_lock(&profiler_mutex);

#if KAP_STACKS_AVAILABLE
    kap_hash_table_iterate(allocation_table, flamegraph_callback, out);
#endif

    pthread_mutex_unlock(&profiler_mutex);
}
