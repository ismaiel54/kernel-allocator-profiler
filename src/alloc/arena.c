/**
 * @file arena.c
 * @brief Per-thread arena implementation
 */

#include "arena.h"
#include "buddy.h"
#include "slab.h"
#include "size_classes.h"
#include <stdlib.h>
#include <string.h>
#include <pthread.h>

#if defined(__STDC_VERSION__) && __STDC_VERSION__ >= 201112L
#define KAP_USE_THREAD_LOCAL 1
#else
#define KAP_USE_THREAD_LOCAL 0
#endif

struct kap_arena {
    kap_buddy_t* global_buddy;
    kap_slab_cache_t* slab_cache;
    pthread_t thread_id;
    void* remote_free_queue;
    pthread_mutex_t remote_free_mutex;
    size_t cross_thread_frees;
};

#if KAP_USE_THREAD_LOCAL
static _Thread_local kap_arena_t* current_arena = NULL;
#else
static pthread_key_t arena_key;
static int arena_key_initialized = 0;
static pthread_once_t arena_key_once = PTHREAD_ONCE_INIT;

static void arena_key_init(void) {
    pthread_key_create(&arena_key, NULL);
    arena_key_initialized = 1;
}

static void arena_destructor(void* arg) {
    kap_arena_t* arena = (kap_arena_t*)arg;
    if (arena) {
        kap_arena_destroy_current_thread();
    }
}
#endif

static void init_arena_key(void) {
#if !KAP_USE_THREAD_LOCAL
    pthread_once(&arena_key_once, arena_key_init);
    if (arena_key_initialized) {
        pthread_key_create(&arena_key, arena_destructor);
    }
#endif
}

kap_arena_t* kap_arena_get_current(kap_buddy_t* global_buddy) {
    if (!global_buddy) {
        return NULL;
    }

#if KAP_USE_THREAD_LOCAL
    if (current_arena) {
        return current_arena;
    }
#else
    init_arena_key();
    kap_arena_t* arena = (kap_arena_t*)pthread_getspecific(arena_key);
    if (arena) {
        return arena;
    }
#endif

    kap_arena_t* arena = malloc(sizeof(kap_arena_t));
    if (!arena) {
        return NULL;
    }

    memset(arena, 0, sizeof(kap_arena_t));
    arena->global_buddy = global_buddy;
    arena->thread_id = pthread_self();
    arena->slab_cache = kap_slab_cache_create(global_buddy);
    if (!arena->slab_cache) {
        free(arena);
        return NULL;
    }

    pthread_mutex_init(&arena->remote_free_mutex, NULL);
    arena->remote_free_queue = NULL;

#if KAP_USE_THREAD_LOCAL
    current_arena = arena;
#else
    pthread_setspecific(arena_key, arena);
#endif

    return arena;
}

void kap_arena_destroy_current_thread(void) {
#if KAP_USE_THREAD_LOCAL
    if (current_arena) {
        if (current_arena->slab_cache) {
            kap_slab_cache_destroy(current_arena->slab_cache);
        }
        pthread_mutex_destroy(&current_arena->remote_free_mutex);
        free(current_arena);
        current_arena = NULL;
    }
#else
    kap_arena_t* arena = (kap_arena_t*)pthread_getspecific(arena_key);
    if (arena) {
        if (arena->slab_cache) {
            kap_slab_cache_destroy(arena->slab_cache);
        }
        pthread_mutex_destroy(&arena->remote_free_mutex);
        free(arena);
        pthread_setspecific(arena_key, NULL);
    }
#endif
}

void* kap_arena_alloc(kap_arena_t* arena, size_t size) {
    if (!arena) {
        return NULL;
    }

    kap_arena_process_remote_frees(arena);

    if (kap_size_class_use_slab(size)) {
        return kap_slab_alloc(arena->slab_cache, size);
    } else {
        return kap_buddy_alloc(arena->global_buddy, size);
    }
}

struct remote_free_node {
    void* ptr;
    struct remote_free_node* next;
    pthread_t owner_thread;
};

int kap_arena_free(kap_arena_t* arena, void* ptr) {
    if (!arena || !ptr) {
        return -1;
    }

    typedef struct {
        uint32_t magic;
        uint8_t alloc_kind;
        uint8_t size_class;
        size_t requested_size;
        void* slab_ptr;
        pthread_t owner_thread;
    } kap_alloc_header_t;

    kap_alloc_header_t* header = (kap_alloc_header_t*)((char*)ptr - sizeof(kap_alloc_header_t));
    if (header->magic != 0xCAFEBABE && header->magic != 0xDEADBEEF) {
        return -1;
    }

    if (header->magic == 0xCAFEBABE && header->alloc_kind == 0x02) {
        pthread_t current_thread = pthread_self();
        if (pthread_equal(header->owner_thread, current_thread)) {
            return kap_slab_free(arena->slab_cache, ptr);
        } else {
            struct remote_free_node* node = malloc(sizeof(struct remote_free_node));
            if (node) {
                node->ptr = ptr;
                node->owner_thread = header->owner_thread;
                pthread_mutex_lock(&arena->remote_free_mutex);
                node->next = (struct remote_free_node*)arena->remote_free_queue;
                arena->remote_free_queue = node;
                arena->cross_thread_frees++;
                pthread_mutex_unlock(&arena->remote_free_mutex);
                return 0;
            }
        }
    } else {
        return kap_buddy_free(arena->global_buddy, ptr);
    }

    return -1;
}

pthread_t kap_arena_get_thread_id(kap_arena_t* arena) {
    if (!arena) {
        return (pthread_t)0;
    }
    return arena->thread_id;
}

void kap_arena_process_remote_frees(kap_arena_t* arena) {
    if (!arena) {
        return;
    }

    pthread_mutex_lock(&arena->remote_free_mutex);
    struct remote_free_node* queue = (struct remote_free_node*)arena->remote_free_queue;
    arena->remote_free_queue = NULL;
    pthread_mutex_unlock(&arena->remote_free_mutex);

    while (queue) {
        struct remote_free_node* next = queue->next;
        if (pthread_equal(queue->owner_thread, arena->thread_id)) {
            kap_slab_free(arena->slab_cache, queue->ptr);
        } else {
            kap_arena_t* target_arena = kap_arena_get_current(arena->global_buddy);
            if (target_arena && pthread_equal(queue->owner_thread, target_arena->thread_id)) {
                kap_slab_free(target_arena->slab_cache, queue->ptr);
            }
        }
        free(queue);
        queue = next;
    }
}

