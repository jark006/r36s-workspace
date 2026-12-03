#include "r36s_vulkan.hpp"

#include <algorithm>

#define VK_NO_PROTOTYPES
#include <vulkan/vulkan.h>

#include <dlfcn.h>
#include <cstdio>
#include <memory>
#include <new>
#include <cstring>
#include <string_view>

namespace r36s {

#define INSTANCE_FUNCTIONS(X) \
    X(DestroyInstance) X(EnumeratePhysicalDevices) X(GetPhysicalDeviceProperties) \
    X(GetPhysicalDeviceFormatProperties) X(GetPhysicalDeviceQueueFamilyProperties) \
    X(GetPhysicalDeviceMemoryProperties) X(CreateDevice)
#define DEVICE_FUNCTIONS(X) \
    X(DestroyDevice) X(GetDeviceQueue) X(CreateImage) X(DestroyImage) \
    X(GetImageMemoryRequirements) X(CreateBuffer) X(DestroyBuffer) \
    X(GetBufferMemoryRequirements) X(AllocateMemory) X(FreeMemory) \
    X(BindBufferMemory) X(BindImageMemory) X(MapMemory) X(UnmapMemory) \
    X(InvalidateMappedMemoryRanges) X(FlushMappedMemoryRanges) X(CreateImageView) X(DestroyImageView) \
    X(CreateRenderPass) X(DestroyRenderPass) X(CreateFramebuffer) X(DestroyFramebuffer) \
    X(CreatePipelineLayout) X(DestroyPipelineLayout) X(CreateGraphicsPipelines) \
    X(DestroyPipeline) X(CreateShaderModule) X(DestroyShaderModule) \
    X(CreateCommandPool) X(DestroyCommandPool) X(AllocateCommandBuffers) \
    X(BeginCommandBuffer) X(EndCommandBuffer) X(CmdBeginRenderPass) \
    X(CmdBindPipeline) X(CmdDraw) X(CmdEndRenderPass) X(CmdCopyImageToBuffer) \
    X(CmdBindVertexBuffers) X(CmdBindIndexBuffer) \
    X(CmdPushConstants) X(CmdDrawIndexed) \
    X(CmdPipelineBarrier) X(CreateFence) X(DestroyFence) X(ResetFences) \
    X(QueueSubmit) X(WaitForFences) X(DeviceWaitIdle)

struct Buffer {
    VkBuffer handle{};
    VkDeviceMemory memory{};
    void *mapped{};
    VkMemoryPropertyFlags flags{};
};

struct Image {
    VkImage handle{};
    VkDeviceMemory memory{};
    VkImageView view{};
};

struct VulkanOffscreen {
    void *library;
    VkInstance instance;
    VkDevice device;
    VkQueue queue;
    uint32_t queue_family;
    VkPhysicalDeviceMemoryProperties memory;
    VkExtent2D size;
    Image color;
    Image depth;
    Buffer readback;
    Buffer mesh;
    Buffer instances;
    VkFormat depth_format;
    VkDeviceSize index_offset;
    std::size_t index_count;
    std::size_t max_instances;
    VkRenderPass pass;
    VkFramebuffer framebuffer;
    VkPipelineLayout layout;
    VkPipeline pipeline;
    VkCommandPool command_pool;
    VkCommandBuffer command;
    VkFence fence;
    bool in_flight;
#define MEMBER(name) PFN_vk##name name;
    INSTANCE_FUNCTIONS(MEMBER)
    DEVICE_FUNCTIONS(MEMBER)
#undef MEMBER
};

static const VkFormat COLOR_FORMAT = VK_FORMAT_R8G8B8A8_UNORM;

static bool check(VkResult result, const char *operation)
{
    if (result != VK_SUCCESS) {
        fprintf(stderr, "vulkan: %s returned %d\n", operation, result);
    }
    return result == VK_SUCCESS;
}

#define CALL(vk, method, ...) check((vk)->method(__VA_ARGS__), "vk" #method)

static bool load_api(VulkanOffscreen *vk, const char *library, bool use_depth)
{
    const std::string_view path{library};
    const auto slash = path.rfind('/');
    const auto name = slash == std::string_view::npos ? path : path.substr(slash + 1);
    const bool mali = name.starts_with("libmali.") || name.starts_with("libmali-");
    // Unloading this driver after device teardown leaves a mali-hist-dump thread behind.
    const int flags = RTLD_NOW | RTLD_LOCAL | (mali ? RTLD_NODELETE : 0);
    vk->library = dlopen(library, flags);
    if (vk->library == nullptr) {
        fprintf(stderr, "vulkan: %s\n", dlerror());
        return false;
    }
    const auto get = reinterpret_cast<PFN_vkGetInstanceProcAddr>(
        dlsym(vk->library, "vkGetInstanceProcAddr"));
    const PFN_vkCreateInstance create = get == nullptr ? nullptr :
        reinterpret_cast<PFN_vkCreateInstance>(get(VK_NULL_HANDLE, "vkCreateInstance"));
    if (create == nullptr) {
        fprintf(stderr, "vulkan: vkCreateInstance unavailable in %s\n", library);
        return false;
    }
    VkApplicationInfo app{};
    app.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
    app.pApplicationName = use_depth ? "R36S Vulkan 3D" : "R36S Vulkan Test";
    app.apiVersion = VK_API_VERSION_1_0;
    VkInstanceCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    info.pApplicationInfo = &app;
    if (!check(create(&info, nullptr, &vk->instance), "vkCreateInstance")) {
        return false;
    }
#define LOAD(name) \
    vk->name = reinterpret_cast<PFN_vk##name>(get(vk->instance, "vk" #name)); \
    if (vk->name == nullptr) { \
        fprintf(stderr, "vulkan: vk%s unavailable in %s\n", #name, library); \
        return false; \
    }
    INSTANCE_FUNCTIONS(LOAD)
    DEVICE_FUNCTIONS(LOAD)
#undef LOAD
    return true;
}

static bool graphics_queue(VulkanOffscreen *vk, VkPhysicalDevice device, uint32_t *queue)
{
    uint32_t count = 0;
    vk->GetPhysicalDeviceQueueFamilyProperties(device, &count, nullptr);
    const std::unique_ptr<VkQueueFamilyProperties[]> families{new (std::nothrow) VkQueueFamilyProperties[count]};
    if (families == nullptr) {
        return false;
    }
    vk->GetPhysicalDeviceQueueFamilyProperties(device, &count, families.get());
    bool found = false;
    for (uint32_t i = 0; i < count; ++i) {
        if (families[i].queueCount > 0 && (families[i].queueFlags & VK_QUEUE_GRAPHICS_BIT)) {
            *queue = i;
            found = true;
            break;
        }
    }
    return found;
}

static VkFormat depth_format(const VulkanOffscreen &vk, VkPhysicalDevice physical)
{
    for (const VkFormat format : {VK_FORMAT_D16_UNORM, VK_FORMAT_D32_SFLOAT}) {
        VkFormatProperties properties;
        vk.GetPhysicalDeviceFormatProperties(physical, format, &properties);
        if (properties.optimalTilingFeatures & VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT) {
            return format;
        }
    }
    return VK_FORMAT_UNDEFINED;
}

static bool open_device(VulkanOffscreen *vk, const char *library, bool use_depth)
{
    uint32_t count = 0;
    if (!CALL(vk, EnumeratePhysicalDevices, vk->instance, &count, nullptr) || count == 0) {
        fprintf(stderr, "vulkan: no physical device from %s\n", library);
        return false;
    }
    const std::unique_ptr<VkPhysicalDevice[]> devices{new (std::nothrow) VkPhysicalDevice[count]};
    if (devices == nullptr) {
        return false;
    }
    VkPhysicalDevice physical = VK_NULL_HANDLE;
    VkPhysicalDeviceProperties properties {};
    if (CALL(vk, EnumeratePhysicalDevices, vk->instance, &count, devices.get())) {
        for (uint32_t i = 0; i < count; ++i) {
            VkPhysicalDeviceProperties candidate;
            VkFormatProperties format;
            uint32_t queue;
            vk->GetPhysicalDeviceProperties(devices[i], &candidate);
            vk->GetPhysicalDeviceFormatProperties(devices[i], COLOR_FORMAT, &format);
            if (physical != VK_NULL_HANDLE &&
                (properties.deviceType != VK_PHYSICAL_DEVICE_TYPE_CPU ||
                 candidate.deviceType == VK_PHYSICAL_DEVICE_TYPE_CPU)) {
                continue;
            }
            const VkFormat depth = use_depth ? depth_format(*vk, devices[i]) : VK_FORMAT_UNDEFINED;
            if ((format.optimalTilingFeatures & VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BIT) &&
                (!use_depth || depth != VK_FORMAT_UNDEFINED) &&
                graphics_queue(vk, devices[i], &queue)) {
                physical = devices[i];
                properties = candidate;
                vk->queue_family = queue;
                vk->depth_format = depth;
            }
        }
    }
    if (physical == VK_NULL_HANDLE) {
        fprintf(stderr, "vulkan: no suitable %sgraphics device from %s\n",
                use_depth ? "RGBA8 + depth " : "RGBA8 ", library);
        return false;
    }

    const float priority = 1.0f;
    VkDeviceQueueCreateInfo queue{};
    queue.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
    queue.queueFamilyIndex = vk->queue_family;
    queue.queueCount = 1;
    queue.pQueuePriorities = &priority;
    VkDeviceCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
    info.queueCreateInfoCount = 1;
    info.pQueueCreateInfos = &queue;
    if (!CALL(vk, CreateDevice, physical, &info, nullptr, &vk->device)) {
        return false;
    }
    vk->GetDeviceQueue(vk->device, vk->queue_family, 0, &vk->queue);
    vk->GetPhysicalDeviceMemoryProperties(physical, &vk->memory);
    printf("vulkan: %s | %s | vendor 0x%04x | Vulkan %u.%u.%u | %ux%u\n",
           library, properties.deviceName, static_cast<unsigned>(properties.vendorID),
           VK_VERSION_MAJOR(properties.apiVersion), VK_VERSION_MINOR(properties.apiVersion),
           VK_VERSION_PATCH(properties.apiVersion), vk->size.width, vk->size.height);
    return true;
}

static bool allocate(VulkanOffscreen *vk, VkMemoryRequirements requirements,
                     VkMemoryPropertyFlags required, VkMemoryPropertyFlags preferred,
                     VkDeviceMemory &memory, VkMemoryPropertyFlags *selected = nullptr)
{
    uint32_t type = UINT32_MAX;
    for (uint32_t i = 0; i < vk->memory.memoryTypeCount; ++i) {
        const VkMemoryPropertyFlags flags = vk->memory.memoryTypes[i].propertyFlags;
        if (!(requirements.memoryTypeBits & (1u << i)) || (flags & required) != required) {
            continue;
        }
        if (type == UINT32_MAX || (flags & preferred) == preferred) {
            type = i;
        }
        if ((flags & preferred) == preferred) {
            break;
        }
    }
    if (type == UINT32_MAX) {
        fprintf(stderr, "vulkan: no suitable memory type\n");
        return false;
    }
    if (selected) {
        *selected = vk->memory.memoryTypes[type].propertyFlags;
    }
    VkMemoryAllocateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    info.allocationSize = requirements.size;
    info.memoryTypeIndex = type;
    return CALL(vk, AllocateMemory, vk->device, &info, nullptr, &memory);
}

static bool create_attachment(VulkanOffscreen *vk, Image &target, VkFormat format,
                              VkImageUsageFlags usage, VkImageAspectFlags aspect)
{
    VkImageCreateInfo image{};
    image.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    image.imageType = VK_IMAGE_TYPE_2D;
    image.format = format;
    image.extent = {vk->size.width, vk->size.height, 1};
    image.mipLevels = 1;
    image.arrayLayers = 1;
    image.samples = VK_SAMPLE_COUNT_1_BIT;
    image.tiling = VK_IMAGE_TILING_OPTIMAL;
    image.usage = usage;
    image.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    image.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    if (!CALL(vk, CreateImage, vk->device, &image, nullptr, &target.handle)) {
        return false;
    }
    VkMemoryRequirements requirements;
    vk->GetImageMemoryRequirements(vk->device, target.handle, &requirements);
    if (!allocate(vk, requirements, 0, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, target.memory) ||
        !CALL(vk, BindImageMemory, vk->device, target.handle, target.memory, 0)) {
        return false;
    }
    VkImageViewCreateInfo view{};
    view.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    view.image = target.handle;
    view.viewType = VK_IMAGE_VIEW_TYPE_2D;
    view.format = format;
    view.subresourceRange = {aspect, 0, 1, 0, 1};
    return CALL(vk, CreateImageView, vk->device, &view, nullptr, &target.view);
}

static bool create_mapped_buffer(VulkanOffscreen *vk, Buffer &target, VkDeviceSize size,
                                 VkBufferUsageFlags usage, VkMemoryPropertyFlags preferred)
{
    VkBufferCreateInfo buffer{};
    buffer.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    buffer.size = size;
    buffer.usage = usage;
    buffer.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    if (!CALL(vk, CreateBuffer, vk->device, &buffer, nullptr, &target.handle)) {
        return false;
    }
    VkMemoryRequirements requirements;
    vk->GetBufferMemoryRequirements(vk->device, target.handle, &requirements);
    return allocate(vk, requirements, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT,
                    preferred, target.memory, &target.flags) &&
        CALL(vk, BindBufferMemory, vk->device, target.handle, target.memory, 0) &&
        CALL(vk, MapMemory, vk->device, target.memory, 0, VK_WHOLE_SIZE, 0, &target.mapped);
}

static bool create_buffers(VulkanOffscreen *vk, bool prefer_coherent)
{
    /* Prioritize CPU reads of the whole frame. Non-coherent memory is
     * invalidated explicitly after the copy completes. */
    const VkMemoryPropertyFlags preferred = prefer_coherent ?
        VK_MEMORY_PROPERTY_HOST_COHERENT_BIT : VK_MEMORY_PROPERTY_HOST_CACHED_BIT;
    return create_attachment(vk, vk->color, COLOR_FORMAT,
                             VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT,
                             VK_IMAGE_ASPECT_COLOR_BIT) &&
        (vk->depth_format == VK_FORMAT_UNDEFINED ||
         create_attachment(vk, vk->depth, vk->depth_format,
                           VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT, VK_IMAGE_ASPECT_DEPTH_BIT)) &&
        create_mapped_buffer(vk, vk->readback, VkDeviceSize{vk->size.width} * vk->size.height * 4,
                             VK_BUFFER_USAGE_TRANSFER_DST_BIT, preferred);
}

static VkMappedMemoryRange mapped_range(const Buffer &buffer)
{
    VkMappedMemoryRange range{};
    range.sType = VK_STRUCTURE_TYPE_MAPPED_MEMORY_RANGE;
    range.memory = buffer.memory;
    range.size = VK_WHOLE_SIZE;
    return range;
}

static bool flush(VulkanOffscreen *vk, const Buffer &buffer)
{
    if (buffer.flags & VK_MEMORY_PROPERTY_HOST_COHERENT_BIT) {
        return true;
    }
    const auto range = mapped_range(buffer);
    return CALL(vk, FlushMappedMemoryRanges, vk->device, 1, &range);
}

static bool upload_geometry(VulkanOffscreen *vk, const VulkanGeometry &geometry)
{
    vk->index_offset = geometry.vertices.size_bytes();
    vk->index_count = geometry.indices.size();
    vk->max_instances = geometry.max_instances;
    if (!create_mapped_buffer(vk, vk->mesh, vk->index_offset + geometry.indices.size_bytes(),
                              VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT,
                              VK_MEMORY_PROPERTY_HOST_COHERENT_BIT) ||
        !create_mapped_buffer(vk, vk->instances, vk->max_instances * sizeof(VulkanInstance),
                              VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, VK_MEMORY_PROPERTY_HOST_COHERENT_BIT)) {
        return false;
    }
    std::memcpy(vk->mesh.mapped, geometry.vertices.data(), geometry.vertices.size_bytes());
    std::memcpy(static_cast<std::byte *>(vk->mesh.mapped) + vk->index_offset,
                geometry.indices.data(), geometry.indices.size_bytes());
    return flush(vk, vk->mesh);
}

static bool create_pass(VulkanOffscreen *vk)
{
    const bool use_depth = vk->depth_format != VK_FORMAT_UNDEFINED;
    VkAttachmentDescription color{};
    color.format = COLOR_FORMAT;
    color.samples = VK_SAMPLE_COUNT_1_BIT;
    color.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    color.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    color.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    color.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    color.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    color.finalLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    VkAttachmentDescription depth = color;
    depth.format = vk->depth_format;
    depth.storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    depth.finalLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
    const VkAttachmentDescription attachments[]{color, depth};
    const VkAttachmentReference attachment = {0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
    const VkAttachmentReference depth_attachment = {1, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL};
    VkSubpassDescription subpass{};
    subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    subpass.colorAttachmentCount = 1;
    subpass.pColorAttachments = &attachment;
    subpass.pDepthStencilAttachment = use_depth ? &depth_attachment : nullptr;
    VkSubpassDependency color_to_copy{};
    color_to_copy.srcSubpass = 0;
    color_to_copy.dstSubpass = VK_SUBPASS_EXTERNAL;
    color_to_copy.srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    color_to_copy.dstStageMask = VK_PIPELINE_STAGE_TRANSFER_BIT;
    color_to_copy.srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
    color_to_copy.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
    VkRenderPassCreateInfo pass{};
    pass.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
    pass.attachmentCount = use_depth ? 2 : 1;
    pass.pAttachments = attachments;
    pass.subpassCount = 1;
    pass.pSubpasses = &subpass;
    pass.dependencyCount = 1;
    pass.pDependencies = &color_to_copy;
    if (!CALL(vk, CreateRenderPass, vk->device, &pass, nullptr, &vk->pass)) {
        return false;
    }
    VkFramebufferCreateInfo framebuffer{};
    framebuffer.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
    framebuffer.renderPass = vk->pass;
    const VkImageView views[]{vk->color.view, vk->depth.view};
    framebuffer.attachmentCount = pass.attachmentCount;
    framebuffer.pAttachments = views;
    framebuffer.width = vk->size.width;
    framebuffer.height = vk->size.height;
    framebuffer.layers = 1;
    return CALL(vk, CreateFramebuffer, vk->device, &framebuffer, nullptr, &vk->framebuffer);
}

static VkShaderModule load_shader(VulkanOffscreen *vk, const char *name)
{
    char *base = SDL_GetBasePath();
    char path[4096];
    const int length = base == nullptr ? -1 : snprintf(path, sizeof(path), "%s%s", base, name);
    SDL_free(base);
    size_t size = 0;
    const std::unique_ptr<Uint32, decltype(&SDL_free)> code{
        length > 0 && static_cast<size_t>(length) < sizeof(path)
            ? static_cast<Uint32 *>(SDL_LoadFile(path, &size)) : nullptr,
        SDL_free};
    VkShaderModule shader = VK_NULL_HANDLE;
    if (code == nullptr || size < 20 || size % sizeof(*code) != 0 || *code != 0x07230203) {
        fprintf(stderr, "vulkan: invalid SPIR-V asset %s\n", name);
    } else {
        VkShaderModuleCreateInfo info{};
        info.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
        info.codeSize = size;
        info.pCode = code.get();
        if (!CALL(vk, CreateShaderModule, vk->device, &info, nullptr, &shader)) {
            shader = VK_NULL_HANDLE;
        }
    }
    return shader;
}

static bool create_pipeline(VulkanOffscreen *vk, const VulkanGeometry *geometry)
{
    const VkPushConstantRange camera{VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
                                      0, 32 * sizeof(float)};
    VkPipelineLayoutCreateInfo layout{};
    layout.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    if (geometry) {
        layout.pushConstantRangeCount = 1;
        layout.pPushConstantRanges = &camera;
    }
    if (!CALL(vk, CreatePipelineLayout, vk->device, &layout, nullptr, &vk->layout)) {
        return false;
    }
    const VkShaderModule vertex = load_shader(vk, geometry ? geometry->vertex_shader : "triangle.vert.spv");
    const VkShaderModule fragment = load_shader(vk, geometry ? geometry->fragment_shader : "triangle.frag.spv");
    VkPipelineShaderStageCreateInfo stages[2]{};
    stages[0].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
    stages[0].module = vertex;
    stages[0].pName = "main";
    stages[1] = stages[0];
    stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
    stages[1].module = fragment;
    VkPipelineVertexInputStateCreateInfo input{};
    input.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
    const VkVertexInputBindingDescription bindings[]{
        {0, sizeof(VulkanVertex), VK_VERTEX_INPUT_RATE_VERTEX},
        {1, sizeof(VulkanInstance), VK_VERTEX_INPUT_RATE_INSTANCE},
    };
    const VkVertexInputAttributeDescription attributes[]{
        {0, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(VulkanVertex, position)},
        {1, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(VulkanVertex, normal)},
        {2, 1, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(VulkanInstance, position)},
        {3, 1, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(VulkanInstance, scale)},
        {4, 1, VK_FORMAT_R32G32B32_SFLOAT, offsetof(VulkanInstance, color)},
    };
    static_assert(offsetof(VulkanInstance, yaw) == offsetof(VulkanInstance, position) + 3 * sizeof(float));
    static_assert(offsetof(VulkanInstance, emission) == offsetof(VulkanInstance, scale) + 3 * sizeof(float));
    if (geometry) {
        input.vertexBindingDescriptionCount = std::size(bindings);
        input.pVertexBindingDescriptions = bindings;
        input.vertexAttributeDescriptionCount = std::size(attributes);
        input.pVertexAttributeDescriptions = attributes;
    }
    VkPipelineInputAssemblyStateCreateInfo assembly{};
    assembly.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
    assembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    const VkViewport viewport = {0, 0, static_cast<float>(vk->size.width), static_cast<float>(vk->size.height), 0, 1};
    const VkRect2D scissor = {{0, 0}, vk->size};
    VkPipelineViewportStateCreateInfo view{};
    view.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
    view.viewportCount = 1;
    view.pViewports = &viewport;
    view.scissorCount = 1;
    view.pScissors = &scissor;
    VkPipelineRasterizationStateCreateInfo raster{};
    raster.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
    raster.polygonMode = VK_POLYGON_MODE_FILL;
    raster.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
    raster.lineWidth = 1.0f;
    VkPipelineMultisampleStateCreateInfo samples{};
    samples.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
    samples.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
    VkPipelineDepthStencilStateCreateInfo depth{};
    depth.sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO;
    depth.depthTestEnable = VK_TRUE;
    depth.depthWriteEnable = VK_TRUE;
    depth.depthCompareOp = VK_COMPARE_OP_LESS;
    VkPipelineColorBlendAttachmentState color{};
    color.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
    VkPipelineColorBlendStateCreateInfo blend{};
    blend.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
    blend.attachmentCount = 1;
    blend.pAttachments = &color;
    VkGraphicsPipelineCreateInfo pipeline{};
    pipeline.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
    pipeline.stageCount = 2;
    pipeline.pStages = stages;
    pipeline.pVertexInputState = &input;
    pipeline.pInputAssemblyState = &assembly;
    pipeline.pViewportState = &view;
    pipeline.pRasterizationState = &raster;
    pipeline.pMultisampleState = &samples;
    pipeline.pDepthStencilState = geometry ? &depth : nullptr;
    pipeline.pColorBlendState = &blend;
    pipeline.layout = vk->layout;
    pipeline.renderPass = vk->pass;
    const bool ok = vertex != VK_NULL_HANDLE && fragment != VK_NULL_HANDLE &&
        CALL(vk, CreateGraphicsPipelines, vk->device, VK_NULL_HANDLE, 1, &pipeline, nullptr, &vk->pipeline);
    if (vertex != VK_NULL_HANDLE) vk->DestroyShaderModule(vk->device, vertex, nullptr);
    if (fragment != VK_NULL_HANDLE) vk->DestroyShaderModule(vk->device, fragment, nullptr);
    return ok;
}

static bool create_commands(VulkanOffscreen *vk, bool dynamic)
{
    VkCommandPoolCreateInfo pool{};
    pool.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    pool.queueFamilyIndex = vk->queue_family;
    pool.flags = dynamic ? VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT : 0;
    if (!CALL(vk, CreateCommandPool, vk->device, &pool, nullptr, &vk->command_pool)) {
        return false;
    }
    VkCommandBufferAllocateInfo allocate_command{};
    allocate_command.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    allocate_command.commandPool = vk->command_pool;
    allocate_command.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    allocate_command.commandBufferCount = 1;
    VkFenceCreateInfo fence{};
    fence.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    return CALL(vk, AllocateCommandBuffers, vk->device, &allocate_command, &vk->command) &&
        CALL(vk, CreateFence, vk->device, &fence, nullptr, &vk->fence);
}

static bool record_frame(VulkanOffscreen *vk, const VulkanFrame *frame)
{
    VkCommandBufferBeginInfo begin{};
    begin.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    if (frame) {
        begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    }
    // The dynamic command pool permits BeginCommandBuffer to reset the previous recording.
    if (!CALL(vk, BeginCommandBuffer, vk->command, &begin)) {
        return false;
    }
    const auto color = frame ? frame->clear_color : std::array{0.04f, 0.06f, 0.10f, 1.0f};
    const VkClearValue clear[]{
        {.color = {.float32 = {color[0], color[1], color[2], color[3]}}},
        {.depthStencil = {1.0f, 0}},
    };
    VkRenderPassBeginInfo pass{};
    pass.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
    pass.renderPass = vk->pass;
    pass.framebuffer = vk->framebuffer;
    pass.renderArea = {{0, 0}, vk->size};
    pass.clearValueCount = frame ? 2 : 1;
    pass.pClearValues = clear;
    vk->CmdBeginRenderPass(vk->command, &pass, VK_SUBPASS_CONTENTS_INLINE);
    vk->CmdBindPipeline(vk->command, VK_PIPELINE_BIND_POINT_GRAPHICS, vk->pipeline);
    if (frame) {
        const VkBuffer buffers[]{vk->mesh.handle, vk->instances.handle};
        const VkDeviceSize offsets[]{0, 0};
        vk->CmdBindVertexBuffers(vk->command, 0, std::size(buffers), buffers, offsets);
        vk->CmdBindIndexBuffer(vk->command, vk->mesh.handle, vk->index_offset, VK_INDEX_TYPE_UINT16);
        std::array<float, 32> constants{};
        std::ranges::copy(frame->view_projection.m, constants.begin());
        std::ranges::copy(frame->lighting, constants.begin() + 16);
        vk->CmdPushConstants(vk->command, vk->layout,
                             VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0,
                             constants.size() * sizeof(float), constants.data());
        std::uint32_t first_instance = 0;
        for (const auto &batch : frame->batches) {
            if (batch.instance_count != 0) {
                vk->CmdDrawIndexed(vk->command, batch.index_count, batch.instance_count,
                                   batch.first_index, 0, first_instance);
            }
            first_instance += batch.instance_count;
        }
    } else {
        vk->CmdDraw(vk->command, 3, 1, 0, 0);
    }
    vk->CmdEndRenderPass(vk->command);
    VkBufferImageCopy copy{};
    copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    copy.imageExtent = {vk->size.width, vk->size.height, 1};
    vk->CmdCopyImageToBuffer(vk->command, vk->color.handle, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                             vk->readback.handle, 1, &copy);
    VkBufferMemoryBarrier host_read{};
    host_read.sType = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER;
    host_read.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    host_read.dstAccessMask = VK_ACCESS_HOST_READ_BIT;
    host_read.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    host_read.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    host_read.buffer = vk->readback.handle;
    host_read.size = VK_WHOLE_SIZE;
    vk->CmdPipelineBarrier(vk->command, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT,
                           0, 0, nullptr, 1, &host_read, 0, nullptr);
    return CALL(vk, EndCommandBuffer, vk->command);
}

static VulkanHandle open(const char *library, int width, int height, bool prefer_coherent,
                         const VulkanGeometry *geometry)
{
    VulkanHandle resource{new (std::nothrow) VulkanOffscreen{}};
    auto *vk = resource.get();
    if (vk == nullptr) {
        return nullptr;
    }
    vk->size = VkExtent2D{static_cast<uint32_t>(width), static_cast<uint32_t>(height)};
    const bool dynamic = geometry != nullptr;
    if (!load_api(vk, library, dynamic) || !open_device(vk, library, dynamic) ||
        !create_buffers(vk, prefer_coherent) || !create_pass(vk) || !create_pipeline(vk, geometry) ||
        !create_commands(vk, dynamic) ||
        (dynamic ? !upload_geometry(vk, *geometry) : !record_frame(vk, nullptr))) {
        return nullptr;
    }
    printf("readback memory: cached=%d coherent=%d\n",
           (vk->readback.flags & VK_MEMORY_PROPERTY_HOST_CACHED_BIT) != 0,
           (vk->readback.flags & VK_MEMORY_PROPERTY_HOST_COHERENT_BIT) != 0);
    return resource;
}

const char *vulkan_library()
{
    if (const char *library = env_string("R36S_VULKAN_LIBRARY")) {
        return library;
    }
#ifdef R36S_TARGET
    return "libmali.so";
#else
    return "libvulkan.so.1";
#endif
}

VulkanHandle vulkan_open(const char *library, int width, int height, bool prefer_coherent)
{
    return open(library, width, height, prefer_coherent, nullptr);
}

VulkanHandle vulkan_open(const char *library, int width, int height, const VulkanGeometry &geometry)
{
    if (geometry.vertices.empty() || geometry.indices.empty() || geometry.max_instances == 0) {
        fprintf(stderr, "vulkan: empty geometry or instance capacity\n");
        return nullptr;
    }
    return open(library, width, height, false, &geometry);
}

static const uint8_t *submit_frame(VulkanOffscreen *vk)
{
    VkSubmitInfo submit{};
    submit.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submit.commandBufferCount = 1;
    submit.pCommandBuffers = &vk->command;
    if (!CALL(vk, ResetFences, vk->device, 1, &vk->fence) ||
        !CALL(vk, QueueSubmit, vk->queue, 1, &submit, vk->fence)) {
        return nullptr;
    }
    vk->in_flight = true;
    if (!CALL(vk, WaitForFences, vk->device, 1, &vk->fence, VK_TRUE, UINT64_C(5000000000))) {
        return nullptr;
    }
    vk->in_flight = false;
    if (!(vk->readback.flags & VK_MEMORY_PROPERTY_HOST_COHERENT_BIT)) {
        const auto range = mapped_range(vk->readback);
        if (!CALL(vk, InvalidateMappedMemoryRanges, vk->device, 1, &range)) {
            return nullptr;
        }
    }
    return static_cast<const uint8_t *>(vk->readback.mapped);
}

const uint8_t *vulkan_draw(VulkanOffscreen &vk)
{
    return vk.max_instances == 0 && !vk.in_flight ? submit_frame(&vk) : nullptr;
}

const uint8_t *vulkan_draw(VulkanOffscreen &vk, const VulkanFrame &frame)
{
    if (vk.max_instances == 0 || vk.in_flight || frame.instances.size() > vk.max_instances) {
        return nullptr;
    }
    std::size_t instances = 0;
    for (const auto &batch : frame.batches) {
        if (batch.first_index > vk.index_count || batch.index_count > vk.index_count - batch.first_index ||
            batch.instance_count > frame.instances.size() - instances) {
            return nullptr;
        }
        instances += batch.instance_count;
    }
    if (instances != frame.instances.size()) {
        return nullptr;
    }
    if (instances != 0) {
        std::memcpy(vk.instances.mapped, frame.instances.data(), frame.instances.size_bytes());
        if (!flush(&vk, vk.instances)) {
            return nullptr;
        }
    }
    return record_frame(&vk, &frame) ? submit_frame(&vk) : nullptr;
}

void VulkanDeleter::operator()(VulkanOffscreen *vk) const
{
    if (vk == nullptr) {
        return;
    }
    if (vk->device != VK_NULL_HANDLE) {
        VkDevice device = vk->device;
        if (vk->in_flight) vk->DeviceWaitIdle(device);
        if (vk->fence) vk->DestroyFence(device, vk->fence, nullptr);
        if (vk->command_pool) vk->DestroyCommandPool(device, vk->command_pool, nullptr);
        if (vk->pipeline) vk->DestroyPipeline(device, vk->pipeline, nullptr);
        if (vk->layout) vk->DestroyPipelineLayout(device, vk->layout, nullptr);
        if (vk->framebuffer) vk->DestroyFramebuffer(device, vk->framebuffer, nullptr);
        if (vk->pass) vk->DestroyRenderPass(device, vk->pass, nullptr);
        for (const Image *image : {&vk->depth, &vk->color}) {
            if (image->view) vk->DestroyImageView(device, image->view, nullptr);
            if (image->handle) vk->DestroyImage(device, image->handle, nullptr);
            if (image->memory) vk->FreeMemory(device, image->memory, nullptr);
        }
        for (const Buffer *buffer : {&vk->instances, &vk->mesh, &vk->readback}) {
            if (buffer->mapped) vk->UnmapMemory(device, buffer->memory);
            if (buffer->handle) vk->DestroyBuffer(device, buffer->handle, nullptr);
            if (buffer->memory) vk->FreeMemory(device, buffer->memory, nullptr);
        }
        vk->DestroyDevice(device, nullptr);
    }
    if (vk->instance != VK_NULL_HANDLE && vk->DestroyInstance != nullptr) {
        vk->DestroyInstance(vk->instance, nullptr);
    }
    if (vk->library != nullptr) dlclose(vk->library);
    delete vk;
}

} // namespace r36s
