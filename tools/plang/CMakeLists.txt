add_executable(plang main.cpp)
target_link_libraries(plang PRIVATE plang-lib)
target_compile_definitions(plang PRIVATE PLANG_VERSION="${PROJECT_VERSION}")
