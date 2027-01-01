cmake_minimum_required(VERSION 3.21)
project(GT4Revisited VERSION 0.5.1 LANGUAGES C CXX)

# GT4 Revisited: a reimplementation of the Gran Turismo 4 engine on GT3 Revisited's engine.
# No game data is part of this project; everything is read at runtime from the user's own
# disc image.

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(GT4R_BUILD_TOOLS "Build the gt4tool command line utility" ON)
option(GT4R_BUILD_TESTS "Build unit tests" ON)

# ---------------------------------------------------------------------------
# The shared engine: GT3 Revisited, a git submodule (docs/ARCHITECTURE.md).
# ---------------------------------------------------------------------------
# (-DGT3R_DIR=<a GT3 Revisited checkout> builds against another engine tree, to try an engine change first.)
if(NOT DEFINED GT3R_DIR)
  set(GT3R_DIR ${CMAKE_SOURCE_DIR}/engine/gt3r)
endif()
if(NOT EXISTS ${GT3R_DIR}/CMakeLists.txt)
  message(FATAL_ERROR "engine/gt3r is missing. Run: git submodule update --init")
endif()

if(IOS)
  # iPhone and iPad (docs/BUILDING.md "iOS"), as GT3 Revisited builds them: the warnings are the flags below, not Xcode's iOS
  # defaults on top (-Wshorten-64-to-32); libtool's note on every file that compiles to nothing on iOS (src/xr without GT3R_XR,
  # SDL's other platforms) is turned off for the static libraries (gt3r_engine, gt4r_engine, SDL3-static, speexdec) with the
  # Xcode generator (other generators archive with ar, which has no such option).
  set(CMAKE_XCODE_ATTRIBUTE_GCC_WARN_64_TO_32_BIT_CONVERSION NO)
  if(CMAKE_GENERATOR STREQUAL "Xcode")
    set(GT3R_LIBTOOL_QUIET -no_warning_for_no_symbols)
  endif()
endif()

# Enable the shared Metal memory probe's language before SDL configures its Apple backends.
if(APPLE)
  enable_language(OBJCXX)
endif()
# SDL3, zlib and libchdr, found or fetched the way GT3 Revisited does (iOS: always SDL built from source).
include(${GT3R_DIR}/cmake/Dependencies.cmake)
include(${GT3R_DIR}/cmake/RetroAchievements.cmake)

# ccache cannot safely reuse these precompiled headers with its default checks.
# Keep upstream defaults for uncached builds, including release packages.
if(CMAKE_C_COMPILER_LAUNCHER MATCHES [[(^|[/\\])ccache(\.exe)?(;|$)]])
  foreach(_sdl_target SDL3-static SDL3-shared)
    if(TARGET ${_sdl_target} AND NOT SDL3_FOUND)
      set_property(TARGET ${_sdl_target} PROPERTY DISABLE_PRECOMPILE_HEADERS ON)
    endif()
  endforeach()
endif()
if(TARGET glslang AND CMAKE_CXX_COMPILER_LAUNCHER MATCHES [[(^|[/\\])ccache(\.exe)?(;|$)]])
  set_property(TARGET glslang PROPERTY DISABLE_PRECOMPILE_HEADERS ON)
  # The generated parser uses relative #line names. ccache resolves them from
  # Ninja's working directory. Track the real inputs there without editing them.
  if(CMAKE_GENERATOR MATCHES "^Ninja")
    foreach(_parser_file glslang.y glslang_tab.cpp glslang_tab.cpp.h)
      configure_file("${glslang_SOURCE_DIR}/glslang/MachineIndependent/${_parser_file}"
                     "${CMAKE_BINARY_DIR}/MachineIndependent/${_parser_file}" COPYONLY)
    endforeach()
  endif()
endif()
# Speex's decoder (before the warning flags below: its own sources build without them).
include(cmake/Speex.cmake)

if(MSVC)
  add_compile_options(/W4 /permissive- /utf-8)
  # /MP: Visual Studio's MSBuild compiles a project's files one at a time without it (CI's Windows build took about 3
  # times as long as the others). (Ninja runs one compiler per file, and ccache caches no /MP compile.)
  if(CMAKE_GENERATOR MATCHES "Visual Studio")
    add_compile_options(/MP)
  endif()
  add_compile_definitions(_CRT_SECURE_NO_WARNINGS)
else()
  add_compile_options(-Wall -Wextra -Wno-unused-parameter)
endif()

