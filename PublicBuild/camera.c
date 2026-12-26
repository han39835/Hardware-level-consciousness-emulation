/* camera.c - Figure8 wave viewer
 * Build:
 *   glslangValidator -V -o wave.comp.spv wave.comp
 *   gcc -O2 -o camera camera.c -lvulkan
 * Run:
 *   ./camera
 * Output:
 *   wave_0000.ppm ... wave_0143.ppm
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <vulkan/vulkan.h>
#include <time.h>

#define W 1920
#define H 1080
#define PLAY_SIZE (288 * 1024 * 1024)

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

static void create_buffer(VkDevice dev, VkPhysicalDeviceMemoryProperties *mem,
                          VkDeviceSize size, VkBufferUsageFlags usage,
                          VkMemoryPropertyFlags props,
                          VkBuffer *out_buf, VkDeviceMemory *out_mem) {
    VkBufferCreateInfo bc = { .sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,
                               .size = size, .usage = usage,
                               .sharingMode = VK_SHARING_MODE_EXCLUSIVE };
    vkCreateBuffer(dev, &bc, NULL, out_buf);
    VkMemoryRequirements mr;
    vkGetBufferMemoryRequirements(dev, *out_buf, &mr);
    VkMemoryAllocateInfo ai = { .sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,
                                 .allocationSize = mr.size,
                                 .memoryTypeIndex = find_mem_type(mem, mr.memoryTypeBits, props) };
    if (vkAllocateMemory(dev, &ai, NULL, out_mem) != VK_SUCCESS) {
        fprintf(stderr, "alloc FAIL size=%llu mt=%u\n",
                (unsigned long long)mr.size, ai.memoryTypeIndex);
        exit(1);
    }
    vkBindBufferMemory(dev, *out_buf, *out_mem, 0);
}

int main(int argc, char **argv) {
    VkApplicationInfo app = { .sType = VK_STRUCTURE_TYPE_APPLICATION_INFO,
                               .pApplicationName = "figure8_camera",
                               .apiVersion = VK_API_VERSION_1_0 };
    VkInstanceCreateInfo ic = { .sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,
                                 .pApplicationInfo = &app };
    VkInstance inst;
    if (vkCreateInstance(&ic, NULL, &inst) != VK_SUCCESS) {
        printf("No Vulkan.\n");
        return 1;
    }

    uint32_t count = 0;
    vkEnumeratePhysicalDevices(inst, &count, NULL);
    VkPhysicalDevice *devs = malloc(sizeof(VkPhysicalDevice) * count);
    vkEnumeratePhysicalDevices(inst, &count, devs);

    VkPhysicalDevice gpu = VK_NULL_HANDLE;
    for (uint32_t i = 0; i < count; i++) {
        VkPhysicalDeviceProperties p;
        vkGetPhysicalDeviceProperties(devs[i], &p);
        printf("GPU %u: %s\n", i, p.deviceName);
        if (strstr(p.deviceName, "6600")) { gpu = devs[i]; break; }
    }
    if (!gpu) gpu = devs[0];

    VkPhysicalDeviceProperties props;
    vkGetPhysicalDeviceProperties(gpu, &props);
    VkPhysicalDeviceMemoryProperties mem;
    vkGetPhysicalDeviceMemoryProperties(gpu, &mem);
    printf("Using: %s\n", props.deviceName);

    uint32_t nqf;
    vkGetPhysicalDeviceQueueFamilyProperties(gpu, &nqf, NULL);
    VkQueueFamilyProperties *qf = malloc(sizeof(VkQueueFamilyProperties) * nqf);
    vkGetPhysicalDeviceQueueFamilyProperties(gpu, &nqf, qf);
    uint32_t comp_fam = 0;
    for (uint32_t i = 0; i < nqf; i++)
        if (qf[i].queueFlags & VK_QUEUE_COMPUTE_BIT) { comp_fam = i; break; }

    float prio = 1.0f;
    VkDeviceQueueCreateInfo qc = { .sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO,
                                    .queueFamilyIndex = comp_fam, .queueCount = 1, .pQueuePriorities = &prio };
    VkDeviceCreateInfo dc = { .sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO,
                               .queueCreateInfoCount = 1, .pQueueCreateInfos = &qc };
    VkDevice dev;
    vkCreateDevice(gpu, &dc, NULL, &dev);
    VkQueue q;
    vkGetDeviceQueue(dev, comp_fam, 0, &q);
    printf("device ok\n");

    // near the top of main(), after includes:
        int single = 0;
    float cam_az = 0.0f, cam_el = 0.0f;
    const char *out_path = "orbit.ppm";
        int mode_funnel = 0;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--single") == 0) single = 1;
        else if (strcmp(argv[i], "--mode") == 0 && i+1 < argc) {
            if (strcmp(argv[++i], "funnel") == 0) mode_funnel = 1;
        }
        else if (strcmp(argv[i], "--az") == 0 && i+1 < argc) cam_az = atof(argv[++i]);
        else if (strcmp(argv[i], "--el") == 0 && i+1 < argc) cam_el = atof(argv[++i]);
        else if (strcmp(argv[i], "--out") == 0 && i+1 < argc) out_path = argv[++i];
    }

    /* Buffers */
    VkBuffer play_buf, stage_buf, wave_out, readback_buf;
    VkDeviceMemory play_mem, stage_mem, wave_out_mem, readback_mem;

    create_buffer(dev, &mem, PLAY_SIZE,
                  VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                  VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, &play_buf, &play_mem);
    printf("play_buf 288MiB ok\n");

    create_buffer(dev, &mem, 147456 * 4,
                  VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                  VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT, &stage_buf, &stage_mem);
    printf("stage_buf ok\n");

    create_buffer(dev, &mem, 1920 * 1080 * 4,
                  VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                  VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, &wave_out, &wave_out_mem);
    printf("wave_out 8MiB ok\n");

    create_buffer(dev, &mem, 1920 * 1080 * 4,
                  VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                  VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT, &readback_buf, &readback_mem);
    printf("readback 8MiB ok\n");

    /* Load plate into staging, copy to play_buf */
    uint32_t *mapped;
    vkMapMemory(dev, stage_mem, 0, 147456 * 4, 0, (void **)&mapped);
    FILE *pd = fopen("plate_data.bin", "rb");
    if (pd) {
        size_t got = fread(mapped, 4, 147456, pd);
        printf("plate_data.bin: %zu floats loaded\n", got);
        fclose(pd);
    } else {
        for (int i = 0; i < 147456; i++) mapped[i] = (float)(i % 256);
        printf("no plate_data.bin, using gradient\n");
    }
    vkUnmapMemory(dev, stage_mem);

    {
        VkCommandPoolCreateInfo cpci0 = { .sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO, .queueFamilyIndex = comp_fam };
        VkCommandPool cp0;
        vkCreateCommandPool(dev, &cpci0, NULL, &cp0);
        VkCommandBufferAllocateInfo cba0 = { .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, .commandPool = cp0, .level = VK_COMMAND_BUFFER_LEVEL_PRIMARY, .commandBufferCount = 1 };
        VkCommandBuffer cmd0;
        vkAllocateCommandBuffers(dev, &cba0, &cmd0);
        VkCommandBufferBeginInfo cbbi0 = { .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT };
        vkBeginCommandBuffer(cmd0, &cbbi0);
        VkBufferCopy rc = { .srcOffset = 0, .dstOffset = 0, .size = 147456 * 4 };
        vkCmdCopyBuffer(cmd0, stage_buf, play_buf, 1, &rc);
        vkEndCommandBuffer(cmd0);
        VkSubmitInfo si0 = { .sType = VK_STRUCTURE_TYPE_SUBMIT_INFO, .commandBufferCount = 1, .pCommandBuffers = &cmd0 };
        vkQueueSubmit(q, 1, &si0, NULL);
        vkQueueWaitIdle(q);
        vkFreeCommandBuffers(dev, cp0, 1, &cmd0);
        vkDestroyCommandPool(dev, cp0, NULL);
    }
    printf("plate copied to play_buf\n");

    /* Shader + pipeline */
    const char *spv_path = mode_funnel ? "wave_funnel.comp.spv" : "wave.comp.spv";
    size_t spv_size;
    uint32_t *spv2 = load_spv(spv_path, &spv_size);

    VkShaderModuleCreateInfo smc2 = { .sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO, .codeSize = spv_size, .pCode = spv2 };
    VkShaderModule wave_sm;
    if (vkCreateShaderModule(dev, &smc2, NULL, &wave_sm) != VK_SUCCESS) { printf("shader FAIL\n"); return 1; }
    printf("shader ok\n");

    VkDescriptorSetLayoutBinding bindings[2] = {};
    bindings[0] = (VkDescriptorSetLayoutBinding){ .binding = 0, .descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, .descriptorCount = 1, .stageFlags = VK_SHADER_STAGE_COMPUTE_BIT };
    bindings[1] = (VkDescriptorSetLayoutBinding){ .binding = 1, .descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, .descriptorCount = 1, .stageFlags = VK_SHADER_STAGE_COMPUTE_BIT };
    VkDescriptorSetLayoutCreateInfo dslc = { .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO, .bindingCount = 2, .pBindings = bindings };
    VkDescriptorSetLayout wave_dsl;
    vkCreateDescriptorSetLayout(dev, &dslc, NULL, &wave_dsl);

    VkPushConstantRange pcr = { .stageFlags = VK_SHADER_STAGE_COMPUTE_BIT, .offset = 0, .size = 28 };
    VkPipelineLayoutCreateInfo plc2 = { .sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO, .setLayoutCount = 1, .pSetLayouts = &wave_dsl, .pushConstantRangeCount = 1, .pPushConstantRanges = &pcr };
    VkPipelineLayout wave_pl;
    vkCreatePipelineLayout(dev, &plc2, NULL, &wave_pl);

    VkComputePipelineCreateInfo cpc = { .sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO, .stage = { .sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, .stage = VK_SHADER_STAGE_COMPUTE_BIT, .module = wave_sm, .pName = "main" }, .layout = wave_pl };
    VkPipeline wave_pipe;
    if (vkCreateComputePipelines(dev, VK_NULL_HANDLE, 1, &cpc, NULL, &wave_pipe) != VK_SUCCESS) { printf("pipeline FAIL\n"); return 1; }
    printf("pipeline ok\n");

    /* Descriptor set */
    VkDescriptorPoolSize dps[2] = {};
    dps[0] = (VkDescriptorPoolSize){ .type = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, .descriptorCount = 1 };
    dps[1] = (VkDescriptorPoolSize){ .type = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, .descriptorCount = 1 };
    VkDescriptorPoolCreateInfo dpc = { .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO, .maxSets = 1, .poolSizeCount = 2, .pPoolSizes = dps };
    VkDescriptorPool wave_dp;
    vkCreateDescriptorPool(dev, &dpc, NULL, &wave_dp);

    VkDescriptorSetAllocateInfo dsai = { .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO, .descriptorPool = wave_dp, .descriptorSetCount = 1, .pSetLayouts = &wave_dsl };
    VkDescriptorSet wave_ds;
    vkAllocateDescriptorSets(dev, &dsai, &wave_ds);

    VkDescriptorBufferInfo dbi0 = { .buffer = play_buf, .offset = 0, .range = 147456 * 4 };
    VkDescriptorBufferInfo dbi1 = { .buffer = wave_out, .offset = 0, .range = 1920 * 1080 * 4 };
    VkWriteDescriptorSet wds[2] = {};
    wds[0] = (VkWriteDescriptorSet){ .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, .dstSet = wave_ds, .dstBinding = 0, .descriptorCount = 1, .descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, .pBufferInfo = &dbi0 };
    wds[1] = (VkWriteDescriptorSet){ .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, .dstSet = wave_ds, .dstBinding = 1, .descriptorCount = 1, .descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, .pBufferInfo = &dbi1 };
    vkUpdateDescriptorSets(dev, 2, wds, 0, NULL);
    printf("descriptors ok\n");

    /* Command pool + buffer */
    VkCommandPoolCreateInfo cpci2 = { .sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO, .flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT, .queueFamilyIndex = comp_fam };
    VkCommandPool wave_cp;
    vkCreateCommandPool(dev, &cpci2, NULL, &wave_cp);
    VkCommandBufferAllocateInfo cba2 = { .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, .commandPool = wave_cp, .level = VK_COMMAND_BUFFER_LEVEL_PRIMARY, .commandBufferCount = 1 };
    VkCommandBuffer wave_cmd;
    vkAllocateCommandBuffers(dev, &cba2, &wave_cmd);
    VkCommandBufferBeginInfo cbbi = { .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT };

    /* Map readback buffer ONCE */
    uint32_t *out_img;
    vkMapMemory(dev, readback_mem, 0, 1920 * 1080 * 4, 0, (void**)&out_img);
    printf("readback mapped\n");

    /* Load layer order (once, before the loop) */
    int order[36];
    FILE *f = fopen("layer_order.txt", "r");
    if (f) {
        for (int i = 0; i < 36; i++) fscanf(f, "%d", &order[i]);
        fclose(f);
    } else {
        for (int i = 0; i < 36; i++) order[i] = i;
    }

    if (single) {
        /* ─── SINGLE FRAME (orbit mode) ─── */
        int frame = 0;
        float fill = 1.0f;
        float t = 0.0f;
        float analytic = 1.0f;

        vkBeginCommandBuffer(wave_cmd, &cbbi);
        vkCmdBindPipeline(wave_cmd, VK_PIPELINE_BIND_POINT_COMPUTE, wave_pipe);
        vkCmdBindDescriptorSets(wave_cmd, VK_PIPELINE_BIND_POINT_COMPUTE, wave_pl, 0, 1, &wave_ds, 0, NULL);

        if (mode_funnel) {
                        // egg tip + slow orbit
            float anim_az = (float)frame / 144.0f * 6.28318f;
            float anim_el = cam_el;
            float push_data[7] = { fill, (float)frame, 0.04f, 0.0f, analytic, anim_az, anim_el };
            vkCmdPushConstants(wave_cmd, wave_pl, VK_SHADER_STAGE_COMPUTE_BIT, 0, 28, push_data);
            vkCmdDispatch(wave_cmd, 1920, 1080, 1);
        } else {
            for (int pos = 0; pos < 36; pos++) {
                int layer = order[pos];
                float push_data[7] = { fill, (float)frame, 0.04f, (float)layer, analytic, cam_az, cam_el };
                vkCmdPushConstants(wave_cmd, wave_pl, VK_SHADER_STAGE_COMPUTE_BIT, 0, 28, push_data);
                vkCmdDispatch(wave_cmd, 320, 180, 1);
            }
        }

        VkBufferCopy rcopy = { .srcOffset = 0, .dstOffset = 0, .size = 1920 * 1080 * 4 };
        vkCmdCopyBuffer(wave_cmd, wave_out, readback_buf, 1, &rcopy);
        vkEndCommandBuffer(wave_cmd);

        VkSubmitInfo si2 = { .sType = VK_STRUCTURE_TYPE_SUBMIT_INFO,
                              .commandBufferCount = 1, .pCommandBuffers = &wave_cmd };
        vkQueueSubmit(q, 1, &si2, NULL);
        vkQueueWaitIdle(q);

        FILE *ppm = fopen(out_path, "wb");
        fprintf(ppm, "P6\n1920 1080\n255\n");
        for (int y = 0; y < 1080; y++)
            for (int x = 0; x < 1920; x++) {
                uint32_t px = out_img[y * 1920 + x];
                fputc(px & 0xFF, ppm);
                fputc((px >> 8) & 0xFF, ppm);
                fputc((px >> 16) & 0xFF, ppm);
            }
        fclose(ppm);
        printf("orbit frame written: %s (az=%.2f el=%.2f)\n", out_path, cam_az, cam_el);

    } else {
        /* ─── 144-FRAME LOOP ─── */
        for (int frame = 0; frame < 144; frame++) {
            if (frame > 0) vkResetCommandPool(dev, wave_cp, 0);
            vkBeginCommandBuffer(wave_cmd, &cbbi);
            vkCmdBindPipeline(wave_cmd, VK_PIPELINE_BIND_POINT_COMPUTE, wave_pipe);
            vkCmdBindDescriptorSets(wave_cmd, VK_PIPELINE_BIND_POINT_COMPUTE, wave_pl, 0, 1, &wave_ds, 0, NULL);

            float fill;
            if (frame <= 72) {
                if (frame < 30)       fill = 1.0f - (frame / 30.0f) * 0.34f;
                else if (frame < 50)  fill = 0.66f - ((frame - 30) / 20.0f) * 0.33f;
                else if (frame < 62)  fill = 0.528f - ((frame - 50) / 12.0f) * 0.25f;
                else                  fill = 0.278f - ((frame - 62) / 10.0f) * 0.278f;
            } else {
                int f2 = frame - 72;
                if (f2 < 10)          fill = (f2 / 10.0f) * 0.278f;
                else if (f2 < 22)     fill = 0.278f + ((f2 - 10) / 12.0f) * 0.25f;
                else if (f2 < 42)     fill = 0.528f + ((f2 - 22) / 20.0f) * 0.33f;
                else                  fill = 0.66f + ((f2 - 42) / 29.0f) * 0.34f;
            }

        float t = (float)frame / 144.0f * 3.14159265f;
        float analytic = 1.0f - 2.0f * fabsf(sinf(t) * sinf(t * 0.5f) * sinf(t * 0.5f));

        if (mode_funnel) {
            float anim_az = (float)frame / 144.0f * 6.28318f;
            float push_data[7] = { fill, (float)frame, 0.04f, 0.0f, analytic, cam_az, cam_el };
            vkCmdPushConstants(wave_cmd, wave_pl, VK_SHADER_STAGE_COMPUTE_BIT, 0, 28, push_data);
            vkCmdDispatch(wave_cmd, 1920, 1080, 1);
        } else {
            for (int pos = 0; pos < 36; pos++) {
                int layer = order[pos];
                float push_data[7] = { fill, (float)frame, 0.04f, (float)layer, analytic, cam_az, cam_el };
                vkCmdPushConstants(wave_cmd, wave_pl, VK_SHADER_STAGE_COMPUTE_BIT, 0, 28, push_data);
                vkCmdDispatch(wave_cmd, 320, 180, 1);
            }
        }


            VkBufferCopy rcopy = { .srcOffset = 0, .dstOffset = 0, .size = 1920 * 1080 * 4 };
            vkCmdCopyBuffer(wave_cmd, wave_out, readback_buf, 1, &rcopy);
            vkEndCommandBuffer(wave_cmd);

            VkSubmitInfo si2 = { .sType = VK_STRUCTURE_TYPE_SUBMIT_INFO,
                                  .commandBufferCount = 1, .pCommandBuffers = &wave_cmd };
            vkQueueSubmit(q, 1, &si2, NULL);
            vkQueueWaitIdle(q);

            char fname[64];
            const char *prefix = mode_funnel ? "funnel_" : "wave_";
                // then:
            snprintf(fname, sizeof(fname), "%s%04d.ppm", prefix, frame);
            FILE *ppm = fopen(fname, "wb");
            fprintf(ppm, "P6\n1920 1080\n255\n");
            for (int y = 0; y < 1080; y++)
                for (int x = 0; x < 1920; x++) {
                    uint32_t px = out_img[y * 1920 + x];
                    fputc(px & 0xFF, ppm);
                    fputc((px >> 8) & 0xFF, ppm);
                    fputc((px >> 16) & 0xFF, ppm);
                }
            fclose(ppm);

            if (frame % 20 == 0)
                printf("%s frame %d/144  fill=%.3f\n", prefix, frame, fill);
        }
        printf("Done. 144 wave frames written.\n");
    }

    vkDestroyBuffer(dev, readback_buf, NULL);
    vkFreeMemory(dev, readback_mem, NULL);
    vkDestroyBuffer(dev, wave_out, NULL);
    vkFreeMemory(dev, wave_out_mem, NULL);
    vkDestroyBuffer(dev, stage_buf, NULL);
    vkFreeMemory(dev, stage_mem, NULL);
    vkDestroyBuffer(dev, play_buf, NULL);
    vkFreeMemory(dev, play_mem, NULL);
    free(spv2);
    free(qf);
    free(devs);
    return 0;
}
