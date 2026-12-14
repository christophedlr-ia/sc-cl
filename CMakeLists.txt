cmake_minimum_required(VERSION 3.24)
project(sc_cl LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

include(FetchContent)
# SFML 3.1 récupérée depuis GitHub (le système ne fournit que la 2.6).
FetchContent_Declare(SFML
    GIT_REPOSITORY https://github.com/SFML/SFML.git
    GIT_TAG 3.1.0
    GIT_SHALLOW ON
    EXCLUDE_FROM_ALL
    SYSTEM)
set(SFML_BUILD_AUDIO OFF CACHE BOOL "" FORCE)
set(SFML_BUILD_NETWORK OFF CACHE BOOL "" FORCE)
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
# Dépendances (FreeType, HarfBuzz) embarquées par SFML : pas besoin de paquets -dev système.
set(SFML_USE_SYSTEM_DEPS OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(SFML)

file(GLOB SC_SOURCES CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/src/*.cpp)
add_executable(sc-cl ${SC_SOURCES})
target_link_libraries(sc-cl PRIVATE SFML::Graphics)
target_compile_options(sc-cl PRIVATE -Wall -Wextra -Wpedantic)
