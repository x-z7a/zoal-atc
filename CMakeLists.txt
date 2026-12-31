cmake_minimum_required(VERSION 3.24)

project(zoal_atc
    DESCRIPTION "zoal-atc X-Plane edge plugin"
    LANGUAGES CXX
)

# The version is the release tag, never a number kept here. `make` passes
# ZOAL_ATC_VERSION: the tag being released (the release workflow exports it),
# or what `git describe` says of this checkout. Configured without one - cmake
# run by hand, or a cross-build script - it is asked of git here, and a tree
# with no tag to describe is "dev". The tag's leading "v" is not part of it.
set(ZOAL_ATC_VERSION "" CACHE STRING "The plugin's version: a release tag, or git describe's output")
set(_zoal_atc_version "${ZOAL_ATC_VERSION}")
if(_zoal_atc_version STREQUAL "" AND DEFINED ENV{ZOAL_ATC_VERSION})
    set(_zoal_atc_version "$ENV{ZOAL_ATC_VERSION}")
endif()
if(_zoal_atc_version STREQUAL "")
    find_package(Git QUIET)
    if(Git_FOUND)
        execute_process(
            COMMAND "${GIT_EXECUTABLE}" describe --tags --match "v[0-9]*" --dirty
            WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
            OUTPUT_VARIABLE _zoal_atc_version
            OUTPUT_STRIP_TRAILING_WHITESPACE
            ERROR_QUIET
        )
    endif()
endif()
if(_zoal_atc_version STREQUAL "")
    set(_zoal_atc_version "dev")
endif()
string(REGEX REPLACE "^v" "" _zoal_atc_version "${_zoal_atc_version}")
message(STATUS "zoal-atc version: ${_zoal_atc_version}")

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
# compile_commands.json, which clang-tidy (make tidy) and editors read.
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(ZOAL_ATC_BUILD_TESTS "Build SDK-free unit tests" ON)
option(ZOAL_ATC_BUILD_PLUGIN "Build the X-Plane plugin module" OFF)
option(ZOAL_ATC_BUILD_PREVIEW "Build tools/panel_preview, which renders the panel off-screen" OFF)
# The plugin hears the pilot with whisper.cpp and speaks the controllers with
# Kokoro through sherpa-onnx, on every platform. Neither is optional: the
# console no longer transcribes audio, and nothing else in the cockpit speaks,
# so a plugin without either is one the pilot cannot use.
set(ZOAL_ATC_WHISPER_SOURCE "" CACHE PATH "whisper.cpp source tree (see scripts/ensure-whisper-src.sh)")
# Whisper on the GPU through Vulkan, off macOS. Off only for a build that
# cannot have it: scripts/build-windows-on-mac.sh has no Windows Vulkan import
# library to link, so a Windows plugin cross-built on a Mac hears on the CPU.
option(ZOAL_ATC_WHISPER_VULKAN "Build whisper's Vulkan backend (Windows and Linux)" ON)
set(ZOAL_ATC_SHERPA_ONNX "" CACHE PATH "sherpa-onnx build (see scripts/ensure-sherpa-onnx.sh)")
set(ATC_XPLANE_SDK "${CMAKE_CURRENT_SOURCE_DIR}/sdk" CACHE PATH "Path to the X-Plane SDK root")
set(ZOAL_ATC_IMGUI_SOURCE "" CACHE PATH "Dear ImGui source tree (see scripts/ensure-imgui.sh)")
set(ZOAL_ATC_FREETYPE_SOURCE "" CACHE PATH "FreeType source tree (see scripts/ensure-freetype.sh)")

# AddressSanitizer and UndefinedBehaviorSanitizer over the core and its tests
# (make test-sanitize). A finding aborts the test rather than printing and
# passing.
option(ZOAL_ATC_SANITIZE "Build the core and its tests with ASan and UBSan" OFF)
if(ZOAL_ATC_SANITIZE)
    add_compile_options(-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer)
    add_link_options(-fsanitize=address,undefined)
endif()

