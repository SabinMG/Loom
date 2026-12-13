# Shared by the renderer host apps (sdl3_host, opengl_host, vulkan_host): the demo UI and the
# SDL3 platform layer. Each host adds only its own window and renderer setup.
# (The gallery and editor apps stay standalone, with their own copies.)

if(NOT TARGET SDL3::SDL3)
    find_package(SDL3 CONFIG QUIET)
endif()
if(NOT TARGET SDL3::SDL3)
    include(FetchContent)
    FetchContent_Declare(SDL3
        GIT_REPOSITORY https://github.com/libsdl-org/SDL.git
        GIT_TAG release-3.4.22
        GIT_SHALLOW TRUE
        SYSTEM)
    set(SDL_SHARED OFF CACHE BOOL "" FORCE)
    set(SDL_STATIC ON CACHE BOOL "" FORCE)
    set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
    set(SDL_EXAMPLES OFF CACHE BOOL "" FORCE)
    set(SDL_TESTS OFF CACHE BOOL "" FORCE)
    set(SDL_INSTALL OFF CACHE BOOL "" FORCE)
    set(SDL_X11_XTEST OFF CACHE BOOL "" FORCE)
    FetchContent_MakeAvailable(SDL3)
endif()

add_library(loom_example_common STATIC Demo.cpp Sdl3Platform.cpp)
target_include_directories(loom_example_common PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(loom_example_common PUBLIC Loom::loom SDL3::SDL3)
loom_target_options(loom_example_common)

# Copies the bundled fonts next to a host executable (the demo loads <exe dir>/fonts).
function(loom_example_fonts target)
    add_custom_command(TARGET ${target} POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E make_directory $<TARGET_FILE_DIR:${target}>/fonts
        COMMAND ${CMAKE_COMMAND} -E copy_if_different ${LOOM_FONT_DIR}/Inter-Regular.ttf ${LOOM_FONT_DIR}/Inter-SemiBold.ttf
            ${LOOM_FONT_DIR}/Inter-LICENSE.txt $<TARGET_FILE_DIR:${target}>/fonts
        VERBATIM)
endfunction()
