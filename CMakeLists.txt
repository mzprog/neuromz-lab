# neuromz-lab — NeuroMZ Lab, the desktop program of NeuroMZ, on the Nodis library.
#
#   cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
#   cmake --build build                     build/neuromz-lab (build\Release\neuromz-lab.exe with MSVC)
#   ctest --test-dir build                  the smoke test (no display needed)
#   cmake --build build --target sanitize   ASan + UBSan build in build-san/, then its tests (GCC/Clang)
#
# Nodis comes from a local checkout, NODIS_LOCAL_PATH (default ../../nodis, relative to this folder); it is
# built in this build tree and never changed. It finds SDL3 and SDL3_ttf, or fetches them.
cmake_minimum_required(VERSION 3.21)
project(neuromz_lab VERSION 2.0.0 DESCRIPTION "Desktop program for the NeuroMZ library" LANGUAGES C)

set(NODIS_LOCAL_PATH "../../nodis" CACHE PATH "The checkout of the Nodis library (branch main)")
option(LAB_WERROR "Treat compiler warnings in NeuroMZ Lab as errors" ON)
option(LAB_SANITIZE "Build with AddressSanitizer + UndefinedBehaviorSanitizer (GCC/Clang)" OFF)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

# flags for this project's code (and, with LAB_SANITIZE, Nodis's)
add_library(lab_flags INTERFACE)
if(MSVC)
  target_compile_options(lab_flags INTERFACE /W4 /wd4244 /wd4267 /wd4305 /utf-8 $<$<BOOL:${LAB_WERROR}>:/WX>)
  target_compile_definitions(lab_flags INTERFACE _CRT_SECURE_NO_WARNINGS)
else()
  target_compile_options(lab_flags INTERFACE -Wall -Wextra -pedantic -Wshadow -Wstrict-prototypes
                                             -Wmissing-prototypes -Wvla $<$<BOOL:${LAB_WERROR}>:-Werror>)
endif()
if(LAB_SANITIZE)
  if(MSVC)
    message(FATAL_ERROR "LAB_SANITIZE is for GCC/Clang")
  endif()
  set(LAB_SAN_FLAGS -fsanitize=address,undefined -fno-omit-frame-pointer -fno-sanitize-recover=all)
  add_compile_options(${LAB_SAN_FLAGS} -O1 -g) # Nodis too
  add_link_options(${LAB_SAN_FLAGS})
endif()

# ------------------------------------------------------------------- Nodis
get_filename_component(_nodis "${NODIS_LOCAL_PATH}" ABSOLUTE BASE_DIR "${PROJECT_SOURCE_DIR}")
if(NOT EXISTS "${_nodis}/include/nodis/nodis.h")
  message(FATAL_ERROR "NODIS_LOCAL_PATH=${NODIS_LOCAL_PATH}: no Nodis checkout there (include/nodis/nodis.h missing)")
endif()
message(STATUS "Nodis: local checkout ${_nodis}")
add_subdirectory("${_nodis}" _deps/nodis)
# an installed SDL3 that Nodis found is known in its folder only (a fetched one everywhere)
if(NOT TARGET SDL3::SDL3)
  find_package(SDL3 3.2 CONFIG REQUIRED)
endif()

# ----------------------------------------------------------------- the app
# all of it but main(), for the program and its tests
add_library(lab_app STATIC src/app.c src/topbar.c src/sidemenu.c src/pages.c src/statusbar.c src/connection.c
                           src/fonts.c src/ui.c)
target_include_directories(lab_app PUBLIC ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(lab_app PUBLIC nodis::nodis PRIVATE SDL3::SDL3 lab_flags)
add_executable(neuromz_lab src/main.c)
set_target_properties(neuromz_lab PROPERTIES OUTPUT_NAME neuromz-lab)
target_link_libraries(neuromz_lab PRIVATE lab_app lab_flags)
set_target_properties(lab_app neuromz_lab PROPERTIES C_STANDARD 11 C_STANDARD_REQUIRED ON C_EXTENSIONS OFF)
# the fonts (and their licences) go next to the program, which reads them from there
add_custom_command(TARGET neuromz_lab POST_BUILD
                   COMMAND ${CMAKE_COMMAND} -E copy_directory ${PROJECT_SOURCE_DIR}/fonts
                           $<TARGET_FILE_DIR:neuromz_lab>/fonts)
nodis_copy_runtime_dlls(neuromz_lab)

# ------------------------------------------------------------------- tests
# The smoke test runs the app's window with SDL's dummy video driver and drives it with SDL events. SDL's software
# renderer on a plain framebuffer: no GL is loaded.
enable_testing()
add_executable(smoke_test tests/smoke_test.c)
set_target_properties(smoke_test PROPERTIES C_STANDARD 11 C_STANDARD_REQUIRED ON C_EXTENSIONS OFF)
target_link_libraries(smoke_test PRIVATE lab_app SDL3::SDL3 lab_flags)
add_dependencies(smoke_test neuromz_lab) # the fonts it copies
nodis_copy_runtime_dlls(smoke_test)
add_test(NAME smoke COMMAND smoke_test)
set_tests_properties(smoke PROPERTIES TIMEOUT 60 ENVIRONMENT
                     "SDL_VIDEO_DRIVER=dummy;SDL_RENDER_DRIVER=software;SDL_FRAMEBUFFER_ACCELERATION=0")
if(LAB_SANITIZE)
  set_property(TEST smoke APPEND PROPERTY ENVIRONMENT "ASAN_OPTIONS=detect_leaks=1" "UBSAN_OPTIONS=print_stacktrace=1")
endif()

# ------------------------------------------------- convenience targets
if(NOT MSVC AND NOT LAB_SANITIZE)
  add_custom_target(sanitize
      COMMAND ${CMAKE_COMMAND} -S ${PROJECT_SOURCE_DIR} -B ${PROJECT_SOURCE_DIR}/build-san -DCMAKE_BUILD_TYPE=Debug
              -DLAB_SANITIZE=ON -DNODIS_LOCAL_PATH=${_nodis} -DCMAKE_C_COMPILER=${CMAKE_C_COMPILER}
      COMMAND ${CMAKE_COMMAND} --build ${PROJECT_SOURCE_DIR}/build-san
      COMMAND ${CMAKE_CTEST_COMMAND} --test-dir ${PROJECT_SOURCE_DIR}/build-san --output-on-failure
      USES_TERMINAL
      COMMENT "ASan + UBSan build and tests in build-san/")
endif()
