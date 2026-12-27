# Super Mario Crossover native port

This directory contains a native C++23 xx12 project converted from \`super-mario-crossover.swf\`.

## Build

Configure the repository with CMake and build the target.

    cmake -S . -B cmake-build-release -G Ninja -DXX12_BUILD_EXAMPLES=ON
    cmake --build cmake-build-release --target super-mario-crossover_gpt63

Run \`cmake-build-release/examples/super-mario-crossover_gpt63/super-mario-crossover_gpt63.exe\`.

## Controls

The bottom bar shows keyboard hints or gamepad hints using Xbox button names.
Connecting a mapped gamepad switches to its hints. Using the keyboard or
disconnecting the gamepad brings back the keyboard hints.

| Action | Keyboard | Gamepad |
| --- | --- | --- |
| Move, aim, navigate menus | Arrow keys | D-pad or left stick |
| Jump | Z or Space | A |
| Attack or run | X | X |
| Special move, where available | S | Y |
| Start or confirm | Enter, Z or Space | Start or A |
| Pause | P or Enter | Start |
| Return to title from selection or pause | Esc | B |
| Toggle sound | M | Back / View |
| Toggle VSync | F7 | |
| Screenshot | F8 | |
| Toggle FPS, HDR, VSync and frame cap display | F9 | |
| Toggle 120 FPS render cap | F10 | |
| Toggle HDR output | F11 | |

F8 saves a timestamped screenshot beside the executable and copies an SDR image
to the clipboard. F11 keeps SDR output when HDR is unavailable.

## Widescreen edition

The original Flash movie is a 512x480 (4:3) stage. This port now renders a
16:9 widescreen logical viewport of 854x480, preserving the 32 px tile grid
and the 480 px gameplay height, and opens in a 1280x720 window (minimum
640x360). The framebuffer is still letterboxed correctly by the engine when
the window is resized to another aspect ratio.

- The gameplay camera keeps the player centred and shows 854 px of each room.
  Rooms narrower than the viewport (the 512 px pipe/treasure/intro rooms) are
  centred horizontally with sky or black margins instead of being stretched.
- Score/character/coin HUD stays on the left; WORLD, TIME and lives are
  anchored to the right edge. Pause, Ready, Game Over and Ending overlays are
  centred for the wider frame.
- The title diorama is tiled across the full width, the logo/prompt are
  centred, and the six character stops are spread across the stage while still
  finishing their entrances by the original 1200-tick mark.
- The hand-layered character-select islands keep their original 512x480
  geometry, centred in the widescreen stage, while scrolling clouds and HUD
  span the full width. Selection timing and animation offsets are unchanged.
- Enemy/projectile activation, culling, Cannon/Cheep/Bullet Bill/Lakitu/Bowser
  flame spawn positions and room-edge camera clamps all derive from the new
  viewport width.


\`extract.py\` documents the SWF conversion pipeline. It extracts the embedded level XML, renders symbol timelines into a pixel atlas, converts embedded sounds to 24 kbps Opus, and writes the resource script. Re-run it with Python and Pillow plus FFmpeg when regenerating assets.

The port includes all 32 stages, alternate rooms and passages, six playable characters, enemies, moving platforms, pipes, vines, teleporters, bosses, audio, score, lives, checkpoints and persistent unlocked-world progress.

## SWF audit provenance

extract.py reads the supplied super-mario-crossover.swf and its embedded game
movie. It keeps the ActionScript timeline labels, PlaceObject3 matrices and
registration points. It also emits swf_geometry.h from the SWF collision
symbols HRect, ARect and the secondary hit rectangle. The native scene uses
those generated rectangles for all six playable characters and their attacks.

The following values are taken from the exported ActionScript classes rather
than estimated in C++.

- Character selection uses the SWF placements in symbol656. The six stage
  coordinates, cursor coordinates, 100 ms animation interval, 60 px/s
  background speed, Mario 700 jump impulse, Simon 130 px/s walk, Mega Man
  600 px/s teleport, and the per-character end durations are in
  CharacterSelectScreen.as.
- The title sequence uses TitleScreen.as values for its 100 ms clip timer,
  100 px/s character walks, 4500 ms logo hold, and 700 ms character delay.
  MessageBox.as and MessageBoxTitleContainer.as supply the panel dimensions
  and logo offsets.
- Character and weapon timers use data/AnimationTimers.as. Projectile
  origins, speeds, gravity and offsets are taken from the corresponding
  projectiles/*.as classes. Enemy movement constants come from the matching
  enemies/*.as classes.
- Room placement follows the Level.as rules for shiftRight, pickups,
  projectiles, platforms and springs. Platform frames and all nested Bill,
  Mega Man and Samus symbols come directly from the SWF timelines.

## Verification

smc_tests verifies 18 hero and power combinations, selection end animations,
weapon release frames, collision rectangles, death effects, moving-platform
registration, shifted warp labels, 31,020 off-screen animation samples over
all 61 exported rooms, plus widescreen geometry, full-width HUD anchoring,
tiles rendered beyond the old 4:3 edge, scrolling camera and centred narrow
rooms.

verify_swf.py independently compares FFDec-rendered frames with the generated
atlas. The current audit reports 22 symbols and 1,000 frames with exact RGBA
pixels and registration offsets after removing FFDec's debug collision
overlays.

The Debug build accepts SMC_TEST_DIR for an isolated progress file. GUI smoke tests use
CreateDesktopW and STARTUPINFO.lpDesktop, so they do not interact with the
active desktop.

With the Debug executable built and Pillow installed, run the visual regression
from the repository root on Windows.

```powershell
python examples/super-mario-crossover_gpt63/flag_hidden_test.py
```

The script launches six instances in parallel on separate hidden desktops.
Each gets its own `SMC_TEST_DIR` and `SMC_FLAG_TEST_HERO` (0 through 5).
Each character starts in base form beside the 1-1 flag. The test captures
one 854×480 backbuffer per tick from flag contact through the final clear
frame. It checks every pixel in rows 64–479 and the high-grab strip between
HUD elements against a reference composed from the exported map, atlas,
logged player coordinates and expected poses. Horizontal motion, camera
and LevelExit contact are checked independently of the hidden flag.
After contact the reference contains only scenery and level objects.

The output under `cmake-build-debug/smc_flag_audit/<run>/` includes
`summary.json`, `flag_contact.png`, and each character's `pixel_check.csv`,
`flag_frames/flag_frames.log` and PNGs. Optional positional arguments specify
the Debug executable and a new output directory.

### Full exit matrix and character regression

```powershell
python examples/super-mario-crossover_gpt63/flag_hidden_test.py --matrix
python examples/super-mario-crossover_gpt63/action_hidden_test.py
```

The matrix reuses the 432 cases in `smc_tests`. Each of 18 hidden processes
handles one hero and power level across 24 rooms. P1, P2 and P3 grab the
pole at y=300, 90 and 384 respectively. Each case starts at the trigger
and saves each backbuffer under `<hero>_<power>/<stage>/flag_frames`.
Capture length depends on the doorway contact tick, time bonus and win music.
Power and stage indices are zero-based. The CSV records every failed frame.
The first pixel discrepancy in each case also saves a reference image and
a difference image. Keep the original output for investigation.
Debug pixel captures force 8-bit SDR output so they compare deterministically
on both HDR and SDR displays, while the normal game keeps its Auto output mode.
Set `SMC_TEST_TIMEOUT` (seconds, default 600) when the capture machine is slow;
`--recheck <run-directory>` re-verifies existing PNGs without launching games.

The action test runs six hidden processes for 225 frames each. It checks
Bill's three firing positions, a coin brick jump, and mushroom and flower
upgrades against sprite crops and the exported ActionScript palettes.
Use `--sources` to point to the FFDec `com/smbc/characters` directory if
it is outside `cmake-build-debug/smc_audit/exp/scripts`. Both scripts accept
`--recheck <run-directory>` for offline checks of matrix or action captures.
Rechecking refreshes the reports in place and preserves the original PNGs.

### Compare with Adobe Flash Player

See [the character audit](ANIMATION_AUDIT.md) for observations and limitations.
The standalone Adobe projector, Flex compiler and playerglobal SWC are local
test dependencies. Use a trusted projector and the supplied movie only.
From this directory, with Java on PATH, set `$w` to the Flex SDK root
`../../cmake-build-debug/smc_adobe` and `$globalSwc` to playerglobal32_0.swc.
Place the projector at `$w/projector.exe`. The recorder loads the supplied
movie via loopback, redirecting the obsolete MochiBot URL in the served copy.
The game file on disk stays intact.

```powershell
$w = (Resolve-Path ../../cmake-build-debug/smc_adobe).Path
java "-Dapplication.home=$w" -jar "$w/lib/mxmlc.jar" -load-config= -theme= -library-path= -source-path=. -locale= -compiler.fonts.local-fonts-snapshot= "-external-library-path=$globalSwc" -target-player=11.1 "-output=$w/Probe.swf" Probe.as
python adobe_test.py flash_run 012345 move shoot brick up flag
python action_matrix_test.py --flash "$w/flash_run" --out "$w/native_run"
python compare_action_matrix.py --flash "$w/flash_run" --cpp "$w/native_run" --out "$w/report"
```

Use fresh directory names for each run. For the other two power levels run
`python adobe_test.py flash_p2 012345 flag --power 2` or use `--power 3`.
Pass `--modes flag` to both following commands with the corresponding paths.
Open the report's `index.html` to step through paired stage images and the
absolute RGB difference. The actor capture is an additional render at a
common pivot. It excludes projectiles and other world elements. The CSV
keeps world coordinates, HUD differences and field differences separate.

伤害与管道专项结果在 cmake-build-debug/smc_adobe/pipe_review1..3。pipe_reviewN 目录含每个角色的 frames.csv、PNG 和 summary.json，对应起始强化形态 N。
