# neuromz-lab — NeuroMZ Lab, the desktop program of NeuroMZ, on the Nodis library.
#
#   cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
#   cmake --build build                     build/neuromz-lab (build\Release\neuromz-lab.exe with MSVC)
#   ctest --test-dir build                  the tests (no display needed)
#   cmake --build build --target sanitize   ASan + UBSan build in build-san/, then its tests (GCC/Clang)
#
# Nodis comes from a local checkout, NODIS_LOCAL_PATH (default ../../nodis, relative to this folder); it is
# built in this build tree and never changed. It finds SDL3, SDL3_ttf and SDL3_image, or fetches them. The same for the
# NeuroMZ library, protocol and command layer: NMZ_LOCAL_PATH, NMZP_LOCAL_PATH and NMZC_LOCAL_PATH (default ../neuromz,
# ../neuromz-protocol, ../neuromz-client). Lab runs the neuromz program's commands through the layer.
# NMZ_CUDA=ON builds the library's CUDA module, for the GPU of this computer.
cmake_minimum_required(VERSION 3.24)
project(neuromz_lab VERSION 2.0.0 DESCRIPTION "Desktop program for the NeuroMZ library" LANGUAGES C)

set(NODIS_LOCAL_PATH "../../nodis" CACHE PATH "The checkout of the Nodis library (branch main)")
set(NMZ_LOCAL_PATH "../neuromz" CACHE PATH "The checkout of the NeuroMZ library")
set(NMZP_LOCAL_PATH "../neuromz-protocol" CACHE PATH "The checkout of neuromz-protocol")
set(NMZC_LOCAL_PATH "../neuromz-client" CACHE PATH "The checkout of neuromz-client, the command layer")
option(NMZ_OPENMP "Multi-threaded CPU kernels in the library (OpenMP, when the compiler has it)" ON)
option(NMZ_CUDA "Build the library's CUDA backend (the devices of this computer include its NVIDIA GPU)" OFF)
option(LAB_WERROR "Treat compiler warnings in NeuroMZ Lab as errors" ON)
option(LAB_SANITIZE "Build with AddressSanitizer + UndefinedBehaviorSanitizer (GCC/Clang)" OFF)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

# flags for this project's code (and, with LAB_SANITIZE, the libraries')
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
  # the libraries too; -g1: whole stacks with their lines (with -g, GCC takes minutes for one of the library's files)
  add_compile_options(${LAB_SAN_FLAGS} -O1 -g1)
  add_link_options(${LAB_SAN_FLAGS})
endif()

# --------------------------------------------------------------- libraries
# the checkout that the cache variable `var` names (a header of it is `header`), its full path into `out`
function(lab_checkout var name header out)
  get_filename_component(_dir "${${var}}" ABSOLUTE BASE_DIR "${PROJECT_SOURCE_DIR}")
  if(NOT EXISTS "${_dir}/${header}")
    message(FATAL_ERROR "${var}=${${var}}: no checkout of ${name} there (${header} missing)")
  endif()
  message(STATUS "${name}: local checkout ${_dir}")
  set(${out} "${_dir}" PARENT_SCOPE)
endfunction()
lab_checkout(NODIS_LOCAL_PATH "Nodis" include/nodis/nodis.h _nodis)
lab_checkout(NMZ_LOCAL_PATH "NeuroMZ library" include/neuromz.h _neuromz)
lab_checkout(NMZP_LOCAL_PATH "NeuroMZ protocol" include/nmzp.h _protocol)
lab_checkout(NMZC_LOCAL_PATH "NeuroMZ command layer" include/neuromz_client.h _client)
if(NMZ_CUDA)
  enable_language(CUDA) # for the module, loaded at run time: the program links nothing of CUDA
endif()
add_subdirectory("${_nodis}" _deps/nodis)
add_subdirectory("${_neuromz}" _deps/neuromz)
add_subdirectory("${_protocol}" _deps/neuromz-protocol)
add_subdirectory("${_client}" _deps/neuromz-client) # (it uses the two above)

# ------------------------------------------------------------- the presets
# Those that come with NeuroMZ are the command layer's (neuromz-client's presets/): Lab keeps them through it.

