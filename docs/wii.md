# Melee Unlocked for Wii

**Powered by YouGame** · Wii beta · [Download the latest Wii build](https://melee-wii-yougame.pages.dev/) · [Report a Wii issue](https://github.com/Hero88go/melee-unlocked/issues/new?template=wii.yml)

Play Melee on a Wii with Slippi Online or play YouGame Ranked and Unranked against Melee Unlocked players on PC. The Wii build has its own version numbers and updater. It targets the original NTSC video cadence. Desktop frame-rate settings and engine choices apply only to the PC build.

## Install

1. Download the Wii ZIP from the [Wii release page](https://melee-wii-yougame.pages.dev/) and extract it to the root of a FAT32 SD card.
2. Check for `apps/melee/boot.dol`. Put your own NTSC 1.02 Melee disc image at `apps/melee/game.iso`.
3. Start **Melee for the Wii** in the Homebrew Channel. That is the name on the app tile. Open **Game info** with Z and confirm revision 2.
4. Choose YouGame in the launcher to link your account. For Slippi, follow the [browser setup instructions](https://melee-wii-yougame.pages.dev/#slippi). You can download `user.json` from your browser without starting the desktop launcher.

## Update and troubleshoot

Use **Updates** in the Wii launcher or the Wii release page. For stutter on a variable connection, try two frames of delay and compare with the same opponent. Fast Polling and Early Inputs are separate options. Change one at a time when diagnosing an issue.

Use the [Wii report form](https://github.com/Hero88go/melee-unlocked/issues/new?template=wii.yml) for a freeze, disconnect, audio problem or missed input. Include both players' platforms and versions if known. Public issues are visible to everyone. Keep account files, credentials, IP addresses and unredacted logs private.

## Project credits

Hero88go and Seimy maintain the Wii integration, built on [wize-logic's Melee for the Wii](https://github.com/wize-logic/melee-wii). Wii development is maintained separately from the desktop source in this repository. This is an unofficial community project. Game files are not included.
