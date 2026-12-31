cmake_minimum_required(VERSION 3.20)
project(DoonLunacyWeb LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT EMSCRIPTEN)
  message(FATAL_ERROR "Use the Emscripten toolchain")
endif()
set(SDL_SHARED OFF CACHE BOOL "" FORCE)
set(SDL_STATIC ON CACHE BOOL "" FORCE)
set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
set(SDL_TESTS OFF CACHE BOOL "" FORCE)
add_subdirectory("${SDL_SOURCE}" sdl)
find_package(Python3 REQUIRED COMPONENTS Interpreter)
add_custom_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/sprite_data.hpp"
  COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/sprites.py"
  "${CMAKE_CURRENT_SOURCE_DIR}/../godot/sprites" "${CMAKE_CURRENT_BINARY_DIR}/sprite_data.hpp"
  DEPENDS sprites.py VERBATIM)
add_executable(sdl-field sdl_field.cpp "${CMAKE_CURRENT_BINARY_DIR}/sprite_data.hpp")
target_include_directories(sdl-field PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
target_link_libraries(sdl-field PRIVATE SDL3::SDL3-static)
target_link_options(sdl-field PRIVATE "-sMODULARIZE=1" "-sEXPORT_NAME=createSDLModule"
  "-sEXPORTED_RUNTIME_METHODS=ccall" "-sALLOW_MEMORY_GROWTH=1" "-sMAX_WEBGL_VERSION=2")
set_target_properties(sdl-field PROPERTIES SUFFIX ".js")
