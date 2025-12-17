/**
 * @file slab.c
 * @brief Slab allocator implementation
 */

#include "slab.h"
#include "buddy.h"
#include "size_classes.h"
#include <stdalign.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>

#define KAP_ALLOC_BUDDY 0x01
#define KAP_ALLOC_SLAB 0x02

/**
 * @brief Allocation header (extends buddy header)
 */
typedef struct {
    uint32_t magic;
    uint8_t alloc_kind;
    uint8_t size_class;
    size_t requested_size;
    void* slab_ptr;
    pthread_t owner_thread;
} kap_alloc_header_t;

/**
 * @brief Slab structure
 */
typedef struct kap_slab {
    struct kap_slab* next;
    struct kap_slab* prev;
    kap_slab_state_t state;
    int size_class;
    size_t object_size;
    size_t total_objects;
    size_t in_use_objects;
    void* free_list;
    void* base;
    uint32_t magic;
} kap_slab_t;

/**
 * @brief Slab cache per size class
 */
typedef struct {
    kap_slab_t* empty_slabs;
    kap_slab_t* partial_slabs;
    kap_slab_t* full_slabs;
    pthread_mutex_t mutex;
    size_t total_slabs;
    size_t total_objects;
    size_t objects_in_use;
} kap_slab_cache_class_t;

/**
 * @brief Slab cache system
 */
struct kap_slab_cache {
    kap_buddy_t* buddy;
    kap_slab_cache_class_t classes[KAP_SLAB_NUM_CLASSES];
    pthread_mutex_t global_mutex;
};

static size_t align_size(size_t size) {
    size_t align = alignof(max_align_t);
    return (size + align - 1) & ~(align - 1);
}

static kap_slab_t* create_slab(kap_buddy_t* buddy, int size_class) {
    size_t object_size = kap_size_class_size(size_class);
    size_t aligned_object_size = align_size(object_size + sizeof(kap_alloc_header_t));

    void* block = kap_buddy_alloc(buddy, KAP_SLAB_BLOCK_SIZE);
    if (!block) {
        return NULL;
    }

    memset(block, 0, KAP_SLAB_BLOCK_SIZE);

    kap_slab_t* slab = (kap_slab_t*)block;
    slab->magic = KAP_SLAB_MAGIC;
    slab->size_class = size_class;
    slab->object_size = object_size;
    slab->base = block;
    slab->next = NULL;
    slab->prev = NULL;
    slab->state = KAP_SLAB_EMPTY;

    size_t slab_header_size = align_size(sizeof(kap_slab_t));
    void* objects_start = (char*)block + slab_header_size;
    size_t available = KAP_SLAB_BLOCK_SIZE - slab_header_size;
    if (available < aligned_object_size) {
        kap_buddy_free(buddy, block);
        return NULL;
    }
    slab->total_objects = available / aligned_object_size;
    slab->in_use_objects = 0;

    void* free_list = NULL;
    for (size_t i = 0; i < slab->total_objects; i++) {
        void* obj = (char*)objects_start + i * aligned_object_size;
        kap_alloc_header_t* header = (kap_alloc_header_t*)obj;
        header->magic = 0;
        void** next_ptr = (void**)obj;
        *next_ptr = free_list;
        free_list = obj;
    }

    slab->free_list = free_list;
    return slab;
}

static void destroy_slab(kap_buddy_t* buddy, kap_slab_t* slab) {
    if (!slab || slab->magic != KAP_SLAB_MAGIC) {
        return;
    }
    kap_buddy_free(buddy, slab->base);
}

static void* alloc_from_slab(kap_slab_t* slab) {
    if (!slab || !slab->free_list) {
        return NULL;
    }

    void* obj = slab->free_list;
    void** next_ptr = (void**)obj;
    slab->free_list = *next_ptr;

    kap_alloc_header_t* header = (kap_alloc_header_t*)obj;
    header->magic = KAP_SLAB_MAGIC;
    header->alloc_kind = KAP_ALLOC_SLAB;
    header->size_class = slab->size_class;
    header->requested_size = slab->object_size;
    header->slab_ptr = slab;
    header->owner_thread = pthread_self();

    void* user_ptr = (char*)obj + sizeof(kap_alloc_header_t);
    slab->in_use_objects++;

    if (slab->in_use_objects == slab->total_objects) {
        slab->state = KAP_SLAB_FULL;
    } else if (slab->in_use_objects > 0) {
        slab->state = KAP_SLAB_PARTIAL;
    }

    return user_ptr;
}

