cmake_minimum_required(VERSION 3.20)
project(reterminal_e1001_host_tests C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_C_STANDARD 99)

include(FetchContent)
FetchContent_Declare(pngle
  URL https://github.com/kikuchan/pngle/archive/refs/tags/v1.1.0.tar.gz
  URL_HASH SHA256=ebdd8254445b07d59ca8cceafe49d2dfd71f5f57f2440d351f3006e134a5d5b6)
FetchContent_GetProperties(pngle)
if(NOT pngle_POPULATED)
  FetchContent_Populate(pngle)
endif()

set(REPO_ROOT ${CMAKE_CURRENT_SOURCE_DIR}/../..)
set(COMPONENT_DIR ${REPO_ROOT}/components/reterminal_e1001)
option(E1001_TSAN "Build only thread_test, with ThreadSanitizer (it cannot be combined with ASan)" OFF)
if(E1001_TSAN)
  set(SANITIZE -fsanitize=thread -fno-omit-frame-pointer)
  set(SANITIZE_VENDORED ${SANITIZE})
else()
  set(SANITIZE -fsanitize=address,undefined -fno-sanitize-recover=undefined -fno-omit-frame-pointer)
  # Vendored C code (pngle, miniz) has benign UB (int shifts, unaligned loads): ASan only.
  set(SANITIZE_VENDORED -fsanitize=address -fno-omit-frame-pointer)
endif()
set(WRAP -Wl,--wrap=time -Wl,--wrap=setenv)
find_package(Threads REQUIRED)

# Vendored libraries: no warnings-as-errors.
add_library(pngle_host STATIC ${pngle_SOURCE_DIR}/src/pngle.c ${pngle_SOURCE_DIR}/src/miniz.c)
target_include_directories(pngle_host PUBLIC ${pngle_SOURCE_DIR}/src)
target_compile_options(pngle_host PRIVATE ${SANITIZE_VENDORED})

# Test support: trace recorder, fixture server, fake ESPHome/IDF/lwip/Arduino.
add_library(harness STATIC support/trace.cpp support/fixture_server.cpp fakes/fakes.cpp)
target_include_directories(harness PUBLIC fakes support)
target_compile_options(harness PRIVATE -Wall -Wextra -Werror ${SANITIZE})
target_link_libraries(harness PUBLIC Threads::Threads)

# The component under test.
file(GLOB COMPONENT_SOURCES CONFIGURE_DEPENDS ${COMPONENT_DIR}/*.cpp)
add_library(e1001_host STATIC ${COMPONENT_SOURCES})
target_include_directories(e1001_host BEFORE PUBLIC fakes)
target_include_directories(e1001_host PUBLIC ${COMPONENT_DIR})
target_compile_definitions(e1001_host PUBLIC RETERMINAL_E1001_HOST_TEST)
target_compile_options(e1001_host PRIVATE -Wall -Wextra -Werror ${SANITIZE})
target_link_libraries(e1001_host PUBLIC harness pngle_host)

function(e1001_test_executable name)
  add_executable(${name} ${ARGN})
  target_compile_options(${name} PRIVATE -Wall -Wextra -Werror ${SANITIZE})
  target_link_options(${name} PRIVATE ${SANITIZE} ${WRAP})
  target_include_directories(${name} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
  target_compile_definitions(${name} PRIVATE E1001_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures"
    E1001_GOLDEN_DIR="${CMAKE_CURRENT_SOURCE_DIR}/golden")
endfunction()

enable_testing()

if(E1001_TSAN)
  e1001_test_executable(thread_test thread_test.cpp)
  target_link_libraries(thread_test PRIVATE e1001_host)
  # setarch -R: older ThreadSanitizer runtimes fail with the address randomization of newer kernels.
  add_test(NAME thread_test COMMAND setarch -R $<TARGET_FILE:thread_test> WORKING_DIRECTORY ${REPO_ROOT})
  return()
endif()

file(GLOB UNIT_SOURCES CONFIGURE_DEPENDS unit/*.cpp)
e1001_test_executable(unit_tests ${UNIT_SOURCES} support/check_main.cpp)
target_link_libraries(unit_tests PRIVATE e1001_host)
add_test(NAME unit_tests COMMAND unit_tests WORKING_DIRECTORY ${REPO_ROOT})

if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/golden_test.cpp)
  e1001_test_executable(golden_test golden_test.cpp)
  target_link_libraries(golden_test PRIVATE e1001_host)
  add_test(NAME golden_test COMMAND golden_test WORKING_DIRECTORY ${REPO_ROOT})
  add_test(NAME golden_test_reverse COMMAND golden_test --reverse WORKING_DIRECTORY ${REPO_ROOT})
endif()

if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/screen_mode_test.cpp)
  e1001_test_executable(screen_mode_test screen_mode_test.cpp)
  target_link_libraries(screen_mode_test PRIVATE e1001_host)
  add_test(NAME screen_mode_test COMMAND screen_mode_test WORKING_DIRECTORY ${REPO_ROOT})
endif()
