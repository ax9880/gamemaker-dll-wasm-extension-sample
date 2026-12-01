cmake_minimum_required(VERSION 4.5)

# TODO: Only for Windows build
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")

project(mines-extension LANGUAGES C)

add_compile_options(-Wall -Wextra -fdiagnostics-color)

add_subdirectory(mines)

if (NOT EMSCRIPTEN)
    add_subdirectory(app)
endif()
