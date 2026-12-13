# Loom::opengl — draws loom::DrawData with OpenGL 3.3 core or OpenGL ES 3.0.
# No dependencies: GL functions are loaded at runtime through the loader the app passes in
# (e.g. SDL_GL_GetProcAddress), so nothing links libGL, glad or GLEW.

add_library(loom_opengl STATIC src/Renderer.cpp)
add_library(Loom::opengl ALIAS loom_opengl)
set_target_properties(loom_opengl PROPERTIES EXPORT_NAME opengl OUTPUT_NAME loom_opengl POSITION_INDEPENDENT_CODE ON)
target_include_directories(loom_opengl
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>)
target_link_libraries(loom_opengl PUBLIC loom)
loom_target_options(loom_opengl)

if(LOOM_INSTALL)
    install(TARGETS loom_opengl EXPORT LoomTargets
        ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
        LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR})
    install(DIRECTORY include/loom/opengl DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/loom)
endif()
