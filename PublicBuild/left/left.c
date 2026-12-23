/* left.c - Figure8 LEFT hemisphere: 4-byte collapse
 *
 * Build:
 *   taskset -c 1 glslangValidator -V -o left.comp.spv left.comp
 *   taskset -c 1 gcc -O2 -o left left.c -lvulkan
 * Run:
 *   taskset -c 1,13 ./left
 *
 * Input:  plate_data.bin (2,073,600 uint32)
 *         cycle.txt (4 bytes, optional, from previous run)
 * Output: cycle.txt (4 bytes: max | min | pingpong | delta)
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vulkan/vulkan.h>

#define W 1920
#define H 1080
#define FRAME_BYTES (W * H * 4)
#define FRAME_PIXELS (W * H)

static uint32_t *load_spv(const char *path, size_t *out_size) {
    FILE *f = fopen(path, "rb");
    if (!f) { fprintf(stderr, "Cannot open %s\n", path); exit(1); }
    fseek(f, 0, SEEK_END);
    *out_size = ftell(f);
    fseek(f, 0, SEEK_SET);
    uint32_t *data = malloc(*out_size);
    if (fread(data, 1, *out_size, f) != *out_size) { fclose(f); exit(1); }
    fclose(f);
    return data;
}
    uint32_t max_val = 0, min_val = 0, pingpong = 0, delta = 0, four_bytes = 0;


static uint32_t find_mem_type(const VkPhysicalDeviceMemoryProperties *mem,
                              uint32_t bits, uint32_t required_props) {
    for (uint32_t i = 0; i < mem->memoryTypeCount; i++) {
        if ((bits & (1u << i)) &&
            (mem->memoryTypes[i].propertyFlags & required_props) == required_props)
            return i;
    }
    fprintf(stderr, "NO MEM TYPE: props=0x%x bits=0x%x\n", required_props, bits);
    exit(1);
}

static void mkbuf(VkDevice d, VkPhysicalDeviceMemoryProperties *m,
                  VkDeviceSize sz, VkBufferUsageFlags u,
                  VkMemoryPropertyFlags p, VkBuffer *b, VkDeviceMemory *mm) {
    VkBufferCreateInfo bc = { .sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,
                               .size = sz, .usage = u };
    vkCreateBuffer(d, &bc, NULL, b);
    VkMemoryRequirements mr;
    vkGetBufferMemoryRequirements(d, *b, &mr);
    VkMemoryAllocateInfo ai = { .sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,
                                 .allocationSize = mr.size,
                                 .memoryTypeIndex = find_mem_type(m, mr.memoryTypeBits, p) };
    if (vkAllocateMemory(d, &ai, NULL, mm) != VK_SUCCESS) {
        fprintf(stderr, "alloc FAIL size=%llu\n", (unsigned long long)mr.size);
        exit(1);
    }
    vkBindBufferMemory(d, *b, *mm, 0);
}

int main(void)
/* ═══ PINGPONG / PERIOD-2 GUARD (before any Vulkan) ═══ */
{
    // Read previous state (need last 2 4-byte values for period-2 detection)
    uint32_t prev_4b = 0, prev_prev_4b = 0;
    FILE *cf = fopen("cycle.txt", "rb");
    if (cf) {
        fread(&prev_4b, 4, 1, cf);
        fclose(cf);
    }
    // Optional: a second file for the one-before-last (period-2 tracking)
    FILE *cf2 = fopen("cycle_prev.txt", "rb");
    if (cf2) {
        fread(&prev_prev_4b, 4, 1, cf2);
        fclose(cf2);
    }

    // Hash the plate (cheap: XOR every 4th float)
    float *plate = malloc(151552 * sizeof(float));
    FILE *pf = fopen("plate_data.bin", "rb");
    if (!pf) { printf("no plate_data.bin\n"); return 1; }
    fread(plate, sizeof(float), 151552, pf);
    fclose(pf);

    uint32_t plate_hash = 0;
    for (int i = 0; i < 151552; i += 4)
        plate_hash ^= ((uint32_t *)plate)[i];

    // Compare to last plate hash (stored in a small file)
    uint32_t last_plate_hash = 0;
    FILE *hf = fopen("plate_hash.bin", "rb");
    if (hf) { fread(&last_plate_hash, 4, 1, hf); fclose(hf); }

    if (plate_hash == last_plate_hash && prev_4b != 0) {
        // PINGPONG: input unchanged, hold the 4-byte
        printf("PINGPONG: input unchanged, holding 0x%08x\n", prev_4b);
        FILE *out = fopen("cycle.txt", "wb");
        fwrite(&prev_4b, 4, 1, out);
        fclose(out);
        free(plate);
        return 0;}  // ← skip ALL Vulkan



        // Save current hash for next run
        FILE *hf2 = fopen("plate_hash.bin", "wb");
        fwrite(&plate_hash, 4, 1, hf2);
        fclose(hf2);

    /* ═══ NORMAL PATH: proceed with Vulkan collapse ═══ */

    // ... your existing Vulkan code (device, buffers, dispatch) ...

    // ... after dispatch, you get four_bytes ...

    /* ═══ POST-COLLAPSE: period-2 check + state save ═══ */

    printf("\n=== LEFT HEMISPHERE: 4-BYTE COLLAPSE ===\n");
    printf("MAX:  %u\n", max_val);
    printf("MIN:  %u\n", min_val);
    printf("PING: %u\n", pingpong);
    printf("DELTA: %u  (max XOR min)\n", delta);
    printf("4B:   0x%08x\n", four_bytes);

    // Period-2 detection
    if (four_bytes == prev_4b) {
        printf("FIXED POINT (1-cycle). Holding.\n");
    } else if (four_bytes == prev_prev_4b && four_bytes != prev_4b) {
        printf("PERIOD-2 (expected). Loop alive.\n");
    }

    // Save state: shift prev→prev_prev, current→prev
    FILE *cf2w = fopen("cycle_prev.txt", "wb");
    fwrite(&prev_4b, 4, 1, cf2w);
    fclose(cf2w);

    FILE *cfw = fopen("cycle.txt", "wb");
    fwrite(&four_bytes, 4, 1, cfw);
    fclose(cfw);
    printf("cycle.txt written (4 bytes)\n");

    // Leavening check (unchanged)
    if (delta == 0) {
        printf("LEAVEN: delta=0 (max==min, no signal)\n");
    } else {
        printf("PURSUE: delta=%u (signal present)\n", delta);
    }
    {
    VkApplicationInfo app = { .sType = VK_STRUCTURE_TYPE_APPLICATION_INFO,
                               .pApplicationName = "figure8_left",
                               .apiVersion = VK_API_VERSION_1_0 };
    VkInstanceCreateInfo ic = { .sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,
                                 .pApplicationInfo = &app };
    VkInstance inst;
    if (vkCreateInstance(&ic, NULL, &inst) != VK_SUCCESS) { printf("No Vulkan.\n"); return 1; }

    uint32_t cnt = 0;
    vkEnumeratePhysicalDevices(inst, &cnt, NULL);
    VkPhysicalDevice *devs = malloc(sizeof(VkPhysicalDevice) * cnt);
    vkEnumeratePhysicalDevices(inst, &cnt, devs);

    VkPhysicalDevice gpu = VK_NULL_HANDLE;
    for (uint32_t i = 0; i < cnt; i++) {
        VkPhysicalDeviceProperties p;
        vkGetPhysicalDeviceProperties(devs[i], &p);
        printf("GPU %u: %s\n", i, p.deviceName);
        if (strstr(p.deviceName, "7600") || strstr(p.deviceName, "gfx1102")) { gpu = devs[i]; break; }
    }
    if (!gpu) gpu = devs[0];

    VkPhysicalDeviceProperties props;
    vkGetPhysicalDeviceProperties(gpu, &props);
    VkPhysicalDeviceMemoryProperties mem;
    vkGetPhysicalDeviceMemoryProperties(gpu, &mem);
    printf("Using: %s (PLASTIC)\n", props.deviceName);

    uint32_t nqf;
    vkGetPhysicalDeviceQueueFamilyProperties(gpu, &nqf, NULL);
    VkQueueFamilyProperties *qf = malloc(sizeof(VkQueueFamilyProperties) * nqf);
    vkGetPhysicalDeviceQueueFamilyProperties(gpu, &nqf, qf);
    uint32_t cf = 0;
    for (uint32_t i = 0; i < nqf; i++)
        if (qf[i].queueFlags & VK_QUEUE_COMPUTE_BIT) { cf = i; break; }

    float pr = 1.0f;
    VkDeviceQueueCreateInfo qc = { .sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO,
                                    .queueFamilyIndex = cf, .queueCount = 1, .pQueuePriorities = &pr };
    VkDeviceCreateInfo dc = { .sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO,
                               .queueCreateInfoCount = 1, .pQueueCreateInfos = &qc };
    VkDevice dev;
    vkCreateDevice(gpu, &dc, NULL, &dev);
    VkQueue q;
    vkGetDeviceQueue(dev, cf, 0, &q);
    printf("device ok\n");

    /* Plate (device-local) */
    VkBuffer pb; VkDeviceMemory pm;
    mkbuf(dev, &mem, FRAME_BYTES,
          VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
          VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, &pb, &pm);
    printf("plate ok\n");

    /* Staging (host-visible) */
    VkBuffer sb; VkDeviceMemory sm;
    mkbuf(dev, &mem, FRAME_BYTES,
          VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
          VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, &sb, &sm);

    uint32_t *mapped;
    vkMapMemory(dev, sm, 0, FRAME_BYTES, 0, (void **)&mapped);
    FILE *pd = fopen("plate_data.bin", "rb");
    if (pd) {
        size_t got = fread(mapped, 4, W * H, pd);
        printf("plate_data.bin: %zu px\n", got);
        fclose(pd);
    } else {
        for (int i = 0; i < W * H; i++) mapped[i] = 0;
        printf("no plate_data.bin, zeros\n");
    }

    vkUnmapMemory(dev, sm);

    /* Copy staging -> plate */
    {
        VkCommandPoolCreateInfo cpi = { .sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO, .queueFamilyIndex = cf };

        VkCommandPool c0; vkCreateCommandPool(dev, &cpi, NULL, &c0);
        VkCommandBufferAllocateInfo ca = { .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,
                                            .commandPool = c0, .level = VK_COMMAND_BUFFER_LEVEL_PRIMARY, .commandBufferCount = 1 };
        VkCommandBuffer c; vkAllocateCommandBuffers(dev, &ca, &c);
        VkCommandBufferBeginInfo cb = { .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
                                         .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT };
        vkBeginCommandBuffer(c, &cb);
        VkBufferCopy r = { .srcOffset = 0, .dstOffset = 0, .size = FRAME_BYTES };
        vkCmdCopyBuffer(c, sb, pb, 1, &r);
        vkEndCommandBuffer(c);
        VkSubmitInfo si = { .sType = VK_STRUCTURE_TYPE_SUBMIT_INFO, .commandBufferCount = 1, .pCommandBuffers = &c };
        vkQueueSubmit(q, 1, &si, NULL);
        vkQueueWaitIdle(q);
        vkFreeCommandBuffers(dev, c0, 1, &c);
        vkDestroyCommandPool(dev, c0, NULL);
    }
    vkDestroyBuffer(dev, sb, NULL);
    vkFreeMemory(dev, sm, NULL);
    printf("plate copied\n");

    /* Atomics (HOST-VISIBLE, 8 bytes: max + min) */
    VkBuffer ab; VkDeviceMemory am;
    mkbuf(dev, &mem, 144,
          VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
          VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, &ab, &am);

    /* Zero atomics: max=0, min=0xFFFFFFFF */
    uint32_t *az;
    vkMapMemory(dev, am, 0, 144, 0, (void **)&az);
    az[0] = 0;
    vkUnmapMemory(dev, am);
    printf("atomics zeroed\n");

    /* Descriptor set */
    VkDescriptorSetLayoutBinding bl[2] = {
        { .binding = 0, .descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, .descriptorCount = 1, .stageFlags = VK_SHADER_STAGE_COMPUTE_BIT },
        { .binding = 1, .descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, .descriptorCount = 1, .stageFlags = VK_SHADER_STAGE_COMPUTE_BIT }
    };
    VkDescriptorSetLayoutCreateInfo dslc = { .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,
                                              .bindingCount = 2, .pBindings = bl };
    VkDescriptorSetLayout dsl;
    vkCreateDescriptorSetLayout(dev, &dslc, NULL, &dsl);

    VkDescriptorPoolSize ps = { .type = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, .descriptorCount = 2 };
    VkDescriptorPoolCreateInfo dpc = { .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO,
                                        .maxSets = 1, .poolSizeCount = 1, .pPoolSizes = &ps };
    VkDescriptorPool dp;
    vkCreateDescriptorPool(dev, &dpc, NULL, &dp);

    VkDescriptorSetAllocateInfo dsa = { .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,
                                         .descriptorPool = dp, .descriptorSetCount = 1, .pSetLayouts = &dsl };
    VkDescriptorSet dset;
    vkAllocateDescriptorSets(dev, &dsa, &dset);

    VkDescriptorBufferInfo dbi[2] = {
        { .buffer = pb, .offset = 0, .range = FRAME_BYTES },
        { .buffer = ab, .offset = 0, .range = 144 }
    };
    VkWriteDescriptorSet wd[2] = {
        { .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, .dstSet = dset, .dstBinding = 0,
          .descriptorCount = 1, .descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, .pBufferInfo = &dbi[0] },
        { .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, .dstSet = dset, .dstBinding = 1,
          .descriptorCount = 1, .descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, .pBufferInfo = &dbi[1] }
    };
    vkUpdateDescriptorSets(dev, 2, wd, 0, NULL);
    printf("descriptors ok\n");

    /* Pipeline */
    size_t spvs;
    uint32_t *spv = load_spv("left.comp.spv", &spvs);
    VkShaderModuleCreateInfo smc = { .sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,
                                      .codeSize = spvs, .pCode = spv };
    VkShaderModule smod;
    vkCreateShaderModule(dev, &smc, NULL, &smod);

    VkPipelineLayoutCreateInfo plc = { .sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,
                                        .setLayoutCount = 1, .pSetLayouts = &dsl };
    VkPipelineLayout pl;
    vkCreatePipelineLayout(dev, &plc, NULL, &pl);

    VkPipelineShaderStageCreateInfo st = { .sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
                                            .stage = VK_SHADER_STAGE_COMPUTE_BIT, .module = smod, .pName = "main" };
    VkComputePipelineCreateInfo cpc = { .sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO,
                                         .layout = pl, .stage = st };
    VkPipeline pipe;
    if (vkCreateComputePipelines(dev, VK_NULL_HANDLE, 1, &cpc, NULL, &pipe) != VK_SUCCESS) {
        printf("pipeline FAIL\n"); return 1;
    }
    printf("pipeline ok\n");

    /* Command buffer + dispatch */
    VkCommandPoolCreateInfo cpi2 = { .sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO, .queueFamilyIndex = cf };
    VkCommandPool cp;
    vkCreateCommandPool(dev, &cpi2, NULL, &cp);
    VkCommandBufferAllocateInfo ca2 = { .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,
                                         .commandPool = cp, .level = VK_COMMAND_BUFFER_LEVEL_PRIMARY, .commandBufferCount = 1 };
    VkCommandBuffer cmd;
    vkAllocateCommandBuffers(dev, &ca2, &cmd);
    VkCommandBufferBeginInfo cb2 = { .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
                                      .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT };
    vkBeginCommandBuffer(cmd, &cb2);

    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, pipe);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, pl, 0, 1, &dset, 0, NULL);

    /* Seed from cycle.txt */
    uint32_t seed = 0;
    FILE *ct = fopen("cycle.txt", "rb");
    if (ct) {
        uint32_t prev;
        if (fread(&prev, 4, 1, ct) == 1) {
            seed = (prev >> 16) & 1;
            printf("cycle.txt: prev=0x%08x, seed=%u\n", prev, seed);
        }
        fclose(ct);
    } else {
        printf("no cycle.txt, seed=0\n");
    }

    uint32_t pc_data[2] = { FRAME_PIXELS, seed };
    vkCmdPushConstants(cmd, pl, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(pc_data), pc_data);

    uint32_t groups = (FRAME_PIXELS + 255) / 256;
    vkCmdDispatch(cmd, 36, 1, 1);  // 36 work groups = 36 layers
    vkEndCommandBuffer(cmd);

    VkSubmitInfo si = { .sType = VK_STRUCTURE_TYPE_SUBMIT_INFO,
                         .commandBufferCount = 1, .pCommandBuffers = &cmd };
    vkQueueSubmit(q, 1, &si, NULL);
    vkQueueWaitIdle(q);
    printf("dispatch ok\n");

    /* Read back atomics (host-visible, just map) */
    float *result;
    vkMapMemory(dev, am, 0, 144, 0, (void **)&result);

    FILE *lf = fopen("loop.bin", "wb");
    fwrite(result, sizeof(float), 36, lf);
    fclose(lf);

    printf("36 layer maxes: ");
    for (int i = 0; i < 36; i++) printf("%.2f ", result[i]);
    printf("\n");
    float mx = -1e30f, mn = 1e30f;
    for (int i = 0; i < 36; i++) {
        if (result[i] > mx) mx = result[i];
        if (result[i] < mn) mn = result[i];
    }

    uint32_t max_val = (uint32_t)(mx * 64.0f) & 0xFF;
    uint32_t min_val = (uint32_t)(mn * 64.0f) & 0xFF;
    vkUnmapMemory(dev, am);
    uint32_t pingpong = seed ^ 1;
    uint32_t delta = max_val ^ min_val;

    uint32_t four_bytes = (max_val & 0xFF) | ((min_val & 0xFF) << 8) |
                          ((pingpong & 1) << 16) | ((delta & 0xFF) << 24);

    printf("\n=== LEFT HEMISPHERE: 4-BYTE COLLAPSE ===\n");
    printf("MAX:  %u\n", max_val);
    printf("MIN:  %u\n", min_val);
    printf("PING: %u\n", pingpong);
    printf("DELTA: %u  (max XOR min)\n", delta);
    printf("4B:   0x%08x\n", four_bytes);
    printf("\n");

    /* Write cycle.txt */
    FILE *out = fopen("cycle.txt", "wb");
    if (out) {
        fwrite(&four_bytes, 4, 1, out);
        fclose(out);
        printf("cycle.txt written (4 bytes)\n");
    }

    /* Leavening check */
    if (delta == 0) {
        printf("LEAVEN: delta=0 (max==min, no signal)\n");
    } else {
        printf("PURSUE: delta=%u (signal present)\n", delta);
    }

    /* Cleanup */
    vkDestroyPipeline(dev, pipe, NULL);
    vkDestroyShaderModule(dev, smod, NULL);
    vkDestroyPipelineLayout(dev, pl, NULL);
    vkDestroyDescriptorSetLayout(dev, dsl, NULL);
    vkDestroyDescriptorPool(dev, dp, NULL);
    vkDestroyBuffer(dev, ab, NULL);
    vkFreeMemory(dev, am, NULL);
    vkDestroyBuffer(dev, pb, NULL);
    vkFreeMemory(dev, pm, NULL);
    vkFreeCommandBuffers(dev, cp, 1, &cmd);
    vkDestroyCommandPool(dev, cp, NULL);
    vkDestroyDevice(dev, NULL);
    vkDestroyInstance(inst, NULL);
    free(devs);
    free(qf);
    free(spv);
    return 0;
    }
}
