# loom_gallery: a standalone example app (own SDL3 host code, no shared sources).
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

add_executable(loom_gallery main.cpp Sdl3Platform.cpp Sdl3Renderer.cpp)
target_link_libraries(loom_gallery PRIVATE Loom::loom SDL3::SDL3)
loom_target_options(loom_gallery)

add_custom_command(TARGET loom_gallery POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory $<TARGET_FILE_DIR:loom_gallery>/fonts
    COMMAND ${CMAKE_COMMAND} -E copy_if_different ${LOOM_FONT_DIR}/Inter-Regular.ttf ${LOOM_FONT_DIR}/Inter-SemiBold.ttf
        ${LOOM_FONT_DIR}/Inter-LICENSE.txt $<TARGET_FILE_DIR:loom_gallery>/fonts
    VERBATIM)