# Its engine library, built from the submodule's sources as its own CMakeLists.txt builds it
# (that file is written for the top of a tree, so it is not added as a subdirectory).
file(GLOB_RECURSE GT3R_ENGINE_SOURCES CONFIGURE_DEPENDS ${GT3R_DIR}/src/*.cpp)
list(FILTER GT3R_ENGINE_SOURCES EXCLUDE REGEX "/src/app/")
add_library(gt3r_engine STATIC ${GT3R_ENGINE_SOURCES})
gt3r_add_achievements(gt3r_engine)
target_include_directories(gt3r_engine PUBLIC ${GT3R_DIR}/src)
gt3r_enable_gamebanana(gt3r_engine)
target_link_libraries(gt3r_engine PUBLIC SDL3::SDL3 ZLIB::ZLIB libzstd_static chdr-static PRIVATE gt3r_lua gt3r_course_deflate)
if(TARGET gt3r_shader_mods)
  target_link_libraries(gt3r_engine PUBLIC gt3r_shader_mods) # shader mods (the engine's cmake/Dependencies.cmake)
endif()
if(APPLE)
  target_sources(gt3r_engine PRIVATE ${GT3R_DIR}/src/platform/memory_metal.mm)
  target_link_libraries(gt3r_engine PRIVATE "-framework Metal" "-framework Foundation")
  target_link_libraries(gt3r_engine PUBLIC objc)
endif()
# The engine's formats/mp4_writer.cpp, a replay's video export: AVAssetWriter on macOS, MediaCodec and MediaMuxer on Android,
# Media Foundation on Windows (below).
if(APPLE AND NOT IOS)
  target_link_libraries(gt3r_engine PUBLIC "-framework AVFoundation" "-framework CoreMedia" "-framework CoreVideo" "-framework CoreFoundation")
endif()
if(ANDROID)
  target_link_libraries(gt3r_engine PUBLIC mediandk)
endif()
if(IOS)
  target_link_libraries(gt3r_engine PUBLIC "-framework UniformTypeIdentifiers") # the engine's platform/ios_files.cpp (UTType)
  set_target_properties(gt3r_engine PROPERTIES STATIC_LIBRARY_OPTIONS "${GT3R_LIBTOOL_QUIET}")
endif()
if(WIN32)
  target_link_libraries(gt3r_engine PUBLIC ws2_32 mfplat mfreadwrite mfuuid ole32 advapi32 dxgi psapi)
endif()
if(WIN32 OR (UNIX AND NOT APPLE AND NOT ANDROID))
  set(_gt3r_gles_default ON)
else()
  set(_gt3r_gles_default OFF)
endif()
option(GT3R_GLES "OpenGL ES 3.0 fallback renderer" ${_gt3r_gles_default})
if(GT3R_GLES)
  target_compile_definitions(gt3r_engine PUBLIC GT3R_GLES=1)
  target_include_directories(gt3r_engine SYSTEM PRIVATE ${GT3R_DIR}/third_party/khronos)
endif()
# VR headsets through OpenXR (the engine's src/xr; docs/VR.md): GT3R_XR (its option in the engine's Dependencies.cmake, which then
# takes SDL's development branch with SDL_GPU's OpenXR support). Without it none of the VR code is compiled.
if(GT3R_XR)
  target_compile_definitions(gt3r_engine PUBLIC GT3R_XR=1)
  target_include_directories(gt3r_engine SYSTEM PUBLIC ${GT3R_OPENXR_INCLUDE_DIR})
endif()

# gt3r_version.h, which the engine includes: the submodule's own version.
file(STRINGS ${GT3R_DIR}/CMakeLists.txt _gt3r_project REGEX "^project\\(GT3Revisited VERSION ")
if(NOT _gt3r_project MATCHES "VERSION ([0-9]+)\\.([0-9]+)\\.([0-9]+)")
  message(FATAL_ERROR "Could not read GT3 Revisited's version from ${GT3R_DIR}/CMakeLists.txt")
endif()
function(gt4r_write_gt3r_version)
  set(PROJECT_VERSION_MAJOR ${CMAKE_MATCH_1})
  set(PROJECT_VERSION_MINOR ${CMAKE_MATCH_2})
  set(PROJECT_VERSION_PATCH ${CMAKE_MATCH_3})
  set(GT3R_VERSION "${CMAKE_MATCH_1}.${CMAKE_MATCH_2}.${CMAKE_MATCH_3}")
  configure_file(${GT3R_DIR}/cmake/gt3r_version.h.in ${CMAKE_BINARY_DIR}/generated/gt3r_version.h @ONLY)
endfunction()
gt4r_write_gt3r_version()
target_include_directories(gt3r_engine PUBLIC ${CMAKE_BINARY_DIR}/generated)

# The sources, commits and compiler of this build (the engine's base/build_info.h), refreshed on every build: this
# tree's and the engine's, each from its own checkout.
include(${GT3R_DIR}/cmake/BuildInfo.cmake)
set(GT4R_UPSTREAM github.com/matt-pulsipher/GT4-revisited)
set(GT4R_NOTICE_SHA256 8205054912830f78d10733b399bae119c6f1a7df1f804ae3ac746b5b616bf886) # (LICENSE's copyright line and the address)
gt3r_add_build_info(APP_DIR ${CMAKE_SOURCE_DIR} APP_PREFIX GT4R ENGINE_DIR ${GT3R_DIR} ENGINE_PREFIX GT3R ENGINE_PATH engine/gt3r)
target_link_libraries(gt3r_engine PUBLIC gt3r_build_info)

# The UI fonts its Ui draws with, embedded as in GT3 Revisited.
set(GT3R_UI_FONTS
  ${GT3R_DIR}/third_party/fonts/barlow/BarlowSemiCondensed-Medium.ttf
  ${GT3R_DIR}/third_party/fonts/barlow/BarlowCondensed-SemiBold.ttf
  ${GT3R_DIR}/third_party/fonts/promptfont/promptfont.ttf)
set(GT3R_UI_FONT_SRC ${CMAKE_BINARY_DIR}/generated/ui_font_data.cpp)
list(JOIN GT3R_UI_FONTS "|" _ui_font_files)
add_custom_command(OUTPUT ${GT3R_UI_FONT_SRC}
  COMMAND ${CMAKE_COMMAND} -DOUT=${GT3R_UI_FONT_SRC} -DNAMESPACE=gt3r::font_data
          -DNAMES=kBody|kTitle|kPrompt -DFILES=${_ui_font_files}
          -P ${GT3R_DIR}/cmake/EmbedFiles.cmake
  DEPENDS ${GT3R_UI_FONTS} ${GT3R_DIR}/cmake/EmbedFiles.cmake
  COMMENT "Embedding UI fonts"
  VERBATIM)
add_library(gt3r_ui_fonts STATIC ${GT3R_UI_FONT_SRC})
# The application icon (packaging/icon.png itself, so the window's icon and the packages' can never differ), embedded for
# SDL_SetWindowIcon: a development build's bare binary has no bundle to take one from.
set(GT4R_APP_ICON_PNG ${CMAKE_SOURCE_DIR}/packaging/icon.png)
set(GT4R_APP_ICON_SRC ${CMAKE_BINARY_DIR}/generated/app_icon_data.cpp)
add_custom_command(OUTPUT ${GT4R_APP_ICON_SRC}
  COMMAND ${CMAKE_COMMAND} -DOUT=${GT4R_APP_ICON_SRC} -DNAMESPACE=gt4r::icon_data -DNAMES=kAppIconPng
          -DFILES=${GT4R_APP_ICON_PNG} -P ${GT3R_DIR}/cmake/EmbedFiles.cmake
  DEPENDS ${GT4R_APP_ICON_PNG} ${GT3R_DIR}/cmake/EmbedFiles.cmake
  COMMENT "Embedding the application icon"
  VERBATIM)
add_library(gt4r_app_icon STATIC ${GT4R_APP_ICON_SRC})
# Its UI toolkit (src/app there is the GT3 game's executable; these files are the
# game-independent part), and the online lobby without a game (its side is app/screen_online.cpp).
set(GT3R_MENU_SOURCES
    ${GT3R_DIR}/src/app/achievements_ui.cpp
    ${GT3R_DIR}/src/app/ui.cpp ${GT3R_DIR}/src/app/ui_font.cpp ${GT3R_DIR}/src/app/button_prompts.cpp
    ${GT3R_DIR}/src/app/landscape.cpp ${GT3R_DIR}/src/app/text_keyboard.cpp)
set(GT3R_UI_SOURCES ${GT3R_MENU_SOURCES} ${GT3R_DIR}/src/app/mod_browser.cpp ${GT3R_DIR}/src/app/mod_settings_editor.cpp
    ${GT3R_DIR}/src/app/overlay_draw.cpp
    ${GT3R_DIR}/src/app/launcher.cpp ${GT3R_DIR}/src/app/vehicle_catalog.cpp
    ${GT3R_DIR}/src/app/screen_touch_overlay.cpp # (and the on-screen controls of phones and tablets)
    ${GT3R_DIR}/src/app/menu_widgets.cpp ${GT3R_DIR}/src/app/online_lobby.cpp ${GT3R_DIR}/src/app/online_lobby_pages.cpp
    ${GT3R_DIR}/src/app/course_pages.cpp ${GT3R_DIR}/src/app/lobby_pickers.cpp ${GT3R_DIR}/src/app/opponent_grid.cpp # (its car, course and CPU car pages)
    ${GT3R_DIR}/src/app/online_race_ui.cpp # (and the players' names and list over an online race)
    ${GT3R_DIR}/src/app/camera_editor.cpp # (and the camera editor, Settings -> Cameras)
    ${GT3R_DIR}/src/app/replay_timeline.cpp ${GT3R_DIR}/src/app/replay_scrubber.cpp # (and the replays' timeline and scrubbing)
    ${GT3R_DIR}/src/app/shader_wait.cpp # (and the page that holds the game as it opens until its 3D pipelines are built)
    ${GT3R_DIR}/src/app/video_export.cpp) # (and a replay's video export: its setup panel, renders and output)

# ---------------------------------------------------------------------------
# GT4 Revisited: everything under src/gt4r except the executable (src/gt4r/app).
# ---------------------------------------------------------------------------
# The game's version: project(GT4Revisited VERSION x.y.z) is the only source, plus a suffix for
# builds that are not releases (-DGT4R_VERSION_SUFFIX=-nightly.20261201, -dev): the game shows it,
# and the online checks count such a build as x.y.z, older than the x.y.z release (the update
# notice shows once that release is out).
set(GT4R_VERSION_SUFFIX "" CACHE STRING "Suffix for builds that are not releases, e.g. -dev (empty for releases)")
if(NOT GT4R_VERSION_SUFFIX STREQUAL "" AND NOT GT4R_VERSION_SUFFIX MATCHES "^-[A-Za-z0-9.]+$")
  message(FATAL_ERROR "GT4R_VERSION_SUFFIX must look like -dev (got '${GT4R_VERSION_SUFFIX}')")
endif()
# A nightly is the next release's x.y.z (tools/release/nightly-version.sh), without a change to this file.
set(GT4R_VERSION_NUMBER "" CACHE STRING "x.y.z instead of project()'s (nightly builds; empty: project()'s)")
if(GT4R_VERSION_NUMBER MATCHES "^[0-9]+\\.[0-9]+\\.[0-9]+$")
  set(PROJECT_VERSION ${GT4R_VERSION_NUMBER})
elseif(NOT GT4R_VERSION_NUMBER STREQUAL "")
  message(FATAL_ERROR "GT4R_VERSION_NUMBER must be x.y.z (got '${GT4R_VERSION_NUMBER}')")
endif()
set(GT4R_VERSION "${PROJECT_VERSION}${GT4R_VERSION_SUFFIX}")
configure_file(${CMAKE_SOURCE_DIR}/cmake/gt4r_version.h.in ${CMAKE_BINARY_DIR}/generated/gt4r_version.h @ONLY)
file(GLOB_RECURSE GT4R_ENGINE_SOURCES CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/src/gt4r/*.cpp)
list(FILTER GT4R_ENGINE_SOURCES EXCLUDE REGEX "/src/gt4r/app/")
add_library(gt4r_engine STATIC ${GT4R_ENGINE_SOURCES})
target_include_directories(gt4r_engine PUBLIC src)
target_link_libraries(gt4r_engine PUBLIC gt3r_engine PRIVATE speexdec gt3r_lua)
if(IOS)
  set_target_properties(gt4r_engine PROPERTIES STATIC_LIBRARY_OPTIONS "${GT3R_LIBTOOL_QUIET}")
endif()

file(GLOB GT4R_APP_SOURCES CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/src/gt4r/app/*.cpp)
if(GT4R_BUILD_TESTS AND NOT IOS)
  # The app's value rows and on-screen keyboard also run on an in-memory renderer in tests (with the race record's
  # encoding, for its version tests).
  set(GT4R_TEST_UI_SOURCES ${GT3R_MENU_SOURCES} ${CMAKE_SOURCE_DIR}/src/gt4r/app/page.cpp ${CMAKE_SOURCE_DIR}/src/gt4r/app/world_record.cpp)
  list(REMOVE_ITEM GT4R_APP_SOURCES ${GT4R_TEST_UI_SOURCES})
  list(REMOVE_ITEM GT3R_UI_SOURCES ${GT3R_MENU_SOURCES})
  add_library(gt4r_test_ui OBJECT ${GT4R_TEST_UI_SOURCES})
  target_link_libraries(gt4r_test_ui PRIVATE gt4r_engine)
  target_include_directories(gt4r_test_ui SYSTEM PRIVATE ${GT3R_DIR}/third_party/stb)
  list(APPEND GT4R_APP_SOURCES $<TARGET_OBJECTS:gt4r_test_ui>)
endif()
if(ANDROID)
  # Android (android/README.md): the game is libmain.so, which SDL's Java glue loads.
  add_library(gt4r SHARED ${GT4R_APP_SOURCES} ${GT3R_UI_SOURCES})
  set_target_properties(gt4r PROPERTIES OUTPUT_NAME main)
else()
  add_executable(gt4r ${GT4R_APP_SOURCES} ${GT3R_UI_SOURCES})
endif()
target_link_libraries(gt4r PRIVATE gt4r_engine gt3r_ui_fonts gt4r_app_icon)
gt3r_check_build_info(gt4r)
target_include_directories(gt4r SYSTEM PRIVATE ${GT3R_DIR}/third_party/stb)
# VR builds' OpenXR loader (the engine's Dependencies.cmake). Windows: next to gt4r.exe. Linux: in the
# package's lib/ (cmake/Packaging.cmake), found by the run path; a build runs with the one it built.
if(GT3R_OPENXR_LOADER AND WIN32)
  add_custom_command(TARGET gt4r POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different ${GT3R_OPENXR_LOADER} $<TARGET_FILE_DIR:gt4r>)
elseif(GT3R_OPENXR_LOADER)
  add_dependencies(gt4r openxr_loader_build)
  set_target_properties(gt4r PROPERTIES BUILD_RPATH "${GT3R_OPENXR_LOADER_DIR}" INSTALL_RPATH "$ORIGIN/../lib")
endif()

if((GT4R_BUILD_TOOLS OR GT4R_BUILD_TESTS) AND NOT IOS)
  # The developer tool and the unit tests use the same checks and interpreter.
  set(GT3R_EE ${GT3R_DIR}/tools/diffharness)
  file(GLOB GT4DIFF_CHECKS CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/tools/gt4diff/*.cpp)
  list(FILTER GT4DIFF_CHECKS EXCLUDE REGEX "/main\\.cpp$")
  add_library(gt4r_checks OBJECT ${GT4DIFF_CHECKS} ${GT3R_EE}/ee.cpp ${GT3R_EE}/ee_fpu.cpp
              ${GT3R_EE}/ee_mmi.cpp ${GT3R_EE}/ee_vu0.cpp)
  target_include_directories(gt4r_checks PRIVATE ${GT3R_EE})
  target_link_libraries(gt4r_checks PRIVATE gt4r_engine)
endif()

if(GT4R_BUILD_TOOLS AND NOT IOS) # (no command-line tools or tests on a phone)
  file(GLOB GT4TOOL_SOURCES CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/tools/gt4tool/*.cpp)
  add_executable(gt4tool ${GT4TOOL_SOURCES})
  target_link_libraries(gt4tool PRIVATE gt4r_engine)
  add_executable(gt4r_diff tools/gt4diff/main.cpp $<TARGET_OBJECTS:gt4r_checks>)
  target_include_directories(gt4r_diff PRIVATE ${GT3R_EE})
  target_link_libraries(gt4r_diff PRIVATE gt4r_engine ${CMAKE_DL_LIBS})
endif()

if(GT4R_BUILD_TESTS AND NOT IOS)
  enable_testing()
  file(GLOB GT4R_TEST_SOURCES CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/tests/*.cpp)
  add_executable(gt4r_tests ${GT4R_TEST_SOURCES} $<TARGET_OBJECTS:gt4r_checks> $<TARGET_OBJECTS:gt4r_test_ui>)
  target_include_directories(gt4r_tests PRIVATE ${GT3R_DIR}/tools/diffharness ${CMAKE_SOURCE_DIR}/tools/gt4diff)
  target_link_libraries(gt4r_tests PRIVATE gt4r_engine gt3r_ui_fonts ${CMAKE_DL_LIBS})
  set_property(SOURCE tests/test_app_identity.cpp tests/test_race_particles.cpp tests/test_lua_menu.cpp APPEND PROPERTY COMPILE_DEFINITIONS GT4R_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
  add_test(NAME unit COMMAND gt4r_tests -j auto) # (in a process per processor: tests/test_main.cpp)
endif()

# Icon, app bundle and install rules for the release packages.
include(cmake/Packaging.cmake)
