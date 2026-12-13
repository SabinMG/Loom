#include "VulkanContext.hpp"

#include <SDL3/SDL_vulkan.h>

#include <cstdio>
#include <cstring>

namespace {

void imageBarrier(VkCommandBuffer cmd, VkImage image, VkImageLayout from, VkImageLayout to, VkPipelineStageFlags2 srcStage,
                  VkAccessFlags2 srcAccess, VkPipelineStageFlags2 dstStage, VkAccessFlags2 dstAccess) {
    VkImageMemoryBarrier2 b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
    b.srcStageMask = srcStage;
    b.srcAccessMask = srcAccess;
    b.dstStageMask = dstStage;
    b.dstAccessMask = dstAccess;
    b.oldLayout = from;
    b.newLayout = to;
    b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image = image;
    b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    VkDependencyInfo dep{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
    dep.imageMemoryBarrierCount = 1;
    dep.pImageMemoryBarriers = &b;
    vkCmdPipelineBarrier2(cmd, &dep);
}

} // namespace

VKAPI_ATTR VkBool32 VKAPI_CALL VulkanContext::debugCallback(VkDebugUtilsMessageSeverityFlagBitsEXT severity,
                                                            VkDebugUtilsMessageTypeFlagsEXT, const VkDebugUtilsMessengerCallbackDataEXT* data,
                                                            void* user) {
    if (severity >= VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT) {
        std::fprintf(stderr, "[vulkan] %s\n", data->pMessage);
        if (severity >= VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT) ++static_cast<VulkanContext*>(user)->m_validationErrors;
    }
    return VK_FALSE;
}

bool VulkanContext::init(SDL_Window* window, const Options& options, std::string& error) {
    m_window = window;
    m_options = options;

    Uint32 extCount = 0;
    const char* const* exts = SDL_Vulkan_GetInstanceExtensions(&extCount);
    if (!exts) {
        error = std::string("SDL_Vulkan_GetInstanceExtensions: ") + SDL_GetError();
        return false;
    }
    vkb::InstanceBuilder ib;
    ib.set_app_name("Loom Vulkan host").require_api_version(1, 3, 0).enable_extensions(extCount, exts);
    if (options.validation)
        ib.request_validation_layers(true).set_debug_callback(&VulkanContext::debugCallback).set_debug_callback_user_data_pointer(this);
    auto inst = ib.build();
    if (!inst) {
        error = "instance: " + inst.error().message();
        return false;
    }
    m_instance = inst.value();

    if (!SDL_Vulkan_CreateSurface(window, m_instance.instance, nullptr, &m_surface)) {
        error = std::string("SDL_Vulkan_CreateSurface: ") + SDL_GetError();
        return false;
    }

    VkPhysicalDeviceVulkan13Features f13{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES};
    f13.dynamicRendering = VK_TRUE; // required by Loom::vulkan
    f13.synchronization2 = VK_TRUE; // used by this sample's barriers
    vkb::PhysicalDeviceSelector selector{m_instance};
    selector.set_minimum_version(1, 3).set_required_features_13(f13).set_surface(m_surface);
    selector.prefer_gpu_device_type(options.preferCpu ? vkb::PreferredDeviceType::cpu : vkb::PreferredDeviceType::discrete);
    auto phys = selector.select();
    if (!phys) {
        error = "physical device: " + phys.error().message();
        return false;
    }
    m_deviceName = phys.value().properties.deviceName;
    auto dev = vkb::DeviceBuilder{phys.value()}.build();
    if (!dev) {
        error = "device: " + dev.error().message();
        return false;
    }
    m_device = dev.value();
    auto queue = m_device.get_queue(vkb::QueueType::graphics);
    auto family = m_device.get_queue_index(vkb::QueueType::graphics);
    if (!queue || !family) {
        error = "no graphics queue";
        return false;
    }
    m_queue = queue.value();
    m_queueFamily = family.value();
    VkBool32 canPresent = VK_FALSE;
    vkGetPhysicalDeviceSurfaceSupportKHR(physicalDevice(), m_queueFamily, m_surface, &canPresent);
    if (!canPresent) {
        error = "the graphics queue cannot present to this surface";
        return false;
    }

    for (Frame& f : m_frames) {
        VkCommandPoolCreateInfo cp{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
        cp.queueFamilyIndex = m_queueFamily;
        vkCreateCommandPool(device(), &cp, nullptr, &f.pool);
        VkCommandBufferAllocateInfo ai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
        ai.commandPool = f.pool;
        ai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        ai.commandBufferCount = 1;
        vkAllocateCommandBuffers(device(), &ai, &f.cmd);
        VkFenceCreateInfo fi{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
        fi.flags = VK_FENCE_CREATE_SIGNALED_BIT;
        vkCreateFence(device(), &fi, nullptr, &f.fence);
        VkSemaphoreCreateInfo si{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
        vkCreateSemaphore(device(), &si, nullptr, &f.imageAvailable);
    }
    if (!createSwapchain(error)) return false;
    m_initialised = true;
    return true;
}

bool VulkanContext::createSwapchain(std::string& error) {
    int w = 0, h = 0;
    SDL_GetWindowSizeInPixels(m_window, &w, &h);
    vkb::SwapchainBuilder sb{m_device};
    sb.set_desired_format({VK_FORMAT_B8G8R8A8_UNORM, VK_COLOR_SPACE_SRGB_NONLINEAR_KHR}) // UNORM: UI blends in sRGB space
        .set_desired_present_mode(m_options.vsync ? VK_PRESENT_MODE_FIFO_KHR : VK_PRESENT_MODE_MAILBOX_KHR)
        .set_desired_extent(static_cast<std::uint32_t>(w), static_cast<std::uint32_t>(h))
        .add_image_usage_flags(VK_IMAGE_USAGE_TRANSFER_SRC_BIT); // for --capture
    if (m_swapchain.swapchain) sb.set_old_swapchain(m_swapchain);
    auto sc = sb.build();
    if (!sc) {
        error = "swapchain: " + sc.error().message();
        return false;
    }
    destroySwapchainViews();
    vkb::destroy_swapchain(m_swapchain);
    m_swapchain = sc.value();
    m_images = m_swapchain.get_images().value();
    m_views = m_swapchain.get_image_views().value();
    m_renderFinished.resize(m_images.size());
    for (VkSemaphore& s : m_renderFinished) {
        VkSemaphoreCreateInfo si{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
        vkCreateSemaphore(device(), &si, nullptr, &s);
    }
    return true;
}

void VulkanContext::destroySwapchainViews() {
    for (VkSemaphore s : m_renderFinished) vkDestroySemaphore(device(), s, nullptr);
    m_renderFinished.clear();
    if (!m_views.empty()) m_swapchain.destroy_image_views(m_views);
    m_views.clear();
    m_images.clear();
}

void VulkanContext::recreateSwapchain() {
    int w = 0, h = 0;
    SDL_GetWindowSizeInPixels(m_window, &w, &h);
    if (w == 0 || h == 0) return; // minimised: try again later
    vkDeviceWaitIdle(device());
    std::string error;
    if (!createSwapchain(error)) std::fprintf(stderr, "%s\n", error.c_str());
    m_resizeRequested = false;
}

VkCommandBuffer VulkanContext::beginFrame() {
    int w = 0, h = 0;
    SDL_GetWindowSizeInPixels(m_window, &w, &h);
    if (w == 0 || h == 0) return VK_NULL_HANDLE;
    if (m_resizeRequested || static_cast<std::uint32_t>(w) != m_swapchain.extent.width ||
        static_cast<std::uint32_t>(h) != m_swapchain.extent.height)
        recreateSwapchain();

    Frame& f = m_frames[frameIndex()];
    vkWaitForFences(device(), 1, &f.fence, VK_TRUE, UINT64_MAX);
    const VkResult r = vkAcquireNextImageKHR(device(), m_swapchain.swapchain, UINT64_MAX, f.imageAvailable, VK_NULL_HANDLE, &m_imageIndex);
    if (r == VK_ERROR_OUT_OF_DATE_KHR) {
        recreateSwapchain();
        return VK_NULL_HANDLE;
    }
    if (r != VK_SUCCESS && r != VK_SUBOPTIMAL_KHR) return VK_NULL_HANDLE;
    if (r == VK_SUBOPTIMAL_KHR) m_resizeRequested = true;
    vkResetFences(device(), 1, &f.fence);
    vkResetCommandPool(device(), f.pool, 0);
    VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    vkBeginCommandBuffer(f.cmd, &bi);
    return f.cmd;
}

void VulkanContext::beginRendering(VkCommandBuffer cmd, const float clear[4]) {
    imageBarrier(cmd, m_images[m_imageIndex], VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                 VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, 0, VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                 VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT);
    VkRenderingAttachmentInfo color{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    color.imageView = m_views[m_imageIndex];
    color.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    color.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    color.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    std::memcpy(color.clearValue.color.float32, clear, sizeof(float) * 4);
    VkRenderingInfo ri{VK_STRUCTURE_TYPE_RENDERING_INFO};
    ri.renderArea = {{0, 0}, m_swapchain.extent};
    ri.layerCount = 1;
    ri.colorAttachmentCount = 1;
    ri.pColorAttachments = &color;
    vkCmdBeginRendering(cmd, &ri);
}

void VulkanContext::endRendering(VkCommandBuffer cmd) {
    vkCmdEndRendering(cmd);
    VkImage image = m_images[m_imageIndex];
    if (!m_captureThisFrame) {
        imageBarrier(cmd, image, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR,
                     VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT, VK_PIPELINE_STAGE_2_NONE, 0);
        return;
    }
    // Capture: copy the image into a host-visible buffer before presenting it.
    const VkExtent2D e = m_swapchain.extent;
    const VkDeviceSize bytes = VkDeviceSize{e.width} * e.height * 4;
    if (m_captureBuffer && m_captureBytes != bytes) { // window was resized since the last capture
        vkDestroyBuffer(device(), m_captureBuffer, nullptr);
        vkFreeMemory(device(), m_captureMemory, nullptr);
        m_captureBuffer = VK_NULL_HANDLE;
        m_captureMemory = VK_NULL_HANDLE;
    }
    if (!m_captureBuffer) {
        m_captureBytes = bytes;
        VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
        bi.size = bytes;
        bi.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT;
        vkCreateBuffer(device(), &bi, nullptr, &m_captureBuffer);
        VkMemoryRequirements req;
        vkGetBufferMemoryRequirements(device(), m_captureBuffer, &req);
        VkPhysicalDeviceMemoryProperties props;
        vkGetPhysicalDeviceMemoryProperties(physicalDevice(), &props);
        std::uint32_t type = 0;
        const VkMemoryPropertyFlags want = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
        for (std::uint32_t i = 0; i < props.memoryTypeCount; ++i)
            if ((req.memoryTypeBits & (1u << i)) && (props.memoryTypes[i].propertyFlags & want) == want) {
                type = i;
                break;
            }
        VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
        ai.allocationSize = req.size;
        ai.memoryTypeIndex = type;
        vkAllocateMemory(device(), &ai, nullptr, &m_captureMemory);
        vkBindBufferMemory(device(), m_captureBuffer, m_captureMemory, 0);
    }
    imageBarrier(cmd, image, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                 VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT, VK_PIPELINE_STAGE_2_COPY_BIT,
                 VK_ACCESS_2_TRANSFER_READ_BIT);
    VkBufferImageCopy region{};
    region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    region.imageExtent = {e.width, e.height, 1};
    vkCmdCopyImageToBuffer(cmd, image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, m_captureBuffer, 1, &region);
    imageBarrier(cmd, image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR, VK_PIPELINE_STAGE_2_COPY_BIT,
                 VK_ACCESS_2_TRANSFER_READ_BIT, VK_PIPELINE_STAGE_2_NONE, 0);
}

void VulkanContext::endFrame(VkCommandBuffer cmd, const char* capturePath) {
    vkEndCommandBuffer(cmd);
    Frame& f = m_frames[frameIndex()];
    VkSemaphoreSubmitInfo wait{VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO};
    wait.semaphore = f.imageAvailable;
    wait.stageMask = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;
    VkSemaphoreSubmitInfo signal{VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO};
    signal.semaphore = m_renderFinished[m_imageIndex];
    signal.stageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
    VkCommandBufferSubmitInfo cbi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO};
    cbi.commandBuffer = cmd;
    VkSubmitInfo2 submit{VK_STRUCTURE_TYPE_SUBMIT_INFO_2};
    submit.waitSemaphoreInfoCount = 1;
    submit.pWaitSemaphoreInfos = &wait;
    submit.commandBufferInfoCount = 1;
    submit.pCommandBufferInfos = &cbi;
    submit.signalSemaphoreInfoCount = 1;
    submit.pSignalSemaphoreInfos = &signal;
    vkQueueSubmit2(m_queue, 1, &submit, f.fence);

    if (m_captureThisFrame && capturePath) {
        vkWaitForFences(device(), 1, &f.fence, VK_TRUE, UINT64_MAX);
        saveCapture(capturePath);
    }
    m_captureThisFrame = false;

    VkPresentInfoKHR present{VK_STRUCTURE_TYPE_PRESENT_INFO_KHR};
    present.waitSemaphoreCount = 1;
    present.pWaitSemaphores = &m_renderFinished[m_imageIndex];
    present.swapchainCount = 1;
    present.pSwapchains = &m_swapchain.swapchain;
    present.pImageIndices = &m_imageIndex;
    const VkResult r = vkQueuePresentKHR(m_queue, &present);
    if (r == VK_ERROR_OUT_OF_DATE_KHR || r == VK_SUBOPTIMAL_KHR) m_resizeRequested = true;
    ++m_frame;
}

bool VulkanContext::saveCapture(const char* path) {
    const VkExtent2D e = m_swapchain.extent;
    void* data = nullptr;
    vkMapMemory(device(), m_captureMemory, 0, VK_WHOLE_SIZE, 0, &data);
    // B8G8R8A8 bytes in memory = SDL_PIXELFORMAT_BGRA32.
    SDL_Surface* s = SDL_CreateSurfaceFrom(static_cast<int>(e.width), static_cast<int>(e.height), SDL_PIXELFORMAT_BGRA32, data,
                                           static_cast<int>(e.width * 4));
    const bool ok = s && SDL_SavePNG(s, path);
    if (!ok) std::fprintf(stderr, "capture failed: %s\n", SDL_GetError());
    SDL_DestroySurface(s);
    vkUnmapMemory(device(), m_captureMemory);
    return ok;
}

void VulkanContext::waitIdle() const {
    if (m_device.device) vkDeviceWaitIdle(m_device.device);
}

VulkanContext::~VulkanContext() {
    if (!m_instance.instance) return;
    if (m_device.device) {
        vkDeviceWaitIdle(device());
        if (m_captureBuffer) vkDestroyBuffer(device(), m_captureBuffer, nullptr);
        if (m_captureMemory) vkFreeMemory(device(), m_captureMemory, nullptr);
        for (Frame& f : m_frames) {
            if (f.fence) vkDestroyFence(device(), f.fence, nullptr);
            if (f.imageAvailable) vkDestroySemaphore(device(), f.imageAvailable, nullptr);
            if (f.pool) vkDestroyCommandPool(device(), f.pool, nullptr);
        }
        destroySwapchainViews();
        vkb::destroy_swapchain(m_swapchain);
        vkb::destroy_device(m_device);
    }
    if (m_surface) vkb::destroy_surface(m_instance, m_surface);
    vkb::destroy_instance(m_instance);
}
