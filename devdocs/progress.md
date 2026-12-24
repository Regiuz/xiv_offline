# Progress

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
