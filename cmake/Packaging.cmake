# Release packaging: the application icon, the macOS app bundle, Windows resources and install
# rules for the archives tools/release/package.sh and CI build (README "Installing"). No game data
# is ever installed.
#
#   cmake -S . -B build-release -DCMAKE_BUILD_TYPE=Release -DGT3R_FETCH_SDL=ON \
#         -DGT4R_MAC_BUNDLE=ON -DCMAKE_OSX_DEPLOYMENT_TARGET=12.0      # (macOS)
#   cmake --build build-release --target gt4r gt4tool
#   cmake --install build-release --prefix dist
#
# What a package holds: gt4r (gt4r.app on macOS), gt4tool (PLAYING.md: texture names, saves for
# checks), README.md, docs/PLAYING.md and docs/SAVE_EDITOR.md, LICENSE, THIRD-PARTY-NOTICES.md and
# the font licenses; on Windows SDL3.dll
# and ANGLE's DLLs (the PC VR package also openxr_loader.dll); on Linux the .desktop file and the icon (the VR
# package also lib/libopenxr_loader.so.1). Never the tests or gt4r_diff.

set(GT4R_PACKAGING_DIR ${CMAKE_SOURCE_DIR}/packaging)

# macOS: gt4r as gt4r.app. Off by default so that a development build stays build/gt4r, which
# the docs, the scripted runs and the tests' recipes name; the release builds turn it on.
option(GT4R_MAC_BUNDLE "macOS: build gt4r as the app bundle gt4r.app (release packages)" OFF)