# Warnings in our own code as errors. On in CI, off by default so a newer
# compiler's new warning does not stop someone building a release from source.
option(ZOAL_ATC_WERROR "Treat warnings in zoal-atc's own code as errors" OFF)

find_package(Threads REQUIRED)

# The warnings our own code is held to. Fetched code (ImGui, FreeType, whisper,
# XPMP2) is not given them.
function(zoal_atc_warnings target)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /permissive-)
    else()
        # A struct whose members all have defaults is meant to be initialised
        # from its first few, so -Wextra's missing-field warning is not wanted.
        target_compile_options(${target} PRIVATE
            -Wall -Wextra -Wpedantic -Wno-missing-field-initializers ${ARGN})
        if(ZOAL_ATC_WERROR)
            target_compile_options(${target} PRIVATE -Werror)
        endif()
    endif()
endfunction()

add_library(zoal_atc_core STATIC
    src/gui/gui_bridge.cpp
    src/gui/hud_layout.cpp
    src/gui/hud_model.cpp
    src/gui/hud_session.cpp
    src/gui/panel_session.cpp
    src/gui/panel_theme.cpp
    src/gui/font_metrics.cpp
    src/gui/display_numbers.cpp
    src/gui/gui_frames.cpp
    src/gui/panel_paths.cpp
    src/ptt/noop_audio_recorder.cpp
    src/ptt/push_to_talk_controller.cpp
    src/stt/transcript_frame.cpp
    src/tts/synthesis.cpp
    src/tts/voice_catalogue.cpp
    src/gui/i18n.cpp
    src/gui/logbook.cpp
    src/gui/flight_stats.cpp
    src/telemetry/flight_timer.cpp
    src/telemetry/telemetry_frame.cpp
    src/telemetry/ownship_identity.cpp
    src/transport/async_websocket_ptt_sink.cpp
    src/transport/base64.cpp
    src/transport/endpoint_config.cpp
    src/transport/json_util.cpp
    src/transport/speech_text.cpp
    src/transport/websocket_client.cpp
    src/weather/metar.cpp
    src/traffic/clock_sync.cpp
    src/traffic/track_smoother.cpp
    src/traffic/traffic_frame.cpp
    src/traffic/traffic_registry.cpp
    src/traffic/traffic_picture.cpp
    src/gui/traffic_panel.cpp
    src/gui/traffic_label.cpp
    src/traffic/screen_projection.cpp
    src/traffic/csl_locator.cpp
    src/traffic/ground_fit.cpp
    src/traffic/config_slew.cpp
    src/taxi/taxi_route.cpp
    src/taxi/centerlines.cpp
    src/taxi/lead_on_lights.cpp
    src/taxi/scenery_match.cpp
    src/models/sha256.cpp
    src/models/model_store.cpp
    src/models/curl_fetcher.cpp
    src/models/model_provisioner.cpp
    src/update/version.cpp
    src/update/release_files.cpp
    src/update/updater.cpp
)

