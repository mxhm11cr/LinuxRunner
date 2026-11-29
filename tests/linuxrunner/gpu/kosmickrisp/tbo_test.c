// RGB32 (emulated) and RGBA8 uniform texel buffers: texelFetch and textureSize.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vulkan/vulkan.h>
#include "tbo_spv.h"
#define CHECK(x) do { VkResult r_ = (x); if (r_ != VK_SUCCESS) { printf("TBO_FAIL %s = %d\n", #x, r_); exit(1); } } while (0)
static VkDevice dev; static VkPhysicalDevice pd;
static VkBuffer mkbuf(VkDeviceSize size, VkBufferUsageFlags usage, void **map) {
    VkBufferCreateInfo bci = {VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, .size = size, .usage = usage};
    VkBuffer b; CHECK(vkCreateBuffer(dev, &bci, NULL, &b));
    VkMemoryRequirements mr; vkGetBufferMemoryRequirements(dev, b, &mr);
    VkPhysicalDeviceMemoryProperties mp; vkGetPhysicalDeviceMemoryProperties(pd, &mp);
    uint32_t t = 0; for (; t < mp.memoryTypeCount; t++) if ((mr.memoryTypeBits & 1u << t) && (mp.memoryTypes[t].propertyFlags & 6) == 6) break;
    VkMemoryAllocateInfo mai = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, .allocationSize = mr.size, .memoryTypeIndex = t};
    VkDeviceMemory m; CHECK(vkAllocateMemory(dev, &mai, NULL, &m)); CHECK(vkBindBufferMemory(dev, b, m, 0)); CHECK(vkMapMemory(dev, m, 0, VK_WHOLE_SIZE, 0, map));
    return b;
}
int main(void) {
    const char *ie[] = {VK_KHR_PORTABILITY_ENUMERATION_EXTENSION_NAME};
    VkApplicationInfo app = {VK_STRUCTURE_TYPE_APPLICATION_INFO, .apiVersion = VK_API_VERSION_1_3};
    VkInstanceCreateInfo ici = {VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO, .flags = VK_INSTANCE_CREATE_ENUMERATE_PORTABILITY_BIT_KHR, .pApplicationInfo = &app, .enabledExtensionCount = 1, .ppEnabledExtensionNames = ie};
    VkInstance inst; CHECK(vkCreateInstance(&ici, NULL, &inst)); uint32_t n = 1; vkEnumeratePhysicalDevices(inst, &n, &pd);
    float prio = 1; VkDeviceQueueCreateInfo qci = {VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, .queueCount = 1, .pQueuePriorities = &prio};
    const char *de[] = {"VK_KHR_portability_subset"};
    VkDeviceCreateInfo dci = {VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, .queueCreateInfoCount = 1, .pQueueCreateInfos = &qci, .enabledExtensionCount = 0, .ppEnabledExtensionNames = de};
    CHECK(vkCreateDevice(pd, &dci, NULL, &dev)); VkQueue q; vkGetDeviceQueue(dev, 0, 0, &q);
    float *rgb; unsigned char *rgba; float *out;
    VkBuffer b0 = mkbuf(48, VK_BUFFER_USAGE_UNIFORM_TEXEL_BUFFER_BIT, (void **) &rgb);
    VkBuffer b1 = mkbuf(16, VK_BUFFER_USAGE_UNIFORM_TEXEL_BUFFER_BIT, (void **) &rgba);
    VkBuffer b2 = mkbuf(8 * 16 + 8, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, (void **) &out);
    for (int i = 0; i < 12; i++) rgb[i] = 10.0f * (i / 3) + (i % 3) + 0.5f;
    for (int i = 0; i < 16; i++) rgba[i] = (unsigned char) (16 * i);
    memset(out, 0, 8 * 16 + 8);
    VkBufferViewCreateInfo v0 = {VK_STRUCTURE_TYPE_BUFFER_VIEW_CREATE_INFO, .buffer = b0, .format = VK_FORMAT_R32G32B32_SFLOAT, .range = 48};
    VkBufferViewCreateInfo v1 = {VK_STRUCTURE_TYPE_BUFFER_VIEW_CREATE_INFO, .buffer = b1, .format = VK_FORMAT_R8G8B8A8_UNORM, .range = 16};
    VkBufferView bv0, bv1; CHECK(vkCreateBufferView(dev, &v0, NULL, &bv0)); CHECK(vkCreateBufferView(dev, &v1, NULL, &bv1));
    VkDescriptorSetLayoutBinding binds[3] = {{0, VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT}, {1, VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT}, {2, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT}};
    VkDescriptorSetLayoutCreateInfo dslci = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO, .bindingCount = 3, .pBindings = binds};
    VkDescriptorSetLayout dsl; CHECK(vkCreateDescriptorSetLayout(dev, &dslci, NULL, &dsl));
    VkDescriptorPoolSize ps[2] = {{VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER, 2}, {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1}};
    VkDescriptorPoolCreateInfo dpci = {VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO, .maxSets = 1, .poolSizeCount = 2, .pPoolSizes = ps};
    VkDescriptorPool dp; CHECK(vkCreateDescriptorPool(dev, &dpci, NULL, &dp));
    VkDescriptorSetAllocateInfo dsai = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO, .descriptorPool = dp, .descriptorSetCount = 1, .pSetLayouts = &dsl};
    VkDescriptorSet ds; CHECK(vkAllocateDescriptorSets(dev, &dsai, &ds));
    VkDescriptorBufferInfo dbi = {b2, 0, VK_WHOLE_SIZE};
    VkWriteDescriptorSet w[3] = {{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, .dstSet = ds, .dstBinding = 0, .descriptorCount = 1, .descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER, .pTexelBufferView = &bv0},
        {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, .dstSet = ds, .dstBinding = 1, .descriptorCount = 1, .descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER, .pTexelBufferView = &bv1},
        {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, .dstSet = ds, .dstBinding = 2, .descriptorCount = 1, .descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, .pBufferInfo = &dbi}};
    vkUpdateDescriptorSets(dev, 3, w, 0, NULL);
    VkPipelineLayoutCreateInfo plci = {VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO, .setLayoutCount = 1, .pSetLayouts = &dsl};
    VkPipelineLayout pl; CHECK(vkCreatePipelineLayout(dev, &plci, NULL, &pl));
    VkShaderModuleCreateInfo smci = {VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO, .codeSize = sizeof tbo_spv, .pCode = tbo_spv};
    VkShaderModule sm; CHECK(vkCreateShaderModule(dev, &smci, NULL, &sm));
    VkComputePipelineCreateInfo cpci = {VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO, .stage = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, .stage = VK_SHADER_STAGE_COMPUTE_BIT, .module = sm, .pName = "main"}, .layout = pl};
    VkPipeline p; CHECK(vkCreateComputePipelines(dev, VK_NULL_HANDLE, 1, &cpci, NULL, &p));
    VkCommandPoolCreateInfo cpoci = {VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO}; VkCommandPool cp; CHECK(vkCreateCommandPool(dev, &cpoci, NULL, &cp));
    VkCommandBufferAllocateInfo cbai = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, .commandPool = cp, .commandBufferCount = 1}; VkCommandBuffer cb; CHECK(vkAllocateCommandBuffers(dev, &cbai, &cb));
    VkCommandBufferBeginInfo bi = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO}; CHECK(vkBeginCommandBuffer(cb, &bi));
    vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_COMPUTE, p); vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_COMPUTE, pl, 0, 1, &ds, 0, NULL);
    vkCmdDispatch(cb, 1, 1, 1); CHECK(vkEndCommandBuffer(cb));
    VkSubmitInfo si = {VK_STRUCTURE_TYPE_SUBMIT_INFO, .commandBufferCount = 1, .pCommandBuffers = &cb}; CHECK(vkQueueSubmit(q, 1, &si, VK_NULL_HANDLE)); CHECK(vkQueueWaitIdle(q));
    int bad = 0;
    for (int i = 0; i < 4; i++) {
        float want[4] = {10.0f * i + 0.5f, 10.0f * i + 1.5f, 10.0f * i + 2.5f, 1.0f};
        for (int c = 0; c < 4; c++) if (out[4 * i + c] != want[c]) bad++;
        for (int c = 0; c < 4; c++) { float w = (16 * (4 * i + c)) / 255.0f; float d = out[16 + 4 * i + c] - w; if (d > 0.002f || d < -0.002f) bad++; }
    }
    int *sizes = (int *) (out + 32);
    printf("TBO rgb32[1]=%g,%g,%g,%g rgba8[1]=%g,%g,%g,%g sizes=%d,%d bad=%d\n", out[4], out[5], out[6], out[7], out[20], out[21], out[22], out[23], sizes[0], sizes[1], bad);
    if (sizes[0] != 4 || sizes[1] != 4) bad++;
    puts(bad ? "TBO_TEST_FAIL" : "TBO_TEST_PASS");
    return bad != 0;
}