if(IOS)
  # iPhone and iPad (docs/BUILDING.md "iOS"), with the Xcode generator. Signing is never committed: a device build gets the
  # builder's own team and bundle identifier at configure time. A bundle identifier belongs to the first team that registers
  # it, so the project's own (org.gt4revisited.gt4r, the identifier the app gives SDL) is only used unsigned (CI, the
  # Simulator), never registered by accident.
  set(GT4R_IOS_TEAM "" CACHE STRING "Apple development team ID that signs the iOS app (empty: unsigned)")
  set(GT4R_IOS_BUNDLE_ID "" CACHE STRING "Bundle identifier of a signed iOS build, e.g. com.example.gt4r")
  # Another generator (CI's Ninja check) compiles and links the app unsigned and without its icon: only Xcode signs it and
  # compiles the asset catalog.
  if(NOT CMAKE_GENERATOR STREQUAL "Xcode" AND NOT GT4R_IOS_TEAM STREQUAL "")
    message(FATAL_ERROR "A signed iOS build needs the Xcode generator (-G Xcode)")
  endif()
  if(GT4R_IOS_TEAM STREQUAL "")
    set(_ios_bundle_id org.gt4revisited.gt4r)
    set_target_properties(gt4r PROPERTIES XCODE_ATTRIBUTE_CODE_SIGNING_ALLOWED NO)
  elseif(GT4R_IOS_BUNDLE_ID STREQUAL "")
    message(FATAL_ERROR "GT4R_IOS_TEAM is set: also set GT4R_IOS_BUNDLE_ID to an identifier of your own")
  else()
    set(_ios_bundle_id ${GT4R_IOS_BUNDLE_ID})
    set_target_properties(gt4r PROPERTIES
      XCODE_ATTRIBUTE_CODE_SIGN_STYLE Automatic
      XCODE_ATTRIBUTE_DEVELOPMENT_TEAM ${GT4R_IOS_TEAM})
  endif()
  if(CMAKE_GENERATOR STREQUAL "Xcode")
    # An asset catalog with the single 1024 px icon, packaging/icon.png (Xcode makes every size from it). It is a directory
    # source, so it is written at configure time; Xcode's actool compiles it.
    set(_xcassets ${CMAKE_BINARY_DIR}/gt4r-ios.xcassets)
    configure_file(${GT4R_PACKAGING_DIR}/icon.png ${_xcassets}/AppIcon.appiconset/icon.png COPYONLY)
    file(WRITE ${_xcassets}/Contents.json "{\"info\": {\"author\": \"xcode\", \"version\": 1}}\n")
    file(WRITE ${_xcassets}/AppIcon.appiconset/Contents.json
      "{\"images\": [{\"filename\": \"icon.png\", \"idiom\": \"universal\", \"platform\": \"ios\",\n"
      "  \"size\": \"1024x1024\"}],\n"
      " \"info\": {\"author\": \"xcode\", \"version\": 1}}\n")
    target_sources(gt4r PRIVATE ${_xcassets})
    set_source_files_properties(${_xcassets} PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
  endif()
  set_target_properties(gt4r PROPERTIES
    MACOSX_BUNDLE TRUE
    MACOSX_BUNDLE_INFO_PLIST ${GT4R_PACKAGING_DIR}/Info-iOS.plist.in
    MACOSX_BUNDLE_GUI_IDENTIFIER ${_ios_bundle_id}
    MACOSX_BUNDLE_BUNDLE_NAME "GT4 Revisited"
    MACOSX_BUNDLE_SHORT_VERSION_STRING ${PROJECT_VERSION}
    MACOSX_BUNDLE_BUNDLE_VERSION ${PROJECT_VERSION}
    XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER ${_ios_bundle_id}
    XCODE_ATTRIBUTE_TARGETED_DEVICE_FAMILY "1,2" # iPhone, iPad
    XCODE_ATTRIBUTE_ASSETCATALOG_COMPILER_APPICON_NAME AppIcon)
  return() # (installed from Xcode by each builder: no package)
elseif(APPLE AND GT4R_MAC_BUNDLE)
  if(NOT CMAKE_OSX_DEPLOYMENT_TARGET)
    message(FATAL_ERROR "GT4R_MAC_BUNDLE: set CMAKE_OSX_DEPLOYMENT_TARGET (the release uses 12.0); "
                        "Info.plist's LSMinimumSystemVersion comes from it")
  endif()
  # .icns made from packaging/icon.png with the macOS tools.
  set(_iconset ${CMAKE_BINARY_DIR}/gt4r.iconset)
  set(_icns ${CMAKE_BINARY_DIR}/gt4r.icns)
  set(_icon_cmds)
  foreach(sz 16 32 128 256 512)
    math(EXPR sz2 "${sz} * 2")
    list(APPEND _icon_cmds
      COMMAND sips -z ${sz} ${sz} ${GT4R_PACKAGING_DIR}/icon.png --out ${_iconset}/icon_${sz}x${sz}.png > /dev/null
      COMMAND sips -z ${sz2} ${sz2} ${GT4R_PACKAGING_DIR}/icon.png --out ${_iconset}/icon_${sz}x${sz}@2x.png > /dev/null)
  endforeach()
  add_custom_command(OUTPUT ${_icns}
    COMMAND ${CMAKE_COMMAND} -E make_directory ${_iconset}
    ${_icon_cmds}
    COMMAND iconutil -c icns ${_iconset} -o ${_icns}
    DEPENDS ${GT4R_PACKAGING_DIR}/icon.png
    COMMENT "Building gt4r.icns")
  target_sources(gt4r PRIVATE ${_icns})
  set_source_files_properties(${_icns} PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
  # The identifier and name are the ones the app gives SDL (SDL_SetAppMetadata in app.cpp).
  set_target_properties(gt4r PROPERTIES
    MACOSX_BUNDLE TRUE
    MACOSX_BUNDLE_INFO_PLIST ${GT4R_PACKAGING_DIR}/Info.plist.in
    MACOSX_BUNDLE_GUI_IDENTIFIER org.gt4revisited.gt4r
    MACOSX_BUNDLE_BUNDLE_NAME "GT4 Revisited"
    MACOSX_BUNDLE_SHORT_VERSION_STRING ${PROJECT_VERSION}
    MACOSX_BUNDLE_BUNDLE_VERSION ${PROJECT_VERSION}
    MACOSX_BUNDLE_ICON_FILE gt4r.icns)
elseif(WIN32)
  # The icon, and a Windows program (no console window beside it).
  target_sources(gt4r PRIVATE ${GT4R_PACKAGING_DIR}/gt4r.rc)
  set_target_properties(gt4r PROPERTIES WIN32_EXECUTABLE TRUE)
endif()

# Windows: ANGLE (OpenGL ES on Direct3D 11) for the OpenGL ES renderer on GPUs without Vulkan,
# copied next to gt4r.exe and packaged with it: libEGL.dll, libGLESv2.dll and LICENSE-ANGLE.txt,
# built with vcpkg by packaging/angle.ps1 as CI's Windows package does. Without it the renderer
# uses the graphics driver's OpenGL ES.
set(GT3R_ANGLE_DIR "" CACHE PATH "Windows: folder with ANGLE's libEGL.dll, libGLESv2.dll and LICENSE-ANGLE.txt")
if(WIN32 AND GT3R_ANGLE_DIR)
  set(GT4R_ANGLE_FILES ${GT3R_ANGLE_DIR}/libEGL.dll ${GT3R_ANGLE_DIR}/libGLESv2.dll)
  foreach(f ${GT4R_ANGLE_FILES} ${GT3R_ANGLE_DIR}/LICENSE-ANGLE.txt)
    if(NOT EXISTS ${f})
      message(FATAL_ERROR "GT3R_ANGLE_DIR: ${f} is missing")
    endif()
  endforeach()
  add_custom_command(TARGET gt4r POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different ${GT4R_ANGLE_FILES} $<TARGET_FILE_DIR:gt4r>)
endif()

set(_tools)
if(TARGET gt4tool)
  set(_tools gt4tool)
endif()
set(_docs ${CMAKE_SOURCE_DIR}/README.md ${CMAKE_SOURCE_DIR}/LICENSE ${CMAKE_SOURCE_DIR}/THIRD-PARTY-NOTICES.md)
# The players' guide, in docs/ beside README.md as README links it.
set(_player_docs ${CMAKE_SOURCE_DIR}/docs/PLAYING.md ${CMAKE_SOURCE_DIR}/docs/SAVE_EDITOR.md)
set(_fonts ${GT3R_DIR}/third_party/fonts)
# The shader mods' compilers (the engine's cmake/Dependencies.cmake, GT3R_SHADER_MODS): their own license files, from the
# fetched sources, beside the fonts'.
function(gt4r_install_shader_compiler_licenses dest)
  if(TARGET gt3r_shader_mods)
    install(FILES ${glslang_SOURCE_DIR}/LICENSE.txt DESTINATION ${dest} RENAME LICENSE-glslang.txt)
    install(FILES ${spirv_cross_SOURCE_DIR}/LICENSE DESTINATION ${dest} RENAME LICENSE-SPIRV-Cross.txt)
  endif()
endfunction()

if(APPLE)
  if(NOT GT4R_MAC_BUNDLE)
    install(CODE "message(FATAL_ERROR \"A macOS package needs gt4r.app: configure with -DGT4R_MAC_BUNDLE=ON\")")
    return()
  endif()
  install(TARGETS gt4r BUNDLE DESTINATION .)
  if(_tools)
    install(TARGETS ${_tools} RUNTIME DESTINATION .)
  endif()
  install(FILES ${_docs} DESTINATION .)
  install(FILES ${_player_docs} DESTINATION docs)
  install(FILES ${_fonts}/barlow/OFL.txt DESTINATION . RENAME Barlow-OFL.txt)
  install(FILES ${_fonts}/promptfont/OFL.txt DESTINATION . RENAME PromptFont-OFL.txt)
  gt4r_install_shader_compiler_licenses(.)
  # Seal the finished bundle with an ad-hoc signature (no Apple account needed). The linker signs
  # only the executable; without sealing the bundle's resources the signature is invalid and
  # macOS calls a downloaded copy "damaged" instead of offering Open Anyway (README "Installing").
  install(CODE "execute_process(COMMAND codesign --force --deep --sign - \"\${CMAKE_INSTALL_PREFIX}/gt4r.app\" RESULT_VARIABLE _rc)
    if(NOT _rc EQUAL 0)
      message(FATAL_ERROR \"codesign (ad-hoc) of gt4r.app failed\")
    endif()")
elseif(WIN32)
  install(TARGETS gt4r ${_tools} RUNTIME DESTINATION .)
  # SDL3.dll (GT3R_SDL_SHARED) and any other DLLs the app links.
  install(FILES $<TARGET_RUNTIME_DLLS:gt4r> DESTINATION .)
  if(GT3R_ANGLE_DIR)
    install(FILES ${GT4R_ANGLE_FILES} ${GT3R_ANGLE_DIR}/LICENSE-ANGLE.txt DESTINATION .)
  endif()
  # The PC VR package (GT3R_XR): the Khronos OpenXR loader, which SDL opens at start (without it, no headset: the window).
  if(GT3R_OPENXR_LOADER)
    install(FILES ${GT3R_OPENXR_LOADER} DESTINATION .)
  endif()
  install(FILES ${_docs} DESTINATION .)
  install(FILES ${_player_docs} DESTINATION docs)
  install(FILES ${_fonts}/barlow/OFL.txt DESTINATION . RENAME Barlow-OFL.txt)
  install(FILES ${_fonts}/promptfont/OFL.txt DESTINATION . RENAME PromptFont-OFL.txt)
  gt4r_install_shader_compiler_licenses(.)
else()
  include(GNUInstallDirs)
  install(TARGETS gt4r ${_tools} RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
  if(GT3R_OPENXR_LOADER) # VR builds (the engine's Dependencies.cmake): bin/gt4r's run path is ../lib
    install(FILES ${GT3R_OPENXR_LOADER} DESTINATION lib RENAME libopenxr_loader.so.1)
    install(FILES ${GT3R_DIR}/third_party/openxr/LICENSE DESTINATION lib RENAME LICENSE-OpenXR.txt)
  endif()
  install(FILES ${GT4R_PACKAGING_DIR}/gt4r.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
  install(FILES ${GT4R_PACKAGING_DIR}/icon.png DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/1024x1024/apps
          RENAME gt4r.png)
  install(FILES ${_docs} DESTINATION ${CMAKE_INSTALL_DATADIR}/doc/gt4r)
  install(FILES ${_player_docs} DESTINATION ${CMAKE_INSTALL_DATADIR}/doc/gt4r/docs)
  install(FILES ${_fonts}/barlow/OFL.txt DESTINATION ${CMAKE_INSTALL_DATADIR}/doc/gt4r RENAME Barlow-OFL.txt)
  install(FILES ${_fonts}/promptfont/OFL.txt DESTINATION ${CMAKE_INSTALL_DATADIR}/doc/gt4r RENAME PromptFont-OFL.txt)
  gt4r_install_shader_compiler_licenses(${CMAKE_INSTALL_DATADIR}/doc/gt4r)
endif()