# ----------------------------------------------------------------- the app
# all of it but main(), for the program and its tests: the backend, which talks to NeuroMZ, and the UI, which only
# sees backend.h and status.h
add_library(lab_backend STATIC src/backend/asking.c src/backend/backend.c src/backend/changes.c src/backend/check.c
                               src/backend/chore.c src/backend/command.c src/backend/conffile.c src/backend/deletion.c
                               src/backend/config.c src/backend/create.c src/backend/devices.c
                               src/backend/download.c src/backend/job.c src/backend/jobs.c src/backend/json.c
                               src/backend/jsonread.c src/backend/layer.c src/backend/library.c src/backend/memory.c
                               src/backend/models.c src/backend/name.c src/backend/order.c src/backend/plan.c
                               src/backend/platform.c src/backend/presets.c src/backend/profile.c
                               src/backend/projects.c src/backend/question.c src/backend/record.c src/backend/refusals.c
                               src/backend/result.c src/backend/rights.c src/backend/runner.c src/backend/server.c
                               src/backend/site.c src/backend/sources.c src/backend/state.c src/backend/states.c
                               src/backend/structure.c src/backend/submit.c src/backend/talk.c src/backend/text.c
                               src/backend/trainer.c)
target_include_directories(lab_backend PUBLIC ${PROJECT_SOURCE_DIR}/src)
target_compile_definitions(lab_backend PRIVATE LAB_VERSION="${PROJECT_VERSION}-dev")
target_link_libraries(lab_backend PUBLIC nodis::nodis neuromz_client::neuromz_client PRIVATE neuromz::neuromz nmzp::nmzp
                                                         SDL3::SDL3 lab_flags)
add_library(lab_app STATIC src/app.c src/topbar.c src/sidemenu.c src/pages.c src/home.c src/projects.c src/project.c
                           src/changer.c src/deleting.c src/items.c src/itemactions.c src/table.c src/names.c src/dataset.c
                           src/projectlist.c src/models.c src/model.c src/modelforms.c src/blank.c src/card.c
                           src/rows.c src/form.c src/fileforms.c src/setform.c src/settings.c src/newproject.c
                           src/password.c src/statusbar.c src/connection.c src/format.c src/assets.c src/ui.c src/jobs.c
                           src/serverpage.c src/serverforms.c
                           src/job.c src/jobcells.c src/jobforms.c src/plan.c src/spec.c
                           src/entry.c src/layerform.c src/newmodel.c src/presetforms.c src/chooser.c src/commandbox.c
                           src/sourcelist.c src/subject.c src/trainform.c src/train.c
                           src/runform.c src/results.c src/talkview.c src/run.c src/vocabview.c
                           src/buildview.c src/netview.c src/collections.c)
