cmake_minimum_required(VERSION 4.1.2)
project(Scheme_Pro LANGUAGES CXX)

# TODO Subtask 0: configure C++23, libraries, include paths and the executable.
set(CMAKE_CXX_STANDARD 23)
add_library(
    UTILITY
    src/Exception.cpp
    src/Frame.cpp
    src/Datum.cpp
)
add_library(
    SCHEME_LIB
    src/Reader.cpp
    src/Analyzer.cpp
    src/Evaluator.cpp
    src/Expander.cpp
)
target_include_directories(UTILITY PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_include_directories(SCHEME_LIB PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)

add_executable( 
    SCHEME_INT
    src/main.cpp
)
target_link_libraries(SCHEME_INT    PUBLIC SCHEME_LIB)
target_link_libraries(SCHEME_LIB    PUBLIC UTILITY)

add_executable(
    code 
    ${CMAKE_CURRENT_SOURCE_DIR}/src/oj_main.cpp
)
target_link_libraries(code PRIVATE SCHEME_LIB)

set_target_properties(code PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "$<1:${CMAKE_CURRENT_SOURCE_DIR}>"
)