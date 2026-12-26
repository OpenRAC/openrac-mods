# SPDX-License-Identifier: GPL-3.0-or-later
# Ratchet & Clank's mods for OpenRAC's native port, each a folder (README.md).
#
# This is the top of the build: it finds the OpenRAC mod SDK and then adds each mod's folder, whose
# CMakeLists.txt builds the mod's library (through the SDK's openrac_add_mod) and its tests. The
# commands to build, test and package are:
#
#   python3 tools/fetch_sdk.py                     # the SDK sdk.lock pins, into .sdk/
#   cmake -S . -B build -G Ninja
#   cmake --build build && ctest --test-dir build
#   python3 .sdk/openrac-mod-sdk-*/tools/package_mod.py build/package/* -o dist
cmake_minimum_required(VERSION 3.20)
project(rac1_mods LANGUAGES C CXX)

# Sources are UTF-8, as Clang and GCC read them. MSVC needs to be told, or a U'Á' is an error.
if(MSVC)
  add_compile_options(/utf-8)
endif()

# The SDK: the release sdk.lock pins, which tools/fetch_sdk.py puts in .sdk/. OPENRAC_SDK=<dir> (an
# unpacked SDK, or sdk/ in a checkout of OpenRAC) or OpenRACMod_DIR=<dir>/cmake build against another.
# An explicit OpenRACMod_DIR wins; otherwise the SDK is found from OPENRAC_SDK or from sdk.lock.
if(NOT OpenRACMod_DIR)
  if(DEFINED OPENRAC_SDK)
    set(OpenRACMod_DIR "${OPENRAC_SDK}/cmake")
  else()
    # The pinned SDK sits in .sdk/ under the version sdk.lock names.
    file(READ "${CMAKE_CURRENT_SOURCE_DIR}/sdk.lock" lock)
    string(JSON sdk_version GET "${lock}" version)
    set(OpenRACMod_DIR "${CMAKE_CURRENT_SOURCE_DIR}/.sdk/openrac-mod-sdk-${sdk_version}/cmake")
    # Stop early, saying how to get the SDK, when it has not been fetched.
    if(NOT EXISTS "${OpenRACMod_DIR}/OpenRACModConfig.cmake")
      message(FATAL_ERROR "No OpenRAC mod SDK ${sdk_version}: run python3 tools/fetch_sdk.py first "
                          "(or pass -DOPENRAC_SDK=<an unpacked SDK>)")
    endif()
  endif()
endif()
# The SDK provides openrac_add_mod and the OpenRAC::mod target the tests link against.
find_package(OpenRACMod 1.14 REQUIRED)

# CTest gives every mod's tests the BUILD_TESTING switch and the ctest command.
include(CTest)

# OPENRAC_MODS: only these folders, separated by ";" (a release builds one mod). Empty: every mod.
set(OPENRAC_MODS "" CACHE STRING "The mod folders to build; empty for all")
function(openrac_mod_folder folder)
  if(OPENRAC_MODS STREQUAL "" OR folder IN_LIST OPENRAC_MODS)
    add_subdirectory(${folder})
  endif()
endfunction()

# One folder per mod; each adds its own library target and tests.
openrac_mod_folder(lock-strafe)
openrac_mod_folder(item-randomizer)
openrac_mod_folder(difficulty-mod)
openrac_mod_folder(keyboard-mouse)
openrac_mod_folder(live-splits)
openrac_mod_folder(dualsense)
openrac_mod_folder(ammo-max)
openrac_mod_folder(xbox-icons)
openrac_mod_folder(multiplayer)
openrac_mod_folder(archipelago)
openrac_mod_folder(ng-plus-plus)
openrac_mod_folder(cheats)
openrac_mod_folder(save-states)
openrac_mod_folder(czech)