static void free_to_slab(kap_slab_t* slab, void* ptr) {
    void* obj = (char*)ptr - sizeof(kap_alloc_header_t);
    kap_alloc_header_t* header = (kap_alloc_header_t*)obj;

    if (header->magic != KAP_SLAB_MAGIC) {
        return;
    }

    header->magic = 0;
    void** next_ptr = (void**)obj;
    *next_ptr = slab->free_list;
    slab->free_list = obj;
    slab->in_use_objects--;

    if (slab->in_use_objects == 0) {
        slab->state = KAP_SLAB_EMPTY;
    } else {
        slab->state = KAP_SLAB_PARTIAL;
    }
}

static void remove_slab_from_list(kap_slab_t** list, kap_slab_t* slab) {
    if (slab->prev) {
        slab->prev->next = slab->next;
    } else {
        *list = slab->next;
    }
    if (slab->next) {
        slab->next->prev = slab->prev;
    }
    slab->next = NULL;
    slab->prev = NULL;
}

static void add_slab_to_list(kap_slab_t** list, kap_slab_t* slab) {
    slab->next = *list;
    slab->prev = NULL;
    if (*list) {
        (*list)->prev = slab;
    }
    *list = slab;
}

kap_slab_cache_t* kap_slab_cache_create(kap_buddy_t* buddy) {
    kap_slab_cache_t* cache = malloc(sizeof(kap_slab_cache_t));
    if (!cache) {
        return NULL;
    }

    memset(cache, 0, sizeof(kap_slab_cache_t));
    cache->buddy = buddy;
    pthread_mutex_init(&cache->global_mutex, NULL);

    for (int i = 0; i < KAP_SLAB_NUM_CLASSES; i++) {
        pthread_mutex_init(&cache->classes[i].mutex, NULL);
        cache->classes[i].empty_slabs = NULL;
        cache->classes[i].partial_slabs = NULL;
        cache->classes[i].full_slabs = NULL;
    }

    return cache;
}

void kap_slab_cache_destroy(kap_slab_cache_t* cache) {
    if (!cache) {
        return;
    }

    pthread_mutex_lock(&cache->global_mutex);

    for (int i = 0; i < KAP_SLAB_NUM_CLASSES; i++) {
        kap_slab_cache_class_t* class_cache = &cache->classes[i];

        kap_slab_t* slab = class_cache->empty_slabs;
        while (slab) {
            kap_slab_t* next = slab->next;
            destroy_slab(cache->buddy, slab);
            slab = next;
        }

        slab = class_cache->partial_slabs;
        while (slab) {
            kap_slab_t* next = slab->next;
            destroy_slab(cache->buddy, slab);
            slab = next;
        }

        slab = class_cache->full_slabs;
        while (slab) {
            kap_slab_t* next = slab->next;
            destroy_slab(cache->buddy, slab);
            slab = next;
        }

        pthread_mutex_destroy(&class_cache->mutex);
    }

    pthread_mutex_unlock(&cache->global_mutex);
    pthread_mutex_destroy(&cache->global_mutex);
    free(cache);
}

void* kap_slab_alloc(kap_slab_cache_t* cache, size_t size) {
    if (!cache || size == 0) {
        return NULL;
    }

    int class_idx = kap_size_class_get(size);
    if (class_idx < 0) {
        return NULL;
    }

    kap_slab_cache_class_t* class_cache = &cache->classes[class_idx];
    pthread_mutex_lock(&class_cache->mutex);

    kap_slab_t* slab = class_cache->partial_slabs;
    if (!slab) {
        slab = class_cache->empty_slabs;
    }

    if (!slab) {
        slab = create_slab(cache->buddy, class_idx);
        if (!slab) {
            pthread_mutex_unlock(&class_cache->mutex);
            return NULL;
        }
        class_cache->total_slabs++;
        class_cache->total_objects += slab->total_objects;
        add_slab_to_list(&class_cache->empty_slabs, slab);
    }

    if (slab->state == KAP_SLAB_EMPTY) {
        remove_slab_from_list(&class_cache->empty_slabs, slab);
    } else if (slab->state == KAP_SLAB_FULL) {
        remove_slab_from_list(&class_cache->full_slabs, slab);
    }

    void* ptr = alloc_from_slab(slab);

    if (slab->state == KAP_SLAB_FULL) {
        add_slab_to_list(&class_cache->full_slabs, slab);
    } else {
        add_slab_to_list(&class_cache->partial_slabs, slab);
    }

    class_cache->objects_in_use++;
    pthread_mutex_unlock(&class_cache->mutex);

    return ptr;
}

