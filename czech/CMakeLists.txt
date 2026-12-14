# SPDX-License-Identifier: GPL-3.0-or-later
# The Czech mod (README.md): one library (C++, on the SDK's openrac/mod.hpp; docs/MULTI_GAME.md's
# layout, Ratchet & Clank only for now): src/mod.cpp hands the load to src/rac1 by openrac_api.game,
# over src/common (the text codec and the Czech letters in the fonts). The texts come from
# po/<game>.po, built into the library by tools/po.py. Its tests: the common part alone, every
# translated text through the codec, and tools/po.py's own.

# tools/po.py builds the texts' table from the translation.
find_package(Python3 REQUIRED COMPONENTS Interpreter)
set(czech_rac1_texts ${CMAKE_CURRENT_BINARY_DIR}/texts_rac1.cpp)
# The other discs' keys (tools/keys.py).
set(czech_rac1_keys ${CMAKE_CURRENT_SOURCE_DIR}/po/rac1-pal1.keys
                    ${CMAKE_CURRENT_SOURCE_DIR}/po/rac1-ntsc.keys)
add_custom_command(
  OUTPUT ${czech_rac1_texts}
  COMMAND Python3::Interpreter ${CMAKE_CURRENT_SOURCE_DIR}/tools/po.py build rac1
          ${CMAKE_CURRENT_SOURCE_DIR}/po/rac1.po -o ${czech_rac1_texts} --keys ${czech_rac1_keys}
  DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/tools/po.py ${CMAKE_CURRENT_SOURCE_DIR}/po/rac1.po
          ${czech_rac1_keys}
  COMMENT "czech: the rac1 texts from po/rac1.po")

# The shared part, compiled into the library and, for the tests, into a library of its own.
set(czech_core src/common/text.cpp src/common/letters.cpp src/common/texts.cpp)

# The mod's library and the manifest it is packaged with.
openrac_add_mod(czech MANIFEST openrac-mod.json
                SOURCES src/mod.cpp src/rac1/game.cpp ${czech_core} ${czech_rac1_texts})
# Each game's sources find their own folder's headers by their place; these give the shared ones.
target_include_directories(czech PRIVATE src src/common)
target_compile_features(czech PRIVATE cxx_std_20)
# Warnings on, for compilers that take these flags.
if(NOT MSVC)
  target_compile_options(czech PRIVATE -Wall -Wextra)
endif()

# The tests build only when testing is on.
if(BUILD_TESTING)
  # The shared part alone, with no host.
  add_library(czech_core STATIC ${czech_core} ${czech_rac1_texts})
  target_include_directories(czech_core PUBLIC src/common)
  target_compile_features(czech_core PUBLIC cxx_std_20)
  foreach(test text letters texts)
    add_executable(czech_${test}_test tests/${test}_test.cpp)
    target_link_libraries(czech_${test}_test PRIVATE czech_core)
    add_test(NAME czech_${test} COMMAND czech_${test}_test)
  endforeach()

  # The translation tool's own tests.
  add_test(NAME czech_po COMMAND Python3::Interpreter -m unittest discover -s
                                 ${CMAKE_CURRENT_SOURCE_DIR}/tools -p "test_*.py")
endif()
