# SPDX-License-Identifier: GPL-3.0-or-later
# The item randomizer (README.md): the mod's library, and the tests of its seed code, solver,
# table, settings and hooks.
#
# The seed code, solver, config and paths are the mod's core, compiled into the library and, for the
# tests, into a static library of their own so they run without a host.

# The sources shared by the mod's library and the tests.
set(item_randomizer_core src/logic.c src/seed.c src/solver.c src/config.c src/paths.c
                         src/rac2/logic2.c src/rac2/solver2.c)

# The mod's library and the manifest it is packaged with.
openrac_add_mod(item_randomizer MANIFEST openrac-mod.json SOURCES src/mod.c src/item_randomizer.c src/rac2/rac2.c src/reward_visuals.cpp
                src/reward_models/reward_store.c
                ${item_randomizer_core})
target_compile_definitions(item_randomizer PRIVATE ITEM_RANDOMIZER_EXTENDED_POOLS=1)
target_link_libraries(item_randomizer PRIVATE ${CMAKE_DL_LIBS})
# The mod's page in the launcher (the manifest's "tool"): what the player has received, and the
# spoiler log.
get_target_property(item_randomizer_package item_randomizer OPENRAC_MOD_PACKAGE_DIR)
file(COPY ui DESTINATION "${item_randomizer_package}")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ui/index.html ui/received.js ui/received.css)

target_include_directories(item_randomizer PRIVATE src src/rac2)
# The maths library (sinf, cosf) is separate on Unix.
if(UNIX)
  target_link_libraries(item_randomizer PRIVATE m)
endif()
set_target_properties(item_randomizer PROPERTIES C_STANDARD 11 C_STANDARD_REQUIRED ON)
# Warnings on, for compilers that take these flags.
if(NOT MSVC)
  target_compile_options(item_randomizer PRIVATE -Wall -Wextra)
endif()