target_include_directories(zoal_atc_core
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_compile_features(zoal_atc_core PUBLIC cxx_std_17)
set_target_properties(zoal_atc_core PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_link_libraries(zoal_atc_core PUBLIC Threads::Threads)

if(WIN32)
    target_link_libraries(zoal_atc_core PUBLIC ws2_32)
endif()

zoal_atc_warnings(zoal_atc_core -Wconversion -Wsign-conversion)

if(ZOAL_ATC_BUILD_PLUGIN OR ZOAL_ATC_BUILD_PREVIEW)
    # Dear ImGui, for the HUD and the panel. Only the core: X-Plane renders its
    # draw lists through the panel-graphics ImGui helpers and the plugin feeds
    # it input, so no backend is built. Static and position-independent, inside
    # the .xpl.
    if(NOT EXISTS "${ZOAL_ATC_IMGUI_SOURCE}/imgui.h")
        message(FATAL_ERROR "Dear ImGui source not found at '${ZOAL_ATC_IMGUI_SOURCE}'. "
            "Run scripts/ensure-imgui.sh.")
    endif()
    # FreeType rasterizes the text, hinted to the pixel grid: stb_truetype, the
    # default, leaves small UI text thin and soft. Built from source with every
    # optional dependency off, so it needs nothing from the system.
    if(NOT EXISTS "${ZOAL_ATC_FREETYPE_SOURCE}/include/ft2build.h")
        message(FATAL_ERROR "FreeType source not found at '${ZOAL_ATC_FREETYPE_SOURCE}'. "
            "Run scripts/ensure-freetype.sh.")
    endif()
    foreach(_ft_dependency ZLIB BZIP2 PNG HARFBUZZ BROTLI)
        set(FT_DISABLE_${_ft_dependency} ON CACHE BOOL "" FORCE)
    endforeach()
    set(SKIP_INSTALL_ALL ON CACHE BOOL "" FORCE)
    add_subdirectory("${ZOAL_ATC_FREETYPE_SOURCE}" "${CMAKE_BINARY_DIR}/freetype" EXCLUDE_FROM_ALL)
    set_target_properties(freetype PROPERTIES POSITION_INDEPENDENT_CODE ON)

    add_library(zoal_atc_imgui STATIC
        "${ZOAL_ATC_IMGUI_SOURCE}/imgui.cpp"
        "${ZOAL_ATC_IMGUI_SOURCE}/imgui_draw.cpp"
        "${ZOAL_ATC_IMGUI_SOURCE}/imgui_tables.cpp"
        "${ZOAL_ATC_IMGUI_SOURCE}/imgui_widgets.cpp"
        "${ZOAL_ATC_IMGUI_SOURCE}/misc/freetype/imgui_freetype.cpp"
    )
    target_include_directories(zoal_atc_imgui SYSTEM PUBLIC
        "${ZOAL_ATC_IMGUI_SOURCE}"
        "${ZOAL_ATC_IMGUI_SOURCE}/misc/freetype")
    # The demo window and the debug tools are not shipped. FreeType is the font
    # loader for every atlas, so no stb_truetype is compiled in.
    # No obsolete API either: a call ImGui has renamed or reordered fails to
    # compile here rather than when the pin next moves past its removal.
    target_compile_definitions(zoal_atc_imgui PUBLIC
        IMGUI_DISABLE_DEMO_WINDOWS IMGUI_DISABLE_DEBUG_TOOLS IMGUI_ENABLE_FREETYPE
        IMGUI_DISABLE_OBSOLETE_FUNCTIONS)
    target_link_libraries(zoal_atc_imgui PUBLIC freetype)
    # The panel's fields paste: a token is pasted far more often than typed.
    # Windows has ImGui's own clipboard; on a Mac it is the system pasteboard.
    if(APPLE)
        target_compile_definitions(zoal_atc_imgui PRIVATE IMGUI_ENABLE_OSX_DEFAULT_CLIPBOARD_FUNCTIONS)
        target_link_libraries(zoal_atc_imgui PUBLIC "-framework ApplicationServices")
    elseif(WIN32)
        target_link_libraries(zoal_atc_imgui PUBLIC user32 imm32)
    endif()
    set_target_properties(zoal_atc_imgui PROPERTIES POSITION_INDEPENDENT_CODE ON)
    if(NOT MSVC)
        target_compile_options(zoal_atc_imgui PRIVATE -fvisibility=hidden)
    endif()

    # The HUD's and the panel's drawing: Dear ImGui and the SDK-free core,
    # no X-Plane, so tools/panel_preview can render the same frames.
    # The panel is one file per thing it draws: its own layer, the components
    # two or more tabs share, and a folder per tab.
    add_library(zoal_atc_imgui_views STATIC
        src/imgui_views/kit.cpp
        src/imgui_views/hud/view.cpp
        src/imgui_views/hud/canvas.cpp
        src/imgui_views/hud/bar.cpp
        src/imgui_views/hud/menu_panel.cpp
        src/imgui_views/hud/plan_notice.cpp
        src/imgui_views/hud/typing_line.cpp
        src/imgui_views/hud/call_strip.cpp
        src/imgui_views/hud/transcript.cpp
        src/imgui_views/traffic_labels_view.cpp
        src/imgui_views/panel/view.cpp
        src/imgui_views/panel/theme.cpp
        src/imgui_views/panel/canvas.cpp
        src/imgui_views/panel/widgets.cpp
        src/imgui_views/panel/header.cpp
        src/imgui_views/panel/components/bubble.cpp
        src/imgui_views/panel/components/charts.cpp
        src/imgui_views/panel/components/label_mode.cpp
        src/imgui_views/panel/components/logbook_words.cpp
        src/imgui_views/panel/components/tile.cpp
        src/imgui_views/panel/tabs/home/comm_log.cpp
        src/imgui_views/panel/tabs/home/home.cpp
        src/imgui_views/panel/tabs/logbook/figures.cpp
        src/imgui_views/panel/tabs/logbook/flight_table.cpp
        src/imgui_views/panel/tabs/logbook/logbook.cpp
        src/imgui_views/panel/tabs/settings/appearance.cpp
        src/imgui_views/panel/tabs/settings/settings.cpp
        src/imgui_views/panel/tabs/settings/settings_index.cpp
        src/imgui_views/panel/tabs/settings/settings_rows.cpp
        src/imgui_views/panel/tabs/traffic/csl_picker.cpp
        src/imgui_views/panel/tabs/traffic/tracking_card.cpp
        src/imgui_views/panel/tabs/traffic/traffic.cpp
        src/imgui_views/panel/tabs/traffic/traffic_list.cpp
    )
    # So a panel file says "panel/theme.hpp" rather than counting its own ../.
    target_include_directories(zoal_atc_imgui_views PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src/imgui_views)
    target_link_libraries(zoal_atc_imgui_views PUBLIC zoal_atc_imgui zoal_atc_core)
    set_target_properties(zoal_atc_imgui_views PROPERTIES POSITION_INDEPENDENT_CODE ON)
    zoal_atc_warnings(zoal_atc_imgui_views)
    if(NOT MSVC)
        target_compile_options(zoal_atc_imgui_views PRIVATE -fvisibility=hidden)
    endif()
endif()

if(ZOAL_ATC_BUILD_PREVIEW)
    add_executable(panel_preview tools/panel_preview.cpp)
    target_link_libraries(panel_preview PRIVATE zoal_atc_imgui_views)
    # The same include root the views are built with, so the preview can name a
    # section of the Settings tab without spelling out a path through tools/.
    target_include_directories(panel_preview PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src/imgui_views)
endif()

if(ZOAL_ATC_BUILD_PLUGIN)
    include(cmake/XPlaneSDK.cmake)

    set(ATC_MINIAUDIO_INCLUDE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/vendor/miniaudio" CACHE PATH "Path containing miniaudio.h")
    if(NOT EXISTS "${ATC_MINIAUDIO_INCLUDE_DIR}/miniaudio.h")
        message(FATAL_ERROR "miniaudio.h not found. `make plugin` fetches it (cmake/SetupMiniaudio.cmake).")
    endif()

    add_library(zoal_atc MODULE
        src/ptt/miniaudio_audio_recorder.cpp
        src/xplane/hud_window.cpp
        src/xplane/imgui_window.cpp
        src/xplane/panel_window.cpp
        src/xplane/xplane_plugin.cpp
        src/xplane/atc_speech.cpp
        src/xplane/plugin_config.cpp
        src/xplane/plugin_flight_log.cpp
        src/xplane/plugin_models.cpp
        src/xplane/plugin_new_flight.cpp
        src/xplane/plugin_ptt.cpp
        src/xplane/plugin_receiver.cpp
        src/xplane/plugin_runtime.cpp
        src/xplane/plugin_settings.cpp
        src/xplane/plugin_typeface.cpp
        src/xplane/plugin_update.cpp
        src/xplane/sim_datarefs.cpp
        src/xplane/sim_telemetry.cpp
        src/xplane/sim_weather.cpp
        src/xplane/folder_picker.cpp
        src/xplane/traffic_labels.cpp
        src/xplane/traffic_layer.cpp
        src/xplane/traffic_renderer.cpp
        src/xplane/pushback_tug.cpp
        src/xplane/taxi_lights.cpp
    )

    # Other pilots and the console's AI aircraft are drawn with XPMP2.
    include(cmake/XPMP2.cmake)
    target_link_libraries(zoal_atc PRIVATE xpmp2)

    target_link_libraries(zoal_atc PRIVATE zoal_atc_imgui_views)

    target_link_libraries(zoal_atc PRIVATE zoal_atc_core)
    target_include_directories(zoal_atc PRIVATE
        ${ATC_XPLANE_INCLUDE_DIRS}
        ${ATC_MINIAUDIO_INCLUDE_DIR}
    )
    target_compile_definitions(zoal_atc PRIVATE
        XPLM200=1
        XPLM210=1
        XPLM300=1
        XPLM301=1
        XPLM400=1
        XPLM410=1
        XPLM420=1
        XPLM430=1
        XPLM440=1
    )
    # On the one file that says it, so a new commit - which changes what git
    # describes - recompiles that file and not the whole plugin.
    set_property(SOURCE src/xplane/xplane_plugin.cpp APPEND PROPERTY
        COMPILE_DEFINITIONS ZOAL_ATC_VERSION="${_zoal_atc_version}")

    if(APPLE)
        target_compile_definitions(zoal_atc PRIVATE APL=1 IBM=0 LIN=0)
    elseif(WIN32)
        target_compile_definitions(zoal_atc PRIVATE APL=0 IBM=1 LIN=0)
    elseif(UNIX)
        target_compile_definitions(zoal_atc PRIVATE APL=0 IBM=0 LIN=1)
    endif()

    zoal_atc_warnings(zoal_atc -Wno-unused-parameter)
    if(NOT MSVC)
        target_compile_options(zoal_atc PRIVATE -fvisibility=hidden)
    endif()

    target_link_libraries(zoal_atc PRIVATE ${ATC_XPLANE_LIBRARIES})
    if(WIN32)
        # The CSL folder dialog (src/xplane/folder_picker.cpp).
        target_link_libraries(zoal_atc PRIVATE ole32 shell32 uuid)
    endif()

    if(NOT EXISTS "${ZOAL_ATC_WHISPER_SOURCE}/include/whisper.h")
        message(FATAL_ERROR "whisper.cpp source not found at '${ZOAL_ATC_WHISPER_SOURCE}'. "
            "Run scripts/ensure-whisper-src.sh.")
    endif()
    # The same whisper.cpp release the console's transcriber used: static, no
    # examples, portable rather than tuned to the build machine because the
    # plugin runs on other people's. On macOS Metal with its shaders embedded.
    # Elsewhere Vulkan, which reaches Nvidia, AMD and Intel cards alike
    # (x-z7a/zoal-atc#66): linked directly rather than loaded, because X-Plane
    # 12 itself needs Vulkan on Windows and Linux, so every machine that can
    # load this plugin has the loader. Its shaders are compiled with glslc at
    # build time and embedded. The CPU is still there, without OpenMP so there
    # is no runtime to ship with it, for a pilot who chooses it and a machine
    # whose driver offers no device.
    set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
    set(WHISPER_BUILD_TESTS OFF CACHE BOOL "" FORCE)
    set(WHISPER_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
    set(WHISPER_BUILD_SERVER OFF CACHE BOOL "" FORCE)
    set(GGML_NATIVE OFF CACHE BOOL "" FORCE)
    if(APPLE)
        set(GGML_METAL ON CACHE BOOL "" FORCE)
        set(GGML_METAL_EMBED_LIBRARY ON CACHE BOOL "" FORCE)
        set(GGML_BLAS ON CACHE BOOL "" FORCE)
        set(GGML_BLAS_VENDOR "Apple" CACHE STRING "" FORCE)
    else()
        set(GGML_OPENMP OFF CACHE BOOL "" FORCE)
        set(GGML_VULKAN ${ZOAL_ATC_WHISPER_VULKAN} CACHE BOOL "" FORCE)
        if(NOT ZOAL_ATC_WHISPER_VULKAN)
            message(WARNING "whisper is built without Vulkan: this plugin hears on the CPU only")
        endif()
    endif()
    # Static, but linked into a shared module, so position-independent.
    set(CMAKE_POSITION_INDEPENDENT_CODE ON)
    add_subdirectory("${ZOAL_ATC_WHISPER_SOURCE}" "${CMAKE_BINARY_DIR}/whisper" EXCLUDE_FROM_ALL)
    target_sources(zoal_atc PRIVATE src/stt/whisper_transcriber.cpp)
    target_link_libraries(zoal_atc PRIVATE whisper)

    if(NOT EXISTS "${ZOAL_ATC_SHERPA_ONNX}/include/sherpa-onnx/c-api/c-api.h")
        message(FATAL_ERROR "sherpa-onnx not found at '${ZOAL_ATC_SHERPA_ONNX}'. "
            "Run scripts/ensure-sherpa-onnx.sh.")
    endif()
    target_include_directories(zoal_atc PRIVATE "${ZOAL_ATC_SHERPA_ONNX}/include")
    target_sources(zoal_atc PRIVATE src/tts/kokoro_synthesizer.cpp)
    if(APPLE)
        # Static, in link order: the C API over the core, the phonemizer and
        # its data, and ONNX Runtime underneath everything.
        set(_sherpa_libs
            sherpa-onnx-c-api sherpa-onnx-core sherpa-onnx-fstfar sherpa-onnx-fst
            sherpa-onnx-kaldifst-core kaldi-decoder-core kaldi-native-fbank-core
            piper_phonemize espeak-ng ucd onnxruntime ssentencepiece_core kissfft-float)
        foreach(_lib IN LISTS _sherpa_libs)
            target_link_libraries(zoal_atc PRIVATE "${ZOAL_ATC_SHERPA_ONNX}/lib/lib${_lib}.a")
        endforeach()
        target_link_libraries(zoal_atc PRIVATE "-framework Foundation" "-framework CoreML")
        set(ZOAL_ATC_SHERPA_RUNTIME "")
    elseif(WIN32)
        # The published MSVC build of the C API, which is a C ABI MinGW can
        # call. Its runtime is statically linked, so the DLLs need nothing but
        # each other, and they ship beside the .xpl where Windows finds them.
        target_link_libraries(zoal_atc PRIVATE "${ZOAL_ATC_SHERPA_ONNX}/lib/sherpa-onnx-c-api.lib")
        set(ZOAL_ATC_SHERPA_RUNTIME
            "${ZOAL_ATC_SHERPA_ONNX}/lib/sherpa-onnx-c-api.dll"
            "${ZOAL_ATC_SHERPA_ONNX}/lib/onnxruntime.dll"
            "${ZOAL_ATC_SHERPA_ONNX}/lib/onnxruntime_providers_shared.dll")
    else()
        # The published shared build; it finds ONNX Runtime by $ORIGIN, as the
        # .xpl finds it.
        target_link_libraries(zoal_atc PRIVATE "${ZOAL_ATC_SHERPA_ONNX}/lib/libsherpa-onnx-c-api.so")
        set(ZOAL_ATC_SHERPA_RUNTIME
            "${ZOAL_ATC_SHERPA_ONNX}/lib/libsherpa-onnx-c-api.so"
            "${ZOAL_ATC_SHERPA_ONNX}/lib/libonnxruntime.so")
    endif()
    # The runtime libraries land beside the built .xpl, where packaging picks
    # them up with it.
    foreach(_runtime IN LISTS ZOAL_ATC_SHERPA_RUNTIME)
        add_custom_command(TARGET zoal_atc POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different "${_runtime}" "$<TARGET_FILE_DIR:zoal_atc>")
    endforeach()

    # The voice runtime's shared libraries ship beside the .xpl, where these
    # find them.
    if(APPLE)
        set_target_properties(zoal_atc PROPERTIES
            BUILD_WITH_INSTALL_RPATH TRUE
            BUILD_RPATH "@loader_path"
            INSTALL_RPATH "@loader_path"
        )
    elseif(UNIX)
        set_target_properties(zoal_atc PROPERTIES
            BUILD_WITH_INSTALL_RPATH TRUE
            BUILD_RPATH "\$ORIGIN"
            INSTALL_RPATH "\$ORIGIN"
        )
    endif()

    # X-Plane loads the plugin directly, so a MinGW build must not require the
    # MinGW runtime DLLs to be installed beside the .xpl.
    if(WIN32 AND MINGW)
        target_link_options(zoal_atc PRIVATE
            -static-libgcc
            -static-libstdc++
            -static
        )
    endif()

    if(APPLE)
        target_link_libraries(zoal_atc PRIVATE
            "-framework CoreAudio"
            "-framework CoreFoundation"
            "-framework AudioToolbox"
            "-framework AudioUnit"
        )
    elseif(WIN32)
        target_link_libraries(zoal_atc PRIVATE ole32 uuid winmm)
    elseif(UNIX)
        target_link_libraries(zoal_atc PRIVATE pthread dl m)
    endif()

    set_target_properties(zoal_atc PROPERTIES
        OUTPUT_NAME "zoal_atc"
        PREFIX ""
        SUFFIX ".xpl"
    )
endif()

if(ZOAL_ATC_BUILD_TESTS)
    enable_testing()

    function(zoal_atc_add_test name source)
        add_executable(${name} ${source})
        target_link_libraries(${name} PRIVATE zoal_atc_core)
        zoal_atc_warnings(${name} -Wconversion -Wsign-conversion)
        add_test(NAME ${name} COMMAND ${name})
    endfunction()

    zoal_atc_add_test(zoal_atc_tests tests/push_to_talk_controller_test.cpp)
    zoal_atc_add_test(zoal_atc_push_tug_tests tests/push_tug_test.cpp)
    zoal_atc_add_test(zoal_atc_telemetry_tests tests/telemetry_frame_test.cpp)
    zoal_atc_add_test(zoal_atc_ownship_identity_tests tests/ownship_identity_test.cpp)
    zoal_atc_add_test(zoal_atc_metar_tests tests/metar_test.cpp)
    zoal_atc_add_test(zoal_atc_speech_text_tests tests/speech_text_test.cpp)
    zoal_atc_add_test(zoal_atc_endpoint_config_tests tests/endpoint_config_test.cpp)
    zoal_atc_add_test(zoal_atc_reconnect_gate_tests tests/reconnect_gate_test.cpp)
    zoal_atc_add_test(zoal_atc_websocket_client_tests tests/websocket_client_test.cpp)
    zoal_atc_add_test(zoal_atc_bounded_queue_tests tests/bounded_queue_test.cpp)
    zoal_atc_add_test(zoal_atc_json_util_tests tests/json_util_test.cpp)
    zoal_atc_add_test(zoal_atc_gui_panel_path_tests tests/gui_panel_paths_test.cpp)
    zoal_atc_add_test(zoal_atc_gui_frames_tests tests/gui_frames_test.cpp)
    zoal_atc_add_test(zoal_atc_gui_bridge_tests tests/gui_bridge_test.cpp)
    zoal_atc_add_test(zoal_atc_hud_layout_tests tests/hud_layout_test.cpp)
    zoal_atc_add_test(zoal_atc_font_metrics_tests tests/font_metrics_test.cpp)
    zoal_atc_add_test(zoal_atc_hud_model_tests tests/hud_model_test.cpp)
    zoal_atc_add_test(zoal_atc_hud_session_tests tests/hud_session_test.cpp)
    zoal_atc_add_test(zoal_atc_panel_session_tests tests/panel_session_test.cpp)
    zoal_atc_add_test(zoal_atc_panel_theme_tests tests/panel_theme_test.cpp)
    zoal_atc_add_test(zoal_atc_local_stt_tests tests/local_stt_test.cpp)
    zoal_atc_add_test(zoal_atc_tts_tests tests/tts_test.cpp)
    zoal_atc_add_test(zoal_atc_voice_catalogue_tests tests/voice_catalogue_test.cpp)
    zoal_atc_add_test(zoal_atc_i18n_tests tests/i18n_test.cpp)
    zoal_atc_add_test(zoal_atc_logbook_tests tests/logbook_test.cpp)
    zoal_atc_add_test(zoal_atc_flight_stats_tests tests/flight_stats_test.cpp)
    zoal_atc_add_test(zoal_atc_flight_timer_tests tests/flight_timer_test.cpp)
    zoal_atc_add_test(zoal_atc_display_numbers_tests tests/display_numbers_test.cpp)
    zoal_atc_add_test(zoal_atc_traffic_frame_tests tests/traffic_frame_wire_test.cpp)
    zoal_atc_add_test(zoal_atc_track_smoother_tests tests/track_smoother_test.cpp)
    zoal_atc_add_test(zoal_atc_track_smoother_accuracy_tests tests/track_smoother_accuracy_test.cpp)
    zoal_atc_add_test(zoal_atc_config_slew_tests tests/config_slew_test.cpp)
    # Not a test: the measurement x-z7a/atc#1128 decides frame rates by.
    add_executable(traffic_measure tools/traffic_measure.cpp)
    target_link_libraries(traffic_measure PRIVATE zoal_atc_core)
    zoal_atc_add_test(zoal_atc_traffic_registry_tests tests/traffic_registry_test.cpp)
    zoal_atc_add_test(zoal_atc_traffic_picture_tests tests/traffic_picture_test.cpp)
    zoal_atc_add_test(zoal_atc_traffic_panel_tests tests/traffic_panel_test.cpp)
    zoal_atc_add_test(zoal_atc_traffic_label_tests tests/traffic_label_test.cpp)
    zoal_atc_add_test(zoal_atc_csl_locator_tests tests/csl_locator_test.cpp)
    zoal_atc_add_test(zoal_atc_ground_fit_tests tests/ground_fit_test.cpp)
    zoal_atc_add_test(zoal_atc_terrain_cache_tests tests/terrain_cache_test.cpp)
    zoal_atc_add_test(zoal_atc_draw_range_tests tests/draw_range_test.cpp)
    zoal_atc_add_test(zoal_atc_track_smoother_monotone_tests tests/track_smoother_monotone_test.cpp)
    zoal_atc_add_test(zoal_atc_taxi_route_tests tests/taxi_route_test.cpp)
    zoal_atc_add_test(zoal_atc_centerlines_tests tests/centerlines_test.cpp)
    zoal_atc_add_test(zoal_atc_lead_on_lights_tests tests/lead_on_lights_test.cpp)
    zoal_atc_add_test(zoal_atc_scenery_match_tests tests/scenery_match_test.cpp)
    zoal_atc_add_test(zoal_atc_update_files_tests tests/update_files_test.cpp)
    zoal_atc_add_test(zoal_atc_updater_tests tests/updater_test.cpp)
    zoal_atc_add_test(zoal_atc_model_store_tests tests/model_store_test.cpp)
    # It reads ensure-models.sh's pins, which the manifest must agree with.
    target_compile_definitions(zoal_atc_model_store_tests PRIVATE
        ZOAL_ATC_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")

    # Headless traffic client: runs the traffic core against a console.
    add_executable(traffic_probe tools/traffic_probe.cpp)
    target_link_libraries(traffic_probe PRIVATE zoal_atc_core)

    # Not a test either: it needs a running console. Built here so it cannot
    # stop compiling unnoticed.
    add_executable(live_console_probe tests/live_console_probe.cpp)
    target_link_libraries(live_console_probe PRIVATE zoal_atc_core)
endif()
