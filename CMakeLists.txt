cmake_minimum_required(VERSION 3.20)
project(KillerInstinctSNESRecomp C CXX)

set(CMAKE_C_STANDARD 11)

# iOS has no desktop OpenGL: presentation goes through SDL's Metal
# renderer, so the optional HD GPU consumer (desktop GL 3.3) stays off.
if(CMAKE_SYSTEM_NAME STREQUAL "iOS")
    set(SNESRECOMP_HD_GPU OFF CACHE BOOL
        "Build the optional desktop HD GPU consumer" FORCE)
endif()

# Release pin for lobby matching. Release builds stamp the VERSION file so two
# peers can prove they are the same build; everything else stamps "dev".
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/VERSION" _GAME_VER_RAW)
string(STRIP "${_GAME_VER_RAW}" GAME_RELEASE_VERSION)
set(SNESRECOMP_BUILD_VERSION "" CACHE STRING
    "Lobby release pin (empty = Release uses VERSION, else dev)")
if(SNESRECOMP_BUILD_VERSION STREQUAL "")
    get_property(_is_multi GLOBAL PROPERTY GENERATOR_IS_MULTI_CONFIG)
    if(_is_multi)
        set(SNESRECOMP_BUILD_VERSION "$<IF:$<CONFIG:Release>,${GAME_RELEASE_VERSION},dev>")
    elseif(CMAKE_BUILD_TYPE STREQUAL "Release")
        set(SNESRECOMP_BUILD_VERSION "${GAME_RELEASE_VERSION}")
    else()
        set(SNESRECOMP_BUILD_VERSION "dev")
    endif()
endif()

set(SNESRECOMP_ROOT "${CMAKE_SOURCE_DIR}/snesrecomp" CACHE PATH
    "Path to the snesrecomp checkout used by this game")
if(NOT EXISTS "${SNESRECOMP_ROOT}/runner/runner.cmake")
    message(FATAL_ERROR
        "snesrecomp submodule missing at ${SNESRECOMP_ROOT}.\n"
        "Run: git submodule update --init --recursive")
endif()
# Mod packages are part of every project, not an option. The launcher's Mods
# page, the .snesmod loader, the trusted-plugin registry and netplay's mod-set
# gate all hang off this one switch; a build without it cannot exchange mods
# with a peer that has them, and the framework says so at every lobby init.
# Must precede the include: runner.cmake reads it to add the loader sources.
set(SNESRECOMP_ENABLE_MODS ON CACHE BOOL
    "Mod package loader + trusted plugins (required for every title)" FORCE)
include(${SNESRECOMP_ROOT}/runner/runner.cmake)

if(CMAKE_SYSTEM_NAME STREQUAL "iOS")
    # Replace the framework's desktop OpenGL presenter wiring: hd_gpu with
    # SNESRECOMP_HD_GPU=OFF compiles only its portable stubs (no
    # find_package(OpenGL)), and ios_present_stub.c satisfies the host's
    # OpenGL hook symbols inertly. The host presents via SDL (Metal).
    function(snesrecomp_target_opengl target)
        include(${SNESRECOMP_ROOT}/runner/hd_gpu.cmake)
        snesrecomp_target_hd_gpu(${target} EXTERNAL_GL_LOADER)
        target_sources(${target} PRIVATE
            ${CMAKE_SOURCE_DIR}/ios/ios_present_stub.c)
        target_include_directories(${target} PRIVATE
            ${SNESRECOMP_ROOT}/runner/src/desktop)
    endfunction()
endif()

if(CMAKE_SYSTEM_NAME STREQUAL "iOS")
    # Framework desktop helpers that spawn processes cannot build/run in
    # an iOS app: launcher_picker.c popen()s a shell file chooser and
    # content_helper.cpp fork/exec()s a helper. Swap in inert iOS stubs
    # (ROM import is via Files/Documents on iOS).
    list(REMOVE_ITEM SNESRECOMP_RUNNER_SOURCES
        ${SNESRECOMP_ROOT}/runner/src/launcher_picker.c
        ${SNESRECOMP_ROOT}/runner/src/content_helper.cpp)
endif()

add_executable(KillerInstinctSNESRecomp
    ${SNESRECOMP_RUNNER_SOURCES}
    src/main.c
    src/host_contract.c
    src/game_rtl.c
    src/gen_stubs.c
    src/ki_features.c
)

