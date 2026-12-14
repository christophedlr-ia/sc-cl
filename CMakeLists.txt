cmake_minimum_required(VERSION 3.24)
project(sc_cl LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

option(SC_CL_BUILD_APP "Construire l'interface SFML" ON)
option(SC_CL_BUILD_TESTS "Construire les tests unitaires" ON)

include(FetchContent)

# --- Cœur de simulation : aucune dépendance graphique -------------------------
file(GLOB SC_CORE_SOURCES CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/src/core/*.cpp)
add_library(sc_core STATIC ${SC_CORE_SOURCES})
target_include_directories(sc_core PUBLIC ${CMAKE_SOURCE_DIR}/src/core)
target_compile_options(sc_core PRIVATE -Wall -Wextra -Wpedantic)

# --- Interface SFML 3.1 -------------------------------------------------------
if(SC_CL_BUILD_APP)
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

    file(GLOB SC_APP_SOURCES CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/src/app/*.cpp)
    add_executable(sc-cl ${SC_APP_SOURCES})
    target_link_libraries(sc-cl PRIVATE sc_core SFML::Graphics)
    target_compile_options(sc-cl PRIVATE -Wall -Wextra -Wpedantic)
endif()

# --- Tests unitaires (doctest), indépendants de SFML ---------------------------
if(SC_CL_BUILD_TESTS)
    FetchContent_Declare(doctest
        GIT_REPOSITORY https://github.com/doctest/doctest.git
        GIT_TAG v2.5.2
        GIT_SHALLOW ON)
    set(DOCTEST_NO_INSTALL ON CACHE BOOL "" FORCE)
    FetchContent_MakeAvailable(doctest)
    enable_testing()
    file(GLOB SC_TEST_SOURCES CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/tests/*.cpp)
    add_executable(sc_tests ${SC_TEST_SOURCES})
    target_link_libraries(sc_tests PRIVATE sc_core doctest::doctest)
    add_test(NAME sc_tests COMMAND sc_tests)
endif()
