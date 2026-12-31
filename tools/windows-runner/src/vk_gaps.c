// See vk_gaps.h.
#include "vk_gaps.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/system_properties.h>

#define GAPS(X) X(textureCompressionBC) X(fillModeNonSolid) X(shaderClipDistance) X(shaderCullDistance) \
    X(multiViewport) X(dualSrcBlend) X(multiDrawIndirect)
static VkPhysicalDeviceFeatures real;

static void once(int *said, const char *what)
{
    if (!__atomic_exchange_n(said, 1, __ATOMIC_RELAXED)) fprintf(stderr, "[gaps] the game uses %s\n", what);
}

void gaps_features(VkPhysicalDevice gpu, VkPhysicalDeviceFeatures *f)
{
    if (!f) return;
    static int said;
    // "adb shell setprop debug.porthub.gaps 1" imitates a driver without any of them.
    char text[PROP_VALUE_MAX];
    int none = __system_property_get("debug.porthub.gaps", text) > 0 && atoi(text);
#define X(n) if (none) f->n = VK_FALSE;
    GAPS(X)
#undef X
    real = *f;
    // DXVK can turn the driver down before it makes a device, so this is the only place that always runs.
    int first = !__atomic_exchange_n(&said, 1, __ATOMIC_RELAXED);
    if (first) {
        VkPhysicalDeviceProperties p;
        vkGetPhysicalDeviceProperties(gpu, &p);
        fprintf(stderr, "[gaps] %s Vulkan %u.%u driver 0x%x, geometryShader=%u shaderStorageImageWriteWithoutFormat=%u "
                "depthClamp=%u depthBiasClamp=%u sampleRateShading=%u\n", p.deviceName, VK_VERSION_MAJOR(p.apiVersion),
                VK_VERSION_MINOR(p.apiVersion), p.driverVersion, f->geometryShader, f->shaderStorageImageWriteWithoutFormat,
                f->depthClamp, f->depthBiasClamp, f->sampleRateShading);
    }
#define X(n) if (!f->n) { f->n = VK_TRUE; if (first) fprintf(stderr, "[gaps] without %s\n", #n); }
    GAPS(X)
#undef X
}
void gaps_enable(VkPhysicalDeviceFeatures *f)
{
#define X(n) f->n &= real.n;
    GAPS(X)
#undef X
}

// Two things in DXVK's shaders that drivers trip over:
// - Every vertex shader says it needs clip and cull distances, also when it writes none.
// - "Is there a texture?" is a constant that is only known when the pipeline is made, but DXVK puts it into a vector
//   with OpConstantComposite, which is for constants that never change. Mali's driver then always reads "no", and
//   everything is black. OpSpecConstantComposite is the right one. Found by leegao and Artewar67:
//   https://leegao.github.io/winlator-internals/2025/08/10/OpCompositeConstant.html
VkResult gaps_shader(VkDevice d, const VkShaderModuleCreateInfo *ci, VkShaderModule *out)
{
    static int clip, cull;
    enum { CAPABILITY = 17, COMPOSITE = 44, SPEC_TRUE = 48, SPEC_FALSE, SPEC_CONSTANT, SPEC_COMPOSITE, SPEC_OP,
           DECORATE = 71, MEMBER_DECORATE = 72, BUILTIN = 11 };
    const uint32_t *in = ci->pCode;
    size_t words = ci->codeSize / 4, to = 5;
    uint32_t ids = words > 5 ? in[3] : 0;
    int uses_clip = 0, uses_cull = 0;
    uint32_t *code = malloc(ci->codeSize);
    char *late = ids && ids < 1 << 22 ? calloc(ids, 1) : NULL;   // constants known when the pipeline is made
    if (!code || !late) goto as_is;
    for (size_t i = 5; i < words; i += in[i] >> 16) {
        uint32_t n = in[i] >> 16, op = in[i] & 0xffff, at = op == DECORATE ? 2 : op == MEMBER_DECORATE ? 3 : 0;
        if (!n || i + n > words) goto as_is;
        if (at && n > at + 1 && in[i + at] == BUILTIN) { uses_clip |= in[i + at + 1] == 3; uses_cull |= in[i + at + 1] == 4; }
    }
    if (uses_clip && !real.shaderClipDistance) once(&clip, "clip distances, which this driver lacks");
    if (uses_cull && !real.shaderCullDistance) once(&cull, "cull distances, which this driver lacks");
    memcpy(code, in, 20);
    for (size_t i = 5; i < words; i += in[i] >> 16) {
        uint32_t n = in[i] >> 16, op = in[i] & 0xffff;
        if (op == CAPABILITY && n == 2 && ((in[i + 1] == 32 && !uses_clip && !real.shaderClipDistance) ||
                                           (in[i + 1] == 33 && !uses_cull && !real.shaderCullDistance))) continue;
        memcpy(code + to, in + i, n * 4);
        if (op == COMPOSITE)
            for (uint32_t k = 3; k < n; ++k)
                if (in[i + k] < ids && late[in[i + k]]) { op = SPEC_COMPOSITE; code[to] = n << 16 | op; break; }
        if (op >= SPEC_TRUE && op <= SPEC_OP && n > 2 && in[i + 2] < ids) late[in[i + 2]] = 1;
        to += n;
    }
    VkShaderModuleCreateInfo copy = *ci;
    copy.pCode = code;
    copy.codeSize = to * 4;
    VkResult r = vkCreateShaderModule(d, &copy, NULL, out);
    free(late);
    free(code);
    return r;
as_is:
    free(late);
    free(code);
    return vkCreateShaderModule(d, ci, NULL, out);
}