if(CMAKE_SYSTEM_NAME STREQUAL "iOS")
    # A plain command-line executable target is not a valid iOS app:
    # Xcode needs an app bundle (Info.plist, bundle id) and explicit
    # no-signing attributes for the unsigned IPA pipeline.
    target_sources(KillerInstinctSNESRecomp PRIVATE
        ios/ios_rom_import.m
        ios/ios_content_helper_stub.cpp)
    # host_main.c's required-mod-packages block dereferences
    # RecompLauncherCModProvider/RecompLauncherCModFeature, whose full
    # definitions live in recomp-ui's recomp_launcher.h -- normally
    # included only under RECOMP_LAUNCHER, which the skipped desktop
    # launcher would have defined. Force-include the header for that
    # one TU so the types are complete; do NOT define RECOMP_LAUNCHER
    # (that un-gates launcher call sites and trades this for link
    # errors). This was run #6's exit-65 compile failure.
    target_include_directories(KillerInstinctSNESRecomp PRIVATE
        ${CMAKE_SOURCE_DIR}/recomp-ui/src)
    set_source_files_properties(
        ${SNESRECOMP_ROOT}/runner/src/desktop/host_main.c
        PROPERTIES COMPILE_OPTIONS
        "-include;${CMAKE_SOURCE_DIR}/recomp-ui/src/recomp_launcher.h")
    set_target_properties(KillerInstinctSNESRecomp PROPERTIES
        MACOSX_BUNDLE TRUE
        MACOSX_BUNDLE_INFO_PLIST ${CMAKE_SOURCE_DIR}/ios/Info.plist
        MACOSX_BUNDLE_BUNDLE_NAME KillerInstinctSNESRecomp
        MACOSX_BUNDLE_GUI_IDENTIFIER com.killerinstinct.snes
        MACOSX_BUNDLE_BUNDLE_VERSION 1
        MACOSX_BUNDLE_SHORT_VERSION_STRING 0.1.0
        XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER com.killerinstinct.snes
        XCODE_ATTRIBUTE_EXECUTABLE_NAME KillerInstinctSNESRecomp
        # Xcode otherwise GENERATES an Info.plist from build settings and
        # ignores ios/Info.plist -- the generated one lacked
        # CFBundleExecutable, so LiveContainer mapped "...app/(null)".
        XCODE_ATTRIBUTE_GENERATE_INFOPLIST_FILE NO
        XCODE_ATTRIBUTE_INFOPLIST_FILE ${CMAKE_SOURCE_DIR}/ios/Info.plist
        XCODE_ATTRIBUTE_CODE_SIGNING_ALLOWED NO
        XCODE_ATTRIBUTE_CODE_SIGNING_REQUIRED NO
        XCODE_ATTRIBUTE_CODE_SIGN_IDENTITY ""
        XCODE_ATTRIBUTE_TARGETED_DEVICE_FAMILY "1,2")
endif()

# ROM identity. rom_identity.txt is the one place the digests live: the build
# turns it into snesrecomp_rom_identity.h (SNESRECOMP_ROM_EXPECTED_SHA256 and
# friends) for src/main.c, and tools/regen.sh, scripts/package_release.sh and
# the release workflow read the same file. A revision bump is one edit there.
snesrecomp_rom_identity(KillerInstinctSNESRecomp ${CMAKE_SOURCE_DIR}/rom_identity.txt)

# Generated recompiler output. Not committed: it is derived from a copyrighted
# ROM, so every developer regenerates it locally from their own copy -- and a
# release does not ship it either. With -DSNESRECOMP_SETUP_HOST=ON and an empty
# src/gen/, this builds the SETUP HOST instead: the same executable minus the
# recompiled code, whose only path is the launcher's Generate & rebuild wizard.
# That is what release zips contain; the player's machine produces the
# playable binary from their own ROM. Without the option an empty src/gen/ is
# still a hard error (the framework owns the message).
option(KI_INTERPRETER_ONLY
    "Link empty dispatch tables and run the imported ROM on the interpreter tier (iOS CI: no src/gen, no setup host)"
    OFF)
if(KI_INTERPRETER_ONLY)
    # NOT SNESRECOMP_SETUP_HOST: that build refuses to boot a guest and was
    # a black screen on iOS. Empty tables + no setup define = SnesInit
    # boots and the interpreter tier executes the imported ROM (it already
    # ran 99.9869% of cycles in the generated build). See
    # ios/interpreter_dispatch.c.
    target_sources(KillerInstinctSNESRecomp PRIVATE ios/interpreter_dispatch.c)
    target_compile_definitions(KillerInstinctSNESRecomp PRIVATE KI_INTERPRETER_ONLY=1)
    message(STATUS "KillerInstinctSNESRecomp: INTERPRETER ONLY -- imported ROM runs on the interpreter tier")
else()
    snesrecomp_target_generated_code(KillerInstinctSNESRecomp ${CMAKE_SOURCE_DIR}/src/gen)
endif()

# The mod catalog. This names WHERE the packages are; the framework owns the
# layout they are staged into beside the executable, and stages them on every
# build OF THE EXECUTABLE -- including the launcher's own Generate & rebuild on
# a player's machine, which builds only this target and would skip a sibling
# ALL target. mods/preloaded/packages/ holds reviewed, default-disabled
# packages; players install .snesmod archives through the launcher.
# snesrecomp/docs/MOD_PACKAGES.md.
#
# It used to be `snesrecomp_target_stage_dir(... ${CMAKE_SOURCE_DIR}/mods mods)`
# -- the destination spelled per title, which is how three ports in the same
# workspace ended up shipping an empty Mods page and nothing said so. Declaring
# it is now also enforced: a project with packages that never calls this fails
# to configure.
snesrecomp_target_mod_catalog(KillerInstinctSNESRecomp ${CMAKE_SOURCE_DIR}/mods/preloaded)
# Any other directory the game reads exe-relative (a translations/ table, ...)
# is staged with snesrecomp_target_stage_dir, never with a separate ALL target.

