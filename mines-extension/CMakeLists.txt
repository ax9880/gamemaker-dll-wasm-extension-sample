cmake_minimum_required(VERSION 4.5)

project(mines-extension LANGUAGES C)

# TODO: Only for Windows build
# Puts all files in the bin directory so that the test app can find the DLLs
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")

add_compile_options(-Wall -Wextra -fdiagnostics-color)

add_subdirectory(mines)

if (NOT EMSCRIPTEN)
    add_subdirectory(app)
endif()
