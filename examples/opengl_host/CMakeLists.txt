# loom_opengl_host: the shared demo drawn with Loom::opengl (desktop GL 3.3 or GLES 3.0).
add_executable(loom_opengl_host main.cpp)
target_link_libraries(loom_opengl_host PRIVATE loom_example_common Loom::opengl)
loom_target_options(loom_opengl_host)
loom_example_fonts(loom_opengl_host)
