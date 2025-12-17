/**
 * @file size_classes.h
 * @brief Size class definitions for slab allocator
 *
 * Size classes: 16, 32, 64, 96, 128, 192, 256, 384, 512, 768, 1024, 1536, 2048
 * Maximum slab size: 2048 bytes
 * Allocations larger than max slab size go to buddy allocator
 */

#ifndef KAP_SIZE_CLASSES_H
#define KAP_SIZE_CLASSES_H

#include <stddef.h>

#define KAP_SLAB_MAX_SIZE 2048
#define KAP_SLAB_NUM_CLASSES 13

/**
 * @brief Get size class index for a given size
 * @param size Requested size in bytes
 * @return Size class index (0-based), or -1 if size exceeds max slab size
 */
int kap_size_class_get(size_t size);

/**
 * @brief Get size for a given size class index
 * @param class_idx Size class index (0-based)
 * @return Size in bytes for this class
 */
size_t kap_size_class_size(int class_idx);

/**
 * @brief Check if a size should use slab allocator
 * @param size Requested size in bytes
 * @return 1 if should use slab, 0 if should use buddy
 */
int kap_size_class_use_slab(size_t size);

#endif /* KAP_SIZE_CLASSES_H */

