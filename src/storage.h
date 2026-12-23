#ifndef LEEL_STORAGE_H
#define LEEL_STORAGE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>

/* Prepare vector growth without changing caller-owned pointer/capacity on failure. */
static inline bool leel_storage_reserve(void *old_buffer, size_t old_capacity, size_t required,
                                        size_t element_size, void **new_buffer,
                                        size_t *new_capacity)
{
    size_t capacity;
    void *buffer;

    if (new_buffer == NULL || new_capacity == NULL || element_size == 0) {
        return false;
    }
    if (required <= old_capacity) {
        *new_buffer = old_buffer;
        *new_capacity = old_capacity;
        return true;
    }
    capacity = old_capacity == 0 ? 4 : old_capacity;
    while (capacity < required) {
        if (capacity > SIZE_MAX / 2) {
            capacity = required;
            break;
        }
        capacity *= 2;
    }
    if (capacity > SIZE_MAX / element_size) {
        return false;
    }
    buffer = realloc(old_buffer, capacity * element_size);
    if (buffer == NULL) {
        return false;
    }
    *new_buffer = buffer;
    *new_capacity = capacity;
    return true;
}

#endif