target_include_directories(lab_app PUBLIC ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(lab_app PUBLIC lab_backend PRIVATE SDL3::SDL3 lab_flags)
add_executable(neuromz_lab src/main.c)
set_target_properties(neuromz_lab PROPERTIES OUTPUT_NAME neuromz-lab)
target_link_libraries(neuromz_lab PRIVATE lab_app lab_flags)
set_target_properties(lab_backend lab_app neuromz_lab PROPERTIES C_STANDARD 11 C_STANDARD_REQUIRED ON C_EXTENSIONS OFF)
# the fonts and the icons (and their licences) go next to the program, which reads them from there
add_custom_command(TARGET neuromz_lab POST_BUILD
                   COMMAND ${CMAKE_COMMAND} -E copy_directory ${PROJECT_SOURCE_DIR}/fonts
                           $<TARGET_FILE_DIR:neuromz_lab>/fonts
                   COMMAND ${CMAKE_COMMAND} -E copy_directory ${PROJECT_SOURCE_DIR}/icons
                           $<TARGET_FILE_DIR:neuromz_lab>/icons)
nodis_copy_runtime_dlls(neuromz_lab)

# ------------------------------------------------------------------- tests
# The tests run the app's window with SDL's dummy video driver and drive it with SDL events. SDL's software renderer
# on a plain framebuffer: no GL is loaded.
#   smoke       the window and its layout
#   limits      what Lab reads and keeps, past every number that it held once: no part and no text is cut
#   config      the client configuration, read by Lab and by the neuromz program
#   connect-*   the connection, to a neuromz-server that the test starts on a free port
#   home-*      the Home page: its figures against those of the neuromz program, and its states
#   projects-*  the Projects page, and the same commands of the neuromz program
#   models-*    the Models page, and the same commands of the neuromz program
#   newmodel-*  the New model page: models of every kind, and those that `new` of the neuromz program makes
#   train-*     the Train page: each kind of training, beside the same command of the neuromz program
#   run-*       the Run page: each way to run a model, beside the same command of the neuromz program
#   look-*      what the Run page shows of the inside of a model, beside what the neuromz program shows
#   jobs-*      the Jobs page, one job's and the plan monitor, and the same commands of the neuromz program
#   batches-*   the batches of the queue, the filters of the Jobs page and the epochs of a job, beside the same program
#   files-*     uploads, imports and conversions of files, beside the same commands of the neuromz program
#   here-*      presets, and changes to a model's file on this computer, beside the same program
#   server-*    the Server page: users, tokens, storage, limits and passwords, beside the same program
#   switch-*    from one profile to another in the avatar's menu: two servers and this computer
#   settings-*  the Settings page and the dialog that asks for a password
#   size-*      every page in the window's least size
# The two programs are built here from their checkouts, unless LAB_CLI_PROGRAM and LAB_SERVER_PROGRAM name built ones.
enable_testing()
set(LAB_CLI_PROGRAM "" CACHE FILEPATH "A neuromz program for the tests (else built from ../neuromz-cli)")
set(LAB_SERVER_PROGRAM "" CACHE FILEPATH "A neuromz-server program for the tests (else built from ../neuromz-server)")
include(ExternalProject)
# the program that the cache variable `var` names, or `program` built from the checkout ../`repo`; its path into `out`
function(lab_test_program var repo program out)
  if(${var})
    set(${out} "${${var}}" PARENT_SCOPE)
    return()
  endif()
  set(_dir "${CMAKE_BINARY_DIR}/_tools/${repo}")
  ExternalProject_Add(${program}_program EXCLUDE_FROM_ALL ON
      SOURCE_DIR "${PROJECT_SOURCE_DIR}/../${repo}" BINARY_DIR "${_dir}"
      CMAKE_ARGS -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_COMPILER=${CMAKE_C_COMPILER} -DNMZ_LOCAL_PATH=${_neuromz}
                 -DNMZP_LOCAL_PATH=${_protocol} -DNMZ_CLIENT_LOCAL_PATH=${_client} -DNMZS_BUILD_TESTS=OFF
      BUILD_ALWAYS ON INSTALL_COMMAND "")
  if(CMAKE_CONFIGURATION_TYPES) # (Visual Studio and Xcode: a folder for each configuration)
    string(APPEND _dir "/$<CONFIG>")
  endif()
  set(${out} "${_dir}/${program}${CMAKE_EXECUTABLE_SUFFIX}" PARENT_SCOPE)
endfunction()
lab_test_program(LAB_CLI_PROGRAM neuromz-cli neuromz _cli_program)
lab_test_program(LAB_SERVER_PROGRAM neuromz-server neuromz-server _server_program)

# The guard of the tests (tests/testing.c): a test program refuses to start unless NEUROMZ_CLIENT_CONFIG and HOME are in
# the temporary folder (and XDG_CONFIG_HOME, when it is set), and refuses while it runs a connection to any server that
# it did not start itself. Every test is given a configuration that is not there and a home folder of its own in
# LAB_TEST_GUARD.
if(WIN32)
  set(_temp "$ENV{TEMP}")
elseif(DEFINED ENV{TMPDIR} AND NOT "$ENV{TMPDIR}" STREQUAL "")
  set(_temp "$ENV{TMPDIR}")
else()
  set(_temp "/tmp")
endif()
set(LAB_TEST_GUARD "${_temp}/neuromz-lab-guard" CACHE PATH
    "The tests' own NEUROMZ_CLIENT_CONFIG and HOME, before each sets its own (in the temporary folder)")

add_library(lab_testing STATIC tests/testing.c tests/scenario.c tests/shown.c tests/waited.c tests/made.c
            tests/runpage.c)
target_link_libraries(lab_testing PUBLIC lab_app nodis::nodis SDL3::SDL3 PRIVATE neuromz::neuromz nmzp::nmzp lab_flags)
# the tests' servers die with their test (tests/child.c)
add_executable(lab_test_child tests/child.c)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  target_compile_definitions(lab_testing PRIVATE "LAB_TEST_CHILD=\"$<TARGET_FILE:lab_test_child>\"")
endif()
add_dependencies(lab_testing lab_test_child)
foreach(t smoke_test limits_test config_test profile_test connect_test home_test projects_test items_test models_test
          newmodel_test train_test run_test look_test jobs_test batches_test files_test here_test server_test
          switch_test settings_test size_test guard_test ends_test network_test collections_test)
  add_executable(${t} tests/${t}.c)
  target_link_libraries(${t} PRIVATE lab_app lab_testing nmzp::nmzp lab_flags)
  if(t STREQUAL "limits_test") # (it calls the backend alone, which uses the app's format.c)
    target_link_libraries(${t} PRIVATE "$<LINK_GROUP:RESCAN,lab_app,lab_backend>")
  endif()
  if(t STREQUAL "guard_test")
    target_link_libraries(${t} PRIVATE lab_backend neuromz_client::neuromz_client) # (it calls the layer)
  endif()
  add_dependencies(${t} neuromz_lab) # the fonts and icons it copies
  nodis_copy_runtime_dlls(${t})
endforeach()
set_target_properties(lab_testing smoke_test limits_test config_test connect_test home_test projects_test items_test
                      models_test newmodel_test train_test run_test look_test jobs_test batches_test files_test
                      here_test server_test switch_test size_test guard_test ends_test network_test collections_test
                      PROPERTIES C_STANDARD 11 C_STANDARD_REQUIRED ON C_EXTENSIONS OFF)
foreach(p neuromz neuromz-server)
  if(TARGET ${p}_program)
    add_dependencies(config_test ${p}_program)
    add_dependencies(connect_test ${p}_program)
    add_dependencies(ends_test ${p}_program)
    add_dependencies(home_test ${p}_program)
    add_dependencies(projects_test ${p}_program)
    add_dependencies(items_test ${p}_program)
    add_dependencies(models_test ${p}_program)
    add_dependencies(newmodel_test ${p}_program)
    add_dependencies(train_test ${p}_program)
    add_dependencies(run_test ${p}_program)
    add_dependencies(look_test ${p}_program)
    add_dependencies(jobs_test ${p}_program)
    add_dependencies(batches_test ${p}_program)
    add_dependencies(files_test ${p}_program)
    add_dependencies(server_test ${p}_program)
    add_dependencies(here_test ${p}_program)
    add_dependencies(switch_test ${p}_program)
    add_dependencies(size_test ${p}_program)
    add_dependencies(network_test ${p}_program)
    add_dependencies(collections_test ${p}_program)
  endif()
endforeach()

set(LAB_TEST_DIR "${CMAKE_BINARY_DIR}/test-files") # each test has a folder there, new for each run
add_test(NAME clean COMMAND ${CMAKE_COMMAND} -E rm -rf ${LAB_TEST_DIR})
set_tests_properties(clean PROPERTIES FIXTURES_SETUP files)
add_test(NAME smoke COMMAND smoke_test)
add_test(NAME limits COMMAND limits_test ${LAB_TEST_DIR}/limits)
add_test(NAME config COMMAND config_test ${_cli_program} ${LAB_TEST_DIR}/config)
add_test(NAME profile COMMAND profile_test ${_cli_program} ${LAB_TEST_DIR}/profile)
set(LAB_TESTS smoke limits config profile)
foreach(s server password refused silent close close-unanswered local broken)
  add_test(NAME connect-${s} COMMAND connect_test ${s} ${_server_program} ${_cli_program} ${LAB_TEST_DIR}/${s})
  list(APPEND LAB_TESTS connect-${s})
endforeach()
# a test that crashes, or is killed, leaves no server of its own running
foreach(s crash killed)
  add_test(NAME ends-${s} COMMAND ends_test ${s} $<TARGET_FILE:connect_test> ${_server_program} ${_cli_program}
                                  ${LAB_TEST_DIR}/ends-${s})
  list(APPEND LAB_TESTS ends-${s})
endforeach()
foreach(s figures project names hidden created lost back refused no-login locked connecting local broken)
  add_test(NAME home-${s} COMMAND home_test ${s} ${_server_program} ${_cli_program} ${LAB_TEST_DIR}/home-${s})
  list(APPEND LAB_TESTS home-${s})
endforeach()
if(CMAKE_SYSTEM_NAME STREQUAL "Linux") # (the time a thread waits for a processor is known there)
  add_test(NAME home-busy COMMAND home_test busy ${_server_program} ${_cli_program} ${LAB_TEST_DIR}/home-busy)
  list(APPEND LAB_TESTS home-busy)
endif()
foreach(s list keyboard pages several details use delete delete-current members hero home owner limits rights local reads
          describe)
  add_test(NAME projects-${s} COMMAND projects_test ${s} ${_server_program} ${_cli_program}
                                      ${LAB_TEST_DIR}/projects-${s})
  list(APPEND LAB_TESTS projects-${s})
endforeach()
foreach(s tabs table pages select header select-pages open models datasets datasets-delete datasets-blocked jobs reader
          trainer smooth)
  add_test(NAME items-${s} COMMAND items_test ${s} ${_server_program} ${_cli_program} ${LAB_TEST_DIR}/items-${s})
  list(APPEND LAB_TESTS items-${s})
endforeach()
foreach(s list table again actions many busy menu details data commands grow download reader trainer no-dialog lost
          local units units-local predict predict-local build build-local build-chars build-chars-local
          build-changed build-changed-elsewhere build-changed-local units-profile build-escaped
          build-escaped-local)
  add_test(NAME models-${s} COMMAND models_test ${s} ${_server_program} ${_cli_program} ${LAB_TEST_DIR}/models-${s})
  list(APPEND LAB_TESTS models-${s})
endforeach()
foreach(s numbers image series text about drawing wrong layers vocabulary many-tokens bpe reader sizes refused
          local)
  add_test(NAME newmodel-${s} COMMAND newmodel_test ${s} ${_server_program} ${_cli_program}
                                      ${LAB_TEST_DIR}/newmodel-${s})
  list(APPEND LAB_TESTS newmodel-${s})
endforeach()
foreach(s files parts dataset validations copy names columns windows text version images digits choose upload wrong
          refused memory quota reader others detach past-bounds sizes local stop)
  add_test(NAME train-${s} COMMAND train_test ${s} ${_server_program} ${_cli_program} ${LAB_TEST_DIR}/train-${s})
  list(APPEND LAB_TESTS train-${s})
endforeach()
foreach(s numbers numbers-there images images-there recurrent recurrent-there attention attention-there others
          others-there wrong wrong-there reader-there stop)
  add_test(NAME look-${s} COMMAND look_test ${s} ${_server_program} ${_cli_program} ${LAB_TEST_DIR}/look-${s})
  list(APPEND LAB_TESTS look-${s})
endforeach()
foreach(s write letters several names about chat draw image numbers wide classes rows sample file dataset test table digits
          noise stop pieces follow wrong reader choose switch sizes local local-chat local-stop long-name
          local-long-name)
  add_test(NAME run-${s} COMMAND run_test ${s} ${_server_program} ${_cli_program} ${LAB_TEST_DIR}/run-${s})
  list(APPEND LAB_TESTS run-${s})
endforeach()
foreach(s list notes actions prune running output output-setting plan plan-reads plan-pause steps states many reader
          own trainer local)
  add_test(NAME jobs-${s} COMMAND jobs_test ${s} ${_server_program} ${_cli_program} ${LAB_TEST_DIR}/jobs-${s})
  list(APPEND LAB_TESTS jobs-${s})
endforeach()
foreach(s filters batches reader trainer epochs)
  add_test(NAME batches-${s} COMMAND batches_test ${s} ${_server_program} ${_cli_program}
                                     ${LAB_TEST_DIR}/batches-${s})
  list(APPEND LAB_TESTS batches-${s})
endforeach()
foreach(s users limits reader password local)
  add_test(NAME server-${s} COMMAND server_test ${s} ${_server_program} ${_cli_program} ${LAB_TEST_DIR}/server-${s})
  list(APPEND LAB_TESTS server-${s})
endforeach()
foreach(s network network-local network-memory network-reader)
  add_test(NAME ${s} COMMAND network_test ${s} ${_server_program} ${_cli_program} ${LAB_TEST_DIR}/${s})
  list(APPEND LAB_TESTS ${s})
endforeach()
foreach(s collections collections-local collections-reader collections-context collections-context-local
          collections-run collections-run-local) # (round 6d)
  add_test(NAME ${s} COMMAND collections_test ${s} ${_server_program} ${_cli_program} ${LAB_TEST_DIR}/${s})
  list(APPEND LAB_TESTS ${s})
endforeach()
foreach(s presets why why-there file)
  add_test(NAME here-${s} COMMAND here_test ${s} ${_server_program} ${_cli_program} ${LAB_TEST_DIR}/here-${s})
  list(APPEND LAB_TESTS here-${s})
endforeach()
foreach(s datasets model import here pack slow reader)
  add_test(NAME files-${s} COMMAND files_test ${s} ${_server_program} ${_cli_program} ${LAB_TEST_DIR}/files-${s})
  list(APPEND LAB_TESTS files-${s})
endforeach()
foreach(s all click job silent quick down mistake)
  add_test(NAME switch-${s} COMMAND switch_test ${s} ${_server_program} ${_cli_program} ${LAB_TEST_DIR}/switch-${s})
  list(APPEND LAB_TESTS switch-${s})
endforeach()
if(NOT WIN32) # (they make the disk slow in the place of a function of the system)
  set(_slow_disk busy-disk close-saving)
endif()
foreach(s edit add password save cancel login discard switch delete missing wrong-password wrong-ask
          refused refused-again refused-command refused-typed refused-token refused-creating
          unreached broken no-host silent ${_slow_disk})
  add_test(NAME settings-${s} COMMAND settings_test ${s} ${_server_program} ${_cli_program}
                                      ${LAB_TEST_DIR}/settings-${s})
  list(APPEND LAB_TESTS settings-${s})
endforeach()
if(NOT WIN32) # (they have another display in the place of SDL's functions)
  set(_low low low-scaled)
endif()
foreach(s connected projects models newmodel train run jobs server ${_low}
          connecting unreached refused wrong-password broken password
          local)
  add_test(NAME size-${s} COMMAND size_test ${s} ${_server_program} ${_cli_program} ${LAB_TEST_DIR}/size-${s})
  list(APPEND LAB_TESTS size-${s})
endforeach()
set_tests_properties(${LAB_TESTS} PROPERTIES TIMEOUT 240 FIXTURES_REQUIRED files ENVIRONMENT
                     "SDL_VIDEO_DRIVER=dummy;SDL_RENDER_DRIVER=software;SDL_FRAMEBUFFER_ACCELERATION=0")
# (it compares what two programs saw of a job at the same moments: others beside it make them miss each other)
set_tests_properties(home-figures jobs-plan PROPERTIES RUN_SERIAL ON)
# (they measure how long the window takes: with less beside them)
set_tests_properties(items-smooth models-many jobs-many PROPERTIES PROCESSORS 3)
# the guard's: every test starts in the temporary folder, never with the user's configuration or home folder
file(MAKE_DIRECTORY "${LAB_TEST_GUARD}/home")
set(_guarded "NEUROMZ_CLIENT_CONFIG=${LAB_TEST_GUARD}/no-such-folder/client.conf" "HOME=${LAB_TEST_GUARD}/home")
set_property(TEST clean ${LAB_TESTS} APPEND PROPERTY ENVIRONMENT ${_guarded})
# and it refuses: without the variable, outside the temporary folder (before main()); a command of the layer to a
# server that the test did not start, by its profile or by --host, the neuromz program started with such a profile,
# and XDG_CONFIG_HOME outside the temporary folder (while it runs)
add_test(NAME guard-unset COMMAND smoke_test)
set_tests_properties(guard-unset PROPERTIES ENVIRONMENT "HOME=${LAB_TEST_GUARD}/home"
                     ENVIRONMENT_MODIFICATION "NEUROMZ_CLIENT_CONFIG=unset:"
                     PASS_REGULAR_EXPRESSION "guard: refuses to start: NEUROMZ_CLIENT_CONFIG is not set")
add_test(NAME guard-config COMMAND smoke_test)
set_tests_properties(guard-config PROPERTIES
                     ENVIRONMENT "NEUROMZ_CLIENT_CONFIG=${CMAKE_BINARY_DIR}/guard/client.conf;HOME=${LAB_TEST_GUARD}/home"
                     PASS_REGULAR_EXPRESSION "guard: refuses to start: NEUROMZ_CLIENT_CONFIG .* is not inside the temporary")
add_test(NAME guard-home COMMAND smoke_test)
set_tests_properties(guard-home PROPERTIES
                     ENVIRONMENT "NEUROMZ_CLIENT_CONFIG=${LAB_TEST_GUARD}/no-such-folder/client.conf;HOME=${CMAKE_BINARY_DIR}"
                     PASS_REGULAR_EXPRESSION "guard: refuses to start: HOME .* is not inside the temporary folder")
add_test(NAME guard-xdg-start COMMAND smoke_test)
set_tests_properties(guard-xdg-start PROPERTIES ENVIRONMENT "${_guarded};XDG_CONFIG_HOME=${CMAKE_BINARY_DIR}"
                     PASS_REGULAR_EXPRESSION "guard: refuses to start: XDG_CONFIG_HOME .* is not inside the temporary")
foreach(m layer host program)
  add_test(NAME guard-${m} COMMAND guard_test ${m} ${LAB_TEST_DIR}/guard-${m} ${_cli_program})
  set_tests_properties(guard-${m} PROPERTIES FIXTURES_REQUIRED files ENVIRONMENT "${_guarded}"
                       PASS_REGULAR_EXPRESSION "guard: refuses to connect: 127.0.0.1 port 1 is not a server that this test")
endforeach()
add_test(NAME guard-xdg COMMAND guard_test xdg ${LAB_TEST_DIR}/guard-xdg ${CMAKE_BINARY_DIR})
set_tests_properties(guard-xdg PROPERTIES FIXTURES_REQUIRED files ENVIRONMENT "${_guarded}"
                     PASS_REGULAR_EXPRESSION "guard: refuses to set it: XDG_CONFIG_HOME .* is not inside the temporary")
# Lab's own words on stderr when it cannot start (here no window can open), not SDL's or Nodis's (round 4c)
add_test(NAME startup-words COMMAND neuromz_lab)
set_tests_properties(startup-words PROPERTIES
                     ENVIRONMENT "${_guarded};XDG_CONFIG_HOME=${LAB_TEST_GUARD}/home/.config;SDL_VIDEO_DRIVER=no-such-driver"
                     PASS_REGULAR_EXPRESSION "^neuromz-lab: Lab's window could not open[^\n]*\n$"
                     FAIL_REGULAR_EXPRESSION "SDL|NODIS_|no-such-driver")

if(LAB_SANITIZE)
  set_property(TEST ${LAB_TESTS} APPEND PROPERTY ENVIRONMENT
               "ASAN_OPTIONS=detect_leaks=1" "UBSAN_OPTIONS=print_stacktrace=1")
endif()

# ------------------------------------------------- convenience targets
if(NOT MSVC AND NOT LAB_SANITIZE)
  add_custom_target(sanitize
      COMMAND ${CMAKE_COMMAND} -S ${PROJECT_SOURCE_DIR} -B ${PROJECT_SOURCE_DIR}/build-san -DCMAKE_BUILD_TYPE=Debug
              -DLAB_SANITIZE=ON -DNODIS_LOCAL_PATH=${_nodis} -DNMZ_LOCAL_PATH=${_neuromz} -DNMZP_LOCAL_PATH=${_protocol}
              -DNMZC_LOCAL_PATH=${_client} -DLAB_CLI_PROGRAM=${LAB_CLI_PROGRAM} -DLAB_SERVER_PROGRAM=${LAB_SERVER_PROGRAM}
              -DCMAKE_C_COMPILER=${CMAKE_C_COMPILER}
      COMMAND ${CMAKE_COMMAND} --build ${PROJECT_SOURCE_DIR}/build-san
      COMMAND ${CMAKE_CTEST_COMMAND} --test-dir ${PROJECT_SOURCE_DIR}/build-san --output-on-failure
      USES_TERMINAL
      COMMENT "ASan + UBSan build and tests in build-san/")
endif()
