cmake_minimum_required(VERSION 3.21)

file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/VERSION" LITERALCRAB_VERSION LIMIT_COUNT 1)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/VERSION")
string(STRIP "${LITERALCRAB_VERSION}" LITERALCRAB_VERSION)
project(LiteralCrab VERSION ${LITERALCRAB_VERSION} LANGUAGES C CXX)

if(NOT WIN32 OR NOT MSVC)
    message(FATAL_ERROR "The DI2 ASI requires Windows and MSVC")
endif()
if(NOT CMAKE_SIZEOF_VOID_P EQUAL 4)
    message(FATAL_ERROR "Disney Infinity 2.0 is 32-bit. Configure with -A Win32")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

set(MINHOOK
    src/minhook/buffer.c
    src/minhook/hook.c
    src/minhook/trampoline.c
    src/minhook/hde/hde32.c
)
# Custom characters: everything but the native hook, also built into its test.
set(CUSTOM_CHARACTERS
    src/characters/lua_data.cpp
    src/characters/scene_format.cpp
    src/characters/portrait_texture.cpp
    src/characters/native_catalog.cpp
    src/characters/figure_registry.cpp
    src/characters/character_assets.cpp
    src/characters/character_model.cpp
    src/characters/character_export.cpp
    src/characters/character_builder.cpp
    src/characters/character_mods.cpp
)
add_library(LiteralCrab SHARED
    src/characters/custom_characters.cpp
    ${CUSTOM_CHARACTERS}
    src/car_reactions.cpp
    src/custom_audio.cpp
    src/footsteps.cpp
    src/skill_unlock.cpp
    src/mods.cpp
    src/toybox_limits.cpp
    src/city_view.cpp
    src/traffic_distance.cpp
    src/toybox_share.cpp
    src/character_freedom.cpp
    src/character_freedom_data.cpp
    src/character_munitions.cpp
    src/character_customization.cpp
    src/character_tools.cpp
    src/character_particles.cpp
    src/character_combat_trace.cpp
    src/character_crash_trace.cpp
    src/toyboxes/save_file.cpp
    src/toyboxes/library.cpp
    src/toyboxes/server.cpp
    src/asset_loader.cpp
    src/mods/mod_index.cpp
    src/mods/lua_mods.cpp
    src/mods/asset_mods.cpp
    src/mods/file_redirect.cpp
    src/mods/zip.cpp
    src/third_party/puff/puff.c
    src/common.cpp
    src/imports.cpp
    src/display.cpp
    src/render_targets.cpp
    src/frame_pacer.cpp
    src/engine.cpp
    src/gamma.cpp
    src/startup.cpp
    src/controller_search.cpp
    src/preload.cpp
    src/message_budget.cpp
    src/camera.cpp
    src/draw_distance.cpp
    src/controller.cpp
    src/main.cpp
    exports.def
    ${MINHOOK}
)
set_target_properties(LiteralCrab PROPERTIES PREFIX "" SUFFIX ".asi" OUTPUT_NAME "LiteralCrab")
target_include_directories(LiteralCrab PRIVATE include src)
target_compile_definitions(LiteralCrab PRIVATE
    WIN32_LEAN_AND_MEAN NOMINMAX _CRT_SECURE_NO_WARNINGS
    LITERALCRAB_VERSION="${PROJECT_VERSION}")
target_compile_options(LiteralCrab PRIVATE /W4 /utf-8 /permissive-)
target_link_libraries(LiteralCrab PRIVATE user32 gdi32 winhttp)
set_source_files_properties(src/third_party/puff/puff.c PROPERTIES COMPILE_OPTIONS /wd4244)
add_custom_command(TARGET LiteralCrab POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_SOURCE_DIR}/LiteralCrab.ini" "$<TARGET_FILE_DIR:LiteralCrab>/LiteralCrab.ini")

