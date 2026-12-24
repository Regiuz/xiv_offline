# Quest objectives and hand-ins · 3.3

The [audit table](quest-objectives-3.3.csv) records the **pre-fix** quantities and reproduction steps from 24 December 2026. Of 97 quests, 92 had an item or interaction mismatch and five more had only a marker warning.

## Repairs

The server translates saved counters and site flags into the values expected by the 3.3 client at login and on live updates. Scripts still use the original fields for ambush ownership, progress and retries. The server now counts one round fossil and two oblong fossils in Buried Truth, and one letter and one delivery in each version of The Gift of Joy. Login advances those stages when the saved sites already meet the corrected goal.

A local checker compared the compiled packet fields with the 3.3 client scripts. All 376 checks passed across the 147 observations. The checks included partial site combinations, remaining quantities, and the last available target. Graphical interaction and trade windows still need in-game confirmation.

Two additional follow-ups sit outside the totals. With the Utmost Care now plays trade scene 8 before reward scene 9. In What's in the Dish, equip a working fishing rod as Fisher and use `!gather 2001889` on the bow of the Rhotano privateer. Taking the ferry alone grants no haddock.

## Original findings

| Route family | Hand-in shortage | Missing usable item | Interaction rejected | Marker suppressed | Unique quests |
|---|---:|---:|---:|---:|---:|
| Main scenario | 34 | 8 | 7 | 4 | 46 |
| Classes and jobs | 13 | 3 | 6 | 1 | 22 |
| Side quests | 15 | 0 | 4 | 2 | 19 |
| Seasonal | 5 | 0 | 4 | 1 | 10 |
| **Total** | **67** | **11** | **21** | **8** | **97** |

Each column counts distinct quest IDs. One quest can have several problems. For example, Search and Seizure has an off-by-one site flag and a short hand-in. An interaction failure means the client's `IsAcceptEvent` returns false for a required target in the modeled state. An `IsAnnounce` failure alone establishes a missing indicator. A different trigger or an alternative order may still work.

## Regression scenarios

1. **Coerthas and job progression.** In Blood for Blood (66476), the bloody encyclical is missing at scenes 4 and 16. In Representing the Representative (66497) and Crazy Enough to Work (66510), the final trade sees zero items. In Double Dragoon (66606) the last ambush retains the Horde skull but clears the draconian flute. Check the three Pugilist hand-ins and the Monk aetherometers in the same pass.
2. **Story progression.** Start with The Price of Principles (66711). Finish target 1007534 before 1007533. The server increments AL as a total, but the client reads AL as the completion marker for 1007533. Then address the early post-ARR trades and missing usable items in the CSV. The Mother of Exiles (66883) requires both Momodi letters and separate NPC progress.
3. **Order-dependent searches.** Search and Seizure (65766) assigns bits 1–4 to the four sites. The client tests 2–5. Completing 2001457 and its ambush first hides 2001456. Even if the searches finish, the trade has one writ out of four. Buried Truth (66272) requires both 2002827 and 2002828, but either increments AL and excludes the other. The final trade also swaps the two item totals. In Stroking the Haft (67069), speaking to either NPC sets the other NPC's gate.
4. **Other hand-ins and indicators.** Include the Ixal gathering transitions. At sequence 2 in 67034 and 67035 the client expects 15 and 5 in BL and CH, but receives 5 and 0. Keep 67057 and 67058 as controls. Those use BH and BL correctly. Prioritize interaction failures above announcement-only warnings.

## How to verify

- CSV paths start at `server/Sapphire/src/scripts/quest/`. Sequence 255 is the final hand-in. For a trade, compare the stage-entry quantity in `available` with the exact amount in `required`. For a usable item, “at least 1” is the minimum for use, not a proposed grant amount. For an interaction or marker, complete the listed targets in order and check the remaining target before advancing. Each listed order is an example, not an exhaustive set.
- In [QuestRoute.h](../server/Sapphire/src/scripts/quest/QuestRoute.h), `advance` resets A–F and then applies the completing objective's `.give()` entries. Parallel grants do not add together. Track totals, per-target flags and event-item amounts separately. Check custom duties, gathering and scene handlers before changing a route. Do not retain all counters across sequence changes.
- See [QuestTests.cpp](../server/Sapphire/tests/xiv_offline/QuestTests.cpp). Test the reported order and its reverse, canceled interactions, duplicate clicks, a reconnect with partial progress and the actual quantity before each trade. Run the isolated Sapphire and launcher smoke tests after repairs. A successful server scene callback alone does not establish that the client can populate the trade window.
- Recovery needs to preserve completed objectives. Verify old saves at both collection and hand-in stages. The fixed Second Lives (66450) and Following the Evidence (66447) serve as controls. Brother from Another Mother (66597) also retains its item because the battle changes sequence without resetting BL.

## Coverage and limits

Matched 1,620 C++ quest files to local 3.3 client scripts. The automated comparison extracted literal route steps in 1,187 files, including 743 modeled entries with trade metadata. It compared the item fields from `GetEventItems` with `GetNpcTradeItemInfo` or `getNpcTradeItemInfo`, checked the corresponding NPC trade scenes, and evaluated client acceptance and announcement predicates after other targets were completed. The review included separate DeepSeek checks of server data flow and targeted checks of Ixal gathering and duty rewards.

Coverage is partial for hand-written scripts, generated loops, random target lists, battle ownership, special callbacks and alternate progression. NPC trade amounts reflect the modeled entry into a stage. Repeated hand-ins may have a larger cumulative requirement. This audit does not establish world spawn positions or availability of seasonal events.