# The tests build only when testing is on.
if(BUILD_TESTING)
  # The core as a library of its own for the tests that need no host.
  add_library(item_randomizer_core STATIC ${item_randomizer_core})
  target_compile_definitions(item_randomizer_core PRIVATE ITEM_RANDOMIZER_EXTENDED_POOLS=1)
  target_include_directories(item_randomizer_core PUBLIC src src/rac2)
  set_target_properties(item_randomizer_core PROPERTIES C_STANDARD 11 C_STANDARD_REQUIRED ON)

  target_compile_definitions(item_randomizer_core PRIVATE ITEM_RANDOMIZER_EXTENDED_POOLS=1)

  # One test program each for the seed code, the solver and the settings, over the core.
  foreach(test seed solver settings table paths options)
    add_executable(item_randomizer_${test}_test tests/${test}_test.c)
    set_target_properties(item_randomizer_${test}_test PROPERTIES C_STANDARD 11 C_STANDARD_REQUIRED ON)
    target_link_libraries(item_randomizer_${test}_test PRIVATE item_randomizer_core)
  endforeach()
  # Register them: the settings test also reads the manifest to check its keys and defaults, the
  # table test both discs' facts.
  add_test(NAME item_randomizer_seed COMMAND item_randomizer_seed_test)
  add_test(NAME item_randomizer_paths COMMAND item_randomizer_paths_test WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
  add_test(NAME item_randomizer_solver COMMAND item_randomizer_solver_test)
  # Panda291's RAC1 options: their codes, and seeds of each checked beatable and as they say.
  add_test(NAME item_randomizer_options COMMAND item_randomizer_options_test 20 1)
  add_test(NAME item_randomizer_settings COMMAND item_randomizer_settings_test ${CMAKE_CURRENT_SOURCE_DIR}/openrac-mod.json)
  add_test(NAME item_randomizer_table COMMAND item_randomizer_table_test ${CMAKE_CURRENT_SOURCE_DIR}/tests/data/discs.tsv)

  # Going Commando's placement: its tables, and many seeds of every setting checked beatable.
  add_executable(item_randomizer_rac2_solver_test tests/rac2/solver_test.c)
  set_target_properties(item_randomizer_rac2_solver_test PROPERTIES C_STANDARD 11 C_STANDARD_REQUIRED ON)
  target_link_libraries(item_randomizer_rac2_solver_test PRIVATE item_randomizer_core)
  add_test(NAME item_randomizer_rac2_solver COMMAND item_randomizer_rac2_solver_test 300 1)
  # RAC2_LOGIC.md is made from src/rac2/locations2.inc: it must say what the table does.
  find_package(Python3 COMPONENTS Interpreter QUIET)
  if(Python3_Interpreter_FOUND)
    add_test(NAME item_randomizer_rac2_logic_doc
             COMMAND Python3::Interpreter ${CMAKE_CURRENT_SOURCE_DIR}/tools/rac2_logic.py doc --check)
  endif()

  # Many seeds of every setting, each checked beatable: tests/solver_test.c with a count and a
  # first seed.
  add_test(NAME item_randomizer_solver_sweep COMMAND item_randomizer_solver_test 5000 1000)

  # The library as the port loads it, against a host table and game memory of the test's own.
  add_executable(item_randomizer_load_test tests/load_test.c)
  set_target_properties(item_randomizer_load_test PROPERTIES C_STANDARD 11 C_STANDARD_REQUIRED ON)
  target_include_directories(item_randomizer_load_test PRIVATE src)
  target_link_libraries(item_randomizer_load_test PRIVATE OpenRAC::mod item_randomizer_core ${CMAKE_DL_LIBS})
  add_dependencies(item_randomizer_load_test item_randomizer)
  add_test(NAME item_randomizer_load COMMAND item_randomizer_load_test $<TARGET_FILE:item_randomizer>)
  add_test(NAME item_randomizer_load_ntsc COMMAND item_randomizer_load_test $<TARGET_FILE:item_randomizer> ntsc)
  # Both write and clear item-randomizer-load-test-data in the build folder: never at once.
  set_tests_properties(item_randomizer_load item_randomizer_load_ntsc PROPERTIES
                       RESOURCE_LOCK item_randomizer_load_test_data)

  # Going Commando's part of the library as the port loads it, against its own host and memory.
  add_executable(item_randomizer_rac2_load_test tests/rac2/load_test.c)
  set_target_properties(item_randomizer_rac2_load_test PROPERTIES C_STANDARD 11 C_STANDARD_REQUIRED ON)
  target_link_libraries(item_randomizer_rac2_load_test PRIVATE OpenRAC::mod item_randomizer_core ${CMAKE_DL_LIBS})
  add_dependencies(item_randomizer_rac2_load_test item_randomizer)
  add_test(NAME item_randomizer_rac2_load COMMAND item_randomizer_rac2_load_test $<TARGET_FILE:item_randomizer>)
endif()

if(BUILD_TESTING)
  add_executable(item_randomizer_gold_pools_test tests/gold_pools_test.c)
  target_link_libraries(item_randomizer_gold_pools_test PRIVATE item_randomizer_core)
  add_test(NAME item_randomizer_gold_pools COMMAND item_randomizer_gold_pools_test)
  add_executable(item_randomizer_gold_load_test tests/gold_load_test.c)
  target_link_libraries(item_randomizer_gold_load_test PRIVATE OpenRAC::mod item_randomizer_core ${CMAKE_DL_LIBS})
  add_dependencies(item_randomizer_gold_load_test item_randomizer)
  add_test(NAME item_randomizer_gold_pal COMMAND item_randomizer_gold_load_test $<TARGET_FILE:item_randomizer> pal)
  add_test(NAME item_randomizer_gold_ntsc COMMAND item_randomizer_gold_load_test $<TARGET_FILE:item_randomizer> ntsc)
  add_executable(item_randomizer_kerwan_access_test tests/kerwan_access_test.c)
  # Assertions are the test oracle, including Release builds.
  if(MSVC)
    target_compile_options(item_randomizer_kerwan_access_test PRIVATE /UNDEBUG)
  else()
    target_compile_options(item_randomizer_kerwan_access_test PRIVATE -UNDEBUG)
  endif()
  add_test(NAME item_randomizer_kerwan_access COMMAND item_randomizer_kerwan_access_test)
endif()

if(BUILD_TESTING)
  add_executable(item_randomizer_npc_reward_text_test tests/npc_reward_text_test.c)
  target_link_libraries(item_randomizer_npc_reward_text_test PRIVATE OpenRAC::mod item_randomizer_core)
  if(MSVC)
    target_compile_options(item_randomizer_npc_reward_text_test PRIVATE /UNDEBUG)
  else()
    target_compile_options(item_randomizer_npc_reward_text_test PRIVATE -UNDEBUG)
  endif()
  add_test(NAME item_randomizer_npc_reward_text COMMAND item_randomizer_npc_reward_text_test)
endif()

if(BUILD_TESTING)
  add_executable(item_randomizer_race_reward_label_test tests/race_reward_label_test.c)
  target_link_libraries(item_randomizer_race_reward_label_test PRIVATE item_randomizer_core)
  if(MSVC)
    target_compile_options(item_randomizer_race_reward_label_test PRIVATE /UNDEBUG)
  else()
    target_compile_options(item_randomizer_race_reward_label_test PRIVATE -UNDEBUG)
  endif()
  add_test(NAME item_randomizer_race_reward_label COMMAND item_randomizer_race_reward_label_test)
endif()

if(BUILD_TESTING)
  add_executable(item_randomizer_reward_pools_test tests/reward_pools_test.c)
  target_link_libraries(item_randomizer_reward_pools_test PRIVATE item_randomizer_core)
  set_target_properties(item_randomizer_reward_pools_test PROPERTIES C_STANDARD 11 C_STANDARD_REQUIRED ON)
  add_test(NAME item_randomizer_reward_pools COMMAND item_randomizer_reward_pools_test)
endif()

if(BUILD_TESTING)
  add_executable(item_randomizer_reward_load_test tests/reward_load_test.c)
  target_link_libraries(item_randomizer_reward_load_test PRIVATE OpenRAC::mod item_randomizer_core ${CMAKE_DL_LIBS})
  set_target_properties(item_randomizer_reward_load_test PROPERTIES C_STANDARD 11 C_STANDARD_REQUIRED ON)
  add_dependencies(item_randomizer_reward_load_test item_randomizer)
  add_test(NAME item_randomizer_rewards_pal COMMAND item_randomizer_reward_load_test $<TARGET_FILE:item_randomizer> pal)
  add_test(NAME item_randomizer_rewards_ntsc COMMAND item_randomizer_reward_load_test $<TARGET_FILE:item_randomizer> ntsc)
endif()

if(BUILD_TESTING)
  add_executable(item_randomizer_gold_case_prompt_test tests/gold_case_prompt_test.c)
  target_include_directories(item_randomizer_gold_case_prompt_test PRIVATE src)
  add_test(NAME item_randomizer_gold_case_prompt COMMAND item_randomizer_gold_case_prompt_test)
endif()

if(BUILD_TESTING)
  add_executable(rac1_menu_items_runtime_test tests/menu_items_runtime_test.c)
  target_include_directories(rac1_menu_items_runtime_test PRIVATE src)
  target_link_libraries(rac1_menu_items_runtime_test PRIVATE OpenRAC::mod)
  foreach(disc pal ntsc)
    foreach(mode local ap)
      add_test(NAME rac1_menu_items_${disc}_${mode} COMMAND rac1_menu_items_runtime_test ${disc} ${mode})
    endforeach()
  endforeach()
endif()

if(BUILD_TESTING)
  add_executable(item_randomizer_menu_load_test tests/menu_items_load_test.c)
  target_include_directories(item_randomizer_menu_load_test PRIVATE src)
  target_link_libraries(item_randomizer_menu_load_test PRIVATE OpenRAC::mod item_randomizer_core ${CMAKE_DL_LIBS})
  add_dependencies(item_randomizer_menu_load_test item_randomizer)
  foreach(disc pal ntsc)
    add_test(NAME item_randomizer_menu_load_${disc}
      COMMAND item_randomizer_menu_load_test $<TARGET_FILE:item_randomizer> ${disc})
  endforeach()
endif()

if(BUILD_TESTING)
  add_executable(item_randomizer_blarg_access_test tests/blarg_access_test.c)
  target_include_directories(item_randomizer_blarg_access_test PRIVATE src)
  if(MSVC)
    target_compile_options(item_randomizer_blarg_access_test PRIVATE /UNDEBUG)
  else()
    target_compile_options(item_randomizer_blarg_access_test PRIVATE -UNDEBUG)
  endif()
  add_test(NAME item_randomizer_blarg_access COMMAND item_randomizer_blarg_access_test)
  add_executable(item_randomizer_return_ship_test tests/return_ship_test.c)
  target_include_directories(item_randomizer_return_ship_test PRIVATE src)
  target_link_libraries(item_randomizer_return_ship_test PRIVATE OpenRAC::mod)
  if(MSVC)
    target_compile_options(item_randomizer_return_ship_test PRIVATE /UNDEBUG)
  else()
    target_compile_options(item_randomizer_return_ship_test PRIVATE -UNDEBUG)
  endif()
  add_test(NAME item_randomizer_return_ship COMMAND item_randomizer_return_ship_test)
  add_executable(item_randomizer_blarg_return_test tests/blarg_return_test.c)
  target_include_directories(item_randomizer_blarg_return_test PRIVATE src)
  target_link_libraries(item_randomizer_blarg_return_test PRIVATE OpenRAC::mod)
  if(MSVC)
    target_compile_options(item_randomizer_blarg_return_test PRIVATE /UNDEBUG)
  else()
    target_compile_options(item_randomizer_blarg_return_test PRIVATE -UNDEBUG)
  endif()
  add_test(NAME item_randomizer_blarg_return COMMAND item_randomizer_blarg_return_test)
  add_executable(item_randomizer_thruster_worn_test tests/thruster_worn_test.c)
  target_include_directories(item_randomizer_thruster_worn_test PRIVATE src)
  target_link_libraries(item_randomizer_thruster_worn_test PRIVATE OpenRAC::mod)
  if(MSVC)
    target_compile_options(item_randomizer_thruster_worn_test PRIVATE /UNDEBUG)
  else()
    target_compile_options(item_randomizer_thruster_worn_test PRIVATE -UNDEBUG)
  endif()
  add_test(NAME item_randomizer_thruster_worn COMMAND item_randomizer_thruster_worn_test)
  add_executable(item_randomizer_novalis_ship_test tests/novalis_ship_test.c)
  target_include_directories(item_randomizer_novalis_ship_test PRIVATE src)
  target_link_libraries(item_randomizer_novalis_ship_test PRIVATE OpenRAC::mod)
  if(MSVC)
    target_compile_options(item_randomizer_novalis_ship_test PRIVATE /UNDEBUG)
  else()
    target_compile_options(item_randomizer_novalis_ship_test PRIVATE -UNDEBUG)
  endif()
  add_test(NAME item_randomizer_novalis_ship COMMAND item_randomizer_novalis_ship_test)



  add_executable(item_randomizer_orxon_access_test tests/orxon_access_test.c)
  target_include_directories(item_randomizer_orxon_access_test PRIVATE src)
  target_link_libraries(item_randomizer_orxon_access_test PRIVATE OpenRAC::mod)
  if(MSVC)
    target_compile_options(item_randomizer_orxon_access_test PRIVATE /UNDEBUG)
  else()
    target_compile_options(item_randomizer_orxon_access_test PRIVATE -UNDEBUG)
  endif()
  add_test(NAME item_randomizer_orxon_access COMMAND item_randomizer_orxon_access_test)

  add_executable(item_randomizer_pickup_platforms_test tests/pickup_platforms_test.c)
  target_include_directories(item_randomizer_pickup_platforms_test PRIVATE src)
  if(MSVC)
    target_compile_options(item_randomizer_pickup_platforms_test PRIVATE /UNDEBUG)
  else()
    target_compile_options(item_randomizer_pickup_platforms_test PRIVATE -UNDEBUG)
  endif()
  add_test(NAME item_randomizer_pickup_platforms COMMAND item_randomizer_pickup_platforms_test)

  add_executable(item_randomizer_kalebo_taxi_test tests/kalebo_taxi_test.c)
  target_include_directories(item_randomizer_kalebo_taxi_test PRIVATE src)
  if(MSVC)
    target_compile_options(item_randomizer_kalebo_taxi_test PRIVATE /UNDEBUG)
  else()
    target_compile_options(item_randomizer_kalebo_taxi_test PRIVATE -UNDEBUG)
  endif()
  add_test(NAME item_randomizer_kalebo_taxi COMMAND item_randomizer_kalebo_taxi_test)
  add_executable(item_randomizer_special_visual_test tests/special_item_visual_test.c)
  target_link_libraries(item_randomizer_special_visual_test PRIVATE item_randomizer_core)
  if(MSVC)
    target_compile_options(item_randomizer_special_visual_test PRIVATE /UNDEBUG)
  else()
    target_compile_options(item_randomizer_special_visual_test PRIVATE -UNDEBUG)
  endif()
  add_test(NAME item_randomizer_special_visual COMMAND item_randomizer_special_visual_test)

  add_executable(item_randomizer_aridia_access_test tests/aridia_access_test.c)
  target_include_directories(item_randomizer_aridia_access_test PRIVATE src)
  if(MSVC)
    target_compile_options(item_randomizer_aridia_access_test PRIVATE /UNDEBUG)
  else()
    target_compile_options(item_randomizer_aridia_access_test PRIVATE -UNDEBUG)
  endif()
  add_test(NAME item_randomizer_aridia_access COMMAND item_randomizer_aridia_access_test)
endif()

if(BUILD_TESTING)
  add_executable(item_randomizer_hoverboard_races_test tests/hoverboard_races_test.c)
  target_include_directories(item_randomizer_hoverboard_races_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../item-randomizer/src)
  target_link_libraries(item_randomizer_hoverboard_races_test PRIVATE OpenRAC::mod)
  if(MSVC)
    target_compile_options(item_randomizer_hoverboard_races_test PRIVATE /UNDEBUG)
  else()
    target_compile_options(item_randomizer_hoverboard_races_test PRIVATE -UNDEBUG)
  endif()
  add_test(NAME item_randomizer_hoverboard_races COMMAND item_randomizer_hoverboard_races_test)
  add_executable(item_randomizer_random_start_test tests/random_start_test.c)
  target_link_libraries(item_randomizer_random_start_test PRIVATE item_randomizer_core)
  if(MSVC)
    target_compile_options(item_randomizer_random_start_test PRIVATE /UNDEBUG)
  else()
    target_compile_options(item_randomizer_random_start_test PRIVATE -UNDEBUG)
  endif()
  add_test(NAME item_randomizer_random_start COMMAND item_randomizer_random_start_test)
endif()

if(BUILD_TESTING)
  add_executable(item_randomizer_random_start_runtime_test tests/random_start_runtime_test.c)
  target_include_directories(item_randomizer_random_start_runtime_test PRIVATE src ${CMAKE_CURRENT_SOURCE_DIR}/../item-randomizer/src)
  target_link_libraries(item_randomizer_random_start_runtime_test PRIVATE OpenRAC::mod)
  if(MSVC)
    target_compile_options(item_randomizer_random_start_runtime_test PRIVATE /UNDEBUG)
  else()
    target_compile_options(item_randomizer_random_start_runtime_test PRIVATE -UNDEBUG)
  endif()
  add_test(NAME item_randomizer_random_start_runtime COMMAND item_randomizer_random_start_runtime_test)
endif()

# Only the asset generator is distributable. Generated meshes and textures stay on the player's machine.
# It goes in the manifest's assets folder (ui): package_mod.py packs that folder whole and leaves out
# any other folder of the package, so a top-level tools/ never reached the archive.
get_target_property(reward_package item_randomizer OPENRAC_MOD_PACKAGE_DIR)
file(COPY tools/reward_models DESTINATION "${reward_package}/ui/tools"
     PATTERN "__pycache__" EXCLUDE PATTERN "*.pyc" EXCLUDE)

if(BUILD_TESTING)
  add_executable(item_randomizer_reward_models_test tests/reward_models_test.c src/reward_models/reward_store.c)
  # reward_store.c finds the mod's folder with dladdr: libdl on older glibc.
  target_link_libraries(item_randomizer_reward_models_test PRIVATE OpenRAC::mod ${CMAKE_DL_LIBS})
  if(MSVC)
    target_compile_options(item_randomizer_reward_models_test PRIVATE /UNDEBUG)
  else()
    target_compile_options(item_randomizer_reward_models_test PRIVATE -UNDEBUG)
    target_link_libraries(item_randomizer_reward_models_test PRIVATE m)
  endif()
  add_test(NAME item_randomizer_reward_models_test COMMAND item_randomizer_reward_models_test)
  # The generated models kept in the data folder across the mod's updates.
  add_executable(item_randomizer_reward_store_test tests/reward_store_test.c src/reward_models/reward_store.c)
  target_link_libraries(item_randomizer_reward_store_test PRIVATE ${CMAKE_DL_LIBS})
  if(MSVC)
    target_compile_options(item_randomizer_reward_store_test PRIVATE /UNDEBUG)
  else()
    target_compile_options(item_randomizer_reward_store_test PRIVATE -UNDEBUG)
  endif()
  add_test(NAME item_randomizer_reward_store COMMAND item_randomizer_reward_store_test
           "${CMAKE_CURRENT_BINARY_DIR}/reward_store_test")
endif()

if(BUILD_TESTING)
  find_package(Python3 COMPONENTS Interpreter QUIET)
  if(Python3_Interpreter_FOUND)
    add_test(NAME item_randomizer_reward_generator COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/reward_asset_generator_test.py")
  endif()
endif()

if(BUILD_TESTING)
  add_executable(item_randomizer_reward_visuals_test tests/reward_visuals_test.cpp src/reward_visuals.cpp)
  target_include_directories(item_randomizer_reward_visuals_test PRIVATE src)
  target_link_libraries(item_randomizer_reward_visuals_test PRIVATE OpenRAC::mod)
  add_test(NAME item_randomizer_reward_visuals COMMAND item_randomizer_reward_visuals_test)
endif()
