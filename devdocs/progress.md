# Progress

## Garuda Duty Finder entry

On 2026-12-27 the installed world server crashed immediately after r1fa navigation loaded. Its executable was from December 27 and its eight script DLLs were from December 25. An isolated copy reproduced the same SIGSEGV and client error 90002 on Commence with a level 44 Lancer and three companions. A matched build with the new timeline passed the identical Duty Finder flow without a test module. The intro, skip prompt, four party members, buffs and Garuda targeting worked. See `build/garuda-check/df-party.png`. The specific incompatible binary was not isolated.

The new DutyFinderTests case covers normal registration, admission, entrance objects, abort and roster restoration. The isolated suite and launcher smoke passed. Both CMake target graphs now include eight script link and publish steps. The build script finds CMake 4.4.2 and Ninja 1.13.2 on this machine. Installed the tested server, eight DLLs and Garuda.json under the launcher lock and checked their hashes. Prior files are in `build/garuda-check/pre-df-repair`. No save changes or live session restart.

## The Howling Eye normal

On 2026-12-27 duty 20003 was checked against both supplied recordings and the local 3.3 data. The normal encounter now sequences north and south jumps, Razor Plume waves, Aerial Blast and the repeating storm phase. See [mechanics and estimates](../server/Sapphire/docs/duties.md#company-of-heroes-through-garuda). Pi traced and reviewed the encounter and implemented impact timing and repeated spawns.

The hidden 3.3 client exposed delayed combat damage destroying monoliths after the script removed one section. The fix excludes the four layouts from ordinary damage. A controlled retest recorded 3/4/3/3 after the first Shriek, 0/1/3/2 before Blast and zero afterward. Verified warp effects, plumes, three-second Slipstream stun, Blast, storm ring, Song and cleanup on victory with eight adds alive. Local evidence is under `build/garuda-check/final-*.png`. This was a synthetic, invulnerable character with controlled HP gates and wave clears.

Rebuilt all eight script modules. The isolated suite and launcher smoke passed twice after the pillar fix, including the final stun build. Three simulated parties cleared that build in 252–258 seconds. All nine enemy skill tests passed. Earlier runs encountered a stale action module and an intermittent Graffias assertion. See [Garuda Duty Finder entry](#garuda-duty-finder-entry) for the subsequent install. Further calibration needs retail observations of individual section breaks, damage scaling and transition thresholds.

## Stone Vigil isolated client

On 2026-12-27 the [isolated DX11 lobby check](isolated-client.md) traced the pre-TCP stall to a blocked ICMP request. Denying the test game access to the NSI device made it fail immediately. A second issue required a distinct lobby address because the game used 54994 despite the port overrides. Verified the game PID on the isolated listener, character selection, Gridania, duty 11 and the return to Gridania. The synthetic game exited normally. Its services, temporary box registration and test modules were cleaned up. The original Palace game and both original server sessions stayed up.

Pi found the first cannon facing off by 48° and tried deriving the heading from the handle. Independent review identified a second mirrored angle on the last dragon. Corrected both at the [layout source](stone-vigil.md) so the same headings apply before spawn without a script override. Verified the staged layout against source. The packet tests now check each Ice Sprite's identity, model and targetability, Swinge cast direction and time, and both ends of all three gun lanes. The existing Cauterize warning check passed. All nine Python checks, the complete Sapphire suite, launcher smoke and character refresh passed in `build/vigil-check/stone-packet-test`.

The [visual check](stone-vigil.md#isolated-33-client-verification-2026-12-27) used controlled boss HP, GM positioning and damage immunity. Verified three sprite packs, Swinge facing, all three Bertha shots, Snowfall interrupts, Typhoon, the gate, duty completion and exit. The original Cauterize packet passed while the model and warning stayed hidden. A staged module sent the warp and timeline 4610 before both passes, restoring both perpendicular warnings. Pi applied the same sequence in `DungeonObjectives.cpp`. The simulation checks approach timing and heading.

The [lingering ice fix](stone-vigil.md#lingering-ice) uses a visual-only frozen helper because standalone VFX 127 was invisible. Pi traced the area lifetime, implemented the helper and reviewed spawn IDs. Verified the 5× scale against the cast circle and tested the rebuilt server on the isolated 3.3 client with lobby 127.0.0.3. Ground and aerial ice stayed visible at the hit positions, expired independently after 30 seconds and cleared on victory. The fixture checked viewer re-entry and the simulation also checked reset. No retail packet match. If a matching 3.3 run becomes available, compare helper creation and deletion with the reconstruction.

Rebuilt via `build/vigil-check/compile-reveal-all.cmd`. Corrected the simulation's stale player cell after a test-only teleport. All nine Python checks passed. Graffias cleared once without meeting the tanking assertion. The unchanged rerun passed the full suite, smoke and character refresh at 10:19:30. Client shutdown completed at 10:24:27. Removed the test modules and disposable box registration. No live install.

Rebuilt the isolated server, tests and instance module with `build/vigil-check/compile-reveal-all.cmd`. Its private build list omits the deleted PalaceFloorOne.cpp still referenced by the shared build. Reusing the earlier module failed Palace. The rebuilt module passed Palace and both Stone Vigil routes. One Adjudicator simulation wiped. All three passed on the unchanged rerun, along with the full Sapphire suite, launcher smoke and character refresh. See `build/vigil-check/stone-packet-test/session.log` ending 09:42:54. All nine Python checks passed.

## Stone Vigil video comparison

Compared the [2018 normal run](https://www.youtube.com/watch?v=6f4bNWqqks8) with 3.3 layouts and animation timelines. See [trigger pairs, cannon bindings and visual checks](stone-vigil.md). Duty 11 now owns all 50 pack actors across three sections, preserves ten patrols, triggers four wyvern passes and three Ice Sprite packs and uses the native boss cues. Pi traced the interaction code, edited packs and cannon bindings and reviewed lane handling after the broader review timed out.

The isolated build in `build/vigil-check` uses a local copy of the linker rules with the current CLion CMake path. All nine staged data files match source. Nine Python checks passed. The final `stone-final-test` run passed normal and Hard route tests including the seven triggers, consecutive Swinge casts, moving Typhoon, three cannon lanes, Snowfall interruption, retreat, Isgebind flight warnings, resets, loot and exit. The route fixture keeps a party member inside between triggers. The full Sapphire suite, launcher smoke and character refresh passed and the isolated services shut down. No live install or graphical playthrough while another game is open. Verify the effects, facing and interaction distances in the 3.3 client next.

## Global scene state and client verification

The shared resolver now covers dialogue HUD, opening and instance templates. EventStart precedes the condition packet. Directors use territory occupation, openings use quest occupation, and cinematic state clears independently. Matched 449 pure spawn notifications in 167 quest handlers against the 3.3 client. Range triggers only apply condition 56 for these notices and preserve other owners. Fixed the quest battle start flag sent as an argument and the missing-territory talk cleanup. Pi traced and reviewed the source and implemented parts of the HUD and occupation rules.

[3.3 evidence and checks](oldcap/verified-33.md) passed for 203 streams, both generated tables and the historical tests. All 273 observed scene masks survived the compiled resolver unchanged. The isolated build, full Sapphire suite, launcher smoke and character refresh passed in `build/vigil-check/scene-replay`. Tested Gridania's actual opening, nested tutorial and reward cancellation, and three delayed dungeon endings. Earlier runs found a test ring and quest slot leak, now fixed and cleaned from the failed fixtures. One Inferno Drake run lost the tank. All three repetitions passed in the final suite without encounter changes.

No live install. A separate Sandboxie desktop with synthetic lancer, muted profile and isolated database reached the DX11 title and data-center screens twice. Both attempts stalled before a game connection reached the local lobby even with UPnP off. A separate loopback probe from the same sandbox succeeded. DX9 needed the desktop active during startup and reproduced the same stall. The three stalled clients hung on normal exit and were cleaned up after confirming their sandbox, process and parent. Removed the test sandbox registration and temporary launcher override. Original Palace session untouched.

Next verify the remaining visual checks in an isolated interactive Windows profile with a working lobby connection. Check movement, camera and hotbar during Gridania scenes 0, 1, 40 and 30, the first quest reward cancel, and the return to loot in duties 2, 4 and 37. The replay logs are in `build/vigil-check/scene-replay`. Run `powershell.exe -NoProfile -File build/vigil-check/launcher/check-scenes.ps1 -Smoke` for the staged regression suite.

## 3.3 duty and event corrections

[Evidence and repeatable checks](oldcap/verified-33.md) cover 203 distinct XML streams and client action, model and camera data. Updated Tam-Tara, Sastasha and Sohm Al movies, specific entry and event flags, Gridania scene arguments, Graffias cast ownership, Claviger and independent Haukke lamp pulses. Kept shared duty lifecycle and Galvanth thresholds unchanged. Pi traced and reviewed scoped sources and contributed lamp and flag changes. Captures stayed local.

The evidence checker, both historical checks and camera table check passed. The isolated build and full Sapphire and launcher smoke tests passed in `build/vigil-check`, including delayed viewers, photocell surplus, tail break and lamp resets. Both staged timelines match the source files. No live install or visual client run. Next verify Gridania fades and Tioman approach in an isolated client, and refine Haukke timings if a 3.3 run becomes available.

## Historical capture analysis

[Old capture evidence](oldcap/README.md) covers 1,067 distinct inputs with dated IPC, three April 2013 dungeons, solo transitions, legacy Ifrit and 1,140 scene keys. Of 236 dungeon casts, 209 resolve and 26 interrupt. One Haukke add cast remains open at clear. Pi traced project headers, implemented TCP reassembly and reviewed parser boundaries without access to captures. Local parser and CSV checks passed. Analysis only, no build, install or client run. Next verify Graffias cast ownership, Haukke lamps and exceptional scene chains against 3.3.

## Stone Vigil normal route

On duty 11 the Gatehouse, Barracks and Strongroom groups previously reset together between separate pulls. Each now uses the opt-in v31 completion flag `preserveDefeated` for unlinked, unsealed enemy-skill packs without waves. They run alongside the route. Boss kills extinguish the fires and the Strongroom Gate interaction (2001880, 0xF00DB) opens the final passage. Client shared groups 4239782, 4239736 and 4239917 have quarter turns missing from the old collision boxes. Entry seals start passable and hide with mask 7.

The [walkthrough at 11:16](https://www.youtube.com/watch?v=FG0wrMCS5a4&t=676s) shows the first entrance and fire exit separately. DeepSeek traced the shared reset, implemented the persistence option and initial seals, and independently reviewed the route. The isolated release in `build/vigil-check` excludes unfinished Palace and Jumbo work. Stone Vigil tests passed for separate pulls, resets, seal delays, collision edges, fire state, checkpoints, gate interaction, Isgebind, loot and exit.

The full Sapphire suite, launcher smoke and character refresh passed. Installed and hash-checked the server, tests, eight script DLLs and six JSON files. Backups are in `build/before-stone-vigil`. No client playthrough while another game was running. On a fresh normal run verify visual seal clearance, Strongroom Gate targeting and the final Shortcut during a party retry.

## Quest objective and item audit · 24 December 2026

Sapphire `5159859b` addresses the [97 audited quests](quest-objectives-3.3.md), the warded pot trade and the privateer haddock catch. The [CSV](quest-objectives-3.3.csv) preserves the 147 original findings. All 376 local checks against the 3.3 client rules passed. The isolated Sapphire suite and launcher smoke tests passed, including legacy saves and the fishing location boundary. Installed the tested server and quest DLL and verified backups in `build/before-quest-objective-repairs`. Confirm trade windows and markers in the graphical client during play.

## Second Lives (66450)

GaiUsb805 had marked site 4 as found when searching site 1. QuestMgr now derives the three Witchdrop item markers and quantity from completed sites on login and on updates. The client visibility check passed for all 720 orders. The isolated run in `build/porter-66447` passed the 5/6 recovery, final search, turn-in, full Sapphire tests and launcher smoke test. Installed and hash-verified the server and quest DLL with backups in `build/before-second-lives`. No save edits. Visual confirmation of site 4 near X 30.8, Y 14.9 remains pending.

## Following the Evidence (66447)

The 3.3 client requires two draconian rosaries at scenes 27 and 40. GaiUsb802 now tracks the two finds separately from the three parcel searches, carries the pair forward and repairs old counts on talking to the appropriate NPC. Tests cover the reported search order, an older partial save, canceled searches and both trade retries. The isolated server and launcher smoke run passed in `build/porter-66447`. Installed the tested quest DLL and verified its hash and the backup under `build/before-following-evidence`. No save edits. The trade window still needs a graphical check on the next launch.

## Astra delegation

- [x] Pi and DeepSeek are configured in `tools/astra.py` and `tools/astra/`. Dependencies are pinned in the npm lockfile. No new key is required on the configured Windows account.
- [x] Live self-test observed a syntax failure, edited the fixture, passed the check and passed an independent syntax check.
- [x] A worker wrote `tools/astra/workspace.test.mjs`. Another corrected the edit schema and added a redirected-parent case. Astra verified all six tests with `node --test tools/astra/workspace.test.mjs`.
- [x] A fresh 14-turn explorer traced Raise from the slot check to the delayed revival offer. Verified against the action sources.
- [x] A read-only review verified inspection and check handling. A broad review reached the response limit. Split large reviews by behavior.
- [x] No changes to the installed game or database for this task.

## Game handoff

The last installed build was verified against Raise and Flash regressions and launcher smoke tests. Qarn's party simulation has intermittently lost its tank before Adjudicator. Preserve that assertion if investigating. See `server/Sapphire/docs/action-audit.md` for the earlier trait audit.

## ARR tribal quests and remaining FATEs

Published the previous work to Sapphire master at `a9f57ea6` and the main repository at `8f32d9f`. This batch was published in the following session. DeepSeek initially returned a model permission error. Later Pi workers reviewed the journal, proposed escort behavior, edited proof tests and reviewed movement. The final review's short-ID concern was ruled out. The firstStory values already include the quest handler bit, and all four before and after offer tests passed. The integrated proof tests use a pure lookup because creating a real inventory item writes to the database.

- Added 120 daily quests and 12 rank advances across the four combat tribes. The four lead-ins are visible after quest 66488. The journal tracks 12 reservations per character per acceptance day and persists reputation through the new SQL migration. See [tribal quests](../server/Sapphire/docs/tribal-quests.md).
- Added six spriggan events and ten short escorts. [FATE coverage](../server/Sapphire/docs/fates.md) now totals 420 timelines across 17 zones. Escort segments use the starting NPC and a local endpoint. Full travel paths were unavailable.
- The quest audit found 1,439 of 1,526 named ARR quests loaded with no missing prerequisite scripts. Checked all 132 new routes against the client scenes, all 381 referenced ambush layouts, nine proof FATEs and all 420 runtime timeline copies.
- The final test.cmd run passed the Sapphire and launcher suites, including 783 regional offers, the four introduction gates, all four weakening hunts and escort success, failure and cleanup.

## Ixal, allied quests and remaining FATEs

Published the earlier tribal work first to Sapphire master at `612e55b3` and main at `7a17b05`. The new work below is local. DeepSeek Pi workers traced the workshop and tribal gates, contributed the recipe and reputation changes and reviewed integration.

- Added 41 Ixal and nine allied scripts, including all three company offers. Friends Forever sets the five ranks to Allied while preserving daily access. The Ixal migration adds the fifth reputation column. The workshop supports 39 components across eight classes. See [tribal quests](../server/Sapphire/docs/tribal-quests.md) for facility access, commands, automatic quality and the offline reputation and donation rules.
- Added six [FATEs](../server/Sapphire/docs/fates.md) using local combat adaptations. Checked all 426 timeline IDs, territories, levels, sync ceilings, range IDs and installed copies. The client probe found no remaining named English events with a mapped ARR outdoor arena.
- The quest audit found 1,489 of 1,526 named ARR quests loaded. No loaded quest has a missing prerequisite script. Checked the new routes against client scene metadata and ambush layouts.
- The final test.cmd run built and installed the updated runtime and passed both Sapphire and launcher smoke tests. Tests cover 833 regional offers, 312 distinct Ixal recipe lookups, gathering counters, all three company branches, Allied rank, sample inspection, failed quality and quantity checks, and all six new FATEs. The Hot Cross Buns regression reproduced a failed live-target lookup before the script rebuild and passed afterwards.

## Resume

Use an isolated character to verify facility expiry and recovery after reconnect, actual HQ synthesis and hand-in, reputation display, daily reset and the allied finale. The graphical client and live character round trip remain unverified. Of the 37 remaining ARR entries, 25 are job or relic scripts, nine seasonal and three other quests. Check the original prerequisites and interaction mechanics before adding those. Special seasonal FATE mechanics and actor variants still need fidelity work.