# Keep the release ZIP self-contained. Only explicitly listed public files belong here.
install(TARGETS LiteralCrab RUNTIME DESTINATION .)
install(FILES LiteralCrab.ini README.md LICENSE NOTICE.txt DESTINATION .)
install(FILES
    docs/character-freedom.md docs/character-sources.md docs/configuration.md
    docs/custom-characters.md docs/custom-characters-reference.md docs/di1-compatibility.md
    docs/draw-distance.md docs/faq.md docs/graphics-settings.md docs/modding.md
    docs/performance.md docs/toybox-limits.md docs/toyboxes.md docs/troubleshooting.md
    DESTINATION docs)
install(FILES examples/mods/example/mod.ini DESTINATION examples/mods/example)
install(FILES examples/mods/example/patches/example.lua DESTINATION examples/mods/example/patches)
install(FILES examples/mods/my-character/mod.ini DESTINATION examples/mods/my-character)
set(CPACK_GENERATOR ZIP)
set(CPACK_PACKAGE_FILE_NAME "LiteralCrab-DI2-${PROJECT_VERSION}")
set(CPACK_INCLUDE_TOPLEVEL_DIRECTORY OFF)
include(CPack)

option(LITERALCRAB_DI2_TESTS "Build DI2 policy, frame-pacer, display and signature tests" ON)
if(LITERALCRAB_DI2_TESTS)
    enable_testing()
    add_executable(di2_toyboxes_tests tests/toyboxes.cpp src/toyboxes/save_file.cpp
        src/toyboxes/library.cpp src/toyboxes/server.cpp src/mods/zip.cpp src/third_party/puff/puff.c)
    target_include_directories(di2_toyboxes_tests PRIVATE include src)
    target_compile_definitions(di2_toyboxes_tests PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX _CRT_SECURE_NO_WARNINGS
        LITERALCRAB_TEST_ROOT="${CMAKE_CURRENT_BINARY_DIR}/test-data")
    target_compile_options(di2_toyboxes_tests PRIVATE /W4 /utf-8 /permissive-)
    target_link_libraries(di2_toyboxes_tests PRIVATE winhttp)
    add_test(NAME di2_toyboxes COMMAND di2_toyboxes_tests)
    find_package(Python3 COMPONENTS Interpreter QUIET)
    if(Python3_Interpreter_FOUND)
        add_test(NAME di2_mirror COMMAND Python3::Interpreter
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/toybox_sync.py" "$<TARGET_FILE:di2_toyboxes_tests>")
        set_tests_properties(di2_mirror PROPERTIES TIMEOUT 45)
    endif()
    add_executable(di2_toybox_share_tests tests/toybox_share.cpp src/common.cpp src/imports.cpp src/mods/mod_index.cpp
        src/toyboxes/save_file.cpp src/toyboxes/library.cpp src/toyboxes/server.cpp
        src/mods/zip.cpp src/third_party/puff/puff.c)
    target_include_directories(di2_toybox_share_tests PRIVATE include src)
    target_compile_definitions(di2_toybox_share_tests PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX _CRT_SECURE_NO_WARNINGS
        LITERALCRAB_VERSION="${PROJECT_VERSION}" LITERALCRAB_TEST_ROOT="${CMAKE_CURRENT_BINARY_DIR}/test-data")
    target_compile_options(di2_toybox_share_tests PRIVATE /W4 /utf-8 /permissive-)
    target_link_libraries(di2_toybox_share_tests PRIVATE winhttp user32)
    add_test(NAME di2_toybox_share COMMAND di2_toybox_share_tests)
    add_executable(di2_pacer_benchmark EXCLUDE_FROM_ALL tools/pacer_benchmark.cpp src/frame_pacer.cpp)
    target_include_directories(di2_pacer_benchmark PRIVATE src)
    target_compile_definitions(di2_pacer_benchmark PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
    target_compile_options(di2_pacer_benchmark PRIVATE /W4 /utf-8 /permissive-)
    add_executable(di2_mod_index_tests tests/mod_index.cpp src/mods/mod_index.cpp)
    add_executable(di2_asset_mods_tests tests/asset_mods.cpp src/mods/mod_index.cpp
        src/mods/asset_mods.cpp src/mods/file_redirect.cpp src/mods/zip.cpp src/third_party/puff/puff.c ${MINHOOK})
    foreach(test_target IN ITEMS di2_mod_index_tests di2_asset_mods_tests)
        target_include_directories(${test_target} PRIVATE include src)
        target_compile_definitions(${test_target} PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX _CRT_SECURE_NO_WARNINGS)
        target_compile_definitions(${test_target} PRIVATE LITERALCRAB_TEST_ROOT="${CMAKE_CURRENT_BINARY_DIR}/test-data")
        target_compile_options(${test_target} PRIVATE /W4 /utf-8 /permissive-)
    endforeach()
    add_test(NAME di2_mod_index COMMAND di2_mod_index_tests)
    add_test(NAME di2_asset_mods COMMAND di2_asset_mods_tests)
    add_executable(di2_render_target_tests tests/render_targets.cpp src/common.cpp ${MINHOOK})
    target_include_directories(di2_render_target_tests PRIVATE src include)
    target_compile_definitions(di2_render_target_tests PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX _CRT_SECURE_NO_WARNINGS LITERALCRAB_VERSION="${PROJECT_VERSION}")
    target_compile_options(di2_render_target_tests PRIVATE /W4 /utf-8 /permissive-)
    target_link_libraries(di2_render_target_tests PRIVATE user32)
    add_test(NAME di2_render_targets COMMAND di2_render_target_tests)
    add_executable(di2_asset_loader_tests tests/asset_loader.cpp src/common.cpp ${MINHOOK})
    target_include_directories(di2_asset_loader_tests PRIVATE src include)
    target_compile_definitions(di2_asset_loader_tests PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX _CRT_SECURE_NO_WARNINGS LITERALCRAB_VERSION="${PROJECT_VERSION}")
    target_compile_options(di2_asset_loader_tests PRIVATE /W4 /utf-8 /permissive-)
    target_link_libraries(di2_asset_loader_tests PRIVATE user32)
    add_test(NAME di2_asset_loader COMMAND di2_asset_loader_tests)
    add_executable(di2_gamma_tests tests/gamma.cpp)
    target_include_directories(di2_gamma_tests PRIVATE src)
    target_compile_definitions(di2_gamma_tests PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX _CRT_SECURE_NO_WARNINGS)
    target_compile_options(di2_gamma_tests PRIVATE /W4 /utf-8 /permissive-)
    add_test(NAME di2_gamma COMMAND di2_gamma_tests)

    # Reference Lua is used only by tests; production binds the game's embedded API.
    option(LITERALCRAB_LUA_TESTS "Test mod runtime against Lua 5.1.5" ON)
    if(LITERALCRAB_LUA_TESTS)
        set(LUA51_MODULES lapi lcode ldebug ldo ldump lfunc lgc llex lmem lobject lopcodes lparser
            lstate lstring ltable ltm lundump lvm lzio lauxlib lbaselib ldblib liolib lmathlib loslib
            ltablib lstrlib loadlib linit)
        list(TRANSFORM LUA51_MODULES PREPEND "${CMAKE_CURRENT_SOURCE_DIR}/src/third_party/lua51/")
        list(TRANSFORM LUA51_MODULES APPEND ".c")
        add_library(lua51_reference STATIC ${LUA51_MODULES})
        target_include_directories(lua51_reference PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src/third_party/lua51")
        target_compile_definitions(lua51_reference PRIVATE _CRT_SECURE_NO_WARNINGS)
        target_compile_options(lua51_reference PRIVATE /W0)
        target_link_libraries(di2_toybox_share_tests PRIVATE lua51_reference)
        target_compile_definitions(di2_toybox_share_tests PRIVATE LITERALCRAB_CATALOGUE_TESTS)
        add_executable(di2_lua_mods_tests tests/lua_mods.cpp src/toybox_limits.cpp src/city_view.cpp src/character_freedom_data.cpp
            src/character_munitions.cpp src/character_customization.cpp src/mods/zip.cpp src/third_party/puff/puff.c
            src/mods/mod_index.cpp src/mods/lua_mods.cpp)
        target_include_directories(di2_lua_mods_tests PRIVATE src)
        target_compile_definitions(di2_lua_mods_tests PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX _CRT_SECURE_NO_WARNINGS)
        target_compile_definitions(di2_lua_mods_tests PRIVATE LITERALCRAB_SOURCE="${CMAKE_CURRENT_SOURCE_DIR}" LITERALCRAB_TEST_ROOT="${CMAKE_CURRENT_BINARY_DIR}/test-data")
        target_compile_options(di2_lua_mods_tests PRIVATE /W4 /utf-8 /permissive-)
        target_link_libraries(di2_lua_mods_tests PRIVATE lua51_reference)
        add_test(NAME di2_lua_mods COMMAND di2_lua_mods_tests)
        add_executable(di2_city_view_tests tests/city_view.cpp src/city_view.cpp src/mods/zip.cpp
            src/third_party/puff/puff.c src/mods/mod_index.cpp src/mods/lua_mods.cpp)
        target_include_directories(di2_city_view_tests PRIVATE src)
        target_compile_definitions(di2_city_view_tests PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX _CRT_SECURE_NO_WARNINGS)
        target_compile_definitions(di2_city_view_tests PRIVATE LITERALCRAB_TEST_ROOT="${CMAKE_CURRENT_BINARY_DIR}/test-data")
        target_compile_options(di2_city_view_tests PRIVATE /W4 /utf-8 /permissive-)
        target_link_libraries(di2_city_view_tests PRIVATE lua51_reference)
        add_test(NAME di2_city_view COMMAND di2_city_view_tests)
        add_executable(di2_custom_characters_tests tests/custom_characters.cpp ${CUSTOM_CHARACTERS}
            src/character_freedom_data.cpp src/mods/mod_index.cpp src/mods/asset_mods.cpp src/mods/lua_mods.cpp
            src/mods/zip.cpp src/third_party/puff/puff.c)
        target_include_directories(di2_custom_characters_tests PRIVATE src)
        target_compile_definitions(di2_custom_characters_tests PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX _CRT_SECURE_NO_WARNINGS
            LITERALCRAB_SOURCE="${CMAKE_CURRENT_SOURCE_DIR}" LITERALCRAB_TEST_ROOT="${CMAKE_CURRENT_BINARY_DIR}/test-data")
        target_compile_options(di2_custom_characters_tests PRIVATE /W4 /utf-8 /permissive-)
        target_link_libraries(di2_custom_characters_tests PRIVATE lua51_reference)
        add_test(NAME di2_custom_characters COMMAND di2_custom_characters_tests)
        # Tests of mods that are not part of the repository.
        include(tests/local.cmake OPTIONAL)
        add_executable(di2_character_customization_tests tests/character_customization.cpp
            src/character_freedom_data.cpp src/mods/mod_index.cpp src/mods/lua_mods.cpp
            src/mods/zip.cpp src/third_party/puff/puff.c)
        target_include_directories(di2_character_customization_tests PRIVATE src)
        target_compile_definitions(di2_character_customization_tests PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX _CRT_SECURE_NO_WARNINGS)
        target_compile_options(di2_character_customization_tests PRIVATE /W4 /utf-8 /permissive-)
        target_link_libraries(di2_character_customization_tests PRIVATE lua51_reference)
        add_test(NAME di2_character_customization COMMAND di2_character_customization_tests)
    endif()
    add_executable(di2_preload_tests tests/preload.cpp src/preload.cpp src/common.cpp src/imports.cpp)
    target_include_directories(di2_preload_tests PRIVATE src)
    target_compile_definitions(di2_preload_tests PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX _CRT_SECURE_NO_WARNINGS
        LITERALCRAB_VERSION="${PROJECT_VERSION}" LITERALCRAB_TEST_ROOT="${CMAKE_CURRENT_BINARY_DIR}/test-data")
    target_compile_options(di2_preload_tests PRIVATE /W4 /utf-8 /permissive-)
    target_link_libraries(di2_preload_tests PRIVATE user32)
    add_test(NAME di2_preload COMMAND di2_preload_tests)
    # Includes src/minhook/hook.c to reach its thread list.
    add_executable(di2_minhook_threads_tests tests/minhook_threads.c src/minhook/buffer.c
        src/minhook/trampoline.c src/minhook/hde/hde32.c)
    target_include_directories(di2_minhook_threads_tests PRIVATE include)
    target_compile_definitions(di2_minhook_threads_tests PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX _CRT_SECURE_NO_WARNINGS)
    target_compile_options(di2_minhook_threads_tests PRIVATE /utf-8)
    add_test(NAME di2_minhook_threads COMMAND di2_minhook_threads_tests)
    add_executable(di2_message_budget_tests tests/message_budget.cpp)
    target_include_directories(di2_message_budget_tests PRIVATE src)
    target_compile_definitions(di2_message_budget_tests PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
    target_compile_options(di2_message_budget_tests PRIVATE /W4 /utf-8 /permissive-)
    target_link_libraries(di2_message_budget_tests PRIVATE user32)
    add_test(NAME di2_message_budget COMMAND di2_message_budget_tests)
    add_executable(di2_policy_tests tests/policy.cpp)
    target_include_directories(di2_policy_tests PRIVATE src)
    target_compile_definitions(di2_policy_tests PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
    target_compile_options(di2_policy_tests PRIVATE /W4 /utf-8 /permissive-)
    add_test(NAME di2_policy COMMAND di2_policy_tests)

    add_executable(di2_character_tools_tests tests/character_tools.cpp src/common.cpp ${MINHOOK})
    target_include_directories(di2_character_tools_tests PRIVATE include src)
    target_compile_definitions(di2_character_tools_tests PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX
        _CRT_SECURE_NO_WARNINGS LITERALCRAB_VERSION="${PROJECT_VERSION}")
    target_compile_options(di2_character_tools_tests PRIVATE /W4 /utf-8 /permissive-)
    target_link_libraries(di2_character_tools_tests PRIVATE user32)
    add_test(NAME di2_character_tools COMMAND di2_character_tools_tests)

    add_executable(di2_character_particles_tests tests/character_particles.cpp src/common.cpp
        src/mods/zip.cpp src/third_party/puff/puff.c ${MINHOOK})
    target_include_directories(di2_character_particles_tests PRIVATE include src)
    target_compile_definitions(di2_character_particles_tests PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX
        _CRT_SECURE_NO_WARNINGS LITERALCRAB_VERSION="${PROJECT_VERSION}")
    target_compile_options(di2_character_particles_tests PRIVATE /W4 /utf-8 /permissive-)
    target_link_libraries(di2_character_particles_tests PRIVATE user32)
    add_test(NAME di2_character_particles COMMAND di2_character_particles_tests)

    add_executable(di2_character_combat_trace_tests tests/character_combat_trace.cpp src/common.cpp ${MINHOOK})
    target_include_directories(di2_character_combat_trace_tests PRIVATE include src)
    target_compile_definitions(di2_character_combat_trace_tests PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX
        _CRT_SECURE_NO_WARNINGS LITERALCRAB_VERSION="${PROJECT_VERSION}")
    target_compile_options(di2_character_combat_trace_tests PRIVATE /W4 /utf-8 /permissive-)
    target_link_libraries(di2_character_combat_trace_tests PRIVATE user32)
    add_test(NAME di2_character_combat_trace COMMAND di2_character_combat_trace_tests)

    add_executable(di2_traffic_distance_tests tests/traffic_distance.cpp src/common.cpp)
    target_include_directories(di2_traffic_distance_tests PRIVATE src)
    target_compile_definitions(di2_traffic_distance_tests PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX
        _CRT_SECURE_NO_WARNINGS LITERALCRAB_VERSION="${PROJECT_VERSION}")
    target_compile_options(di2_traffic_distance_tests PRIVATE /W4 /utf-8 /permissive-)
    target_link_libraries(di2_traffic_distance_tests PRIVATE user32)
    add_test(NAME di2_traffic_distance COMMAND di2_traffic_distance_tests)

    add_executable(di2_controller_search_tests tests/controller_search.cpp src/common.cpp)
    target_include_directories(di2_controller_search_tests PRIVATE src)
    target_compile_definitions(di2_controller_search_tests PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX
        _CRT_SECURE_NO_WARNINGS LITERALCRAB_VERSION="${PROJECT_VERSION}")
    target_compile_options(di2_controller_search_tests PRIVATE /W4 /utf-8 /permissive-)
    target_link_libraries(di2_controller_search_tests PRIVATE user32)
    add_test(NAME di2_controller_search COMMAND di2_controller_search_tests)

    add_executable(di2_footsteps_tests tests/footsteps.cpp src/common.cpp)
    target_include_directories(di2_footsteps_tests PRIVATE src)
    target_compile_definitions(di2_footsteps_tests PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX
        _CRT_SECURE_NO_WARNINGS LITERALCRAB_VERSION="${PROJECT_VERSION}")
    target_compile_options(di2_footsteps_tests PRIVATE /W4 /utf-8 /permissive-)
    target_link_libraries(di2_footsteps_tests PRIVATE user32)
    add_test(NAME di2_footsteps COMMAND di2_footsteps_tests)

    add_executable(di2_skill_unlock_tests tests/skill_unlock.cpp src/common.cpp ${MINHOOK})
    target_include_directories(di2_skill_unlock_tests PRIVATE src include)
    target_compile_definitions(di2_skill_unlock_tests PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX
        _CRT_SECURE_NO_WARNINGS LITERALCRAB_VERSION="${PROJECT_VERSION}")
    target_compile_options(di2_skill_unlock_tests PRIVATE /W4 /utf-8 /permissive-)
    target_link_libraries(di2_skill_unlock_tests PRIVATE user32)
    add_test(NAME di2_skill_unlock COMMAND di2_skill_unlock_tests)

    add_executable(di2_car_reactions_tests tests/car_reactions.cpp src/common.cpp)
    target_include_directories(di2_car_reactions_tests PRIVATE src)
    target_compile_definitions(di2_car_reactions_tests PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX
        _CRT_SECURE_NO_WARNINGS LITERALCRAB_VERSION="${PROJECT_VERSION}")
    target_compile_options(di2_car_reactions_tests PRIVATE /W4 /utf-8 /permissive-)
    target_link_libraries(di2_car_reactions_tests PRIVATE user32)
    add_test(NAME di2_car_reactions COMMAND di2_car_reactions_tests)

    add_executable(di2_character_crash_trace_tests tests/character_crash_trace.cpp)
    target_include_directories(di2_character_crash_trace_tests PRIVATE src)
    target_compile_definitions(di2_character_crash_trace_tests PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX _CRT_SECURE_NO_WARNINGS)
    target_compile_options(di2_character_crash_trace_tests PRIVATE /W4 /utf-8 /permissive-)
    add_test(NAME di2_character_crash_trace COMMAND di2_character_crash_trace_tests)

    add_executable(di2_frame_pacer_tests tests/frame_pacer.cpp src/frame_pacer.cpp)
    target_include_directories(di2_frame_pacer_tests PRIVATE src)
    target_compile_definitions(di2_frame_pacer_tests PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
    target_compile_options(di2_frame_pacer_tests PRIVATE /W4 /utf-8 /permissive-)
    add_test(NAME di2_frame_pacer COMMAND di2_frame_pacer_tests)

    add_executable(di2_display_tests tests/display.cpp src/common.cpp src/imports.cpp src/frame_pacer.cpp ${MINHOOK})
    target_include_directories(di2_display_tests PRIVATE include src)
    target_compile_definitions(di2_display_tests PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX _CRT_SECURE_NO_WARNINGS
        LITERALCRAB_VERSION="${PROJECT_VERSION}")
    target_compile_options(di2_display_tests PRIVATE /W4 /utf-8 /permissive-)
    target_link_libraries(di2_display_tests PRIVATE d3d9 user32 gdi32)
    add_test(NAME di2_display COMMAND di2_display_tests)
    set_tests_properties(di2_display PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 30)

    add_executable(di2_signature_tests tests/signatures.cpp)
    target_include_directories(di2_signature_tests PRIVATE src)
    target_compile_definitions(di2_signature_tests PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX _CRT_SECURE_NO_WARNINGS)
    target_compile_options(di2_signature_tests PRIVATE /W4 /utf-8 /permissive-)
    add_test(NAME di2_signatures COMMAND di2_signature_tests)
endif()
