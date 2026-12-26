cmake_minimum_required(VERSION 4.1)
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_BINARY_DIR)
    message(FATAL_ERROR "Use an out-of-source build, e.g. cmake --preset debug")
endif()
project(LongExposure LANGUAGES C CXX)

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
option(LE_SANITIZERS "Enable ASan and UBSan for project code" OFF)
option(LE_GRAPHICS_TESTS "Run the render test (requires a display and OpenGL)" OFF)

include(FetchContent)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    option(GLFW_BUILD_WAYLAND "Build native Wayland support alongside X11" ON)
endif()
set(BUILD_EXAMPLES OFF)
set(CUSTOMIZE_BUILD ON)
set(SUPPORT_MODULE_RAUDIO OFF)
set(SUPPORT_SCREEN_CAPTURE OFF) # No implicit F12 files in the launch directory.
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    set(SUPPORT_PARTIALBUSY_WAIT_LOOP OFF) # Sleep instead of spinning at the end of each frame.
endif()
set(OPENGL_VERSION "3.3" CACHE STRING "raylib OpenGL version")
# raylib 6.2, including its bundled GLFW.
FetchContent_Declare(raylib SYSTEM EXCLUDE_FROM_ALL
    URL https://codeload.github.com/raysan5/raylib/tar.gz/02566453880e06bec97f5b8160fa6fe1e98397ca
    DOWNLOAD_NAME raylib-6.2.tar.gz
    URL_HASH SHA256=46d2b8ab1960480d197d84e6d01620c1d920603c2970169c8964d5e6f7a1085a
)
FetchContent_MakeAvailable(raylib)
# Undo the two -Werror flags raylib adds to its own C sources and GLFW.
if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang" AND NOT MSVC)
    foreach(dep IN ITEMS raylib glfw)
        target_compile_options(${dep} PRIVATE -Wno-error=pointer-arith -Wno-error=implicit-function-declaration)
    endforeach()
endif()

function(le_executable target)
    add_executable(${target} ${ARGN})
    target_include_directories(${target} PRIVATE src)
    target_compile_features(${target} PRIVATE cxx_std_26)
    set_target_properties(${target} PROPERTIES CXX_EXTENSIONS OFF CXX_SCAN_FOR_MODULES OFF)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /permissive-)
    elseif(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
    endif()
    if(LE_SANITIZERS)
        if(MSVC OR NOT CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
            message(FATAL_ERROR "LE_SANITIZERS requires a GCC or Clang toolchain with ASan and UBSan")
        endif()
        target_compile_options(${target} PRIVATE -fsanitize=address,undefined -fno-omit-frame-pointer)
        target_link_options(${target} PRIVATE -fsanitize=address,undefined)
    endif()
endfunction()

le_executable(long-exposure src/main.cpp src/scene.cpp src/exploration.cpp src/district.cpp)
target_link_libraries(long-exposure PRIVATE raylib)

# Ninja reruns configuration when a shader changes, even without relinking.
foreach(shader IN ITEMS reference.vert reference.frag district.frag)
    configure_file(assets/shaders/${shader} assets/shaders/${shader} COPYONLY)
endforeach()

include(CTest)
if(BUILD_TESTING)
    le_executable(update-test tests/update.cpp)
    add_test(NAME update COMMAND update-test)
    le_executable(exploration-test tests/exploration.cpp src/exploration.cpp src/district.cpp)
    target_link_libraries(exploration-test PRIVATE raylib)
    add_test(NAME exploration COMMAND exploration-test)
    if(LE_GRAPHICS_TESTS)
        le_executable(render-test tests/render.cpp src/scene.cpp src/exploration.cpp src/district.cpp)
        target_link_libraries(render-test PRIVATE raylib)
        add_test(NAME render COMMAND render-test WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/tests")
        set_tests_properties(render PROPERTIES TIMEOUT 20)
    endif()
endif()