target_include_directories(KillerInstinctSNESRecomp PRIVATE
    ${SNESRECOMP_RUNNER_INCLUDE_DIRS}
    # common_rtl.c includes "config.h": the desktop key-map / Config contract
    # the framework host supplies (snesrecomp_target_desktop_host below).
    ${SNESRECOMP_ROOT}/runner/src/desktop
    ${CMAKE_SOURCE_DIR}/src
    ${CMAKE_SOURCE_DIR}/recomp
)
target_link_libraries(KillerInstinctSNESRecomp PRIVATE ${SNESRECOMP_RUNNER_LIBRARIES})
target_compile_definitions(KillerInstinctSNESRecomp PRIVATE
    SNES_GAME_VERSION="${SNESRECOMP_BUILD_VERSION}"
    SNES_GAME_TITLE="Killer Instinct"
)
snesrecomp_target_sdl(KillerInstinctSNESRecomp)
if(CMAKE_SYSTEM_NAME STREQUAL "iOS")
  # iOS haptics bridge (no-op symbols elsewhere via weak KiHaptic).
  target_sources(KillerInstinctSNESRecomp PRIVATE ios/KIHaptics.m)
  target_link_libraries(KillerInstinctSNESRecomp PRIVATE "-framework UIKit" "-framework UniformTypeIdentifiers")
endif()

# The desktop host: launcher flow, ROM resolution, config.ini + [KeyMap],
# window + SDL/OpenGL presenters, audio, gamepads, the save-state browser and
# rewind filmstrip, the pacing clock, crash handlers and the post-mortem
# report. src/main.c is the shim that names this title and supplies its
# hooks; the host is the framework's and improves on a submodule pull.
# Add TIER2 once this port reads the interpreter-gap manifest after each run.
snesrecomp_target_desktop_host(KillerInstinctSNESRecomp)
# rom.cfg (the ROM the wizard set this project up from; git-ignored) is
# staged beside the executable when none is there yet, so the first launch
# opens on that dump rather than asking for one.
snesrecomp_target_rom_cache(KillerInstinctSNESRecomp)

if(CMAKE_SYSTEM_NAME STREQUAL "iOS")
    # The recomp-ui launcher is a desktop OpenGL/ImGui surface and the
    # codegen host needs it; neither exists on iOS. The host falls back
    # to its console ROM resolver (beside-exe / rom.cfg / picker).
    message(STATUS "KillerInstinctSNESRecomp: iOS build, desktop launcher skipped")
else()
# Shared Dear ImGui pre-boot launcher (ROM picker, verification, display /
# audio / input settings). Self-contained: it brings its own ImGui, GL link and
# staged assets, and defines RECOMP_LAUNCHER so src/main.c compiles its GUI path.
set(RECOMP_UI_ROOT "${CMAKE_SOURCE_DIR}/recomp-ui" CACHE PATH
    "Root directory of the recomp-ui launcher repo" FORCE)
if(NOT EXISTS "${RECOMP_UI_ROOT}/recomp_ui.cmake")
    message(FATAL_ERROR
        "recomp-ui missing at ${RECOMP_UI_ROOT}.\n"
        "Run: git submodule update --init --recursive recomp-ui")
endif()
include(${RECOMP_UI_ROOT}/recomp_ui.cmake)
# BOXART stages launcher_assets/img/boxart.tga beside the exe; the launcher
# shows assets/img/boxart.tga by default. EXISTS-guarded in recomp_ui.cmake,
# so this configures cleanly before any art is fetched.
recomp_target_launcher_ui(KillerInstinctSNESRecomp CONSOLE snes
    BOXART "${CMAKE_SOURCE_DIR}/launcher_assets/img/boxart.tga")

# Generate & rebuild from inside the launcher: pick ROM -> recompile locally
# -> cmake --build -> relaunch. The implementation is the framework's; this
# project contributes no configuration (snesrecomp_codegen_host_autowire in
# src/main.c). recomp-ui/src is on the include path because the host speaks
# RecompLauncherCGameInfo.
target_sources(KillerInstinctSNESRecomp PRIVATE
    ${SNESRECOMP_ROOT}/host/snesrecomp_codegen_host.c)
target_include_directories(KillerInstinctSNESRecomp PRIVATE
    ${SNESRECOMP_ROOT}/host
    ${RECOMP_UI_ROOT}/src)

endif()

# Netplay is not built into this target.
# No multitap: two seats, one controller per port.
