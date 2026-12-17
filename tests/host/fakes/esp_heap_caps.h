#pragma once
// Host stand-in for ESP-IDF's heap_caps API. The size getters return
// unsigned int, the width of size_t on the ESP32, so "%u" stays correct.
#include <cstddef>
#include <cstdint>

#define MALLOC_CAP_8BIT (1U << 2)
#define MALLOC_CAP_SPIRAM (1U << 10)

void *heap_caps_malloc(size_t size, uint32_t caps);
void heap_caps_free(void *ptr);
unsigned int heap_caps_get_free_size(uint32_t caps);
unsigned int heap_caps_get_largest_free_block(uint32_t caps);