int kap_slab_free(kap_slab_cache_t* cache, void* ptr) {
    if (!cache || !ptr) {
        return -1;
    }

    void* obj = (char*)ptr - sizeof(kap_alloc_header_t);
    kap_alloc_header_t* header = (kap_alloc_header_t*)obj;

    if (header->magic != KAP_SLAB_MAGIC || header->alloc_kind != KAP_ALLOC_SLAB) {
        return -1;
    }

    int class_idx = header->size_class;
    if (class_idx < 0 || class_idx >= KAP_SLAB_NUM_CLASSES) {
        return -1;
    }

    kap_slab_cache_class_t* class_cache = &cache->classes[class_idx];
    pthread_mutex_lock(&class_cache->mutex);

    kap_slab_t* slab = (kap_slab_t*)header->slab_ptr;
    if (!slab || slab->magic != KAP_SLAB_MAGIC) {
        pthread_mutex_unlock(&class_cache->mutex);
        return -1;
    }

    kap_slab_state_t old_state = slab->state;

    if (old_state == KAP_SLAB_FULL) {
        remove_slab_from_list(&class_cache->full_slabs, slab);
    } else if (old_state == KAP_SLAB_PARTIAL) {
        remove_slab_from_list(&class_cache->partial_slabs, slab);
    }

    free_to_slab(slab, ptr);

    if (slab->state == KAP_SLAB_EMPTY) {
        if (class_cache->total_slabs > 1) {
            destroy_slab(cache->buddy, slab);
            class_cache->total_slabs--;
            class_cache->total_objects -= slab->total_objects;
        } else {
            add_slab_to_list(&class_cache->empty_slabs, slab);
        }
    } else {
        add_slab_to_list(&class_cache->partial_slabs, slab);
    }

    class_cache->objects_in_use--;
    pthread_mutex_unlock(&class_cache->mutex);

    return 0;
}

void kap_slab_stats(kap_slab_cache_t* cache, size_t* slab_bytes_committed,
                    size_t* slab_objects_in_use, size_t* slab_objects_free,
                    size_t* slab_waste_bytes) {
    if (!cache) {
        if (slab_bytes_committed) *slab_bytes_committed = 0;
        if (slab_objects_in_use) *slab_objects_in_use = 0;
        if (slab_objects_free) *slab_objects_free = 0;
        if (slab_waste_bytes) *slab_waste_bytes = 0;
        return;
    }

    size_t committed = 0;
    size_t in_use = 0;
    size_t free = 0;
    size_t waste = 0;

    pthread_mutex_lock(&cache->global_mutex);

    for (int i = 0; i < KAP_SLAB_NUM_CLASSES; i++) {
        kap_slab_cache_class_t* class_cache = &cache->classes[i];
        pthread_mutex_lock(&class_cache->mutex);

        size_t class_size = kap_size_class_size(i);
        committed += class_cache->total_slabs * KAP_SLAB_BLOCK_SIZE;
        in_use += class_cache->objects_in_use;
        free += class_cache->total_objects - class_cache->objects_in_use;
        waste += (class_cache->total_slabs * KAP_SLAB_BLOCK_SIZE) -
                 (class_cache->objects_in_use * class_size);

        pthread_mutex_unlock(&class_cache->mutex);
    }

    pthread_mutex_unlock(&cache->global_mutex);

    if (slab_bytes_committed) *slab_bytes_committed = committed;
    if (slab_objects_in_use) *slab_objects_in_use = in_use;
    if (slab_objects_free) *slab_objects_free = free;
    if (slab_waste_bytes) *slab_waste_bytes = waste;
}

