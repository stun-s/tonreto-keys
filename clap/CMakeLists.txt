# The piano as a CLAP, and the VST3, Audio Unit and standalone app clap-wrapper makes of it. ./fetch-deps.sh first puts
# what it's built with in deps/. The Makefile beside this says the usual ways to build it.
cmake_minimum_required(VERSION 3.27)
set(CMAKE_OSX_DEPLOYMENT_TARGET 11.0 CACHE STRING "The oldest macOS it runs on")
set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "The Macs it runs on, Apple silicon and Intel. One alone builds in half the time")
project(tonreto-piano VERSION 0.1.2 LANGUAGES C CXX)   # the one place the version is written, which everything else reads
set(CMAKE_CXX_STANDARD 17)
set(PLUGIN_NAME "Tonreto Keys")   # what a host lists it as, and the panel and the bundles are called
set(CMAKE_C_STANDARD 11)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)   # everything here ends up in a shared library, which Linux needs told
if (APPLE)
  enable_language(OBJC OBJCXX)   # the wrappers and the panel's Mac side are written in it
endif()

# The engine is written with clang's vectors, which Microsoft's own compiler hasn't got, so on Windows it's built with
# clang-cl: cmake -T ClangCL with Visual Studio, or CC=clang-cl CXX=clang-cl with Ninja.
if (MSVC AND NOT CMAKE_C_COMPILER_ID STREQUAL "Clang")
  message(FATAL_ERROR "Build with clang-cl, as CMakeLists.txt says, since the engine needs clang's vectors")
endif()

set(DEPS ${CMAKE_CURRENT_SOURCE_DIR}/deps)
set(CLAP_SDK_ROOT ${DEPS}/clap)
set(VST3_SDK_ROOT ${DEPS}/vst3sdk)
set(AUDIOUNIT_SDK_ROOT ${DEPS}/AudioUnitSDK)
add_subdirectory(${DEPS}/clap-wrapper clap-wrapper)

# The panel's page, built into the plugin as a string so the plugin is one file with nothing beside it to find.
set(PAGE ${CMAKE_CURRENT_SOURCE_DIR}/panel/index.html)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${PAGE})
file(READ ${PAGE} PAGE_TEXT)
file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/panel_page.h "static const char PANEL_PAGE[] = R\"PANEL(${PAGE_TEXT})PANEL\";\n")
# The engine, the plugin round it, and its panel, as the static library clap-wrapper builds each format from.
set(ENGINE ${CMAKE_CURRENT_SOURCE_DIR}/../engine)
add_library(piano-impl STATIC plugin.c panel.cpp maker.cpp ${ENGINE}/piano.c ${ENGINE}/lite.c ${ENGINE}/native.c)
target_include_directories(piano-impl PRIVATE ${CMAKE_CURRENT_BINARY_DIR} ${DEPS}/choc)
target_link_libraries(piano-impl PUBLIC clap clap-wrapper-extensions)
if (APPLE)
  set_source_files_properties(panel.cpp PROPERTIES LANGUAGE OBJCXX)
  target_link_libraries(piano-impl PUBLIC "-framework WebKit" "-framework Cocoa")
elseif (UNIX)   # the panel is WebKitGTK on Linux, from libgtk-3-dev and libwebkit2gtk-4.1-dev
  find_package(PkgConfig REQUIRED)
  pkg_check_modules(WEBVIEW REQUIRED IMPORTED_TARGET gtk+-3.0 webkit2gtk-4.1)
  target_link_libraries(piano-impl PUBLIC PkgConfig::WEBVIEW)
endif()
target_compile_definitions(piano-impl PRIVATE ENGINE_INSIDE "PLUGIN_NAME=\"${PLUGIN_NAME}\"" "PLUGIN_VERSION=\"${PROJECT_VERSION}\"")
set_target_properties(piano-impl PROPERTIES C_VISIBILITY_PRESET hidden CXX_VISIBILITY_PRESET hidden OBJCXX_VISIBILITY_PRESET hidden)   # a host sees clap_entry and nothing else
set_source_files_properties(${ENGINE}/piano.c ${ENGINE}/lite.c PROPERTIES COMPILE_OPTIONS "-O2")

