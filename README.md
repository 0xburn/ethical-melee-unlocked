# Ethical Melee Unlocked

This fork of [Melee Unlocked](https://github.com/Hero88go/melee-unlocked) removes the YouGame integration and adds Slippi Ranked back.

## Improvements over Slippi Dolphin

- **Native execution (no PowerPC emulation):** Runs Melee's game logic as native compiled x64 code instead of JIT-emulating a GameCube CPU, reducing per-frame CPU overhead and eliminating JIT stutter.
- **Lower input and display latency:** Reads GameCube adapters on a dedicated high-priority 1000 Hz polling thread, samples inputs closer to simulation, and presents through a waitable low-latency swap chain (D3D12 on Windows, with optional NVIDIA Reflex).
- **Prewarmed shaders:** Pre-compiles shader pipelines at startup so matches don't hitch on first-seen effects.
- **High-refresh presentation:** Keeps Melee's exact 60 Hz simulation while rendering at your monitor's refresh rate (or uncapped) with optional sub-frame animation between 60 Hz ticks.
- **Fewer online rollbacks (Early inputs):** Sends meaningful controller state changes between frames so opponents predict more accurately while staying 100% compatible with stock Slippi Dolphin and match checksums.
- **Lower audio latency:** Timer-driven WASAPI audio with tight buffering and immediate audio DMA forwarding.

## Bubble Theory

Open **F1 → Overlays → Bubble Theory** to see where any of the 26 playable characters could hit or grab during local and online play. The overlay starts off. Turn it on to see the next 11 frames. Purple marks grabs. See the [controls, supported fighters and limits](docs/attack-reach.md).

## Recommended Settings (Closest to CRT)

Open **PC Settings** in-game with **F1** (or **Start + D-pad Down + Z**):

- **Video**
  - **VSync (prevents tearing):** **Off** for the lowest display latency.
  - **Frame rate:** **Monitor** or **Uncapped** on high-refresh displays (120 Hz / 144 Hz / 165 Hz / 240 Hz+) so each 60 Hz game tick presents on the very next refresh.
  - **Sub-frame animation:** **Off (60 Hz poses only)** for exact vanilla CRT frame timing, or **Predict ahead** for smoother high-refresh motion with zero added delay. Avoid **Interpolate**, which adds up to 1 frame (~16.7 ms) of visual delay.
  - **Frame generation:** **Off** (adds input latency).
  - **NVIDIA Reflex Low Latency:** **On** or **On + Boost** (NVIDIA GPUs on D3D12).
- **Audio**
  - **Audio mode:** **WASAPI Exclusive** (or **ASIO** if available) for lowest audio latency; use **Auto** if you need Discord/browser audio alongside the game.
- **Online / Game**
  - **Early inputs:** **On** (fewer online rollbacks; 100% compatible with stock Slippi Dolphin).
  - **Offline input delay:** **Off** for minimum offline latency (or **2 frames** if you want offline practice to match online timing).

## Troubleshooting (Windows)

- **Visuals look choppy / low-FPS ("PowerPoint") while inputs still feel 60 Hz:**
  - Open **PC Settings** (`F1`) → **Video** and switch **Graphics backend** from **Direct3D 12** to **Vulkan** or **Direct3D 11**, then save and restart.
  - Turn off **NVIDIA ShadowPlay / Instant Replay** (and overlays like Discord Overlay or Medal), which can stall DXGI presentation on some NVIDIA/Windows setups.
  - Avoid **VSync On + 60 FPS cap** on high-refresh G-Sync/FreeSync monitors; use **VSync Off** with **Frame rate: Monitor** or **Uncapped**.
- **Windows Defender / antivirus deletes `MeleeUnlockedLauncher.exe`:**
  - Unsigned launchers with auto-updaters can trigger false positives. Extract into a dedicated folder (e.g., `C:\MeleeUnlocked`) and add that folder as an exclusion in **Windows Security → Virus & threat protection → Manage settings → Exclusions**.

## Play

[Download Ethical Melee Unlocked for Windows, Mac, or Linux.](https://github.com/0xburn/ethical-melee-unlocked/releases/latest) You need your own Melee NTSC 1.02 ISO.

- **Windows x64:** Extract the zip, open `MeleeUnlockedLauncher.exe`, click **Browse** to select your ISO, then click **Play**. You can also drag the ISO onto `MeleeUnlocked.bat`.
- **Mac:** Extract the zip, open Melee Unlocked, and select your ISO. Requires macOS 15 or later and Rosetta on Apple Silicon.
- **Linux x86-64:** Extract the tar.gz, open a terminal in the extracted folder, and run `./MeleeUnlocked`. Select your ISO and choose **Play**.

For Ranked, sign in to Slippi Launcher with an account that has Ranked access. Choose **Online > Ranked**, or press **Tab** during Training and choose **Search > Ranked**.

To play on a different Slippi account on Windows, click **Switch account** next to the account line in the launcher. It lists every account the launcher has seen. Slippi Launcher writes an account's sign-in only when it starts Slippi Dolphin, so sign in there and press **Play** once to add an account to the list.

## Build

- **Windows:** From a pushed checkout, run `python windows-build/release.py --iso "path/to/melee.iso"`. The command uses LLVM, Microsoft C++ headers, Python 3.11+ and GitHub CLI access to your fork. It builds the translated game code locally, runs the original Windows packager in Actions, and downloads both CPU builds to `release/`.
- **Mac:** Follow the [Mac build instructions](port/mac/README.md) to build the game library and package the app.
- **Linux x86-64:** On Ubuntu 24.04, install the dependencies listed in the [Linux workflow](.github/workflows/linux-release.yml) and run `bash tools/build_linux_release.sh`. The archive is written to `release/`.

For controls, features, and other documentation, see the [original Melee Unlocked repository](https://github.com/Hero88go/melee-unlocked).
