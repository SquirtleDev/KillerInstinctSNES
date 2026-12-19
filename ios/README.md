# Killer Instinct iOS

Landscape-only. Gameplay is exact 4:3 in the center; all touch controls,
cheat list and settings live in the black sidebars (`src/ki_features.c`,
auto-enabled on iOS, `KI_SIDEBAR=1` elsewhere). No widescreen/stretch, no
save states/rewind, no online rollback.

- Touch: SNES-style D-pad + L/Select (left sidebar), ABXY purple/lavender +
  R/Start (right sidebar), CHEAT / SET menus split across both sidebars,
  TOUCH P1/P2 switches which seat touch drives.
- Controllers: SDL gamepads, two seats (local 2P), host-provided.
- Haptics: `ios/KIHaptics.m` (button = light, hit = heavy), toggles in SET.
- CRT filter, training hitboxes/dummy/infinite-health: SET menu, persisted
  to `ki_settings.ini` in the SDL pref path.
- Cheats: CHEAT menu. Built-in codes auto-input (press at VS/character
  select like by hand); PAR/Game Genie RAM toggles apply every frame.

## Build status / blocker

No playable IPA can be produced in CI from this repo alone: `src/gen/` is
derived from the player's own ROM and is never committed, and the desktop
host/launcher has no iOS app target yet. A device build needs, on a Mac:
generate `src/gen/` locally from your ROM (`tools/regen.sh`), build the
runner + SDL3 for arm64 iOS, link with `ios/Info.plist`, sign with your own
method. `.github/workflows/ios-core-check.yml` only syntax-checks the
portable feature core + haptics bridge on macOS; it does not ship a game.
