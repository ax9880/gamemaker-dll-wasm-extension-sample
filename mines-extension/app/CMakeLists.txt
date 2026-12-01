project(mines-app)

add_executable(${PROJECT_NAME} src/main.c)

target_include_directories(${PROJECT_NAME} PUBLIC include)

target_link_libraries(${PROJECT_NAME} PUBLIC test-extension mines)