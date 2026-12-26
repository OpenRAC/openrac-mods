# SPDX-License-Identifier: GPL-3.0-or-later
# The save states mod (README.md): one library (C++, on the SDK's openrac/mod.hpp) for every game
# the port has snapshots for. src/common is the part with no host in it: a slot's file, its
# compression and a load's steps. Its tests: that part alone, and the library as the port loads it.

# The shared part, compiled into the library and, for the tests, into a library of its own.
set(save_states_core src/common/lz.cpp src/common/state_file.cpp src/common/load_flow.cpp)

find_package(Threads REQUIRED)

# The mod's library and the manifest it is packaged with.
openrac_add_mod(save-states MANIFEST openrac-mod.json SOURCES src/mod.cpp ${save_states_core})
target_include_directories(save-states PRIVATE src/common)
target_link_libraries(save-states PRIVATE Threads::Threads)
# Warnings on, for compilers that take these flags.
if(NOT MSVC)
  target_compile_options(save-states PRIVATE -Wall -Wextra)
endif()

# The tests build only when testing is on.
if(BUILD_TESTING)
  # The shared part alone, with no host.
  add_library(save_states_core STATIC ${save_states_core})
  target_include_directories(save_states_core PUBLIC src/common)
  target_link_libraries(save_states_core PUBLIC OpenRAC::mod)
  target_compile_features(save_states_core PUBLIC cxx_std_17)
  add_executable(save_states_core_test tests/core_test.cpp)
  target_link_libraries(save_states_core_test PRIVATE save_states_core)
  add_test(NAME save_states_core COMMAND save_states_core_test
           WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})

  # The library as the port loads it, against a host table of the test's own.
  add_executable(save_states_load_test tests/load_test.cpp)
  target_link_libraries(save_states_load_test PRIVATE OpenRAC::mod ${CMAKE_DL_LIBS})
  target_compile_features(save_states_load_test PRIVATE cxx_std_17)
  add_dependencies(save_states_load_test save-states)
  add_test(NAME save_states_load COMMAND save_states_load_test $<TARGET_FILE:save-states>
           WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
endif()
