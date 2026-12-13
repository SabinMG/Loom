cmake_minimum_required(VERSION 3.24)

project(Loom
    VERSION 0.1.0
    DESCRIPTION "Immediate-mode C++ UI toolkit with renderer-agnostic draw lists"
    LANGUAGES CXX)

# Top level when configured directly (not embedded with add_subdirectory / FetchContent).
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    set(LOOM_TOP_LEVEL ON)
else()
    set(LOOM_TOP_LEVEL OFF)
endif()

option(LOOM_BUILD_EXAMPLES "Build the SDL3 host example" ${LOOM_TOP_LEVEL})
option(LOOM_BUILD_TESTS "Build unit tests" ${LOOM_TOP_LEVEL})
option(LOOM_INSTALL "Generate install rules and a CMake package" ${LOOM_TOP_LEVEL})
option(LOOM_BUILD_OPENGL_BACKEND "Build Loom::opengl (renderer backend, no dependencies)" ${LOOM_TOP_LEVEL})
option(LOOM_BUILD_VULKAN_BACKEND "Build Loom::vulkan (renderer backend, needs Vulkan)" OFF)
option(LOOM_VULKAN_USE_VOLK "Vulkan backend: use an existing volk target instead of the loader" OFF)
option(LOOM_BUILD_DOCS "Add a loom_docs target (API reference with Doxygen, if found)" ${LOOM_TOP_LEVEL})

if(LOOM_TOP_LEVEL)
    set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
    if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
        set(CMAKE_BUILD_TYPE Debug CACHE STRING "" FORCE)
    endif()
    set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
endif()

include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/LoomOptions.cmake)

# ---- Library ------------------------------------------------------------------------------
# Static by design: the API has no export macros yet (see docs/architecture.md, "Trade-offs").
add_library(loom STATIC
    src/DrawList.cpp
    src/Font.cpp
    src/Context.cpp
    src/Style.cpp
    src/widgets/Text.cpp
    src/widgets/Buttons.cpp
    src/widgets/Values.cpp
    src/widgets/InputText.cpp
    src/widgets/Choices.cpp
    src/widgets/Structure.cpp
    src/widgets/Media.cpp
    src/widgets/Menus.cpp
    src/widgets/AppLayout.cpp
    src/widgets/Tables.cpp
    src/widgets/Lists.cpp
    src/Windows.cpp
    src/Docking.cpp)
add_library(Loom::loom ALIAS loom)
set_target_properties(loom PROPERTIES EXPORT_NAME loom OUTPUT_NAME loom POSITION_INDEPENDENT_CODE ON)
target_include_directories(loom
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src)
# stb_truetype is vendored (public domain / MIT) and compiled privately into the library.
target_include_directories(loom SYSTEM PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/third_party/stb)
loom_target_options(loom)

# Vendored stb headers (stb_image / stb_image_write are used by tests only).
set(LOOM_STB_DIR ${CMAKE_CURRENT_SOURCE_DIR}/third_party/stb CACHE INTERNAL "Loom vendored stb")
# Bundled default fonts, for hosts that want them (Inter, SIL OFL 1.1).
set(LOOM_FONT_DIR ${CMAKE_CURRENT_SOURCE_DIR}/assets/fonts CACHE INTERNAL "Loom bundled fonts")

# ---- Renderer backends (optional) -----------------------------------------------------------
if(LOOM_BUILD_OPENGL_BACKEND)
    add_subdirectory(backends/opengl)
endif()
if(LOOM_BUILD_VULKAN_BACKEND)
    add_subdirectory(backends/vulkan)
endif()

# ---- Examples & tests ---------------------------------------------------------------------
if(LOOM_BUILD_EXAMPLES)
    # Renderer hosts (sdl3/opengl/vulkan) share examples/common; gallery and editor are standalone.
    add_subdirectory(examples/common)      # shared by the renderer hosts below
    add_subdirectory(examples/sdl3_host)
    add_subdirectory(examples/editor)
    add_subdirectory(examples/gallery)
    if(LOOM_BUILD_OPENGL_BACKEND)
        add_subdirectory(examples/opengl_host)
    endif()
    if(LOOM_BUILD_VULKAN_BACKEND)
        add_subdirectory(examples/vulkan_host)
    endif()
endif()

if(LOOM_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()

# ---- Install / package --------------------------------------------------------------------
if(LOOM_INSTALL)
    include(CMakePackageConfigHelpers)
    if(LOOM_BUILD_VULKAN_BACKEND AND NOT LOOM_VULKAN_USE_VOLK)
        set(LOOM_EXPORT_VULKAN ON)
    else()
        set(LOOM_EXPORT_VULKAN OFF)
    endif()
    install(TARGETS loom EXPORT LoomTargets
        ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
        LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
        INCLUDES DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
    install(DIRECTORY include/loom DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
    install(DIRECTORY assets/fonts DESTINATION ${CMAKE_INSTALL_DATADIR}/Loom)
    install(EXPORT LoomTargets NAMESPACE Loom:: DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/Loom)
    configure_package_config_file(cmake/LoomConfig.cmake.in
        ${CMAKE_CURRENT_BINARY_DIR}/LoomConfig.cmake
        INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/Loom
        PATH_VARS CMAKE_INSTALL_DATADIR)
    write_basic_package_version_file(${CMAKE_CURRENT_BINARY_DIR}/LoomConfigVersion.cmake
        COMPATIBILITY SameMinorVersion)
    install(FILES ${CMAKE_CURRENT_BINARY_DIR}/LoomConfig.cmake ${CMAKE_CURRENT_BINARY_DIR}/LoomConfigVersion.cmake
        DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/Loom)
endif()

# ---- API reference ----------------------------------------------------------------------------
# `cmake --build build --target loom_docs` writes build/docs/html/index.html.
if(LOOM_BUILD_DOCS)
    find_package(Doxygen QUIET)
    if(DOXYGEN_FOUND)
        set(DOXYGEN_PROJECT_NAME "Loom")
        set(DOXYGEN_PROJECT_BRIEF "${PROJECT_DESCRIPTION}")
        set(DOXYGEN_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/docs)
        set(DOXYGEN_USE_MDFILE_AS_MAINPAGE ${CMAKE_CURRENT_SOURCE_DIR}/README.md)
        set(DOXYGEN_EXTRACT_ALL YES)            # document every public declaration
        set(DOXYGEN_EXCLUDE_SYMBOLS "detail" "*::Impl")
        set(DOXYGEN_JAVADOC_AUTOBRIEF YES)
        set(DOXYGEN_GENERATE_TREEVIEW YES)
        set(DOXYGEN_WARN_IF_UNDOCUMENTED NO)
        set(DOXYGEN_WARN_AS_ERROR NO)       # warnings are printed; tighten once the reference is clean
        set(DOXYGEN_QUIET YES)
        doxygen_add_docs(loom_docs
            ${CMAKE_CURRENT_SOURCE_DIR}/include
            ${CMAKE_CURRENT_SOURCE_DIR}/backends/opengl/include
            ${CMAKE_CURRENT_SOURCE_DIR}/backends/vulkan/include
            ${CMAKE_CURRENT_SOURCE_DIR}/README.md
            ${CMAKE_CURRENT_SOURCE_DIR}/docs/architecture.md
            COMMENT "Loom API reference (build/docs/html)")
    endif()
endif()
