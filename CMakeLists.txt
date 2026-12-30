cmake_minimum_required(VERSION 3.21)

project(epic_pinball_recomp VERSION 0.1.0 LANGUAGES C CXX)

option(EPIC_BUILD_TESTS "Build synthetic and conditional real-data format/viewer/physics tests" ON)
option(EPIC_BUILD_SDL "Build the SDL2 static viewer, physics sandboxes and partial EP1 M3a/M3b game" ON)
option(EPIC_SANITIZE "Build this project's code with AddressSanitizer (plus UBSan outside MSVC)" OFF)
option(EPIC_FETCH_SDL "Fetch the pinned SDL2 release when no system SDL2 is found" ON)
set(EPIC_VERSION "dev" CACHE STRING "Version of a release; any other text never looks for updates")
if(EPIC_VERSION STREQUAL "")
    set(EPIC_VERSION "dev")
endif()
set(EPIC_TEST_DATA_DIR "${CMAKE_CURRENT_SOURCE_DIR}/data" CACHE PATH "Default directory for optional real-data tests")
set(EPIC_SDL2_STUB_LIB "" CACHE FILEPATH "Optional link-only SDL2 stub library (PortMaster)")
set(EPIC_SDL2_HEADERS "" CACHE PATH "SDL2 headers matching EPIC_SDL2_STUB_LIB")

# Pinned libopenmpt 0.8.11 baseline for offline and real-time PSM music. The
# archive is fetched into the build tree and is never vendored in the checkout.
include(cmake/Libopenmpt.cmake)
if(NOT MSVC)
    # libopenmpt assertions use __FILE__ even in Release (including
    # MPT_ASSERT_ALWAYS). Keep diagnostics without embedding host/build paths
    # in stripped PortMaster executables; do not disable assertions or baseline
    # components to hide those strings.
    target_compile_options(epic_libopenmpt PRIVATE
        "-fmacro-prefix-map=${EPIC_LIBOPENMPT_SOURCE_DIR}=libopenmpt-0.8.11"
    )
endif()

