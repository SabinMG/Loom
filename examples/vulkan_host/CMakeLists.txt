# loom_vulkan_host: the shared demo drawn with Loom::vulkan.
# Its own Vulkan setup uses vk-bootstrap (instance, device, swapchain); the UI backend itself
# needs nothing but the Vulkan device handed to it.
if(NOT TARGET vk-bootstrap::vk-bootstrap)
    include(FetchContent)
    FetchContent_Declare(vkbootstrap
        GIT_REPOSITORY https://github.com/charles-lunarg/vk-bootstrap.git
        GIT_TAG v1.4.341
        GIT_SHALLOW TRUE
        SYSTEM)
    set(VK_BOOTSTRAP_TEST OFF CACHE BOOL "" FORCE)
    set(VK_BOOTSTRAP_INSTALL OFF CACHE BOOL "" FORCE)
    FetchContent_MakeAvailable(vkbootstrap)
endif()

add_executable(loom_vulkan_host main.cpp VulkanContext.cpp)
target_link_libraries(loom_vulkan_host PRIVATE loom_example_common Loom::vulkan vk-bootstrap::vk-bootstrap)
loom_target_options(loom_vulkan_host)

loom_example_fonts(loom_vulkan_host)
