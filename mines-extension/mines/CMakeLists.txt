project(mines)

file(GLOB_RECURSE SOURCES src/ *.c)

if(EMSCRIPTEN)
    # Creates .wasm and .js files
    add_executable(${PROJECT_NAME} ${SOURCES})

    # Export as a module so that there is no conflict with GameMaker's
    # runner.wasm. Otherwise, you might get errors like "X is not defined" when
    # loading this wasm. In addition, export malloc, free, and HEAP8 to allocate
    # buffers in the memory space of our .wasm module. The pointers that
    # GameMaker provides are in their own memory space and our module does not
    # have access to them. We have to copy the data back and forth instead.
    target_link_options(${PROJECT_NAME} PRIVATE
        -sMODULARIZE
        -sEXPORT_NAME=minesModule
        -sENVIRONMENT=web
        -sEXPORTED_FUNCTIONS=_malloc,_free
        -sEXPORTED_RUNTIME_METHODS=HEAP8
    )

    # Link file with our JS glue
    set(EXTERN_POST_JS_PATH "${CMAKE_CURRENT_SOURCE_DIR}/js/extern-post.js")

    target_link_options(${PROJECT_NAME} PRIVATE "SHELL:--extern-post-js ${EXTERN_POST_JS_PATH}")
    set_target_properties(${PROJECT_NAME} PROPERTIES LINK_DEPENDS ${EXTERN_POST_JS_PATH})

    # Enable Link Time Optimization in Release builds as recommended by
    # emscripten docs, and use closure compiler to minify code
    if(CMAKE_BUILD_TYPE MATCHES "Release")
        target_compile_options(${PROJECT_NAME} PRIVATE -flto)

        target_link_options(${PROJECT_NAME} PRIVATE -flto --closure=1)
    endif()
else()
    add_library(${PROJECT_NAME} SHARED ${SOURCES})
endif()

target_include_directories(${PROJECT_NAME} PUBLIC include)

if(CMAKE_BUILD_TYPE MATCHES "Debug")
    target_compile_definitions(${PROJECT_NAME} PRIVATE GRID_DIAGNOSTICS SOLVER_DIAGNOSTICS TIME_MINELAYOUT)
endif()
