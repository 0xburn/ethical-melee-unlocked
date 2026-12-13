# Melee Unlocked for Wii

**Powered by YouGame** · Wii beta · [Get the Wii beta](https://melee-wii-yougame.pages.dev/beta) · [Report a Wii issue](https://github.com/Hero88go/melee-unlocked/issues/new?template=wii.yml)

Play Melee on a Wii with Slippi Online or play YouGame Ranked and Unranked against Melee Unlocked players on PC. The Wii build has its own version numbers and updater. It targets the original NTSC video cadence. Desktop frame-rate settings and engine choices apply only to the PC build.

## Windows Setup

1. Open the [Wii beta page](https://melee-wii-yougame.pages.dev/beta) and download **Windows Setup**. This unsigned companion works without installing desktop MU. In Windows launcher builds with the **Wii Setup** button, use it beside **Browse** on the Play or Game page to pass your selected ISO to the same companion.
2. Keep Wize's `apps/melee` folder. MU installs separately in `apps/melee-unlocked`. Upgrading from 1.2.43 or earlier? Run Setup once and sign in again. Connect a FAT32 SD card or USB drive with 1.5 GB free. Confirm the detected image or select **Browse** for your own clean, full US Melee 1.02 ISO or GCM. Direct disc playback is unavailable in 1.2.44.
3. Select the drive, click **Prepare drive** and wait for **Ready**. Safely eject and open **Melee Unlocked** in the Homebrew Channel. For YouGame, choose **YouGame account** and enter the TV code at [yougame.co/link](https://yougame.co/link). For Slippi, use the browser instructions below.

## Mac Setup (untested on macOS)

The [beta page](https://melee-wii-yougame.pages.dev/beta#mac) includes an unsigned Mac helper for preparing your Wii drive. Back up the FAT32 drive, unzip the Mac download in Finder and open **MU Wii Setup.app**. Choose your drive and your clean US 1.02 ISO or GCM if requested. Click **Prepare drive** and wait for **Ready** before ejecting. If macOS blocks the app or the drive is missing, follow the original manual steps below.

## Manual install on Windows, macOS or Linux

The [original step-by-step guide](https://melee-wii-yougame.pages.dev/#install-wii) remains available. For USB use the same paths at the drive root and select USB in your homebrew loader.

1. Download the Wii ZIP from the [Wii release page](https://melee-wii-yougame.pages.dev/) and extract it to the root of a FAT32 SD card.
2. Check for `apps/melee-unlocked/boot.dol`. Put your own NTSC 1.02 Melee disc image at `apps/melee-unlocked/game.iso`.
3. Start **Melee Unlocked** in the Homebrew Channel. That is the name on the app tile. Open **Game info** with Z and confirm revision 2.
4. Choose YouGame in the launcher to link your account. For Slippi, follow the [browser setup instructions](https://melee-wii-yougame.pages.dev/#slippi). You can download `user.json` from your browser without starting the desktop launcher.

## Update and troubleshoot

Use **Updates** in the Wii launcher or the Wii release page. For stutter on a variable connection, try two frames of delay and compare with the same opponent. Fast Polling and Early Inputs are separate options. Change one at a time when diagnosing an issue.

Use the [Wii report form](https://melee-wii-yougame.pages.dev/report) or [resend logs](https://melee-wii-yougame.pages.dev/report#logs) for a freeze, disconnect, audio problem or missed input. Include both players' platforms and versions if known. Keep account files, credentials, IP addresses and unredacted logs private.

## Project credits

Hero88go and Seimy maintain the Wii integration, built on [wize-logic's Melee for the Wii](https://github.com/wize-logic/melee-wii). Wii development is maintained separately from the desktop source in this repository. This is an unofficial community project. Game files are not included.
