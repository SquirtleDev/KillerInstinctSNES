/*
 * Killer Instinct — desktop host shim.
 *
 * Identity and hooks, nothing else. The host itself is the framework's
 * (snesrecomp/runner/src/desktop/host_main.h): the pre-boot launcher, ROM
 * resolution and digest checks, config.ini and keybinds.ini, the window and
 * the SDL / OpenGL presenters, audio, gamepads, the in-game save-state
 * browser and rewind filmstrip, the OSD, the pacing clock, crash handlers and
 * the post-mortem report, mod packages, Generate & rebuild, and the netplay
 * barrier when the project is built with it. A fix there reaches this
 * project on a submodule pull; nothing in this file needs to change for it.
 *
 * This file used to BE the host -- a ~700-line copy made at scaffold time --
 * so every project scaffolded before a fix kept the bug. Two ports of the
 * same game, a week apart, had different hosts.
 *
 * Nothing here ever ships a ROM. The player supplies one; the host makes
 * that easy (launcher, then positional argument, then a copy beside the
 * executable, then the rom.cfg cache, then a file picker) and checks what it
 * is handed against the digests in rom_identity.txt.
 *
 * Grow this file only with what is specific to THIS title: a custom
 * presenter (prepare_frame / draw_frame), an SPC player, a pacing rule
 * (keep_pacing_debt), a Mods provider. See SnesDesktopHostGame for the
 * complete list of hooks and what each is for.
 */

#include "host_main.h"
#include "game_rtl.h"
#include "ki_features.h"
#include "snesrecomp_rom_identity.h"  /* generated from rom_identity.txt */

#if defined(__APPLE__)
#include <TargetConditionals.h>
#endif
#ifndef __ANDROID__
#define SDL_MAIN_HANDLED 1
#endif
#include "desktop/sdl_compat.h"
#ifdef __ANDROID__
/* SDLActivity loads libmain.so and dlsyms its SDL_main. */
#define main SDL_main
#endif

#ifndef SNES_GAME_VERSION
#define SNES_GAME_VERSION "dev"
#endif

/* No save states / rewind (rejected): no hotkeys, rewind ring off. */
static const char kKiConfig[] =
  "[General]\nAutosave = 0\nDisableFrameDelay = 0\n"
  "[Graphics]\nWindowSize = Auto\nFullscreen = 0\nWindowScale = 3\n"
  "NewRenderer = 1\nIgnoreAspectRatio = 0\nIntegerScaling = 0\nNoSpriteLimits = 1\n"
#if defined(__APPLE__)
#include <TargetConditionals.h>
#if TARGET_OS_IPHONE
  /* No desktop OpenGL presenter on iOS: SDL's Metal renderer presents,
   * and Mode7 HD supersampling (which forces the GL presenter) is off. */
  "Renderer = metal\nMode7Enabled = 0\n"
#endif
#endif
  "[Sound]\nEnableAudio = 1\nVolume = 100\nAudioFreq = 32000\nAudioChannels = 2\nAudioSamples = 512\n"
  "[KeyMap]\nFullscreen = Alt+Return\nReset = Ctrl+r\nPause = Shift+p\nPauseDimmed = p\n"
  "Turbo = Tab\nWindowBigger = Ctrl+Up\nWindowSmaller = Ctrl+Down\n"
  "VolumeUp = Keypad +\nVolumeDown = Keypad -\nDisplayPerf = f\nToggleRenderer = r\n"
  "[Rewind]\nEnabled = 0\n"
  "[GamepadMap]\nEnableGamepad1 = true\nEnableGamepad2 = true\n"
  "Controls = DpadUp, DpadDown, DpadLeft, DpadRight, Back, Start, B, A, Y, X, Lb, Rb\n"
  "ControlsP2 = DpadUp, DpadDown, DpadLeft, DpadRight, Back, Start, B, A, Y, X, Lb, Rb\n";
static const SnesDesktopHostGame kGameHost = {
    .display_name        = "Killer Instinct",
    .window_title        = "Killer Instinct",
    .region              = SNESRECOMP_ROM_REGION,
    .rom_file            = SNESRECOMP_ROM_FILE,
    .expected_sha256_hex = SNESRECOMP_ROM_EXPECTED_SHA256,
    .expected_crc32_hex  = SNESRECOMP_ROM_EXPECTED_CRC32,
    .game_id             = SNESRECOMP_ROM_GAME_ID,
    .build_version       = SNES_GAME_VERSION,
    .game_info           = &kGameInfo,
    .num_players         = 2,
    /* Battery-backed SRAM shows the launcher's SAVES panel. Leave NULL for a
     * title without one. The path is exe-relative. */
    .sram_path           = NULL, /* KI cart has no battery SRAM */
    .display_aspect_supported = 0,
    .shader_supported = 0,
    .rewind_settings = 0,
    .default_config_ini = kKiConfig,
    .after_config = KiFeaturesInit,
    .prepare_frame = KiPrepareFrame,
    .draw_frame = KiDrawFrame,
    .present_frame = KiPresentFrame,
    .compute_viewport = KiComputeViewport,
    .window_base_width = KiWindowBaseWidth,
    .window_base_height = KiWindowBaseHeight,
    .attach_window = KiAttachWindow,
    .handle_event = KiHandleEvent,
};

#ifndef __ANDROID__
#undef main   /* desktop: keep plain main() even if SDL_main.h remapped it */
#endif
static int KiMain(int argc, char **argv)
{
    return snesrecomp_desktop_main(&kGameHost, argc, argv);
}
#if defined(__APPLE__) && TARGET_OS_IPHONE
/* SDL_MAIN_HANDLED is defined target-wide, so SDL does not provide the
 * iOS entry point: route main() through SDL_RunApp, which runs
 * UIApplicationMain and calls KiMain from the app delegate. A plain
 * main() never starts the UIKit run loop. */
int main(int argc, char **argv)
{
    return SDL_RunApp(argc, argv, KiMain, NULL);
}
#elif defined(__ANDROID__)
int SDL_main(int argc, char **argv) { return KiMain(argc, argv); }
#else
int main(int argc, char **argv) { return KiMain(argc, argv); }
#endif
