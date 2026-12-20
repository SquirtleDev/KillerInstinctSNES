# Killer Instinct SNES — iOS Port

A native iOS port of **Killer Instinct** (Super Nintendo, USA v1.1), built on
[snesrecomp](https://github.com/RetroPortingToolKit/snesrecomp), the SNES
static-recompilation framework. The game runs full-speed on iPhone in
landscape, with the original 4:3 picture untouched in the center and all
touch controls living in the sidebars — nothing is stretched and no gameplay
is ever covered.

> **Bring your own ROM.** No ROM is included in this repository or in the
> IPA, and no ROM-derived generated code is committed. You must legally own
> a copy of the game and import your own dump on first launch.

- **Bundle ID:** `com.killerinstinct.snes`
- **IPA name:** `KillerInstinctSNES.ipa` (unsigned — sign with your own method)
- **Platform:** iPhone, landscape only, iOS 15+

## Status

Playable. The game boots, fights run at full speed, and touch controls,
cheats, settings, controllers, local 2P and haptics all work on device.
Development is ongoing — see [Known limits](#known-limits).

## Features

### Display

- Exact **4:3 gameplay in the center**, nearest-neighbor, never stretched,
  cropped or covered by controls.
- The SNES shell sidebars fill the rest of the screen edge to edge — no
  black borders, no inset. Extra screen width goes to the sidebars.
- **Sidebar styles:** White (light-grey SNES shell), Dark (dark grey), or
  None (pure black bars, floating buttons only). Cycle with **SIDEBAR** in
  SET.
- Optional **CRT filter** (scanlines + aperture grille, center picture
  only) in SET.

### Touch controls

Real SNES shapes, smooth vector-drawn at display resolution — not pixels:

- **Left sidebar:** D-pad (charcoal cross in a circular dish, arrow
  markers, center pivot), **L** shoulder, angled **Select** pill, **CHEAT**
  button.
- **Right sidebar:** **X / Y / A / B** diamond, **R** shoulder, angled
  **Start** pill, **SET** button, **TOUCH P1/P2** seat switch.
- **Pad styles:** **US** (concave lavender X/Y, convex purple A/B) or
  **PAL/Japan** (X blue, A red, Y green, B yellow) — same shapes, color
  only. Switch with **PAD STYLE** in SET; works in every sidebar style.
- **Button letters** in Noto Sans Display ExtraBold, centered on every
  button and menu item, auto-fitted so long labels never overflow.
- **Press animation:** buttons sink, darken and lose their shadow;
  CHEAT/SET/TOUCH flash purple. The **D-pad tilts** toward the pressed
  direction instead of just highlighting.
- **Swipe between buttons** (default **ON**): slide your finger across
  buttons and each one presses as you cross it — no need to lift and tap.
  Toggle with **SWIPE BTNS** in SET. A haptic tick fires on button change
  while swiping.
- Multi-touch: every finger is tracked separately, D-pad diagonals work.
- **Button opacity** slider (20–100%) in SET, applies to all controls and
  menus in every sidebar style.
- **Edit layout** mode in SET: drag each control group (CHEAT, SET, L, R,
  D-pad, Select, Start, TOUCH, ABXY cluster) anywhere inside its sidebar —
  groups are clamped so they can never enter or cover the gameplay.
  **DONE** returns to settings, **RESET** restores default positions.
- All settings and layout positions persist between launches
  (`ki_settings.ini`).

### Controllers and local 2P

- Bluetooth / wired gamepads work through SDL (MFi, Xbox, PlayStation and
  more), two seats — **local 2-player versus** on one phone.
- **TOUCH P1/P2** switches which player the touch controls drive, so one
  player can use touch and the other a controller.

### Haptics

- **Button haptics:** light impact on every button press (and on swipe
  button changes).
- **Hit haptics:** heavy impact when a fighter takes damage.
- Both toggle separately in SET (**BTN HAPTIC** / **HIT HAPTIC**).

### Settings (SET button)

| Setting | What it does |
|---|---|
| CRT FILTER | Scanlines + aperture grille over the gameplay |
| HITBOXES | Training hitbox overlay (approximate sprite bounds) |
| DUMMY P2 | Player 2 input zeroed — practice dummy |
| INF HEALTH | Infinite health training toggle |
| BTN HAPTIC | Haptic tick on button presses |
| HIT HAPTIC | Haptic thump when a hit lands |
| SIDEBAR | White / Dark / None sidebar style |
| PAD STYLE | US purple/lavender or PAL colorful buttons |
| OPACITY | Button opacity slider, 20–100% |
| SWIPE BTNS | Swipe-between-buttons on/off (default on) |
| EDIT LAYOUT | Drag control groups to custom positions |
| TOUCH P1/P2 | Which player touch controls drive |

Training mode = HITBOXES + DUMMY P2 + INF HEALTH together. **BACK** (top of
either sidebar) closes the menu back to the controls.

### Cheats (CHEAT button)

Tap a cheat to apply it — no button combos to memorize. **BACK** closes
the menu.

Built-in game codes (auto-input for you; press them at the VS /
character-select screen, same as entering them by hand):

- **EYEDOL** — unlock Eyedol
- **EASY BREAK** — easy combo breakers
- **NO BREAK** — combo breakers disabled
- **SPEED SLOW / FAST / FASTER / FASTEST** — game speed modes
- **RANDOM CHAR** — random character select
- **COSTUME** — alternate costumes
- **STAGE NEXT** — stage / music select

RAM toggles (apply every frame while on):

- **INF HEALTH** / **INF HEALTH P2** — infinite health per player
- **MAX SCORE** — maxed score
- **DANGER MODE** — both fighters at danger health
- **DIM BG** — dimmed background
- **MID AIR** — mid-air moves
- **MAX JUMP P1** / **MAX JUMP P2** — super jump per player

## ROM import

No ROM ships in the IPA. On first launch the app shows a clear
**"No ROM imported"** screen (never a black screen) with an **Import ROM**
button:

1. Tap **Import ROM** and pick your own Killer Instinct dump in Files.
2. It is copied into the app's Documents directory as
   `KillerInstinct.sfc`. Later launches boot straight into the game.

You can also copy the ROM into **Files → On My iPhone → Killer Instinct**
before launching and it is auto-detected. A wrong-revision ROM gets an
on-screen message saying so, with another chance to import.

### Exact ROM required

Only one revision is supported — **Killer Instinct USA v1.1**:

| | |
|---|---|
| Mapping | HiROM |
| Region | USA |
| Coprocessor | none |
| Size | 4 MB (4,194,304 bytes headerless) |
| CRC32 (headerless) | `09e9a04e` |
| SHA-256 (headerless) | `7a5261f1a5e84b67483c79fb002ce1539f2360f88333bda60f12e617d86e0def` |

Both file types are accepted:

- **`.sfc`** — headerless dump, used as-is.
- **`.smc`** — headered dump (4,194,816 bytes); the 512-byte copier header
  is stripped automatically on import.

Anything else is refused with an on-screen message instead of booting
wrong.

## How it runs: interpreter build

`src/gen/` (the recompiled C) is derived from the player's ROM, so it is
never committed and CI never sees a ROM. The shipped IPA is built with
`-DKI_INTERPRETER_ONLY=ON`: empty AOT dispatch tables and no setup-host
gate, so the imported ROM executes on snesrecomp's interpreter tier. That
tier already ran **99.9869% of S-CPU cycles** in the local generated build
(only 4 AOT roots so far), so the interpreter build is the playable path
and holds full speed.

A private build can link real AOT code instead: generate `src/gen/`
locally from your own ROM with `tools/regen.sh` and build with
`KI_INTERPRETER_ONLY=OFF`. It is not required to play. Promoting more code
to AOT through `recomp/symbols.toml` is future performance work.

## Building the IPA

### GitHub Actions (the normal way)

1. Open the repo's **Actions** tab.
2. Run the **Build SNES IPA** workflow (manual trigger only).
3. Download the **KillerInstinctSNES** artifact — it contains
   `KillerInstinctSNES.ipa`.
4. Sign/install with your own method, launch, and import your ROM.

The workflow builds for arm64 iOS on a macOS runner, packages the whole
Xcode-built `.app` bundle (with the app icon generated from
`ios/make_icon.py`), asserts `CFBundleExecutable` and the executable exist
inside the bundle, and zips it as the unsigned IPA. Bundle ID
`com.killerinstinct.snes`, display name "Killer Instinct", landscape only.

> Note: this repository uses SHA-256 Git object IDs, so the checkout step
> sets `GIT_DEFAULT_HASH: sha256` — without it `actions/checkout` creates a
> SHA-1 workspace and cannot fetch the branch.

### Local desktop build (development)

```sh
git submodule update --init --recursive   # or: sh scripts/fetch-deps.sh
bash tools/regen.sh --rom /path/to/KillerInstinct.sfc
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
./build/KillerInstinctSNESRecomp /path/to/KillerInstinct.sfc
```

`tools/regen.sh` verifies the ROM against the digests above, generates
`src/gen/*.c`, and re-syncs `recomp/funcs.h`. The ROM never has to live in
the repository; `.gitignore` blocks ROMs and `src/gen/` from ever being
committed. `KI_SIDEBAR=1` enables the sidebar touch controls on desktop
for testing.

## Project layout

| Path | What lives there |
|---|---|
| `src/main.c` | Host entry, iOS `SDL_RunApp` routing, default config |
| `src/ki_features.c` | Sidebar controls, menus, cheats, settings, layout editor |
| `src/ki_font.h` | Embedded ExtraBold letter atlas (no runtime font) |
| `ios/` | Info.plist, ROM import UI, haptics bridge, icon generator, present/platform stubs |
| `recomp/` | Analysis input: `bank*.cfg`, `symbols.toml`, `funcs.h` |
| `rom_identity.txt` | ROM digests read by build, regen and CI |
| `scripts/fetch-deps.sh` | Clones pinned snesrecomp + recomp-ui (see `framework_pins.txt`) |
| `tools/regen.sh` | ROM → generated C pipeline (local only) |
| `src/gen/` | Generated C from your ROM. Never committed |

## Known limits

- **Interpreter-only in CI.** The IPA runs the interpreter tier; AOT
  coverage is currently tiny (4 roots). It holds full speed, but a private
  AOT build is the faster path and more promotion is future work.
- **No save data.** The original cartridge has no SRAM and the arcade
  ladder has nothing to save. Settings and layout persist; game progress
  does not. No save states or rewind, by design.
- **No online play.** Local 2P only — no rollback netplay.
- **No widescreen.** The 4:3 picture is exact; sidebars use the extra
  width. No stretching, ever.
- **Hitboxes are approximate** (large-sprite OAM bounds), not true
  collision boxes.
- **Cheat macros** must be pressed at the VS / character-select screen
  like the original codes; RAM cheat addresses come from published
  PAR/Game Genie codes.
- Very narrow screens scale sidebar controls down horizontally rather than
  covering gameplay.

## Credits

- [snesrecomp](https://github.com/RetroPortingToolKit/snesrecomp) — the
  SNES static-recompilation framework this port is built on (65816 → C
  translation, SNES hardware runtime, interpreter tier, SDL host).
- [recomp-ui](https://github.com/RetroPortingToolKit/recomp-ui) — desktop
  launcher used by local builds.
- SDL3 — windowing, input, controllers, Metal presentation on iOS.
- Killer Instinct is a trademark of its respective owners. This is an
  unofficial fan port; no game data is distributed.

## License

This project's own source is under the license in [`LICENSE`](LICENSE).
The framework carries its own terms — see `snesrecomp/LICENSE` and
`snesrecomp/THIRD_PARTY_ATTRIBUTION.md`. Neither covers the game data,
which is not distributed here.
