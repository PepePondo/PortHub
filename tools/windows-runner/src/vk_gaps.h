#pragma once
#include "windows_vk.h"

// DXVK 1.10.3 asks for every Direct3D 11 feature before it starts, also those a 2D game never uses. What a phone's
// driver lacks and a game can do without is reported as there, kept from the driver, and replaced where it's used.

/** Fills in what's missing in the driver's answer. */
void gaps_features(VkPhysicalDevice gpu, VkPhysicalDeviceFeatures *);
/** Takes out again what the driver doesn't have. */
void gaps_enable(VkPhysicalDeviceFeatures *);
VkResult gaps_shader(VkDevice, const VkShaderModuleCreateInfo *, VkShaderModule *);
VkResult gaps_pipelines(VkDevice, VkPipelineCache, uint32_t, const VkGraphicsPipelineCreateInfo *, VkPipeline *);
void gaps_viewport(VkCommandBuffer, uint32_t first, uint32_t count, const VkViewport *);
void gaps_scissor(VkCommandBuffer, uint32_t first, uint32_t count, const VkRect2D *);
void gaps_draw_indirect(VkCommandBuffer, VkBuffer, VkDeviceSize, uint32_t count, uint32_t stride);
void gaps_draw_indexed_indirect(VkCommandBuffer, VkBuffer, VkDeviceSize, uint32_t count, uint32_t stride);
