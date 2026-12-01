project(mines)

file(GLOB_RECURSE SOURCES src/ *.c)

if (EMSCRIPTEN)
    add_executable(${PROJECT_NAME} ${SOURCES})
else()
    add_library(${PROJECT_NAME} SHARED ${SOURCES})
endif()

target_include_directories(${PROJECT_NAME} PUBLIC include)

if(CMAKE_BUILD_TYPE MATCHES DEBUG)
    target_compile_definitions(${PROJECT_NAME} PUBLIC GRID_DIAGNOSTICS SOLVER_DIAGNOSTICS TIME_MINELAYOUT)
endif()
