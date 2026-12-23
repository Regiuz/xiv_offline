# Progress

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

Published the previous work to Sapphire master at `a9f57ea6` and the main repository at `8f32d9f`. New changes are local. DeepSeek initially returned a model permission error. Later Pi workers reviewed the journal, proposed escort behavior, edited proof tests and reviewed movement. The final review's short-ID concern was ruled out. The firstStory values already include the quest handler bit, and all four before and after offer tests passed. The integrated proof tests use a pure lookup because creating a real inventory item writes to the database.

- Added 120 daily quests and 12 rank advances across the four combat tribes. The four lead-ins are visible after quest 66488. The journal tracks 12 reservations per character per acceptance day and persists reputation through the new SQL migration. See [tribal quests](../server/Sapphire/docs/tribal-quests.md).
- Added six spriggan events and ten short escorts. [FATE coverage](../server/Sapphire/docs/fates.md) now totals 420 timelines across 17 zones. Escort segments use the starting NPC and a local endpoint. Full travel paths were unavailable.
- The quest audit found 1,439 of 1,526 named ARR quests loaded with no missing prerequisite scripts. Checked all 132 new routes against the client scenes, all 381 referenced ambush layouts, nine proof FATEs and all 420 runtime timeline copies.
- The final test.cmd run passed the Sapphire and launcher suites, including 783 regional offers, the four introduction gates, all four weakening hunts and escort success, failure and cleanup.

## Resume

Check reputation display, journal refresh on reset and a relog with an active daily in an isolated graphical client. The smoke tests did not verify the UI or a live character round trip. Next investigate the Ixal crafting facility statuses, component recipes and hand-ins starting with 67023. Those gates precede allied progression. The 87 remaining ARR entries include 50 tribal, 25 relic, nine seasonal and three other quests. Remaining named FATE candidates are 541 and the five Gloria in Eggcelsis locations. Their actor templates need confirmation.