# The standalone app is for trying the piano without a host. Elsewhere than on a Mac it needs RtAudio too, which fetch-deps.sh doesn't get, so it's only
# built if asked for. On a Mac its window is compiled by Apple's ibtool, which comes with Xcode and not with the command line tools alone.
option(STANDALONE_APP "Build the standalone app too" ${APPLE})
set(STANDALONE STANDALONE_CONFIGURATIONS standalone "${PLUGIN_NAME}" "com.tonreto.piano")
if (NOT STANDALONE_APP)
  set(STANDALONE "")
elseif (APPLE)
  execute_process(COMMAND xcrun --find ibtool RESULT_VARIABLE NO_IBTOOL OUTPUT_QUIET ERROR_QUIET)
  if (NO_IBTOOL)
    message(WARNING "No ibtool, which comes with Xcode, so the standalone app isn't built")
    set(STANDALONE "")
  endif()
endif()

make_clapfirst_plugins(
  TARGET_NAME tonreto-piano
  IMPL_TARGET piano-impl
  OUTPUT_NAME "${PLUGIN_NAME}"
  ENTRY_SOURCE entry.cpp
  BUNDLE_IDENTIFIER "com.tonreto.piano.clap"
  BUNDLE_VERSION ${PROJECT_VERSION}
  COPY_AFTER_BUILD FALSE
  PLUGIN_FORMATS CLAP VST3 AUV2
  WINDOWS_FOLDER_VST3 TRUE   # a folder there too, as on a Mac and Linux, which is what Steinberg's validator wants
  ASSET_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/plugins
  # Not Pian, which an older Audio Unit of ours has, so a Mac can have both
  AUV2_MANUFACTURER_NAME "Tonreto"
  AUV2_MANUFACTURER_CODE "Tnrt"
  AUV2_SUBTYPE_CODE "PiaC"
  AUV2_INSTRUMENT_TYPE "aumu"
  ${STANDALONE}
  STANDALONE_WINDOW_SIZE "980x620"
  STANDALONE_BACKGROUND_COLOR "#1c1c1e"
)

if (MINGW)   # which would call it "libTonreto Keys.vst3"
  set_target_properties(tonreto-piano_vst3 PROPERTIES PREFIX "")
endif()

# The license, and the notices of what it's built with, go wherever the plugin does: beside the plugins, since most of
# Windows' and Linux's are one file, and inside each of a Mac's, which is signed again so its seal takes them in.
set(PAPERS ${CMAKE_CURRENT_SOURCE_DIR}/../LICENSE ${CMAKE_CURRENT_SOURCE_DIR}/../NOTICES.txt)
foreach (PAPER ${PAPERS})
  get_filename_component(NAME ${PAPER} NAME)
  configure_file(${PAPER} ${CMAKE_BINARY_DIR}/plugins/${NAME} COPYONLY)
endforeach()
if (APPLE)
  foreach (BUNDLE tonreto-piano_clap tonreto-piano_vst3 tonreto-piano_auv2 tonreto-piano_standalone)
    if (TARGET ${BUNDLE})
      set_property(TARGET ${BUNDLE} APPEND PROPERTY LINK_DEPENDS ${PAPERS})   # so a change to either is taken in too
      add_custom_command(TARGET ${BUNDLE} POST_BUILD VERBATIM
        COMMAND ${CMAKE_COMMAND} -E make_directory $<TARGET_BUNDLE_CONTENT_DIR:${BUNDLE}>/Resources
        COMMAND ${CMAKE_COMMAND} -E copy ${PAPERS} $<TARGET_BUNDLE_CONTENT_DIR:${BUNDLE}>/Resources
        COMMAND codesign --force --sign - $<TARGET_BUNDLE_DIR:${BUNDLE}>)
    endif()
  endforeach()
endif()
