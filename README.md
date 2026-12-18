# Gridrunner++ Enhanced Edition 1.3.0

Gridrunner++ Enhanced Edition is a native C++ rebuild of Gridrunner++, based on
decompilation of the 2002 Windows PC release. It aims to modernize the original
experience with improved support for different screen orientations and input
devices, and offer a polished "remastered" experience in the form of optional
graphical and performance improvements, while preserving gameplay and camera
behavior.

Features:
- Upcycled game logic allowing for faster response and gameplay up to 200fps.
- Support for letterboxing or extended drawing, expanding the viewport for any
  aspect ratio, and adapt in realtime to changing viewports or orientation.
- Enhanced graphics mode uses a new renderer featuring simulated phosphor beams
  and particles inspired by arcade vector displays.
- Support for controllers and touchscreens alongside original mouse support.
- Includes the variant Arse on Fire Special Edition and its included Endurance
  mode, now accessible across both versions.
- Local replay saving. Replay recording is passive and always on, with saving
  managed on quit or game over.
- Hi-res UX and presentation assets in enhanced mode.


## Changes in 1.3.0

- Android uses display timing feedback for smoother frame pacing on supported
  devices and reduces rendering work for grids, particles and sprites.
- The frame cap menu shows rates supported by the active display and a Max option.
- New Game and Restart Best are together. The edition selector sits above Exit.
- Pause groups settings under Graphics and Controls. The touch target for Pause
  is larger and inset from the corner. Relative is the default for new settings.
- Menu labels are centered. Information includes an Enhanced Edition article,
  and single-page articles show only Exit.

## Install and play

On Windows, extract the whole download and run `grpp_enhanced.exe`. Keep `assets/`
and `SDL3.dll` beside it. On Android, install the APK; Android 7 or later and
OpenGL ES 3 graphics are required. The APK includes ARM64 and ARMv7 libraries.
No network or shared-storage permission is needed.

Select New Game, adjust the starting level with Left/Right, then press Down to select
Start. Starting levels follow the active profile's progress. Standard and Arse on
Fire have separate campaigns and records; Endurance can be selected at level one.

## Replays

Each run records automatically in memory. After dismissing the Game Over screen
or choosing Exit in the pause menu, Save Replay? offers Yes or No. Yes lets you choose one of ten slots
for the current profile; occupied slots require confirmation before overwriting.
No discards the recording. Nothing is written until you confirm a save slot.

To watch a run, choose Save Slots/Replays, select a profile (including Guest), then
Watch Saved Replays. Standard and Arse on Fire share the profile's ten slots.
Playback supports the normal pause menu and graphical options. Live game controls
cannot alter the recording, and watching does not change profiles or high scores.
Pause menu Exit returns to the replay list; the list also returns when playback
finishes. See [replay format and behavior](docs/REPLAYS.md).

This release updates the existing application and retains its profiles, records
and options. Windows uses the existing per-user save directory; Android updates
the existing package when signed with the same release certificate.

Windows display changes restore and focus the game window. An interrupted display
change recovers windowed on the next launch. If needed, run Start-Windowed.cmd from
the Windows download, or pass `--windowed`, to save a windowed display setting.
Profiles and replay files are unaffected by display recovery.

## Controls

The ship fires automatically. Secondary-fire commands apply to Arse on Fire.

- Mouse: bounded relative movement during play. Left button supplies secondary
  fire; Right button uses the bomb. The pointer is released outside live play.
- Keyboard: arrow keys move/navigate; Enter confirms; Space uses the bomb; Shift
  supplies secondary fire; Tab selects an unlocked alternate craft.
- Controller: left stick/D-pad move or navigate; A confirms/uses the bomb;
  B supplies secondary fire in Arse on Fire; X selects an unlocked alternate craft.
- Esc or Android Back opens pause during a run; Start or P also
  pauses. Back from Graphics or Controls returns to the pause menu. Back from
  there resumes play. Choose Exit to end the run. F11 switches desktop window/fullscreen.
- In Information articles, left and right change pages. Use up and down to
  highlight Prev Page, Next Page or Exit and press A, or tap a choice directly.
  B returns to the article list.

In Pause → Controls, Touch 1 (Direct) targets the point you touch. Touch 2
(Relative) uses dragging and discards excess movement at a playfield edge.
Touch 3 (Virtual Stick) uses the initial touch as its center. Moving one quarter
of the shorter screen dimension gives full travel. Sensitivity ranges from 0.5x
to 3.0x in 0.1 steps and affects Relative, Virtual Stick, mouse and analog
controller input. Direct ignores it.

Touch settings appear only on devices with touch hardware. With another input
available, Touch Off disables touch until you turn it back on, even if the
other input disconnects. The Pause button is hidden when touch is unavailable
or disabled. B is unused in standard gameplay and in menus with an Exit choice,
except when reading articles.

