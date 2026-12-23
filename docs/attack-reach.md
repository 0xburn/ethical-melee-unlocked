# Bubble Theory

Press **F1** and open **Overlays → Bubble Theory**. On a Mac keyboard, use **Fn + F1** if the top row controls brightness. The overlay starts off. You can turn it on during a local or online match. Only your screen changes.

For spacing practice, choose the opponent under **Show bubbles for**. By default the map covers **11 frames** (183 ms). Increase **Frames ahead** to include attacks that need a run or jump first. The window measures how soon a move could connect, starting from the current picture.

## Read the map

The outline and fill use the attacker’s port color. Purple marks grabs. Where several moves overlap, the map shows the earliest contact. No single move covers the whole map.

**Hitboxes** starts on **All**. Choose **Hits** to hide grabs or **Grabs** to see them even where a strike would land first. **Frames ahead** ranges from 1 to 30. **Bubble opacity** fades the map without changing the legend.

Choose **Custom** to practice against specific hitboxes. Pick a fighter, a move type and a move. Toggle **Whole move** or select individual hits. For Peach’s strong dash attack, choose **Peach → Ground → Dash attack → Early upward** (12%, frames 6–8). You can add a grab under **Grabs** without losing the dash attack. The frame numbers on each hit refer to the move itself.

Choices are saved per fighter. Mirror matches share a selection. A fighter with no selected hitboxes has no custom bubble. Use **Clear fighter** to start over or **All** to show everything without erasing your picks.

For **Sheik’s boost grab**, choose **Grabs** and set **Frames ahead** to **12** during a full run or **16** from a standstill. Bubble Theory checks grabs after the first, second and third frames of dash attack. If Sheik has already started the move, a shorter window can show the same grab.

For **Falco’s aerial shine**, a 16-frame prediction can reach well above the ledge even if Falco starts below it. From the last tick of shine startup, he can double jump on the next tick and input up air four ticks later. By the end of the window his feet can rise about 38.5 units, with the kick reaching another 23.4 units above them. That route requires a remaining jump.

While a fighter is in **hitstun**, the map follows their fall and remaining knockback. The first threat may appear away from their current position. For example, Jigglypuff can land Rest on the tick that hitstun ends.

All 26 playable characters can attack and defend. The overlay follows Zelda and Sheik through transformations. Selecting the Ice Climbers shows both active fighters in one port color. Each gets their own range and opponent. Popo can threaten a paired Squall Hammer when Nana is within 20 units and out of hitlag and hitstun. This approximates her availability. A solo hammer starts later. **No data** identifies an unsupported fighter, such as a custom character outside the standard roster.

The model covers common strikes, grabs and selected character-specific attacks. A clear spot can still be threatened by an unmodeled option such as a projectile.

## Native integration

Build the host and game module from the same checkout. The full Windows, macOS and Linux hosts include the model in `port/app/melee_reach/core`. No external overlay app, online service or additional character download is needed. The host reads `mu_reach_snapshot_v2` for each active fighter, their partner and their separate knockback velocities. Older modules with only `mu_reach_snapshot_v1` supply one fighter per port and omit knockback velocity. The host shows an update hint if neither export is available. Lab view has a separate camera and hides the map while it covers the game.

For a scripted launch, use `--bubble-theory` to enable the overlay or `--no-bubble-theory` to disable it. Set the time window with `--bubble-frames 11`. These flags override saved settings for the launch.

The game thread copies fighter values and stage bounds when drawing starts. At picture handoff it samples the final match camera, rechecks those inputs and discards any work based on changed values. The host skips rollback resimulation and skipped pictures. Workers trace smooth boundaries and build a sparse mesh for the gradients. The renderer collects the results just before drawing the overlays, after recording the game scene. It projects the mesh first, then draws every contour at screen resolution. This avoids uploading a new texture on each frame.

Each port has room for one running job and one pending job. A worker publishes the leader’s map before processing that port’s partner. A change in partner availability invalidates the previous paired attack estimate. The renderer checks the picture and settings revision before drawing. If a result is still pending, a compatible map from the immediately previous picture can follow the new position and camera. Turning, changing actions or targets, getting hit, or a camera cut invalidates that fallback. Late results never write back to the game.

Stage floors and platforms are approximations for Battlefield, Dream Land, Final Destination, Fountain of Dreams, Pokémon Stadium and Yoshi’s Story. Other stages use a flat floor. The native host supplies the current blast zones. The overlay follows the simulated picture at 60 Hz, including when the renderer interpolates extra pictures.

The movement model builds on [Nick Rossi’s original project](https://github.com/NickRossiProjects/MeleeHeatmap_v27), used with permission.

## Verify

The portable C++ test checks strikes and grabs for all 27 fighter IDs, including both Climbers. It covers the timing colors, Falco’s double jump out of shine, Jigglypuff’s Rest after hitstun, Sheik’s boost grab, gradient sampling and camera projection. It renders ImGui commands without a game disc.

```sh
cmake -S . -B build-reach-tests -DCMAKE_BUILD_TYPE=Release
cmake --build build-reach-tests --target port_reach_overlay_test --config Release
ctest --test-dir build-reach-tests -C Release -R '^port_reach_overlay$' --output-on-failure
```

For a packaged [Mac build](../port/mac/README.md), point `MELEE_GAME_LIBRARY` at the matching game module and `MELEE_CHECK_DISC` at your local NTSC 1.02 disc image. Run the following from the repository root.

```sh
python3 port/mac/check_reach.py --loopback --trace
python3 port/mac/check_reach.py --frames-ahead 16 --trace
python3 port/mac/check_bubble_grab.py
python3 port/mac/check_bubble_hitstun.py
python3 port/mac/check_bubble_roster.py
```

The check launches muted, hidden matches in separate test profiles. It checks the legend and both fighters’ boundaries in captured pictures, compares game state with the overlay off and on, and reports simulation timing. The optional `--loopback` run pairs two local clients, enables reach for one, and injects lag and jitter to check rollback and peer checksums. Screenshots and logs stay in the build folder under `checks/reach-*`.

The boost grab check runs Sheik toward a stationary Fox on Final Destination. It captures the 12-frame forecast and checks that a third-frame cancel connects from a distance where a dash grab misses.

The hitstun check follows Jigglypuff after Falco’s forward smash. It verifies the position of the 9-frame forecast, then checks that Rest activates on the first legal tick and fails one tick earlier.

The roster check opens 13 paired matches at the default 11 frames, verifies the live character IDs and jump counts, and checks the on-screen outlines and per-fighter forecasts. It exercises both transformation directions and checks Nana separately from Popo.

The optional `--trace` check compares each fighter’s first displayed range with the result available at the next picture. It reports missing ranges separately from intentional gaps with no attacks, compatible fallbacks, unexpected ranges and jobs still unfinished at that point. The last picture has no comparison.

## Test environments

The packaged x86-64 game ran on an Apple M5 Max under Rosetta, macOS 27.2.1. Local matches and two clients connected over loopback exercised the overlay with artificial lag and jitter. The Mac tests also ran with AddressSanitizer, UndefinedBehaviorSanitizer and ThreadSanitizer.

The Windows x64 test ran in CrossOver. The Linux x86-64 test ran in QEMU. These portable checks cover the movement model, camera projection, mesh generation, worker scheduling and ImGui drawing commands. Full game rendering on Windows and Linux hardware still needs verification.
