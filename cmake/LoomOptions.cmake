# Shared build settings for Loom's targets (library, backends, examples, tests).
# Included by the top-level CMakeLists.txt; the guard makes it run once per build.
# Expects LOOM_TOP_LEVEL to be set (ON when Loom is the main project, OFF when embedded).
include_guard(GLOBAL)

option(LOOM_WARNINGS "Strict warnings for Loom's own targets" ${LOOM_TOP_LEVEL})
set(LOOM_SANITIZE "" CACHE STRING "Sanitizers for every target, e.g. address,undefined (GCC/Clang) or address (MSVC)")

include(GNUInstallDirs)

# Sanitizers apply to everything in the build (dependencies too), as ASan requires.
if(LOOM_SANITIZE)
    if(MSVC)
        add_compile_options(/fsanitize=${LOOM_SANITIZE} /Zi)
        add_link_options(/INCREMENTAL:NO)
    else()
        add_compile_options(-fsanitize=${LOOM_SANITIZE} -fno-omit-frame-pointer -fno-sanitize-recover=all)
        add_link_options(-fsanitize=${LOOM_SANITIZE})
    endif()
    message(STATUS "Loom: sanitizers enabled (${LOOM_SANITIZE})")
endif()

function(loom_target_options target)
    target_compile_features(${target} PUBLIC cxx_std_20)
    set_target_properties(${target} PROPERTIES CXX_EXTENSIONS OFF)
    if(LOOM_WARNINGS)
        if(MSVC)
            target_compile_options(${target} PRIVATE /W4 /permissive- /utf-8)
        else()
            target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic -Wshadow -Wconversion
                -Wsign-conversion -Wold-style-cast -Wno-missing-field-initializers)
        endif()
    endif()
endfunction()

# doctest for the unit tests of every Loom library (fetched once).
macro(loom_fetch_doctest)
    if(NOT TARGET doctest::doctest)
        include(FetchContent)
        FetchContent_Declare(doctest
            GIT_REPOSITORY https://github.com/doctest/doctest.git
            GIT_TAG v2.4.12
            GIT_SHALLOW TRUE
            SYSTEM)
        set(DOCTEST_NO_INSTALL ON CACHE BOOL "" FORCE)
        FetchContent_MakeAvailable(doctest)
    endif()
endmacro()
