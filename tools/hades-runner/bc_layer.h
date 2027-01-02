#pragma once
#include <vulkan/vulkan_core.h>
#ifdef __cplusplus
extern "C" {
#endif

// Stands in for PC texture formats (BC1 to BC5 and BC7) the graphics driver can't read: the images are made in a
// format it can, and what the game uploads is unpacked on the way. Every call does the driver's own work when
// nothing is missing.

/** Before anything else. Looks at what [gpu] can read. */
void bc_look(VkPhysicalDevice gpu, PFN_vkGetPhysicalDeviceFormatProperties);
/** Never leaves a texture as pixels when ETC2 can hold it, so the same picture always takes the same memory. */
void bc_always_etc2(void);
/** Whether any format needs this. */
int bc_active(void);
/** [format] is one the driver can't read and this unpacks. */
int bc_stands_in(VkFormat format);
void bc_device(VkPhysicalDevice gpu, VkDevice, PFN_vkGetDeviceProcAddr, PFN_vkGetPhysicalDeviceMemoryProperties);

void bc_format_properties(VkFormat, VkFormatProperties *);
/** What to ask the driver about instead of [format]. */
VkFormat bc_asked(VkFormat);

VkResult bc_create_image(VkDevice, const VkImageCreateInfo *, VkImage *);
void bc_destroy_image(VkDevice, VkImage);
/** Changes a copy of the view's description. */
void bc_view(VkImageViewCreateInfo *);

VkResult bc_allocate_memory(VkDevice, const VkMemoryAllocateInfo *, VkDeviceMemory *);
void bc_free_memory(VkDevice, VkDeviceMemory);
VkResult bc_map_memory(VkDevice, VkDeviceMemory, VkDeviceSize offset, VkDeviceSize size, VkMemoryMapFlags, void **);
void bc_unmap_memory(VkDevice, VkDeviceMemory);
VkResult bc_bind_buffer(VkDevice, VkBuffer, VkDeviceMemory, VkDeviceSize);
VkResult bc_bind_buffers(VkDevice, uint32_t, const VkBindBufferMemoryInfo *);
void bc_destroy_buffer(VkDevice, VkBuffer);

VkResult bc_allocate_commands(VkDevice, const VkCommandBufferAllocateInfo *, VkCommandBuffer *);
void bc_free_commands(VkDevice, VkCommandPool, uint32_t, const VkCommandBuffer *);
VkResult bc_begin(VkCommandBuffer, const VkCommandBufferBeginInfo *);
VkResult bc_reset(VkCommandBuffer, VkCommandBufferResetFlags);
VkResult bc_reset_pool(VkDevice, VkCommandPool, VkCommandPoolResetFlags);
void bc_destroy_pool(VkDevice, VkCommandPool);
void bc_upload(VkCommandBuffer, VkBuffer, VkImage, VkImageLayout, uint32_t, const VkBufferImageCopy *);
void bc_download(VkCommandBuffer, VkImage, VkImageLayout, VkBuffer, uint32_t, const VkBufferImageCopy *);
void bc_copy(VkCommandBuffer, VkImage, VkImageLayout, VkImage, VkImageLayout, uint32_t, const VkImageCopy *);
/** After the driver destroyed the device. */
void bc_forget(void);
#ifdef __cplusplus
}
#endif
