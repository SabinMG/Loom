#pragma once

#include <SDL3/SDL.h>
#include <vulkan/vulkan.h>

#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include <VkBootstrap.h>

/// The application's Vulkan setup for this sample: instance, device, swapchain and two frames in
/// flight. Loom's backend only records into the command buffers handed out here.
class VulkanContext {
public:
    static constexpr std::uint32_t kFramesInFlight = 2;

    struct Options {
        bool validation = false;
        bool preferCpu = false; ///< pick a CPU device (llvmpipe) instead of the discrete GPU
        bool vsync = true;
    };

    VulkanContext() = default;
    ~VulkanContext();
    VulkanContext(const VulkanContext&) = delete;
    VulkanContext& operator=(const VulkanContext&) = delete;

    bool init(SDL_Window* window, const Options& options, std::string& error);

    /// Waits for this frame slot, acquires an image and begins its command buffer.
    /// Returns VK_NULL_HANDLE when the frame must be skipped (minimised, or swapchain rebuilt).
    VkCommandBuffer beginFrame();
    /// Transitions the image and begins dynamic rendering with a clear.
    void beginRendering(VkCommandBuffer cmd, const float clear[4]);
    void endRendering(VkCommandBuffer cmd);
    /// Copies this frame's image for saving. Call before endRendering().
    void armCapture() { m_captureThisFrame = true; }
    /// Submits and presents. If a capture was armed, saves it to `capturePath` as PNG (blocks).
    void endFrame(VkCommandBuffer cmd, const char* capturePath = nullptr);
    /// Call when the window size changed.
    void requestResize() { m_resizeRequested = true; }

    [[nodiscard]] std::uint32_t frameIndex() const noexcept { return m_frame % kFramesInFlight; }
    [[nodiscard]] VkExtent2D extent() const noexcept { return m_swapchain.extent; }
    [[nodiscard]] VkFormat colorFormat() const noexcept { return m_swapchain.image_format; }
    [[nodiscard]] VkPhysicalDevice physicalDevice() const noexcept { return m_device.physical_device.physical_device; }
    [[nodiscard]] VkDevice device() const noexcept { return m_device.device; }
    [[nodiscard]] VkQueue queue() const noexcept { return m_queue; }
    [[nodiscard]] std::uint32_t queueFamily() const noexcept { return m_queueFamily; }
    [[nodiscard]] const std::string& deviceName() const noexcept { return m_deviceName; }
    [[nodiscard]] std::uint32_t validationErrors() const noexcept { return m_validationErrors; }
    void waitIdle() const;

private:
    bool createSwapchain(std::string& error);
    void destroySwapchainViews();
    void recreateSwapchain();
    bool saveCapture(const char* path);
    static VKAPI_ATTR VkBool32 VKAPI_CALL debugCallback(VkDebugUtilsMessageSeverityFlagBitsEXT severity,
                                                        VkDebugUtilsMessageTypeFlagsEXT type,
                                                        const VkDebugUtilsMessengerCallbackDataEXT* data, void* user);

    struct Frame {
        VkCommandPool pool = VK_NULL_HANDLE;
        VkCommandBuffer cmd = VK_NULL_HANDLE;
        VkFence fence = VK_NULL_HANDLE;
        VkSemaphore imageAvailable = VK_NULL_HANDLE;
    };

    SDL_Window* m_window = nullptr;
    Options m_options;
    vkb::Instance m_instance;
    VkSurfaceKHR m_surface = VK_NULL_HANDLE;
    vkb::Device m_device;
    vkb::Swapchain m_swapchain;
    std::vector<VkImage> m_images;
    std::vector<VkImageView> m_views;
    std::vector<VkSemaphore> m_renderFinished; ///< one per swapchain image
    VkQueue m_queue = VK_NULL_HANDLE;
    std::uint32_t m_queueFamily = 0;
    std::array<Frame, kFramesInFlight> m_frames{};
    std::uint64_t m_frame = 0;
    std::uint32_t m_imageIndex = 0;
    bool m_resizeRequested = false;
    bool m_initialised = false;
    std::string m_deviceName;
    std::uint32_t m_validationErrors = 0;

    // Capture: a host-visible buffer the swapchain image is copied into.
    VkBuffer m_captureBuffer = VK_NULL_HANDLE;
    VkDeviceMemory m_captureMemory = VK_NULL_HANDLE;
    VkDeviceSize m_captureBytes = 0;
    bool m_captureThisFrame = false;
};
