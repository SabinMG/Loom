# Loom::vulkan — draws loom::DrawData with Vulkan 1.3 dynamic rendering.
# Optional (LOOM_BUILD_VULKAN_BACKEND). The core library never links Vulkan.
#
# Function loading: by default links the Vulkan loader (find_package(Vulkan)). With
# LOOM_VULKAN_USE_VOLK=ON it uses an existing `volk` target instead (as RenderEngine does); the
# application then owns volkInitialize / volkLoadInstance / volkLoadDevice.

add_library(loom_vulkan STATIC src/Renderer.cpp)
add_library(Loom::vulkan ALIAS loom_vulkan)
set_target_properties(loom_vulkan PROPERTIES EXPORT_NAME vulkan OUTPUT_NAME loom_vulkan POSITION_INDEPENDENT_CODE ON)
target_include_directories(loom_vulkan
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/shaders) # embedded SPIR-V (*.inl)
target_link_libraries(loom_vulkan PUBLIC loom)

if(LOOM_VULKAN_USE_VOLK)
    if(NOT TARGET volk)
        message(FATAL_ERROR "LOOM_VULKAN_USE_VOLK=ON needs a `volk` target defined before Loom")
    endif()
    target_link_libraries(loom_vulkan PUBLIC volk)
    target_compile_definitions(loom_vulkan PUBLIC LOOM_VULKAN_USE_VOLK VK_NO_PROTOTYPES)
else()
    find_package(Vulkan REQUIRED)
    target_link_libraries(loom_vulkan PUBLIC Vulkan::Vulkan)
endif()
loom_target_options(loom_vulkan)

if(LOOM_INSTALL AND NOT LOOM_VULKAN_USE_VOLK)
    install(TARGETS loom_vulkan EXPORT LoomTargets
        ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
        LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR})
    install(DIRECTORY include/loom/vulkan DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/loom)
endif()
