#pragma once
#include <vulkan/vulkan_core.h>

// A unified memory type can be both device-local and host-visible. Decide
// whether to map it from the resource's use, never from the type index.
enum class MemoryUse { Upload, Readback, Image };
static uint32_t memtype(const VkPhysicalDeviceMemoryProperties &mp, uint32_t bits, MemoryUse use) {
    const VkMemoryPropertyFlags host = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
    uint32_t best = ~0u;
    int score = -1;
    for (uint32_t i = 0; i < mp.memoryTypeCount; ++i) {
        auto flags = mp.memoryTypes[i].propertyFlags;
        if (!(bits & (1u << i)) || (flags & (VK_MEMORY_PROPERTY_LAZILY_ALLOCATED_BIT | VK_MEMORY_PROPERTY_PROTECTED_BIT))) continue;
        int rank;
        if (use == MemoryUse::Image) {
            rank = (flags & VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT) ? 2 : 0;
            if (!(flags & VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT)) ++rank;
        } else {
            if ((flags & host) != host) continue;
            bool cached = flags & VK_MEMORY_PROPERTY_HOST_CACHED_BIT;
            rank = cached == (use == MemoryUse::Readback);
        }
        if (rank > score) { score = rank; best = i; }
    }
    return best;
}