In Standard, a second touch uses the bomb. In Arse on Fire, hold a second finger
for secondary fire; use a third finger or double-tap with the second for the bomb.

## Display and defaults

Fresh settings use Enhanced graphics, 200 Hz motion updates, Draw to Edge,
Relative touch and 1.0x sensitivity. Frame cap defaults to Max. Pause → Graphics offers
30, 60 and 120 only up to the active display's refresh rate. For example, a
60 Hz display offers 30, 60 and Max. On Android, Max requests the fastest
refresh rate at the current resolution and follows the active display rate,
including fractional rates. Changing the cap leaves gameplay speed unchanged.

Letterbox preserves the original viewport. Draw to Edge fills extra horizontal
or vertical space without enlarging the gameplay world or changing its panning.
Score, lives and multiplier follow the display edges. Scrolling green/cyan dashed
lines indicate world bounds; actors can still draw outside them.

Android defaults to Orientation Auto, following the system rotation setting.
Upright, Right and Left lock the intended view. If the device forces a different
orientation, rendering and pointer input compensate. Desktop orientation rotates
the view within the window. Display mode and View are separate settings.

Profiles, records and options are stored in the per-user application directory,
not beside the executable. Android app updates retain data when signed with the
same certificate. Removing an app can remove its local data. `--save-dir PATH`
selects another desktop save location; `--help` lists command-line options.

## Credits and rights

Original games, artwork, audio, text and related material: Llamasoft and their
respective authors. Modern port and presentation contributions: Travis Fahs and
contributors. Original contributions use 0BSD; original game/asset rights and
third-party licenses remain separate. See LICENSE.txt, THIRD-PARTY-NOTICES.txt
and LICENSES/. Inclusion does not grant permission to reuse original assets.

## Build from source

Use CMake 3.22+, a C++17 compiler and SDL 3.2.24. SDL is an external dependency;
provide its source through `SDL3_SOURCE_DIR` or an installed package through
`SDL3_DIR`. Windows builds use the MSVC x64 toolchain. Windows and Android are
the tested release platforms; other desktop ports have not been validated.

```sh
cmake -S . -B build -DSDL3_SOURCE_DIR=/path/to/SDL3 -DBUILD_TESTING=ON
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
```

On Windows, `build.ps1 -SDL3SourceDir C:/path/to/SDL3` builds and runs the checks.
The application target is `grpp_app`; it produces `grpp_enhanced.exe` on Windows
and `libmain.so` on Android. Tests build separately and do not add diagnostic
commands or synthetic input scripts to the release executable.

For core-only checks without SDL or a display, configure `GRPP_BUILD_APP=OFF`.
For GPU rendering checks, configure `GRPP_RUN_RENDER_TESTS=ON` on a GLES 3 system.
`cmake --build build --config Release --target check` builds and runs registered
checks. See tests/README.md for fixture provenance and scope.

### Android

Use Java 21, SDK platform/build tools 35, NDK 27.2.12479018 and SDK CMake 3.22.1.
The included wrapper selects Gradle 8.12 and Android Gradle Plugin 8.7.3. SDL Java
and native sources must come from the same checkout. Android's application ID is
`org.openminotaur.gridrunnerplusplus`.

```powershell
./tools/build_android.ps1 -AndroidSdk C:/Android/sdk -SdlSource C:/src/SDL3 `
    -JavaHome C:/Java/jdk-21 -NativeBuildDirectory C:/build/grpp-android
```

A short native build path avoids Windows NDK object-path limits. The script
builds both ARM ABIs and verifies APK signing/alignment. For full static package
checks, run tools/verify_android.ps1 with `-Apk`, `-AndroidSdk` and `-JavaHome`.

Release signing is optional for local builds. `-PandroidSigningFile=PATH` or
`OPENMINOTAUR_SIGNING_FILE` selects a private JSON file with `storeFile`,
`storePassword` and `keyAlias`; `keyPassword` and `storeType` are optional. Keep
that file and the keystore outside the public tree. Without private settings,
the helper creates a local development key in the ignored android/local folder.
A locally signed APK cannot update a release-signed install.

## Source layout

- `include/grpp/`, `src/`: typed game mechanisms, frontend, presentation and host.
- `generated/`: checked-in typed tables and text extracted from identified games.
  Building needs neither an original executable nor reverse-engineering tools.
- `assets/`: runtime game data; its rights are reserved separately from code.
- `third_party/`: GLAD loader and the independently authored Neon vector support.
- `android/`: platform bridge, Gradle wrapper and application resources.
- `tests/`: core, original-output fixture, renderer and input/menu checks.
- `docs/ARCHITECTURE.md`: ownership, timing, numerical rules and intentional changes.

Project C++ uses .clang-format. Preserve fixed-point arithmetic, source scheduling,
random draw ownership and draw-owned effects when changing mechanisms. Repainting
or changing display settings must not advance simulation. A passing saved-output
check is regression evidence; it is not proof of full original-game equivalence.
