/**
 * @file kap_hash.c
 * @brief Hash table implementation for allocation tracking
 */

#include "../util/kap_hash.h"
#include <stdlib.h>
#include <string.h>

#define KAP_HASH_PRIME 1009

static uint64_t hash_ptr(void* ptr) {
    uintptr_t p = (uintptr_t)ptr;
    return p ^ (p >> 16);
}

kap_hash_table_t* kap_hash_table_create(size_t bucket_count) {
    kap_hash_table_t* ht = malloc(sizeof(kap_hash_table_t));
    if (!ht) {
        return NULL;
    }

    ht->bucket_count = bucket_count > 0 ? bucket_count : KAP_HASH_PRIME;
    ht->entry_count = 0;
    ht->buckets = calloc(ht->bucket_count, sizeof(kap_allocation_record_t*));
    if (!ht->buckets) {
        free(ht);
        return NULL;
    }

    return ht;
}

void kap_hash_table_destroy(kap_hash_table_t* ht) {
    if (!ht) {
        return;
    }

    for (size_t i = 0; i < ht->bucket_count; i++) {
        kap_allocation_record_t* rec = ht->buckets[i];
        while (rec) {
            kap_allocation_record_t* next = rec->next;
            free(rec);
            rec = next;
        }
    }

    free(ht->buckets);
    free(ht);
}

int kap_hash_table_insert(kap_hash_table_t* ht, void* ptr, size_t size,
                          const char* file, int line, uint64_t timestamp) {
    if (!ht || !ptr) {
        return -1;
    }

    size_t idx = hash_ptr(ptr) % ht->bucket_count;
    kap_allocation_record_t* rec = ht->buckets[idx];

    while (rec) {
        if (rec->ptr == ptr) {
            return -1;
        }
        rec = rec->next;
    }

    rec = malloc(sizeof(kap_allocation_record_t));
    if (!rec) {
        return -1;
    }

    memset(rec, 0, sizeof(kap_allocation_record_t));
    rec->ptr = ptr;
    rec->size = size;
    rec->file = file;
    rec->line = line;
    rec->alloc_timestamp = timestamp;
    rec->free_timestamp = 0;
    rec->lifetime = 0;
    rec->thread_id = pthread_self();
    rec->stack_depth = 0;
    rec->next = ht->buckets[idx];
    ht->buckets[idx] = rec;
    ht->entry_count++;

    return 0;
}

int kap_hash_table_remove(kap_hash_table_t* ht, void* ptr) {
    if (!ht || !ptr) {
        return -1;
    }

    size_t idx = hash_ptr(ptr) % ht->bucket_count;
    kap_allocation_record_t* rec = ht->buckets[idx];
    kap_allocation_record_t* prev = NULL;

    while (rec) {
        if (rec->ptr == ptr) {
            if (prev) {
                prev->next = rec->next;
            } else {
                ht->buckets[idx] = rec->next;
            }
            free(rec);
            ht->entry_count--;
            return 0;
        }
        prev = rec;
        rec = rec->next;
    }

    return -1;
}

kap_allocation_record_t* kap_hash_table_find(kap_hash_table_t* ht, void* ptr) {
    if (!ht || !ptr) {
        return NULL;
    }

    size_t idx = hash_ptr(ptr) % ht->bucket_count;
    kap_allocation_record_t* rec = ht->buckets[idx];

    while (rec) {
        if (rec->ptr == ptr) {
            return rec;
        }
        rec = rec->next;
    }

    return NULL;
}

void kap_hash_table_iterate(kap_hash_table_t* ht,
                            void (*callback)(kap_allocation_record_t* rec, void* user_data),
                            void* user_data) {
    if (!ht || !callback) {
        return;
    }

    for (size_t i = 0; i < ht->bucket_count; i++) {
        kap_allocation_record_t* rec = ht->buckets[i];
        while (rec) {
            callback(rec, user_data);
            rec = rec->next;
        }
    }
}

