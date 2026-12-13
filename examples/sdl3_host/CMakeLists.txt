# loom_sdl3_host: the shared demo drawn with SDL_Renderer (adapter in Sdl3Renderer.*).
add_executable(loom_sdl3_host main.cpp Sdl3Renderer.cpp)
target_link_libraries(loom_sdl3_host PRIVATE loom_example_common)
loom_target_options(loom_sdl3_host)
loom_example_fonts(loom_sdl3_host)
