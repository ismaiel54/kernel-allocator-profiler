/**
 * @file size_classes.c
 * @brief Size class implementation
 */

#include "size_classes.h"

static const size_t size_classes[KAP_SLAB_NUM_CLASSES] = {
    16, 32, 64, 96, 128, 192, 256, 384, 512, 768, 1024, 1536, 2048
};

int kap_size_class_get(size_t size) {
    if (size > KAP_SLAB_MAX_SIZE) {
        return -1;
    }

    for (int i = 0; i < KAP_SLAB_NUM_CLASSES; i++) {
        if (size <= size_classes[i]) {
            return i;
        }
    }

    return KAP_SLAB_NUM_CLASSES - 1;
}

size_t kap_size_class_size(int class_idx) {
    if (class_idx < 0 || class_idx >= KAP_SLAB_NUM_CLASSES) {
        return 0;
    }
    return size_classes[class_idx];
}

int kap_size_class_use_slab(size_t size) {
    return size <= KAP_SLAB_MAX_SIZE;
}