# After libopenmpt: only this project's own code is checked.
if(EPIC_SANITIZE)
    if(MSVC)
        add_compile_options(/fsanitize=address /Zi)
        add_link_options(/INCREMENTAL:NO /DEBUG)
        # libopenmpt is not instrumented: the two may not disagree on these annotations.
        add_compile_definitions(_DISABLE_VECTOR_ANNOTATION _DISABLE_STRING_ANNOTATION _DISABLE_OPTIONAL_ANNOTATION)
    else()
        add_compile_options(-fsanitize=address,undefined -fno-sanitize-recover=all -g)
        add_link_options(-fsanitize=address,undefined)
    endif()
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_library(epic_core
    src/core/binary_reader.cpp
    src/core/data_locator.cpp
    src/core/help_file.cpp
    src/core/id_file.cpp
    src/core/intro_file.cpp
    src/core/menu_program.cpp
    src/core/menu_state.cpp
    src/core/text_screen.cpp
    src/core/mz_image.cpp
    src/core/pcx.cpp
    src/core/persistence.cpp
    src/core/sha256.cpp
    src/core/version.cpp
)
add_library(epic::core ALIAS epic_core)
target_include_directories(epic_core PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_compile_features(epic_core PUBLIC cxx_std_20)
target_compile_definitions(epic_core PRIVATE _CRT_SECURE_NO_WARNINGS)

add_library(epic_engine
    src/engine/audio.cpp
    src/engine/palette.cpp
    src/engine/physics_data.cpp
    src/engine/sprites.cpp
    src/engine/table_assets.cpp
)
add_library(epic::engine ALIAS epic_engine)
target_include_directories(epic_engine PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_compile_features(epic_engine PUBLIC cxx_std_20)
target_link_libraries(epic_engine PUBLIC epic::core)
if(NOT MSVC)
    # The existing palette code uses floating point; keep its evaluation and
    # all dependents consistent as well as the integer-only classic engine.
    target_compile_options(epic_engine PUBLIC -ffp-contract=off)
endif()

# SDL-independent SFX mixing and deterministic offline PCM/WAV rendering.
# Bank conversion, sample storage and all four voices are allocated here on the
# control thread, never in the real-time callback.
add_library(epic_audio
    src/audio/offline.cpp
    src/audio/psm_music.cpp
    src/audio/sfx_mixer.cpp
)
add_library(epic::audio ALIAS epic_audio)
target_include_directories(epic_audio PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_compile_features(epic_audio PUBLIC cxx_std_20)
target_link_libraries(epic_audio PUBLIC epic::engine epic::libopenmpt)
if(NOT MSVC)
    target_compile_options(epic_audio PUBLIC -ffp-contract=off)
endif()

# The original's menu and help pages. No SDL: a host gives the retraces, keys and sounds.
add_library(epic_ui
    src/ui/dot_text.cpp
    src/ui/help_viewer.cpp
    src/ui/main_menu.cpp
    src/ui/menu_screen.cpp
)
add_library(epic::ui ALIAS epic_ui)
target_include_directories(epic_ui PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_compile_features(epic_ui PUBLIC cxx_std_20)
target_link_libraries(epic_ui PUBLIC epic::core)

# Deterministic classic physics and bounded scenario/trace support. This target
# deliberately has no SDL or platform/framebuffer dependency.
add_library(epic_game
    src/game/classic_physics.cpp
    src/game/ep1_rules.cpp
    src/game/ep1_dmd_data.cpp
    src/game/ep1_dmd_kernel.cpp
    src/game/ep1_sound.cpp
    src/game/ep2_rules.cpp
    src/game/ep3_rules.cpp
    src/game/ep4_rules.cpp
    src/game/ep5_rules.cpp
    src/game/ep6_rules.cpp
    src/game/ep7_rules.cpp
    src/game/ep8_rules.cpp
    src/game/ep9_rules.cpp
    src/game/bumper_value_rules.cpp
    src/game/ep10_rules.cpp
    src/game/ep11_rules.cpp
    src/game/ep12_rules.cpp
    src/game/ep13_rules.cpp
    src/game/panel_dmd.cpp
    src/game/panel_rules.cpp
    src/game/json.cpp
    src/game/rules.cpp
    src/game/scenario.cpp
    src/game/table_rules.cpp
    src/game/trace.cpp
)
add_library(epic::game ALIAS epic_game)
target_include_directories(epic_game PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_compile_features(epic_game PUBLIC cxx_std_20)
target_link_libraries(epic_game PUBLIC epic::engine)
if(NOT MSVC)
    # PUBLIC so every consumer gets the same no-contraction setting. Classic
    # physics itself is integer-only; this also covers any enhanced float code.
    target_compile_options(epic_game PUBLIC -ffp-contract=off)
endif()

# The indexed renderer, CLI and BMP writer deliberately have no SDL dependency,
# so their synthetic tests and headless use remain host-side and deterministic.
add_library(epic_viewer
    src/platform/framebuffer.cpp
    src/platform/viewer.cpp
    src/platform/viewer_options.cpp
)
add_library(epic::viewer ALIAS epic_viewer)
target_include_directories(epic_viewer PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_compile_features(epic_viewer PUBLIC cxx_std_20)
target_link_libraries(epic_viewer PUBLIC epic::game)

# The updates of the port itself: the network and its files, without SDL.
find_package(Threads REQUIRED)
add_library(epic_update
    src/update/archive.cpp
    src/update/http_get.cpp
    src/update/json.cpp
    src/update/process.cpp
    src/update/release.cpp
    src/update/self_update.cpp
    src/update/update_checker.cpp
)
add_library(epic::update ALIAS epic_update)
target_include_directories(epic_update PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_compile_features(epic_update PUBLIC cxx_std_20)
target_link_libraries(epic_update PUBLIC epic::core Threads::Threads ${CMAKE_DL_LIBS})
if(WIN32)
    target_link_libraries(epic_update PRIVATE winhttp)
endif()

# EP1/EP2/limited-EP13 interactive/headless bounded-sandbox integration plus
# the optional partial EP1 M3a/M3b game. This library has no SDL dependency; only
# the windowed adapter and SDL key/button translation link SDL.
add_library(epic_play
    src/platform/game_audio.cpp
    src/platform/game_presentation.cpp
    src/platform/launcher.cpp
    src/platform/play_input.cpp
    src/platform/play_sandbox.cpp
    src/platform/updates.cpp
)
add_library(epic::play ALIAS epic_play)
target_include_directories(epic_play PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_compile_features(epic_play PUBLIC cxx_std_20)
target_link_libraries(epic_play PUBLIC epic::viewer epic::audio epic::update)

add_executable(epic-data tools/native/epic_data.cpp)
target_compile_features(epic-data PRIVATE cxx_std_20)
target_link_libraries(epic-data PRIVATE epic::engine)

add_executable(epic-physics tools/native/epic_physics.cpp)
target_compile_features(epic-physics PRIVATE cxx_std_20)
target_link_libraries(epic-physics PRIVATE epic::game epic::viewer epic::play)

function(epic_enable_warnings target)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /permissive- /EHsc)
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic)
    endif()
endfunction()

epic_enable_warnings(epic_core)
epic_enable_warnings(epic_engine)
epic_enable_warnings(epic_audio)
epic_enable_warnings(epic_ui)
epic_enable_warnings(epic_game)
epic_enable_warnings(epic_viewer)
epic_enable_warnings(epic_play)
epic_enable_warnings(epic_update)
epic_enable_warnings(epic-data)
epic_enable_warnings(epic-physics)

if(EPIC_BUILD_SDL)
    if(EPIC_SDL2_STUB_LIB)
        if(NOT EPIC_SDL2_HEADERS)
            message(FATAL_ERROR "EPIC_SDL2_HEADERS is required with EPIC_SDL2_STUB_LIB")
        endif()
        if(WIN32 AND EPIC_SDL2_STUB_LIB MATCHES "\\.lib$")
            add_library(epic_sdl2 UNKNOWN IMPORTED GLOBAL)
            set_target_properties(epic_sdl2 PROPERTIES
                IMPORTED_LOCATION "${EPIC_SDL2_STUB_LIB}"
                INTERFACE_INCLUDE_DIRECTORIES "${EPIC_SDL2_HEADERS}"
            )
        else()
            add_library(epic_sdl2 SHARED IMPORTED GLOBAL)
            set_target_properties(epic_sdl2 PROPERTIES
                IMPORTED_LOCATION "${EPIC_SDL2_STUB_LIB}"
                IMPORTED_SONAME "libSDL2-2.0.so.0"
                INTERFACE_INCLUDE_DIRECTORIES "${EPIC_SDL2_HEADERS}"
            )
        endif()
        set(EPIC_SDL2_TARGET epic_sdl2)
    else()
        # Prefer a system package/config. Variable-based FindSDL2 modules are
        # wrapped as an imported interface when they do not define a target.
        find_package(SDL2 QUIET)
        if(TARGET SDL2::SDL2)
            set(EPIC_SDL2_TARGET SDL2::SDL2)
        elseif(TARGET SDL2::SDL2-static)
            set(EPIC_SDL2_TARGET SDL2::SDL2-static)
        elseif(SDL2_FOUND AND (SDL2_LIBRARIES OR SDL2_LIBRARY))
            add_library(epic_sdl2_system INTERFACE IMPORTED GLOBAL)
            set_target_properties(epic_sdl2_system PROPERTIES
                INTERFACE_INCLUDE_DIRECTORIES "${SDL2_INCLUDE_DIRS};${SDL2_INCLUDE_DIR}"
                INTERFACE_LINK_LIBRARIES "${SDL2_LIBRARIES};${SDL2_LIBRARY}"
            )
            set(EPIC_SDL2_TARGET epic_sdl2_system)
        elseif(EPIC_FETCH_SDL)
            include(FetchContent)
            set(SDL_SHARED OFF CACHE BOOL "" FORCE)
            set(SDL_STATIC ON CACHE BOOL "" FORCE)
            set(SDL_TEST OFF CACHE BOOL "" FORCE)
            set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
            FetchContent_Declare(SDL2
                DOWNLOAD_EXTRACT_TIMESTAMP TRUE
                URL https://github.com/libsdl-org/SDL/releases/download/release-2.32.10/SDL2-2.32.10.tar.gz
                    https://www.libsdl.org/release/SDL2-2.32.10.tar.gz
                URL_HASH SHA256=5f5993c530f084535c65a6879e9b26ad441169b3e25d789d83287040a9ca5165
            )
            FetchContent_MakeAvailable(SDL2)
            if(TARGET SDL2::SDL2-static)
                set(EPIC_SDL2_TARGET SDL2::SDL2-static)
            elseif(TARGET SDL2::SDL2)
                set(EPIC_SDL2_TARGET SDL2::SDL2)
            else()
                message(FATAL_ERROR "The pinned SDL2 source did not define an SDL2 target")
            endif()
        else()
            message(FATAL_ERROR
                "SDL2 was not found and EPIC_FETCH_SDL=OFF. Install SDL2, enable "
                "EPIC_FETCH_SDL, or provide EPIC_SDL2_STUB_LIB and EPIC_SDL2_HEADERS.")
        endif()
    endif()

    add_library(epic_audio_sdl src/audio/sdl_audio.cpp)
    add_library(epic::audio_sdl ALIAS epic_audio_sdl)
    target_include_directories(epic_audio_sdl PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src")
    target_compile_features(epic_audio_sdl PUBLIC cxx_std_20)
    target_link_libraries(epic_audio_sdl PUBLIC epic::audio ${EPIC_SDL2_TARGET})
    epic_enable_warnings(epic_audio_sdl)

    add_library(epic_play_sdl
        src/platform/launcher_sdl_input.cpp
        src/platform/menu_keys.cpp
        src/platform/play_sdl_input.cpp
        src/platform/sdl_display.cpp
    )
    add_library(epic::play_sdl ALIAS epic_play_sdl)
    target_include_directories(epic_play_sdl PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src")
    target_compile_features(epic_play_sdl PUBLIC cxx_std_20)
    target_link_libraries(epic_play_sdl PUBLIC epic::play epic::ui ${EPIC_SDL2_TARGET})
    epic_enable_warnings(epic_play_sdl)

    add_executable(epic-pinball
        src/main.cpp
        src/platform/menu_app.cpp
        src/platform/sdl_app.cpp
    )
    target_compile_features(epic-pinball PRIVATE cxx_std_20)
    target_link_libraries(epic-pinball PRIVATE epic::play epic::play_sdl epic::audio_sdl ${EPIC_SDL2_TARGET})
    target_compile_definitions(epic-pinball PRIVATE
        EPIC_VERSION="${EPIC_VERSION}"
        SDL_MAIN_HANDLED
        _CRT_SECURE_NO_WARNINGS
    )
    epic_enable_warnings(epic-pinball)

    if(WIN32)
        enable_language(RC)
        target_sources(epic-pinball PRIVATE src/platform/icon.rc)
        set_source_files_properties(src/platform/icon.rc PROPERTIES
            OBJECT_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/src/platform/icon.ico"
        )
    endif()
endif()

# Never leak a host/build SDL path into desktop or PortMaster executables.
# PortMaster resolves SDL2 through the firmware, not through our link-only stub.
foreach(target epic-data epic-physics epic-pinball)
    if(TARGET ${target})
        set_target_properties(${target} PROPERTIES
            SKIP_BUILD_RPATH TRUE
            BUILD_WITH_INSTALL_RPATH TRUE
            INSTALL_RPATH ""
        )
    endif()
endforeach()

if(EPIC_BUILD_TESTS)
    enable_testing()

    add_executable(epic-unit-tests
        tests/test_main.cpp
        tests/test_core.cpp
        tests/test_formats.cpp
        tests/test_viewer.cpp
        tests/persistence_tests.cpp
        tests/menu_tests.cpp
    )
    target_compile_features(epic-unit-tests PRIVATE cxx_std_20)
    target_link_libraries(epic-unit-tests PRIVATE epic::viewer epic::ui)
    target_compile_definitions(epic-unit-tests PRIVATE _CRT_SECURE_NO_WARNINGS)
    epic_enable_warnings(epic-unit-tests)
    add_test(NAME epic.unit COMMAND epic-unit-tests)

    add_executable(epic-persistence-process-tests tests/persistence_process_main.cpp)
    target_compile_features(epic-persistence-process-tests PRIVATE cxx_std_20)
    target_link_libraries(epic-persistence-process-tests PRIVATE epic::core)
    target_compile_definitions(epic-persistence-process-tests PRIVATE _CRT_SECURE_NO_WARNINGS)
    epic_enable_warnings(epic-persistence-process-tests)
    add_test(NAME epic.persistence_process COMMAND epic-persistence-process-tests)
    set_tests_properties(epic.persistence_process PROPERTIES TIMEOUT 60)

    add_executable(epic-physics-tests
        tests/test_main.cpp
        tests/physics_tests.cpp
        tests/ep1_rules_tests.cpp
        tests/ep1_sound_tests.cpp
        tests/ep2_physics_tests.cpp
        tests/ep13_physics_tests.cpp
    )
    target_compile_features(epic-physics-tests PRIVATE cxx_std_20)
    target_link_libraries(epic-physics-tests PRIVATE epic::game)
    target_compile_definitions(epic-physics-tests PRIVATE _CRT_SECURE_NO_WARNINGS)
    epic_enable_warnings(epic-physics-tests)
    add_test(NAME epic.physics_unit COMMAND epic-physics-tests)

    add_executable(epic-dmd-semantics-tests
        tests/test_main.cpp
        tests/ep1_dmd_semantics_tests.cpp
        src/game/ep1_dmd_semantics.cpp
    )
    target_compile_features(epic-dmd-semantics-tests PRIVATE cxx_std_20)
    target_link_libraries(epic-dmd-semantics-tests PRIVATE epic::core)
    target_compile_definitions(epic-dmd-semantics-tests PRIVATE _CRT_SECURE_NO_WARNINGS)
    epic_enable_warnings(epic-dmd-semantics-tests)
    add_test(NAME epic.dmd_semantics COMMAND epic-dmd-semantics-tests)

    add_executable(epic-dmd-semantics-real-data-tests
        tests/ep1_dmd_semantics_real_main.cpp
        src/game/ep1_dmd_semantics.cpp
    )
    target_compile_features(epic-dmd-semantics-real-data-tests PRIVATE cxx_std_20)
    target_link_libraries(epic-dmd-semantics-real-data-tests PRIVATE epic::core)
    target_compile_definitions(epic-dmd-semantics-real-data-tests PRIVATE
        EPIC_TEST_DATA_DIR="${EPIC_TEST_DATA_DIR}"
        _CRT_SECURE_NO_WARNINGS
    )
    epic_enable_warnings(epic-dmd-semantics-real-data-tests)
    add_test(NAME epic.dmd_semantics_real_data
        COMMAND epic-dmd-semantics-real-data-tests --data "${EPIC_TEST_DATA_DIR}"
    )
    set_tests_properties(epic.dmd_semantics_real_data PROPERTIES SKIP_RETURN_CODE 77)

    # Native strict AL=1 is intentionally test-only. Both targets compile the
    # isolated runner directly and link only epic::core; neither epic_game nor
    # any production/presentation target contains this module. The real test
    # independently reads verified EXE data and needs no DMD decoder backend.
    add_executable(epic-strict-al1-tests
        tests/test_main.cpp
        tests/ep1_strict_al1_tests.cpp
        src/game/ep1_strict_al1.cpp
    )
    target_compile_features(epic-strict-al1-tests PRIVATE cxx_std_20)
    target_link_libraries(epic-strict-al1-tests PRIVATE epic::core)
    target_compile_definitions(epic-strict-al1-tests PRIVATE _CRT_SECURE_NO_WARNINGS)
    epic_enable_warnings(epic-strict-al1-tests)
    add_test(NAME epic.strict_al1 COMMAND epic-strict-al1-tests)

    add_executable(epic-strict-al1-real-data-tests
        tests/ep1_strict_al1_real_main.cpp
        src/game/ep1_strict_al1.cpp
    )
    target_compile_features(epic-strict-al1-real-data-tests PRIVATE cxx_std_20)
    target_link_libraries(epic-strict-al1-real-data-tests PRIVATE epic::core)
    target_compile_definitions(epic-strict-al1-real-data-tests PRIVATE
        EPIC_TEST_DATA_DIR="${EPIC_TEST_DATA_DIR}"
        _CRT_SECURE_NO_WARNINGS
    )
    epic_enable_warnings(epic-strict-al1-real-data-tests)
    add_test(NAME epic.strict_al1_real_data
        COMMAND epic-strict-al1-real-data-tests --data "${EPIC_TEST_DATA_DIR}"
    )
    set_tests_properties(epic.strict_al1_real_data PROPERTIES SKIP_RETURN_CODE 77)

    # Native strict AL=3 is also intentionally test-only. These targets compile
    # the isolated runner directly and link only epic::core (used by the real
    # data reader); epic_game and production/presentation targets are unchanged.
    add_executable(epic-strict-al3-tests
        tests/test_main.cpp
        tests/ep1_strict_al3_tests.cpp
        src/game/ep1_strict_al3.cpp
    )
    target_compile_features(epic-strict-al3-tests PRIVATE cxx_std_20)
    target_link_libraries(epic-strict-al3-tests PRIVATE epic::core)
    target_compile_definitions(epic-strict-al3-tests PRIVATE _CRT_SECURE_NO_WARNINGS)
    epic_enable_warnings(epic-strict-al3-tests)
    add_test(NAME epic.strict_al3 COMMAND epic-strict-al3-tests)

    add_executable(epic-strict-al3-real-data-tests
        tests/ep1_strict_al3_real_main.cpp
        src/game/ep1_strict_al3.cpp
    )
    target_compile_features(epic-strict-al3-real-data-tests PRIVATE cxx_std_20)
    target_link_libraries(epic-strict-al3-real-data-tests PRIVATE epic::core)
    target_compile_definitions(epic-strict-al3-real-data-tests PRIVATE
        EPIC_TEST_DATA_DIR="${EPIC_TEST_DATA_DIR}"
        _CRT_SECURE_NO_WARNINGS
    )
    epic_enable_warnings(epic-strict-al3-real-data-tests)
    add_test(NAME epic.strict_al3_real_data
        COMMAND epic-strict-al3-real-data-tests --data "${EPIC_TEST_DATA_DIR}"
    )
    set_tests_properties(epic.strict_al3_real_data PROPERTIES SKIP_RETURN_CODE 77)

    # Production DMD kernel (inside epic_game) against the independent runners,
    # which stay compiled into test targets only.
    add_executable(epic-dmd-kernel-tests
        tests/test_main.cpp
        tests/ep1_dmd_kernel_tests.cpp
        tests/panel_dmd_tests.cpp
        src/game/ep1_strict_al1.cpp
        src/game/ep1_strict_al3.cpp
    )
    add_executable(epic-dmd-kernel-real-data-tests
        tests/ep1_dmd_kernel_real_main.cpp
        src/game/ep1_strict_al1.cpp
        src/game/ep1_strict_al3.cpp
    )
    foreach(target epic-dmd-kernel-tests epic-dmd-kernel-real-data-tests)
        target_compile_features(${target} PRIVATE cxx_std_20)
        target_link_libraries(${target} PRIVATE epic::play)
        target_compile_definitions(${target} PRIVATE
            EPIC_TEST_DATA_DIR="${EPIC_TEST_DATA_DIR}"
            _CRT_SECURE_NO_WARNINGS
        )
        epic_enable_warnings(${target})
    endforeach()
    add_test(NAME epic.dmd_kernel COMMAND epic-dmd-kernel-tests)
    add_test(NAME epic.dmd_kernel_real_data
        COMMAND epic-dmd-kernel-real-data-tests --data "${EPIC_TEST_DATA_DIR}"
    )
    set_tests_properties(epic.dmd_kernel_real_data PROPERTIES SKIP_RETURN_CODE 77)

    add_executable(epic-play-tests
        tests/test_main.cpp
        tests/play_tests.cpp
        tests/ep1_presentation_tests.cpp
        tests/ep1_dmd_data_tests.cpp
        tests/launcher_tests.cpp
        tests/high_score_tests.cpp
        tests/updates_tests.cpp
    )
    target_compile_features(epic-play-tests PRIVATE cxx_std_20)
    target_link_libraries(epic-play-tests PRIVATE epic::play)
    target_compile_definitions(epic-play-tests PRIVATE _CRT_SECURE_NO_WARNINGS)
    if(TARGET epic_play_sdl)
        target_link_libraries(epic-play-tests PRIVATE epic::play_sdl)
        target_compile_definitions(epic-play-tests PRIVATE EPIC_PLAY_HAS_SDL=1)
    endif()
    epic_enable_warnings(epic-play-tests)
    add_test(NAME epic.play_unit COMMAND epic-play-tests)

    add_executable(epic-update-tests tests/update_tests.cpp)
    target_link_libraries(epic-update-tests PRIVATE epic::update)
    epic_enable_warnings(epic-update-tests)
    add_test(NAME epic.update COMMAND epic-update-tests)

    set(EPIC_AUDIO_TEST_SOURCES
        tests/test_main.cpp
        tests/audio_tests.cpp
    )
    if(TARGET epic_audio_sdl)
        list(APPEND EPIC_AUDIO_TEST_SOURCES tests/audio_sdl_tests.cpp)
    endif()
    add_executable(epic-audio-tests ${EPIC_AUDIO_TEST_SOURCES})
    target_compile_features(epic-audio-tests PRIVATE cxx_std_20)
    target_link_libraries(epic-audio-tests PRIVATE epic::play epic::audio)
    target_compile_definitions(epic-audio-tests PRIVATE _CRT_SECURE_NO_WARNINGS)
    if(TARGET epic_audio_sdl)
        target_link_libraries(epic-audio-tests PRIVATE epic::audio_sdl)
        target_compile_definitions(epic-audio-tests PRIVATE SDL_MAIN_HANDLED)
    endif()
    epic_enable_warnings(epic-audio-tests)
    add_test(NAME epic.audio_unit COMMAND epic-audio-tests)
    set_tests_properties(epic.audio_unit PROPERTIES
        ENVIRONMENT "SDL_VIDEODRIVER=dummy;SDL_AUDIODRIVER=dummy"
    )

    add_executable(epic-psm-music-tests
        tests/test_main.cpp
        tests/psm_music_tests.cpp
        tests/psm_music_option_tests.cpp
    )
    target_compile_features(epic-psm-music-tests PRIVATE cxx_std_20)
    target_link_libraries(epic-psm-music-tests PRIVATE epic::audio epic::core epic::viewer)
    target_compile_definitions(epic-psm-music-tests PRIVATE _CRT_SECURE_NO_WARNINGS)
    epic_enable_warnings(epic-psm-music-tests)
    add_test(NAME epic.psm_music_unit COMMAND epic-psm-music-tests)

    add_executable(epic-real-data-tests tests/real_data_main.cpp)
    target_compile_features(epic-real-data-tests PRIVATE cxx_std_20)
    target_link_libraries(epic-real-data-tests PRIVATE epic::engine)
    target_compile_definitions(epic-real-data-tests PRIVATE
        EPIC_SOURCE_DATA_DIR="${EPIC_TEST_DATA_DIR}"
        _CRT_SECURE_NO_WARNINGS
    )
    epic_enable_warnings(epic-real-data-tests)
    add_test(NAME epic.real_data COMMAND epic-real-data-tests)
    set_tests_properties(epic.real_data PROPERTIES SKIP_RETURN_CODE 77)

    add_executable(epic-audio-real-data-tests tests/audio_real_data_main.cpp)
    target_compile_features(epic-audio-real-data-tests PRIVATE cxx_std_20)
    target_link_libraries(epic-audio-real-data-tests PRIVATE epic::audio)
    target_compile_definitions(epic-audio-real-data-tests PRIVATE
        EPIC_SOURCE_DATA_DIR="${EPIC_TEST_DATA_DIR}"
        _CRT_SECURE_NO_WARNINGS
    )
    epic_enable_warnings(epic-audio-real-data-tests)
    add_test(NAME epic.audio_real_data COMMAND epic-audio-real-data-tests)
    set_tests_properties(epic.audio_real_data PROPERTIES SKIP_RETURN_CODE 77)

    add_executable(epic-psm-music-real-data-tests tests/psm_music_real_data_main.cpp)
    target_compile_features(epic-psm-music-real-data-tests PRIVATE cxx_std_20)
    target_link_libraries(epic-psm-music-real-data-tests PRIVATE epic::audio epic::core)
    target_compile_definitions(epic-psm-music-real-data-tests PRIVATE
        EPIC_SOURCE_DATA_DIR="${EPIC_TEST_DATA_DIR}"
        _CRT_SECURE_NO_WARNINGS
    )
    epic_enable_warnings(epic-psm-music-real-data-tests)
    add_test(NAME epic.psm_music_real_data COMMAND epic-psm-music-real-data-tests)
    set_tests_properties(epic.psm_music_real_data PROPERTIES SKIP_RETURN_CODE 77)

    add_executable(epic-psm-music-offline-integration-tests
        tests/psm_music_offline_integration_main.cpp
    )
    target_compile_features(epic-psm-music-offline-integration-tests PRIVATE cxx_std_20)
    target_link_libraries(epic-psm-music-offline-integration-tests PRIVATE epic::play epic::audio epic::core)
    target_compile_definitions(epic-psm-music-offline-integration-tests PRIVATE _CRT_SECURE_NO_WARNINGS)
    epic_enable_warnings(epic-psm-music-offline-integration-tests)
    add_test(NAME epic.psm_music_offline_integration
        COMMAND epic-psm-music-offline-integration-tests
                --data "${EPIC_TEST_DATA_DIR}"
                --scenarios "${CMAKE_CURRENT_SOURCE_DIR}/scenarios"
                --output "${CMAKE_CURRENT_BINARY_DIR}/psm-music-offline"
    )
    set_tests_properties(epic.psm_music_offline_integration PROPERTIES SKIP_RETURN_CODE 77)

    add_executable(epic-table-games-tests tests/table_games_main.cpp)
    target_compile_features(epic-table-games-tests PRIVATE cxx_std_20)
    target_link_libraries(epic-table-games-tests PRIVATE epic::play)
    epic_enable_warnings(epic-table-games-tests)
    foreach(table IN ITEMS 2 3 4 5 6 7 8 9 10 11 12 13)
        add_test(NAME epic.ep${table}_demo_game
            COMMAND epic-table-games-tests "${EPIC_TEST_DATA_DIR}" ${table})
        set_tests_properties(epic.ep${table}_demo_game PROPERTIES SKIP_RETURN_CODE 77)
    endforeach()

    add_executable(epic-menu-real-data-tests tests/menu_real_data_main.cpp)
    target_compile_features(epic-menu-real-data-tests PRIVATE cxx_std_20)
    target_link_libraries(epic-menu-real-data-tests PRIVATE epic::ui epic::viewer)
    target_compile_definitions(epic-menu-real-data-tests PRIVATE
        EPIC_TEST_DATA_DIR="${EPIC_TEST_DATA_DIR}" _CRT_SECURE_NO_WARNINGS)
    epic_enable_warnings(epic-menu-real-data-tests)
    add_test(NAME epic.menu_real_data COMMAND epic-menu-real-data-tests "${EPIC_TEST_DATA_DIR}")
    set_tests_properties(epic.menu_real_data PROPERTIES SKIP_RETURN_CODE 77)

    # A local comparison tool, not a test: see tests/table_rules_probe_main.cpp.
    add_executable(epic-table-rules-probe tests/table_rules_probe_main.cpp)
    target_compile_features(epic-table-rules-probe PRIVATE cxx_std_20)
    target_link_libraries(epic-table-rules-probe PRIVATE epic::game)

    add_executable(epic-physics-real-data-tests tests/physics_real_data_main.cpp)
    target_compile_features(epic-physics-real-data-tests PRIVATE cxx_std_20)
    target_link_libraries(epic-physics-real-data-tests PRIVATE epic::game)
    target_compile_definitions(epic-physics-real-data-tests PRIVATE
        EPIC_SOURCE_DATA_DIR="${EPIC_TEST_DATA_DIR}"
        EPIC_SOURCE_SCENARIO_DIR="${CMAKE_CURRENT_SOURCE_DIR}/scenarios"
        _CRT_SECURE_NO_WARNINGS
    )
    epic_enable_warnings(epic-physics-real-data-tests)
    add_test(NAME epic.physics_real_data COMMAND epic-physics-real-data-tests)
    set_tests_properties(epic.physics_real_data PROPERTIES SKIP_RETURN_CODE 77)

    add_executable(epic-ep7-headless-tests tests/ep7_headless_main.cpp)
    target_compile_features(epic-ep7-headless-tests PRIVATE cxx_std_20)
    target_link_libraries(epic-ep7-headless-tests PRIVATE epic::game)
    target_compile_definitions(epic-ep7-headless-tests PRIVATE _CRT_SECURE_NO_WARNINGS)
    epic_enable_warnings(epic-ep7-headless-tests)
    add_test(NAME epic.ep7_headless
        COMMAND epic-ep7-headless-tests
                --data "${EPIC_TEST_DATA_DIR}"
                --physics "$<TARGET_FILE:epic-physics>"
                --scenario "${CMAKE_CURRENT_SOURCE_DIR}/scenarios/ep7-flat-wall.json"
    )
    set_tests_properties(epic.ep7_headless PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 60)

    add_executable(epic-ep2-static-scenario-tests tests/ep2_static_scenarios_main.cpp)
    target_compile_features(epic-ep2-static-scenario-tests PRIVATE cxx_std_20)
    target_link_libraries(epic-ep2-static-scenario-tests PRIVATE epic::game)
    target_compile_definitions(epic-ep2-static-scenario-tests PRIVATE
        EPIC_SOURCE_DATA_DIR="${EPIC_TEST_DATA_DIR}"
        _CRT_SECURE_NO_WARNINGS
    )
    epic_enable_warnings(epic-ep2-static-scenario-tests)
    add_test(NAME epic.ep2_static_scenarios COMMAND epic-ep2-static-scenario-tests)
    set_tests_properties(epic.ep2_static_scenarios PROPERTIES SKIP_RETURN_CODE 77)

    add_executable(epic-ep13-real-data-tests tests/ep13_real_data_main.cpp)
    target_compile_features(epic-ep13-real-data-tests PRIVATE cxx_std_20)
    target_link_libraries(epic-ep13-real-data-tests PRIVATE epic::game)
    target_compile_definitions(epic-ep13-real-data-tests PRIVATE
        EPIC_SOURCE_DATA_DIR="${EPIC_TEST_DATA_DIR}"
        _CRT_SECURE_NO_WARNINGS
    )
    epic_enable_warnings(epic-ep13-real-data-tests)
    add_test(NAME epic.ep13_real_data COMMAND epic-ep13-real-data-tests)
    set_tests_properties(epic.ep13_real_data PROPERTIES SKIP_RETURN_CODE 77)

    add_executable(epic-ep13-static-scenario-tests tests/ep13_static_scenarios_main.cpp)
    target_compile_features(epic-ep13-static-scenario-tests PRIVATE cxx_std_20)
    target_link_libraries(epic-ep13-static-scenario-tests PRIVATE epic::game)
    target_compile_definitions(epic-ep13-static-scenario-tests PRIVATE
        EPIC_SOURCE_DATA_DIR="${EPIC_TEST_DATA_DIR}"
        _CRT_SECURE_NO_WARNINGS
    )
    epic_enable_warnings(epic-ep13-static-scenario-tests)
    add_test(NAME epic.ep13_static_scenarios COMMAND epic-ep13-static-scenario-tests)
    set_tests_properties(epic.ep13_static_scenarios PROPERTIES SKIP_RETURN_CODE 77)

    add_executable(epic-viewer-real-data-tests tests/viewer_real_data_main.cpp)
    target_compile_features(epic-viewer-real-data-tests PRIVATE cxx_std_20)
    target_link_libraries(epic-viewer-real-data-tests PRIVATE epic::viewer)
    target_compile_definitions(epic-viewer-real-data-tests PRIVATE
        EPIC_SOURCE_DATA_DIR="${EPIC_TEST_DATA_DIR}"
        _CRT_SECURE_NO_WARNINGS
    )
    epic_enable_warnings(epic-viewer-real-data-tests)
    add_test(NAME epic.viewer_real_data COMMAND epic-viewer-real-data-tests)
    set_tests_properties(epic.viewer_real_data PROPERTIES SKIP_RETURN_CODE 77)

    if(TARGET epic-pinball)
        add_executable(epic-sdl-pixel-tests tests/sdl_pixel_test.cpp)
        target_compile_features(epic-sdl-pixel-tests PRIVATE cxx_std_20)
        target_link_libraries(epic-sdl-pixel-tests PRIVATE epic::viewer epic::play epic::play_sdl ${EPIC_SDL2_TARGET})
        target_compile_definitions(epic-sdl-pixel-tests PRIVATE SDL_MAIN_HANDLED)
        epic_enable_warnings(epic-sdl-pixel-tests)
        add_test(NAME epic.sdl_pixel COMMAND epic-sdl-pixel-tests)
        add_test(NAME epic.sdl_smoke COMMAND epic-pinball --smoke-test --frames 2)
        set_tests_properties(epic.sdl_pixel epic.sdl_smoke PROPERTIES
            ENVIRONMENT "SDL_VIDEODRIVER=dummy;SDL_AUDIODRIVER=dummy"
        )

        # Same window loop as the program, with SDL events pushed by the test.
        add_executable(epic-quit-screen-tests tests/quit_screen_sdl_main.cpp src/platform/menu_app.cpp
            src/platform/sdl_app.cpp)
        target_compile_features(epic-quit-screen-tests PRIVATE cxx_std_20)
        target_link_libraries(epic-quit-screen-tests PRIVATE epic::play epic::play_sdl epic::audio_sdl
            ${EPIC_SDL2_TARGET})
        target_compile_definitions(epic-quit-screen-tests PRIVATE
            EPIC_VERSION="${EPIC_VERSION}"
            SDL_MAIN_HANDLED
            _CRT_SECURE_NO_WARNINGS
        )
        epic_enable_warnings(epic-quit-screen-tests)
        foreach(case keyboard controller hotkey simple demo intro score menu)
            add_test(NAME epic.quit_screen_${case}
                COMMAND epic-quit-screen-tests --data "${EPIC_TEST_DATA_DIR}" --case ${case})
            set_tests_properties(epic.quit_screen_${case} PROPERTIES
                SKIP_RETURN_CODE 77 TIMEOUT 60
                ENVIRONMENT "SDL_VIDEODRIVER=dummy;SDL_AUDIODRIVER=dummy"
            )
        endforeach()

        add_executable(epic-play-integration-tests tests/play_integration_main.cpp)
        target_compile_features(epic-play-integration-tests PRIVATE cxx_std_20)
        target_link_libraries(epic-play-integration-tests PRIVATE epic::play)
        target_compile_definitions(epic-play-integration-tests PRIVATE _CRT_SECURE_NO_WARNINGS)
        epic_enable_warnings(epic-play-integration-tests)

        add_test(NAME epic.play_parity
            COMMAND epic-play-integration-tests --mode parity
                    --data "${EPIC_TEST_DATA_DIR}"
                    --pinball "$<TARGET_FILE:epic-pinball>"
                    --physics "$<TARGET_FILE:epic-physics>"
        )
        set_tests_properties(epic.play_parity PROPERTIES
            SKIP_RETURN_CODE 77
            # Invalid drivers prove that scripted play never initializes SDL.
            ENVIRONMENT "SDL_VIDEODRIVER=epic_invalid_driver;SDL_AUDIODRIVER=epic_invalid_driver"
        )
        add_test(NAME epic.play_sdl_smoke
            COMMAND epic-play-integration-tests --mode smoke
                    --data "${EPIC_TEST_DATA_DIR}"
                    --pinball "$<TARGET_FILE:epic-pinball>"
                    --physics "$<TARGET_FILE:epic-physics>"
        )
        set_tests_properties(epic.play_sdl_smoke PROPERTIES
            SKIP_RETURN_CODE 77
            ENVIRONMENT "SDL_VIDEODRIVER=dummy;SDL_AUDIODRIVER=dummy"
        )

        add_executable(epic-ep2-play-integration-tests tests/ep2_play_integration_main.cpp)
        target_compile_features(epic-ep2-play-integration-tests PRIVATE cxx_std_20)
        target_link_libraries(epic-ep2-play-integration-tests PRIVATE epic::play)
        target_compile_definitions(epic-ep2-play-integration-tests PRIVATE _CRT_SECURE_NO_WARNINGS)
        epic_enable_warnings(epic-ep2-play-integration-tests)

        add_test(NAME epic.ep2_play_parity
            COMMAND epic-ep2-play-integration-tests --mode parity
                    --data "${EPIC_TEST_DATA_DIR}"
                    --pinball "$<TARGET_FILE:epic-pinball>"
                    --physics "$<TARGET_FILE:epic-physics>"
        )
        add_test(NAME epic.ep2_play_sdl_smoke
            COMMAND epic-ep2-play-integration-tests --mode smoke
                    --data "${EPIC_TEST_DATA_DIR}"
                    --pinball "$<TARGET_FILE:epic-pinball>"
                    --physics "$<TARGET_FILE:epic-physics>"
        )
        add_test(NAME epic.ep2_refusals
            COMMAND epic-ep2-play-integration-tests --mode refusals
                    --data "${EPIC_TEST_DATA_DIR}"
                    --pinball "$<TARGET_FILE:epic-pinball>"
                    --physics "$<TARGET_FILE:epic-physics>"
        )
        set_tests_properties(epic.ep2_play_parity epic.ep2_refusals PROPERTIES
            SKIP_RETURN_CODE 77
            ENVIRONMENT "SDL_VIDEODRIVER=epic_invalid_driver;SDL_AUDIODRIVER=epic_invalid_driver"
        )
        set_tests_properties(epic.ep2_play_sdl_smoke PROPERTIES
            SKIP_RETURN_CODE 77
            ENVIRONMENT "SDL_VIDEODRIVER=dummy;SDL_AUDIODRIVER=dummy"
        )

        add_executable(epic-ep13-play-integration-tests tests/ep13_play_integration_main.cpp)
        target_compile_features(epic-ep13-play-integration-tests PRIVATE cxx_std_20)
        target_link_libraries(epic-ep13-play-integration-tests PRIVATE epic::play)
        target_compile_definitions(epic-ep13-play-integration-tests PRIVATE _CRT_SECURE_NO_WARNINGS)
        epic_enable_warnings(epic-ep13-play-integration-tests)

        add_test(NAME epic.ep13_play_parity
            COMMAND epic-ep13-play-integration-tests --mode parity
                    --data "${EPIC_TEST_DATA_DIR}"
                    --pinball "$<TARGET_FILE:epic-pinball>"
                    --physics "$<TARGET_FILE:epic-physics>"
        )
        add_test(NAME epic.ep13_play_sdl_smoke
            COMMAND epic-ep13-play-integration-tests --mode smoke
                    --data "${EPIC_TEST_DATA_DIR}"
                    --pinball "$<TARGET_FILE:epic-pinball>"
                    --physics "$<TARGET_FILE:epic-physics>"
        )
        add_test(NAME epic.ep13_refusals
            COMMAND epic-ep13-play-integration-tests --mode refusals
                    --data "${EPIC_TEST_DATA_DIR}"
                    --pinball "$<TARGET_FILE:epic-pinball>"
                    --physics "$<TARGET_FILE:epic-physics>"
        )
        set_tests_properties(epic.ep13_play_parity epic.ep13_refusals PROPERTIES
            SKIP_RETURN_CODE 77
            ENVIRONMENT "SDL_VIDEODRIVER=epic_invalid_driver;SDL_AUDIODRIVER=epic_invalid_driver"
        )
        set_tests_properties(epic.ep13_play_sdl_smoke PROPERTIES
            SKIP_RETURN_CODE 77
            ENVIRONMENT "SDL_VIDEODRIVER=dummy;SDL_AUDIODRIVER=dummy"
        )

        add_executable(epic-ep1-game-integration-tests tests/ep1_game_integration_main.cpp)
        target_compile_features(epic-ep1-game-integration-tests PRIVATE cxx_std_20)
        target_link_libraries(epic-ep1-game-integration-tests PRIVATE epic::play)
        target_compile_definitions(epic-ep1-game-integration-tests PRIVATE
        EPIC_SOURCE_SCENARIO_DIR="${CMAKE_CURRENT_SOURCE_DIR}/scenarios"
        _CRT_SECURE_NO_WARNINGS
    )
        epic_enable_warnings(epic-ep1-game-integration-tests)

        add_test(NAME epic.ep1_game_parity
            COMMAND epic-ep1-game-integration-tests --mode parity
                    --data "${EPIC_TEST_DATA_DIR}"
                    --pinball "$<TARGET_FILE:epic-pinball>"
                    --physics "$<TARGET_FILE:epic-physics>"
        )
        add_test(NAME epic.ep1_game_sdl_smoke
            COMMAND epic-ep1-game-integration-tests --mode smoke
                    --data "${EPIC_TEST_DATA_DIR}"
                    --pinball "$<TARGET_FILE:epic-pinball>"
                    --physics "$<TARGET_FILE:epic-physics>"
        )
        add_test(NAME epic.ep1_game_refusals
            COMMAND epic-ep1-game-integration-tests --mode refusals
                    --data "${EPIC_TEST_DATA_DIR}"
                    --pinball "$<TARGET_FILE:epic-pinball>"
                    --physics "$<TARGET_FILE:epic-physics>"
        )
        set_tests_properties(epic.ep1_game_parity epic.ep1_game_sdl_smoke epic.ep1_game_refusals PROPERTIES
            SKIP_RETURN_CODE 77
        )
        set_tests_properties(epic.ep1_game_parity epic.ep1_game_refusals PROPERTIES
            # Scripted games must not initialize SDL.
            ENVIRONMENT "SDL_VIDEODRIVER=epic_invalid_driver;SDL_AUDIODRIVER=epic_invalid_driver"
        )
        set_tests_properties(epic.ep1_game_sdl_smoke PROPERTIES
            ENVIRONMENT "SDL_VIDEODRIVER=dummy;SDL_AUDIODRIVER=dummy"
        )
        add_test(NAME epic.ep1_game_mute_invalid_audio
            COMMAND epic-ep1-game-integration-tests --mode mute
                    --data "${EPIC_TEST_DATA_DIR}"
                    --pinball "$<TARGET_FILE:epic-pinball>"
                    --physics "$<TARGET_FILE:epic-physics>"
        )
        set_tests_properties(epic.ep1_game_mute_invalid_audio PROPERTIES
            SKIP_RETURN_CODE 77
            # Dummy video lets the windowed smoke run; invalid audio must never
            # be touched because --mute skips SdlSfxAudio construction/start.
            ENVIRONMENT "SDL_VIDEODRIVER=dummy;SDL_AUDIODRIVER=epic_invalid_driver"
        )
    endif()
endif()

# Keep the additional offline-music test executables free of host/build
# RPATHs just like the product executables above.
foreach(target epic-psm-music-tests epic-psm-music-real-data-tests epic-psm-music-offline-integration-tests)
    if(TARGET ${target})
        set_target_properties(${target} PROPERTIES
            SKIP_BUILD_RPATH TRUE
            BUILD_WITH_INSTALL_RPATH TRUE
            INSTALL_RPATH ""
        )
    endif()
endforeach()
