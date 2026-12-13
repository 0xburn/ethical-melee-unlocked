# Melee Unlocked 1.0.78 launcher handoff

**Release hold, 2026-12-12.** The owner controls publication. Nothing was pushed, tagged, uploaded or installed. Work is on the local branch `launcher/orchid-yougame` in `mu-bo`. Its origin is the local rel165 checkout. Base `819a1f235` includes the Diet looks fix after tag v1.0.77. Launcher changes are in `f3c9d6908`, version in `4c5c22555`. Review the diff against the current release head before integration.

## What changed

Orchid is the default palette. Melee Blue, Slate and Classic share the sidebar and footer. Compact pages retain every link. Existing look and beta choices persist. The separate Settings launch is replaced by searchable in-window categories. Advanced settings still use the embedded game settings process. Create room now dismisses with Escape. Removed the alternate shortcut grid and redundant beta button. No game mode was removed. Palette selection resets a custom tint.

The hub exposes room presets, friend invites, mute and voice preferences, live search, ranked singles history and the leaderboard. History shows up to 20 results. The leaderboard is the public top ten. Neither screen supplies missing service data.

## Evidence

- Built the Windows Release launcher as 1.0.78. SHA-256 `4f8f4453a7bf5628a648548ffb58c6825af5f689c79e11c2d9cd66449764857e`. MSVC issued a C4244 conversion warning. The hidden fixture without edition.txt passed settings, mute, room arguments, invite arguments and palette persistence. The fixture intercepts game launches.
- Repeated the read-only checks with the 1.0.78 launcher on two distinct staging profiles. Both passed hello, mpCode and mpRank. Both returned HTTP 200 for counts, rooms, players and friends through the launcher. The fixture referenced 1.0.77 game files. It did not launch a 1.0.78 match or demonstrate populated history.
- On the 1.0.77 preview build all four folders passed the UI script and 90-frame muted game boots. The first host launch failed because preview copies lacked deltas. Restored all four plus QA, added a manifest check, then reran. The normal packager already copies deltas. Never distribute the preview folders. Their edition.txt marker suppresses startup updates and link registration.
- Real YouGame staging on the 1.0.77 preview used two test accounts and the actual launcher bridge. Both returned hello, mpCode and mpRank. The game bridge rejected direct social requests. The launcher uses HTTPS for these requests and both accounts returned 200 for counts, rooms, players and friends. Rank replies had no history rows.
- The native Friends staging probe passed with items off on both clients, three shared match IDs, peak online frame 1410 per client, zero checksum mismatches, no crashes and both exits 0. Logs also contained matchmaking shutdown messages and one disconnect marker. Verify teardown and reconnect before release. This did not prove the six-seat rematch path.
- Staging hashes for the 1.0.77 preview were launcher `3d6a053987ec112043d6a64d2f5bd64127363cb2db5e6567000583ca829bf9bd`, game executable `114c54142f8707a81906fa680f05eb9fc797f70eaf5f64b427b82f5ace9fdab4` and game DLL `bea90abe93cb773afae4e45cdc54cfd316353c4978d3220d8f4645e11699c0a7`.

## Test ledger

[The companion CSV](launcher-1.0.78-validation.csv) records the names and results of 383 checks. 42 native CTests passed on the preview build. The Python suite ran 341 checks with 315 passing, 15 failures, 1 error and 10 skips. All 16 unsuccessful cases also failed or errored on the unmodified release baseline. Four additional baseline cases now pass after test maintenance. Three separate scripts for sign-in, local channel and missing recomp also passed and are excluded from the 383.

From the repository root in PowerShell, use Python 3.12 with MinGW gcc and g++ on PATH. Set MELEE_DECOMP_DIR to a patched melee checkout with src/melee. The Windows candidate used the local rel165 decomp. Set Build to the configured Windows CMake output directory and Package to an isolated extracted Windows package.

```powershell
Push-Location port/tests
$cases = Get-ChildItem -Filter '*wiring_test.py' |
  Where-Object Name -match 'yougame|online|friends|launcher|lobby|room|settings|spectat|replay|voice' |
  Where-Object {Select-String 'unittest' $_.FullName} |
  Select-Object -ExpandProperty BaseName
py -3.12 -B -X utf8 -m unittest -v @cases
Pop-Location
foreach ($case in 'launcher_recomp_missing','yougame_channel','yougame_signin') {
  py -3.12 "port/tests/${case}_wiring_test.py" .
}
$targets = Get-ChildItem "$Build/port" -Filter '*test.vcxproj' |
  Where-Object Name -match 'launcher|room|yougame|voice' |
  Select-Object -ExpandProperty BaseName
cmake --build $Build --config Release --target melee_unlocked @targets
ctest --test-dir $Build -C Release -R '^port_launcher|^port_voice$|^port_yougame_(agent_fight|ranked$|ranked_rules$|relay_pads$|mod_online|friends_carousel|controller_relay$)' --timeout 75 --output-on-failure
py -3.12 port/tests/launcher_hub_preview_test.py $Package
```

## Before publication

1. Triage the CSV failures in Friends local channel and Squad, main menu input ownership, Squad online and replay, and the pinned YouGame header digest. Compare the intentional Friends-by-code gate with the old picker expectations. Inspect changed headers before updating any digest. Rerun the four compiler-dependent skips with cc and the six history checks with revision eb04f3c available.
2. Review open OWNER-PICKS, SEIMY-REQUESTS and WALTER-QUEUE items separately, especially replay hangs, extension sign-in and online stalls. They remain open. Recheck new Walter replies. No unrelated issue is marked shipped.
3. Build and package matching 1.0.78 launcher, source game, DLL and remaining required platform artifacts from one revision. Verify version, hashes, deltas, clean install and updater from 1.0.77. No full 1.0.78 game package was built here.
4. Use the workspace staging harness bugwatch/state/codex-lobby/real_probe.py with isolated tester profiles, the matching package, and the matching port_launcher_yougame_test. Run staging sign-in, then --actual-launcher --native-friends-items and a three-client couch --play-code --players 3 --couch --require-rematch run with sufficient frames. Keep private profiles and tokens out of evidence. Require distinct users, shared match IDs, clean exits and zero mismatches.
5. Verify real invites from launcher and game, passwords and private access, doubles, six seats and rematch, live spectator catch-up, populated history, leaderboard filtering, chat mute, mic audio, reconnect, and production compatibility. Confirm the release build is accepted by YouGame. The owner decides when to publish.
