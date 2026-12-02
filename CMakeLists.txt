cmake_minimum_required(VERSION 3.16)
project(s7_cpp LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE RelWithDebInfo)
endif()

# s7 interpreter 
add_library(s7 STATIC src/s7.c)
target_include_directories(s7 PUBLIC src)
target_compile_options(s7 PRIVATE -w)
target_link_libraries(s7 PUBLIC m ${CMAKE_DL_LIBS})

#C++ interface.
add_library(s7_cpp INTERFACE)
target_link_libraries(s7_cpp INTERFACE s7)

add_executable(basic examples/basic.cpp)
target_link_libraries(basic PRIVATE s7_cpp)
target_compile_options(basic PRIVATE -Wall -Wextra)

include(CTest)
if(BUILD_TESTING)
  add_executable(test_scheme tests/test_scheme.cpp)
  target_link_libraries(test_scheme PRIVATE s7_cpp)
  target_compile_options(test_scheme PRIVATE -Wall -Wextra)
  add_test(NAME test_scheme COMMAND test_scheme)
endif()