static int lines(const VkGraphicsPipelineCreateInfo *p)
{
    return !real.fillModeNonSolid && p->pRasterizationState && p->pRasterizationState->polygonMode != VK_POLYGON_MODE_FILL;
}
static int views(const VkGraphicsPipelineCreateInfo *p)
{
    return !real.multiViewport && p->pViewportState && (p->pViewportState->viewportCount > 1 || p->pViewportState->scissorCount > 1);
}
static VkBlendFactor single(VkBlendFactor f)
{
    switch (f) {
    case VK_BLEND_FACTOR_SRC1_COLOR: return VK_BLEND_FACTOR_SRC_COLOR;
    case VK_BLEND_FACTOR_ONE_MINUS_SRC1_COLOR: return VK_BLEND_FACTOR_ONE_MINUS_SRC_COLOR;
    case VK_BLEND_FACTOR_SRC1_ALPHA: return VK_BLEND_FACTOR_SRC_ALPHA;
    case VK_BLEND_FACTOR_ONE_MINUS_SRC1_ALPHA: return VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    default: return f;
    }
}
static int dual(const VkGraphicsPipelineCreateInfo *p)
{
    if (real.dualSrcBlend || !p->pColorBlendState) return 0;
    for (uint32_t i = 0; i < p->pColorBlendState->attachmentCount; ++i) {
        const VkPipelineColorBlendAttachmentState *a = &p->pColorBlendState->pAttachments[i];
        if (a->blendEnable && (single(a->srcColorBlendFactor) != a->srcColorBlendFactor || single(a->dstColorBlendFactor) != a->dstColorBlendFactor ||
            single(a->srcAlphaBlendFactor) != a->srcAlphaBlendFactor || single(a->dstAlphaBlendFactor) != a->dstAlphaBlendFactor)) return 1;
    }
    return 0;
}

static VkResult one(VkDevice d, VkPipelineCache cache, const VkGraphicsPipelineCreateInfo *in, VkPipeline *out)
{
    static int line, view, blend;
    VkGraphicsPipelineCreateInfo p = *in;
    VkPipelineRasterizationStateCreateInfo raster;
    VkPipelineViewportStateCreateInfo viewport;
    VkPipelineColorBlendStateCreateInfo colors;
    VkPipelineColorBlendAttachmentState attachments[8];
    if (lines(in)) {
        once(&line, "wireframes, drawn as solid here");
        raster = *in->pRasterizationState;
        raster.polygonMode = VK_POLYGON_MODE_FILL;
        p.pRasterizationState = &raster;
    }
    if (views(in)) {
        once(&view, "several viewports, only the first works here");
        viewport = *in->pViewportState;
        viewport.viewportCount = viewport.scissorCount = 1;
        p.pViewportState = &viewport;
    }
    if (dual(in) && in->pColorBlendState->attachmentCount <= 8) {
        once(&blend, "blending with two colours, done with one here");
        colors = *in->pColorBlendState;
        for (uint32_t i = 0; i < colors.attachmentCount; ++i) {
            VkPipelineColorBlendAttachmentState *a = &attachments[i];
            *a = colors.pAttachments[i];
            a->srcColorBlendFactor = single(a->srcColorBlendFactor); a->dstColorBlendFactor = single(a->dstColorBlendFactor);
            a->srcAlphaBlendFactor = single(a->srcAlphaBlendFactor); a->dstAlphaBlendFactor = single(a->dstAlphaBlendFactor);
        }
        colors.pAttachments = attachments;
        p.pColorBlendState = &colors;
    }
    return vkCreateGraphicsPipelines(d, cache, 1, &p, NULL, out);
}

VkResult gaps_pipelines(VkDevice d, VkPipelineCache cache, uint32_t n, const VkGraphicsPipelineCreateInfo *list, VkPipeline *out)
{
    int any = 0;
    for (uint32_t i = 0; i < n; ++i) any |= lines(&list[i]) | views(&list[i]) | dual(&list[i]);
    if (!any) return vkCreateGraphicsPipelines(d, cache, n, list, NULL, out);
    VkResult r = VK_SUCCESS;
    for (uint32_t i = 0; i < n; ++i) {
        out[i] = VK_NULL_HANDLE;
        VkResult now = one(d, cache, &list[i], &out[i]);
        if (now) r = now;
    }
    return r;
}

void gaps_viewport(VkCommandBuffer cb, uint32_t first, uint32_t n, const VkViewport *list)
{
    if (!real.multiViewport) { if (first) return; n = 1; }
    vkCmdSetViewport(cb, first, n, list);
}
void gaps_scissor(VkCommandBuffer cb, uint32_t first, uint32_t n, const VkRect2D *list)
{
    if (!real.multiViewport) { if (first) return; n = 1; }
    vkCmdSetScissor(cb, first, n, list);
}
void gaps_draw_indirect(VkCommandBuffer cb, VkBuffer b, VkDeviceSize at, uint32_t n, uint32_t stride)
{
    if (real.multiDrawIndirect || n < 2) vkCmdDrawIndirect(cb, b, at, n, stride);
    else for (uint32_t i = 0; i < n; ++i) vkCmdDrawIndirect(cb, b, at + (VkDeviceSize)i * stride, 1, stride);
}
void gaps_draw_indexed_indirect(VkCommandBuffer cb, VkBuffer b, VkDeviceSize at, uint32_t n, uint32_t stride)
{
    if (real.multiDrawIndirect || n < 2) vkCmdDrawIndexedIndirect(cb, b, at, n, stride);
    else for (uint32_t i = 0; i < n; ++i) vkCmdDrawIndexedIndirect(cb, b, at + (VkDeviceSize)i * stride, 1, stride);
}
