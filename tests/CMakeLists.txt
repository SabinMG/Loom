loom_fetch_doctest()

add_executable(loom_tests
    main.cpp
    ContextTests.cpp
    DrawListTests.cpp
    FontTests.cpp
    InternalTests.cpp
    ScopeTests.cpp
    ContainerTests.cpp
    InteractionTests.cpp
    StyleTests.cpp
    DockingTests.cpp
    GoldenTests.cpp
    Raster.cpp
    WidgetTests.cpp)
target_link_libraries(loom_tests PRIVATE Loom::loom doctest::doctest)
# Internal headers (Memory.hpp) are unit-tested directly.
target_include_directories(loom_tests PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_compile_definitions(loom_tests PRIVATE LOOM_TEST_FONT_DIR="${LOOM_FONT_DIR}"
    LOOM_GOLDEN_DIR="${CMAKE_CURRENT_SOURCE_DIR}/golden"
    LOOM_GOLDEN_OUT="${CMAKE_CURRENT_BINARY_DIR}/golden_out")
# stb_image / stb_image_write (tests only) live next to stb_truetype.
target_include_directories(loom_tests PRIVATE ${LOOM_STB_DIR})
if(MSVC)
    target_compile_definitions(loom_tests PRIVATE _CRT_SECURE_NO_WARNINGS) # stb_image uses fopen
endif()
loom_target_options(loom_tests)
add_test(NAME loom_tests COMMAND loom_tests)
