// Host test: c++ -std=c++17 test_memory.cpp -o /tmp/test_memory && /tmp/test_memory
#include "src/vk_memory.h"
#include <cassert>

int main() {
    VkPhysicalDeviceMemoryProperties mp = {};
    const auto host = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
    const auto local = VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;
    mp.memoryTypeCount = 3;
    mp.memoryTypes[0].propertyFlags = local | VK_MEMORY_PROPERTY_LAZILY_ALLOCATED_BIT;
    mp.memoryTypes[1].propertyFlags = local | VK_MEMORY_PROPERTY_PROTECTED_BIT;
    mp.memoryTypes[2].propertyFlags = local | host;
    // Unified memory, no cached type. Readback must still be mappable.
    assert(memtype(mp, 7, MemoryUse::Readback) == 2);
    assert(memtype(mp, 7, MemoryUse::Image) == 2);
    assert(memtype(mp, 7, MemoryUse::Upload) == 2);
    assert(memtype(mp, 3, MemoryUse::Image) == ~0u);

    mp.memoryTypeCount = 5;
    mp.memoryTypes[3].propertyFlags = host | VK_MEMORY_PROPERTY_HOST_CACHED_BIT;
    mp.memoryTypes[4].propertyFlags = local;
    assert(memtype(mp, ~0u, MemoryUse::Image) == 4);
    assert(memtype(mp, ~0u, MemoryUse::Readback) == 3);
    assert(memtype(mp, ~0u, MemoryUse::Upload) == 2);
    assert(memtype(mp, 1u << 2, MemoryUse::Image) == 2);
    assert(memtype(mp, 1u << 3, MemoryUse::Upload) == 3);
    assert(memtype(mp, 1u << 4, MemoryUse::Upload) == ~0u);
}
