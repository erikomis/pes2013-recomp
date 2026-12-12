/* tools/android/pipetest.c: replays one engine pipeline of the Vulkan RSX
 * backend (rsx_vulkan_backend.c vk_eng_variant) from two files of the
 * device's PS3RECOMP_SPIRV_CACHE, in its own process, to find what crashes a
 * driver's shader compiler without running the game. The state arguments
 * are the ones PS3RECOMP_VK_PIPE_GUARD writes to its pending file.
 *
 * Build:  $NDK/toolchains/llvm/prebuilt/darwin-x86_64/bin/aarch64-linux-android31-clang \
 *             -O1 -o pipetest tools/android/pipetest.c -lvulkan
 * Run:    adb push pipetest vs.spv fs.spv /data/local/tmp/pt/
 *         adb shell 'cd /data/local/tmp/pt && ./pipetest vs.spv fs.spv 1 2 32 0 0 1 1 0 3'
 *         (rt slots stride blend depth_test depth_write split_layout no_opt topology)
 * rc 0: created; 139: the driver crashed.
 */
#include <vulkan/vulkan.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static unsigned* load(const char* p, size_t* bytes) {
    FILE* f = fopen(p, "rb"); if (!f) { perror(p); exit(2); }
    unsigned hdr[13]; if (fread(hdr, 4, 13, f) != 13) exit(3);
    fseek(f, hdr[11], SEEK_CUR);
    unsigned* w = malloc(hdr[12] * 4u); if (fread(w, 4, hdr[12], f) != hdr[12]) exit(4);
    fclose(f); *bytes = hdr[12] * 4u; return w;
}
#define CK(x) do { VkResult r_ = (x); if (r_) { printf("%s -> %d\n", #x, r_); return 1; } } while (0)
int main(int argc, char** argv) {
    if (argc < 12) { puts("usage: vs fs rt slots stride blend dtest dwrite split noopt topo"); return 2; }
    unsigned rt = atoi(argv[3]), slots = atoi(argv[4]), stride = atoi(argv[5]), blend = atoi(argv[6]);
    unsigned dtest = atoi(argv[7]), dwrite = atoi(argv[8]), split = atoi(argv[9]), noopt = atoi(argv[10]);
    unsigned topo = atoi(argv[11]);
    VkApplicationInfo ai = { VK_STRUCTURE_TYPE_APPLICATION_INFO, 0, "pipetest", 1, 0, 0, VK_API_VERSION_1_0 };
    VkInstanceCreateInfo ici = { VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO, 0, 0, &ai };
    VkInstance inst; CK(vkCreateInstance(&ici, 0, &inst));
    unsigned n = 1; VkPhysicalDevice pd; vkEnumeratePhysicalDevices(inst, &n, &pd);
    float pr = 1; VkDeviceQueueCreateInfo q = { VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, 0, 0, 0, 1, &pr };
    VkPhysicalDeviceFeatures feat; vkGetPhysicalDeviceFeatures(pd, &feat);
    VkDeviceCreateInfo dci = { VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, 0, 0, 1, &q, 0, 0, 0, 0, &feat };
    VkDevice dev; CK(vkCreateDevice(pd, &dci, 0, &dev));
    size_t vb, fb; unsigned* vw = load(argv[1], &vb); unsigned* fw = load(argv[2], &fb);
    VkShaderModuleCreateInfo smi = { VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO, 0, 0, vb, vw };
    VkShaderModule vs, fs; CK(vkCreateShaderModule(dev, &smi, 0, &vs));
    smi.codeSize = fb; smi.pCode = fw; CK(vkCreateShaderModule(dev, &smi, 0, &fs));
    /* layouts: shared (b0,b1 UBO, b16 sampled image x16, b48 sampler x16) or split */
    VkShaderStageFlags both = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
    VkDescriptorSetLayoutBinding b[19]; unsigned nb = 0;
    b[nb++] = (VkDescriptorSetLayoutBinding){ 0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, both, 0 };
    b[nb++] = (VkDescriptorSetLayoutBinding){ 1, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, both, 0 };
    b[nb++] = (VkDescriptorSetLayoutBinding){ 48, VK_DESCRIPTOR_TYPE_SAMPLER, 16, VK_SHADER_STAGE_FRAGMENT_BIT, 0 };
    if (split) for (unsigned u = 0; u < 16; u++)
        b[nb++] = (VkDescriptorSetLayoutBinding){ 16 + u, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1, VK_SHADER_STAGE_FRAGMENT_BIT, 0 };
    else b[nb++] = (VkDescriptorSetLayoutBinding){ 16, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 16, VK_SHADER_STAGE_FRAGMENT_BIT, 0 };
    VkDescriptorSetLayoutCreateInfo lci = { VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO, 0, 0, nb, b };
    VkDescriptorSetLayout sl; CK(vkCreateDescriptorSetLayout(dev, &lci, 0, &sl));
    VkPipelineLayoutCreateInfo plci = { VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO, 0, 0, 1, &sl };
    VkPipelineLayout pl; CK(vkCreatePipelineLayout(dev, &plci, 0, &pl));
    /* render pass: rt x RGBA8 + D32S8 (first candidate; checked below) */
    VkFormat df = VK_FORMAT_D32_SFLOAT_S8_UINT;
    VkFormatProperties fp; vkGetPhysicalDeviceFormatProperties(pd, df, &fp);
    if (!(fp.optimalTilingFeatures & VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT)) df = VK_FORMAT_D24_UNORM_S8_UINT;
    VkAttachmentDescription att[5]; VkAttachmentReference cr[4];
    for (unsigned i = 0; i <= rt; i++) {
        att[i] = (VkAttachmentDescription){ 0, i < rt ? VK_FORMAT_R8G8B8A8_UNORM : df, VK_SAMPLE_COUNT_1_BIT,
            VK_ATTACHMENT_LOAD_OP_LOAD, VK_ATTACHMENT_STORE_OP_STORE, VK_ATTACHMENT_LOAD_OP_LOAD,
            VK_ATTACHMENT_STORE_OP_STORE, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_GENERAL };
        if (i < rt) cr[i] = (VkAttachmentReference){ i, VK_IMAGE_LAYOUT_GENERAL };
    }
    VkAttachmentReference dr = { rt, VK_IMAGE_LAYOUT_GENERAL };
    VkSubpassDescription sub = { 0, VK_PIPELINE_BIND_POINT_GRAPHICS, 0, 0, rt, cr, 0, &dr };
    VkRenderPassCreateInfo rci = { VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO, 0, 0, rt + 1, att, 1, &sub };
    VkRenderPass rp; CK(vkCreateRenderPass(dev, &rci, 0, &rp));
    VkPipelineShaderStageCreateInfo st[2] = {
        { VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, 0, 0, VK_SHADER_STAGE_VERTEX_BIT, vs, "main" },
        { VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, 0, 0, VK_SHADER_STAGE_FRAGMENT_BIT, fs, "main" } };
    VkVertexInputBindingDescription vbd = { 0, stride, VK_VERTEX_INPUT_RATE_VERTEX };
    VkVertexInputAttributeDescription va[16];
    for (unsigned s = 0; s < slots; s++) va[s] = (VkVertexInputAttributeDescription){ s, 0, VK_FORMAT_R32G32B32A32_SFLOAT, s * 16 };
    VkPipelineVertexInputStateCreateInfo vi = { VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO, 0, 0, 1, &vbd, slots, va };
    static const VkPrimitiveTopology tp[5] = { VK_PRIMITIVE_TOPOLOGY_POINT_LIST, VK_PRIMITIVE_TOPOLOGY_LINE_LIST,
        VK_PRIMITIVE_TOPOLOGY_LINE_STRIP, VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST, VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP };
    VkPipelineInputAssemblyStateCreateInfo ia = { VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO, 0, 0, tp[topo] };
    VkPipelineViewportStateCreateInfo vps = { VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO, 0, 0, 1, 0, 1, 0 };
    VkPipelineRasterizationStateCreateInfo ras = { VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO };
    ras.polygonMode = VK_POLYGON_MODE_FILL; ras.depthBiasEnable = VK_TRUE; ras.lineWidth = 1;
    VkPipelineMultisampleStateCreateInfo ms = { VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO };
    ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
    VkPipelineDepthStencilStateCreateInfo ds = { VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO };
    ds.depthTestEnable = dtest; ds.depthWriteEnable = dtest && dwrite; ds.depthCompareOp = VK_COMPARE_OP_LESS_OR_EQUAL;
    ds.maxDepthBounds = 1;
    VkPipelineColorBlendAttachmentState cba[4];
    for (unsigned r = 0; r < rt; r++) cba[r] = (VkPipelineColorBlendAttachmentState){ blend,
        VK_BLEND_FACTOR_SRC_ALPHA, VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA, VK_BLEND_OP_ADD,
        VK_BLEND_FACTOR_ONE, VK_BLEND_FACTOR_ZERO, VK_BLEND_OP_ADD, 0xF };
    VkPipelineColorBlendStateCreateInfo cb = { VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO };
    cb.attachmentCount = rt; cb.pAttachments = cba;
    VkDynamicState dyn[6] = { VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR, VK_DYNAMIC_STATE_STENCIL_REFERENCE,
        VK_DYNAMIC_STATE_DEPTH_BIAS, VK_DYNAMIC_STATE_BLEND_CONSTANTS, VK_DYNAMIC_STATE_DEPTH_BOUNDS };
    VkPipelineDynamicStateCreateInfo dy = { VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO, 0, 0, 6, dyn };
    VkGraphicsPipelineCreateInfo gci = { VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO };
    gci.flags = noopt ? VK_PIPELINE_CREATE_DISABLE_OPTIMIZATION_BIT : 0;
    gci.stageCount = 2; gci.pStages = st; gci.pVertexInputState = &vi; gci.pInputAssemblyState = &ia;
    gci.pViewportState = &vps; gci.pRasterizationState = &ras; gci.pMultisampleState = &ms;
    gci.pDepthStencilState = &ds; gci.pColorBlendState = &cb; gci.pDynamicState = &dy;
    gci.layout = pl; gci.renderPass = rp;
    printf("creating (rt=%u slots=%u split=%u noopt=%u)...\n", rt, slots, split, noopt); fflush(stdout);
    VkPipeline p; VkResult r = vkCreateGraphicsPipelines(dev, VK_NULL_HANDLE, 1, &gci, 0, &p);
    printf("result %d\n", r);
    return r ? 1 : 0;
}
