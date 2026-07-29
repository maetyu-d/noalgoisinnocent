cmake_minimum_required(VERSION 3.16)
project(recursive_growth_raytracer LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
add_executable(growth_renderer src/main.cpp)
if(MSVC)
  target_compile_options(growth_renderer PRIVATE /O2 /W4)
else()
  target_compile_options(growth_renderer PRIVATE -O3 -Wall -Wextra -Wpedantic)
endif()

if(APPLE)
  add_custom_target(mac_app
    COMMAND "${CMAKE_CURRENT_SOURCE_DIR}/build_app.sh"
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
    DEPENDS growth_renderer
    COMMENT "Building Recursive Growth Studio.app"
  )
endif()
