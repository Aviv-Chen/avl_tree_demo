cmake_minimum_required(VERSION 3.16)
project(wet_01 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_executable(wet_01
        main.cpp
        AVLTree.cpp
        AVLTree.h
        AutoFleetRegistry.cpp
        AutoFleetRegistry.h
)

if(MSVC)
    target_compile_options(wet_01 PRIVATE /W4)
else()
    target_compile_options(wet_01 PRIVATE -Wall -Wextra)
endif()

if(WIN32)
    target_link_libraries(wet_01 PRIVATE ws2_32)
endif()
