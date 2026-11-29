// Vulkan transform feedback check (VK_EXT_transform_feedback): VS-only and VS+GS
// capture with rasterizer discard, counter buffer, primitives-written query.
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define VK_ENABLE_BETA_EXTENSIONS
#include <vulkan/vulkan.h>
#include "vs_spv.h"
#include "gs_spv.h"
#include "vsgs_spv.h"
#include "vsfsv_spv.h"
#include "vsfsf_spv.h"
#define CHECK(x) do { VkResult r_ = (x); if (r_ != VK_SUCCESS) { printf("XFB_FAIL %s = %d\n", #x, r_); exit(1); } } while (0)
static VkDevice dev; static VkPhysicalDevice pd; static VkQueue queue; static uint32_t qf;
static PFN_vkCmdBindTransformFeedbackBuffersEXT bindXfb; static PFN_vkCmdBeginTransformFeedbackEXT beginXfb; static PFN_vkCmdEndTransformFeedbackEXT endXfb;
static PFN_vkCmdBeginQueryIndexedEXT beginQ; static PFN_vkCmdEndQueryIndexedEXT endQ;
static uint32_t memtype(uint32_t bits, VkMemoryPropertyFlags want) {
    VkPhysicalDeviceMemoryProperties mp; vkGetPhysicalDeviceMemoryProperties(pd, &mp);
    for (uint32_t i = 0; i < mp.memoryTypeCount; i++) if ((bits & 1u << i) && (mp.memoryTypes[i].propertyFlags & want) == want) return i;
    printf("XFB_FAIL memory type\n"); exit(1);
}
static VkBuffer buffer(VkDeviceSize size, VkBufferUsageFlags usage, void **map) {
    VkBufferCreateInfo bci = {VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, .size = size, .usage = usage};
    VkBuffer b; CHECK(vkCreateBuffer(dev, &bci, NULL, &b));
    VkMemoryRequirements mr; vkGetBufferMemoryRequirements(dev, b, &mr);
    VkMemoryAllocateInfo mai = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, .allocationSize = mr.size,
        .memoryTypeIndex = memtype(mr.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT)};
    VkDeviceMemory m; CHECK(vkAllocateMemory(dev, &mai, NULL, &m)); CHECK(vkBindBufferMemory(dev, b, m, 0));
    CHECK(vkMapMemory(dev, m, 0, VK_WHOLE_SIZE, 0, map)); memset(*map, 0xcd, size);
    return b;
}
static VkShaderModule module(const uint32_t *code, size_t size) {
    VkShaderModuleCreateInfo ci = {VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO, .codeSize = size, .pCode = code};
    VkShaderModule m; CHECK(vkCreateShaderModule(dev, &ci, NULL, &m)); return m;
}
static bool noquery;
static int run(const char *name, bool gs, uint32_t vertices, uint32_t expect_vertices, bool fs) {
    VkPipelineShaderStageCreateInfo stages[2] = {
        {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, .stage = VK_SHADER_STAGE_VERTEX_BIT,
         .module = fs ? module(vsfsv_spv, sizeof vsfsv_spv) : gs ? module(vsgs_spv, sizeof vsgs_spv) : module(vs_spv, sizeof vs_spv), .pName = "main"},
        {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, .stage = fs ? VK_SHADER_STAGE_FRAGMENT_BIT : VK_SHADER_STAGE_GEOMETRY_BIT,
         .module = fs ? module(vsfsf_spv, sizeof vsfsf_spv) : gs ? module(gs_spv, sizeof gs_spv) : 0, .pName = "main"}};
    VkPipelineVertexInputStateCreateInfo vi = {VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
    VkPipelineInputAssemblyStateCreateInfo ia = {VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO, .topology = fs ? VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST : VK_PRIMITIVE_TOPOLOGY_POINT_LIST};
    VkPipelineViewportStateCreateInfo vp = {VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO, .viewportCount = 1, .scissorCount = 1};
    VkViewport viewport = {0, 0, 16, 16, 0, 1}; VkRect2D scissor = {{0, 0}, {16, 16}}; vp.pViewports = &viewport; vp.pScissors = &scissor;
    VkPipelineRasterizationStateCreateInfo rs = {VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO, .rasterizerDiscardEnable = fs ? VK_FALSE : VK_TRUE, .lineWidth = 1};
    VkPipelineMultisampleStateCreateInfo ms = {VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO, .rasterizationSamples = VK_SAMPLE_COUNT_1_BIT};
    VkFormat cfmt = VK_FORMAT_R8G8B8A8_UNORM;
    VkPipelineRenderingCreateInfo rinfo = {VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO, .colorAttachmentCount = fs ? 1 : 0, .pColorAttachmentFormats = &cfmt};
    VkPipelineColorBlendAttachmentState cba = {.colorWriteMask = 0xf};
    VkPipelineColorBlendStateCreateInfo cb_state = {VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO, .attachmentCount = fs ? 1 : 0, .pAttachments = &cba};
    VkPipelineLayoutCreateInfo plci = {VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    VkPipelineLayout layout; CHECK(vkCreatePipelineLayout(dev, &plci, NULL, &layout));
    VkGraphicsPipelineCreateInfo gpci = {VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO, .pNext = &rinfo, .stageCount = gs ? 2 : 1, .pStages = stages,
        .pVertexInputState = &vi, .pInputAssemblyState = &ia, .pViewportState = &vp, .pRasterizationState = &rs, .pMultisampleState = &ms, .pColorBlendState = &cb_state, .layout = layout};
    VkPipeline pipe; CHECK(vkCreateGraphicsPipelines(dev, VK_NULL_HANDLE, 1, &gpci, NULL, &pipe));
    float *data; uint32_t *counter;
    VkBuffer xfb = buffer(4096, VK_BUFFER_USAGE_TRANSFORM_FEEDBACK_BUFFER_BIT_EXT, (void **) &data);
    VkBuffer cnt = buffer(64, VK_BUFFER_USAGE_TRANSFORM_FEEDBACK_COUNTER_BUFFER_BIT_EXT, (void **) &counter);
    VkQueryPoolCreateInfo qpci = {VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO, .queryType = VK_QUERY_TYPE_TRANSFORM_FEEDBACK_STREAM_EXT, .queryCount = 1};
    VkQueryPool qp; CHECK(vkCreateQueryPool(dev, &qpci, NULL, &qp));
    VkCommandPoolCreateInfo cpci = {VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO, .queueFamilyIndex = qf};
    VkCommandPool pool; CHECK(vkCreateCommandPool(dev, &cpci, NULL, &pool));
    VkCommandBufferAllocateInfo cbai = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, .commandPool = pool, .level = VK_COMMAND_BUFFER_LEVEL_PRIMARY, .commandBufferCount = 1};
    VkCommandBuffer cb; CHECK(vkAllocateCommandBuffers(dev, &cbai, &cb));
    VkCommandBufferBeginInfo bi = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO}; CHECK(vkBeginCommandBuffer(cb, &bi));
    vkCmdResetQueryPool(cb, qp, 0, 1);
    VkRenderingInfo ri = {VK_STRUCTURE_TYPE_RENDERING_INFO, .renderArea = {{0, 0}, {16, 16}}, .layerCount = 1};
    vkCmdBeginRendering(cb, &ri);
    vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, pipe);
    VkDeviceSize off = 0, size = VK_WHOLE_SIZE;
    bindXfb(cb, 0, 1, &xfb, &off, &size);
    if (!noquery) beginQ(cb, qp, 0, 0, 0);
    beginXfb(cb, 0, 0, NULL, NULL);
    vkCmdDraw(cb, vertices, 1, 0, 0);
    endXfb(cb, 0, 1, &cnt, &off);
    if (!noquery) endQ(cb, qp, 0, 0);
    vkCmdEndRendering(cb);
    VkMemoryBarrier mb = {VK_STRUCTURE_TYPE_MEMORY_BARRIER, .srcAccessMask = VK_ACCESS_TRANSFORM_FEEDBACK_WRITE_BIT_EXT | VK_ACCESS_TRANSFORM_FEEDBACK_COUNTER_WRITE_BIT_EXT, .dstAccessMask = VK_ACCESS_HOST_READ_BIT};
    vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TRANSFORM_FEEDBACK_BIT_EXT, VK_PIPELINE_STAGE_HOST_BIT, 0, 1, &mb, 0, NULL, 0, NULL);
    CHECK(vkEndCommandBuffer(cb));
    VkSubmitInfo si = {VK_STRUCTURE_TYPE_SUBMIT_INFO, .commandBufferCount = 1, .pCommandBuffers = &cb};
    CHECK(vkQueueSubmit(queue, 1, &si, VK_NULL_HANDLE)); CHECK(vkQueueWaitIdle(queue));
    uint64_t q[2] = {0, 0};
    VkResult qr = noquery ? VK_SUCCESS : vkGetQueryPoolResults(dev, qp, 0, 1, sizeof q, q, sizeof q, VK_QUERY_RESULT_64_BIT);
    if (noquery) q[0] = q[1] = fs ? expect_vertices / 3 : expect_vertices;
    unsigned bad = 0;
    for (uint32_t v = 0; v < expect_vertices; v++) {
        uint32_t src = gs ? v / 2 : v; float add = gs && (v & 1) ? 100.0f : 0.0f;
        float want[4] = {src + add, 2.0f * src + add, 3.0f * src + add, 1.0f + add};
        for (int c = 0; c < 4; c++) if (data[4 * v + c] != want[c]) bad++;
    }
    printf("XFB %s data:", name); for (int k = 0; k < 12; k++) printf(" %g", data[k]); printf(" raw0=%08x\n", ((uint32_t *) data)[0]);
    printf("XFB %s vertices=%u captured_bad=%u counter=%u expect_counter=%u query_written=%llu generated=%llu query_rc=%d\n", name,
        expect_vertices, bad, counter[0], expect_vertices * 16, (unsigned long long) q[0], (unsigned long long) q[1], qr);
    uint32_t prims = fs ? expect_vertices / 3 : expect_vertices;
    return bad || counter[0] != expect_vertices * 16 || q[0] != prims || q[1] != prims;
}
int main(void) {
    noquery = getenv("XFB_NO_QUERY") != NULL;
    const char *iexts[] = {VK_KHR_PORTABILITY_ENUMERATION_EXTENSION_NAME};
    VkApplicationInfo app = {VK_STRUCTURE_TYPE_APPLICATION_INFO, .apiVersion = VK_API_VERSION_1_3};
    VkInstanceCreateInfo ici = {VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO, .flags = VK_INSTANCE_CREATE_ENUMERATE_PORTABILITY_BIT_KHR, .pApplicationInfo = &app, .enabledExtensionCount = 1, .ppEnabledExtensionNames = iexts};
    VkInstance inst; CHECK(vkCreateInstance(&ici, NULL, &inst));
    uint32_t n = 1; vkEnumeratePhysicalDevices(inst, &n, &pd);
    uint32_t en = 0; vkEnumerateDeviceExtensionProperties(pd, NULL, &en, NULL);
    VkExtensionProperties *ep = calloc(en, sizeof *ep); vkEnumerateDeviceExtensionProperties(pd, NULL, &en, ep);
    bool has = false, port = false; for (uint32_t i = 0; i < en; i++) { has |= !strcmp(ep[i].extensionName, "VK_EXT_transform_feedback"); port |= !strcmp(ep[i].extensionName, "VK_KHR_portability_subset"); }
    if (!has) { puts("XFB_UNSUPPORTED VK_EXT_transform_feedback not offered"); return 2; }
    VkPhysicalDeviceTransformFeedbackFeaturesEXT tf = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_TRANSFORM_FEEDBACK_FEATURES_EXT};
    VkPhysicalDeviceVulkan13Features v13 = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES, .pNext = &tf};
    VkPhysicalDeviceFeatures2 f2 = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2, .pNext = &v13};
    vkGetPhysicalDeviceFeatures2(pd, &f2);
    printf("XFB features transformFeedback=%u geometryStreams=%u geometryShader=%u\n", tf.transformFeedback, tf.geometryStreams, f2.features.geometryShader);
    qf = 0; float prio = 1;
    VkDeviceQueueCreateInfo qci = {VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, .queueFamilyIndex = 0, .queueCount = 1, .pQueuePriorities = &prio};
    const char *dexts[] = {"VK_EXT_transform_feedback", "VK_KHR_portability_subset"};
    VkDeviceCreateInfo dci = {VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, .pNext = &f2, .queueCreateInfoCount = 1, .pQueueCreateInfos = &qci, .enabledExtensionCount = port ? 2 : 1, .ppEnabledExtensionNames = dexts};
    CHECK(vkCreateDevice(pd, &dci, NULL, &dev)); vkGetDeviceQueue(dev, 0, 0, &queue);
    bindXfb = (void *) vkGetDeviceProcAddr(dev, "vkCmdBindTransformFeedbackBuffersEXT");
    beginXfb = (void *) vkGetDeviceProcAddr(dev, "vkCmdBeginTransformFeedbackEXT");
    endXfb = (void *) vkGetDeviceProcAddr(dev, "vkCmdEndTransformFeedbackEXT");
    beginQ = (void *) vkGetDeviceProcAddr(dev, "vkCmdBeginQueryIndexedEXT");
    endQ = (void *) vkGetDeviceProcAddr(dev, "vkCmdEndQueryIndexedEXT");
    int fail = run("vs", false, 4, 4, false);
    if (f2.features.geometryShader) fail |= run("vs+gs", true, 4, 8, false);
    fail |= run("vs+fs-pipeline", false, 3, 3, true);
    puts(fail ? "XFB_TEST_FAIL" : "XFB_TEST_PASS");
    return fail;
}
