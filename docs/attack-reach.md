# Bubble Theory

Press **F1** and open **Overlays → Bubble Theory**. On a Mac keyboard, use **Fn + F1** if the top row controls brightness. The overlay starts off. You can turn it on during a local or online match. Only your screen changes.

For spacing practice, choose the opponent under **Show bubbles for**. By default the map covers **7 frames**, just over a tenth of a second. Increase **Frames ahead** to include attacks that need a run or jump first.

## Read the map

The thin line follows the attacker’s port color. A fighter can reach different places through different choices. No single move covers the whole map.

| Bubble colors | What you see |
| --- | --- |
| Risk | Teal marks light hits, amber marks tumbles and red marks potential KOs. Each spot shows the most severe estimated hit. |
| Timing | Each fighter has a color. Brighter areas can be hit sooner. |
| Crouch | The same risk scale with reduced knockback for hits estimated to connect against a crouching opponent on the ground. |

Purple marks grabs. Choose **Grabs** under **Attacks** to see them where a strike would otherwise take priority. **Frames ahead** ranges from 1 to 30. **Bubble opacity** fades the map separately from **Bubble legend**.

For **Sheik’s boost grab**, choose **Grabs** and set **Frames ahead** to **12** during a full run or **16** from a standstill. Bubble Theory checks grabs after the first, second and third frames of dash attack. If Sheik has already started the move, a shorter window can show the same grab. The default seven frames can end before the grab becomes active.

The first nine attackers are Captain Falcon, Dr. Mario, Falco, Fox, Jigglypuff, Luigi, Marth, Peach and Sheik. **No data** identifies an unsupported attacker. Other fighters still count as defenders. The overlay follows the currently active fighter through a transformation.

Risk uses the closest living opponent’s percent and character. In teams, it skips allies. Without an opponent it uses 0% and weight 100. Red assumes a fresh, uncharged hit and no directional influence. Actual outcomes can change with positioning, defense, move staleness, charge and stage geometry. A clear spot can still be threatened by an unmodeled option such as a projectile.

## Native integration

Build the host and game module from the same checkout. The full Windows, macOS and Linux hosts include the model in `port/app/melee_reach/core`. No external overlay app, online service or additional character download is needed. The installed host checks for the optional `mu_reach_snapshot_v1` export and shows a hint if the module predates it. Lab view has a separate camera and hides the map while it covers the game.

For a scripted launch, use `--bubble-theory` to enable the overlay or `--no-bubble-theory` to disable it. Set the time window with `--bubble-frames 7`. These flags override saved settings for the launch.

The game thread copies fighter values and stage bounds when drawing starts. At picture handoff it samples the final match camera, rechecks those inputs and discards any work based on changed values. The host skips rollback resimulation and skipped pictures. Workers trace smooth boundaries and build a sparse mesh for the gradients. The renderer collects the results just before drawing the overlays, after recording the game scene. It projects the mesh first, then draws every contour at screen resolution. This avoids uploading a new texture on each frame.

Each port has room for one running job and one pending job. The renderer checks the picture and settings revision before drawing. If a result is still pending, a compatible map from the immediately previous picture can follow the new position and camera. Turning, changing actions or targets, getting hit, or a camera cut invalidates that fallback. Late results never write back to the game.

Stage floors and platforms are approximations for Battlefield, Dream Land, Final Destination, Fountain of Dreams, Pokémon Stadium and Yoshi’s Story. Other stages use a flat floor. The native host supplies the current blast zones. The overlay follows the simulated picture at 60 Hz, including when the renderer interpolates extra pictures.

The movement model builds on [Nick Rossi’s original project](https://github.com/NickRossiProjects/MeleeHeatmap_v27), used with permission.

## Verify

The portable C++ test uses the real nine-character data, checks all three color modes, gradient sampling and camera projection, and renders ImGui commands without a game disc.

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
```

The check launches muted, hidden matches in separate test profiles. It checks the legend and both fighters’ boundaries in captured pictures, compares game state with the overlay off and on, and reports simulation timing. The optional `--loopback` run pairs two local clients, enables reach for one, and injects lag and jitter to check rollback and peer checksums. Screenshots and logs stay in the build folder under `checks/reach-*`.

The boost grab check runs Sheik toward a stationary Fox on Final Destination. It captures the 12-frame forecast and checks that a third-frame cancel connects from a distance where a dash grab misses.

The optional `--trace` check compares each player’s first displayed range with the result available at the next picture. It reports missing ranges separately from intentional gaps with no attacks, compatible fallbacks, unexpected ranges and jobs still unfinished at that point. The last picture has no comparison.

## Test environments

The packaged x86-64 game ran on an Apple M5 Max under Rosetta, macOS 27.2.1. Local matches and two clients connected over loopback exercised the overlay with artificial lag and jitter. The Mac tests also ran with AddressSanitizer, UndefinedBehaviorSanitizer and ThreadSanitizer.

The Windows x64 test ran in CrossOver. The Linux x86-64 test ran in QEMU. These portable checks cover the movement model, camera projection, mesh generation, worker scheduling and ImGui drawing commands. Full game rendering on Windows and Linux hardware still needs verification.
