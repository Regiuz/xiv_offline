# Historical combat, duty transitions and scene flags

See the [3.3 cross-check and implemented corrections](verified-33.md) before applying historical observations. In particular, the three verified 3.3 duty endings use scene 3.

Use these as regression examples for Sapphire. The strongest evidence is the order of effects on the same actor. One run per dungeon gives observed timings and HP crossings, not exact cooldowns, AI conditions, wipe behavior or guarantees for 3.3.

[Run timeline](runs.csv) · [Scene masks](scenes.csv) · [Action candidates](actions.csv) · [Analyzer](../../tools/oldcap.py)

## First changes worth testing

1. **Separate ending a scene, clearing a duty and returning to the field.** All three dungeon bosses reach zero before scene 4. The player can remain inside for tens of seconds or minutes after its event ends. Failure also sends director clear.
2. **Preserve surplus photocells.** Test five held, spend four, retain one, collect three, spend four. Keep fight state separate from gate consumption.
3. **Check Graffias's cast source and add waves.** In this run the boss issues both Deadly Thrust casts while a separate destructible part exists. The first cast even precedes the part Create in stream order.
4. **Infer flags per version, handler and scene.** Use current camera metadata as one input. Check adjacent scenes and director context before overriding it. The small 2016 sample supports two full cinematic masks, not a blanket conversion of beta masks.

## Combat evidence

Times are seconds relative to the first decoded IPC in each named file. Cast matching uses the source actor and repeated action key, with a one-second tolerance around the displayed duration because timestamps have whole-second resolution. Interruption control 15 carries the action at +12. A result means a packet was observed, not necessarily damage. Single and multi identify packet forms, not targeting rules.

| April 2013 file | Casts | Results matched | Interrupted | Unresolved |
|---|---:|---:|---:|---:|
| TamTara_Run.pcap | 135 | 119 | 16 | 0 |
| TotoRakRun.pcap | 53 | 48 | 5 | 0 |
| HaukkeManorFullRunCapture.pcap | 48 | 42 | 5 | 1 |

The remaining cast is 119 from layout 3632945 at +1644, one second before the clear scene. Do not schedule a guaranteed hit on a cast start. Recheck actor, interruption and duty state. The stream cannot establish why that result was absent.

Names below are candidate labels checked against the installed 3.3 English Action sheet and local encounter layouts. IDs can move. For example, frequent old attack codes 277–279 point to crafting actions in that sheet. Do not import them literally. The corpus-wide action table includes non-player allies and objects. Use Create and encounter context to assign a hostile role.

### Tam-Tara

[Galvanth](../../server/Sapphire/data/encounterTimelines/dungeons/tamtara/Galvanth.json) is layout 1332316, old base 76. The previous and latest distinct HP samples before each wave bracket the current 80/60/30 settings.

| Second | HP change | Create packets grouped by base |
|---:|---|---|
| 2183 | 81.01% → 79.89% | 1 × 125 |
| 2210 | 60.50% → 58.63% | 1 × 125, 2 × 126, 1 × 127 |
| 2254 | 30.20% → 28.71% | 2 × 125, 2 × 126, 2 × 127 |

The wave counts agree with the timeline. Protector layout IDs differ. Creates alone do not prove tether immunity. Test one wave per crossing and require both protectors to be cleared in the last wave against a 3.3 trace.

- Mind Blast candidate 362 starts at 2244 and 2303 with 4 s displayed. Both multi results arrive four seconds later. The first starts at 48.6% HP. This supports checking the current 987 at 50% with a roughly 60 s repeat.
- Drain Touch candidate 363 resolves at 2185, 2215, 2241, 2267 and 2294. Gaps are 30, 26, 26 and 27 s. Compare current 988 with its 26 s cooldown.
- The repeated spell is 121 with 16 two-second casts, 15 results and an interruption at 2265. Its 3.3 label is Aero. The current timeline uses Water 971. Verify the effect before swapping it.
- Earlier, layouts 3859972, 3859980 and 3859984 use 430 with 2 s casts, one, two and two results respectively.
- Progress bytes +6 through +9 go from `3e 00 00 00` through `3c 00 01 01`, `38 00 02 02`, `30 00 03 03` and finally `01 00 03 04`. At 497, 1258 and 2034 the third byte advances before the fourth. Keep encounter activation, resolution and the final interaction separate.

### Toto-Rak

- Progress +6 rises to five at 616. At 668 the first encounter control returns to zero. At 686 progress becomes `01 00 00 01`. It rises back to four, remains four through the second fight, then becomes `00 00 02 03` at 1531, 17 s after that fight's control returns to zero. This strongly suggests two spends of four, separate from defeating each Coeurl. The minimum required to interact still needs a below-four test.
- Coeurl layouts 3642541 and 3642543 each issue four 364 and three 366 multi results. Both map to Acid Mist. The second alternates them at 1455, 1463, 1474, 1482, 1491, 1500 and 1510. The first uses 364 twice consecutively. Avoid forcing strict alternation or merging both codes by display name.
- [Graffias](../../server/Sapphire/data/encounterTimelines/dungeons/totorak/Graffias.json), layout 3446839, issues 697 Realm Shaker six times, 698 Sticky Web five times (1.5 s), 701 Silkscreen four times (3 s), 704 Tail Molt once and 702 Deadly Thrust twice (2 s). Both single and multi results occur for 701.
- At 2154 and 2252 two base-260 Creates each reference layout 3862492 near 75.8% and 29.9%. The current timeline has one pair at 65%. Check a second wave and a time trigger as competing explanations. Reuse of a layout is why the parser tracks runtime actors separately.
- At 2207 action 704 resolves at 51.5%. At 2210 HP crosses 50.97% → 49.85%. Boss control 31 takes value 2, the boss starts 702, then a base-266 actor appears with 2,001 HP. The boss starts 702 again at 2232. At 2238 control 30 takes value 0, the part reports zero HP and control 31 takes value 1. No further 702 appears before victory at 2271. Test part exposure, targeting, cast ownership and disabling this attack on part death independently. Current 702 belongs to name ID 440 on the tail.

### Haukke Manor

- Progress +6 behaves like a consumable key count. It reaches two at 825, drops to one at 976 and zero at 1006. Object scenes 0x000F0056 and 0x000F0055 play at 972 and 1002 with mask 1. The adjacent progression byte stays 09 across both spends. A key count alone cannot describe door state.
- Claviger layout 3633770 uses 489 five times, 855 twice successfully with one interruption, and 705 once successfully. The pair 3633631 and 3633633 show 859 twice and 860 once respectively. Sentry 3633689 uses 513 twice and five resolved casts of 119.
- [Amandine](../../server/Sapphire/data/encounterTimelines/dungeons/haukke/Amandine.json), layout 3632938, casts 854 Void Fire III three times and 856 Void Thunder III four times, all 4 s. The former uses both result forms. Dark Mist 705 begins at 1573, interrupts at 1577, then starts at 1624 and resolves at 1628.
- 706 Void Lamp resolves at 1559 and 1580 at 78.5% and 46.4%. Base 257 appears at 1584 and 1605, both 25 s later. Test a delayed consequence of each lamp separately from the HP crossing. Two observations cannot distinguish a timer from a failed interaction. At 1608 two base-256 and one base-258 Creates arrive at 28.5%, above the current 25% setting. All three still issue actions at 1644. Check whether live adds really block completion in the target version.

All four base-434 layouts (3759978, 3759975, 3759943, 3760036) issue 707 at 1562, three seconds after the first 706. Layout 3759943 issues it 12 times through 1641 at 7–8 s intervals. Layout 3760036 has a 21 s gap between 1562 and 1583. Test independent lamp activation and suppression, including a second activation while another lamp is still firing. The cause of each gap remains unknown.

### Legacy Ifrit

The paired enter_ifrit.xiv and ifrit_fight.xiv records date to November 2012. Keep these out of the ARR action table. On the most active 0x47-prefix source for 0x139/56 and 0x13A/184 in the fight, packed value 0x21012000 precedes 0x21013000 at 224→234, 270→281, 296→306, 427→436 and 454→456. The last gap rules out a fixed ten-second delay. These are candidate sequence markers only. Neither ability names nor a cast/result relationship are established.

## Duty and event transitions

In the April server stream, 0x1CC starts an event, 0x1C3 plays a scene and 0x1CD finishes the event. The low byte at start +12 is the event type. The following byte is separate. Reading both as a scene would turn type 15 into 271. The actual scene is a little-endian u16 at Play +12. Do not compare client and server timestamps as one clock.

| Duty | Type 15 → scene 1 → finish | Type 14 → scene 4 → finish | Return transfer and control 101 |
|---|---|---|---|
| Tam-Tara 0x80030002 | 28→42 | 2311→2314 | 2351 to 148 |
| Toto-Rak 0x80030001 | 22→34 | 2271→2274 | 2449 to 153 |
| Haukke 0x8003000E | 12→34 | 1645→1647 | 1686 to 148 |

All three entry masks are 0x183FC and all three victory masks zero. Only Tam-Tara shows director scene 3 here, under type 13 at 2144 with 0x400, finishing at 2154. The boss Create occurs during it at 2149. Do not force a scene before every boss or confuse creation with permission to attack. In Haukke, four type-7 transfers at 1242–1271 retain territory 166 and progress. Treat these as individual relocations, not new duties.

Control 109 on the duty handler with argument 0x80000001 pairs 0x28 with zero three times in Tam-Tara and twice each in Toto-Rak and Haukke. The latter two have a later 0x29 without a matching zero. Haukke's 0x29 occurs at 1326, well before Amandine combat. Do not identify it as a universal final pull or convert those durations into seal timers.

Solo traces in runs.csv provide boundary cases.

- **Failed** (DutyFailed!!!.pcap) and **Silvaire** (TrainingWithSilvaire_Update4_FightInstanceZone.pcap) use 0x80030016. Type 15 ends before type 13 plays scene 1 with 0xEFB. The failed trace still transfers out and clears the director at 151. Control 101 cannot award success by itself.
- **Proposition** (ADangerousProposition_Update5_DutyComplete_backToZone.pcap) starts type 13, scene 6 at 387. Finish, transfer and director clear follow at 410.
- **Sultantree** (UnderneathTheSultantree_InstanceKillCS.pcap) uses June handler 0x80060025. Type 15 plays scene 1 with 0x1AEFB. Type 13 plays 60000 with 0x2000 and ends. A new type 13 plays 60001 with 0x2000 at 188, then scene 6 with 0x2EFB at 191 inside that same event. Finish and return occur at 681. Preserve unsigned high scene IDs, allow multiple scenes per event, and await the actual finish instead of baking in that long delay.


## Rules for inferring scene flags

[scenes.csv](scenes.csv) has 1,283 samples across 1,140 distinct month, handler and scene combinations. All 68 combinations seen more than once keep the same mask within the month. Most keys occur only once. A repeated capture may contain the same play, so this measures consistency rather than independent replication.

1. **Choose the decoder first.** Key observations by protocol family, full 32-bit handler and unsigned 16-bit scene. Use month as a provisional grouping here. Check event type, branch, parameters and preceding fade or skip if an exact key conflicts. Prefer target-version observations over inferred flags.
2. **Split presentation from gameplay.** In [EventDefs.h](../../server/Sapphire/src/world/Event/EventDefs.h) 0x1 suppresses the default camera, 0x2 fades, 0x400 sets cutscene condition, 0x800 hides UI and 0x2000 hides the hotbar. They vary independently. A 0x2001 interaction alone says nothing about a movie. Preserve script choices for object visibility, audio, invulnerability, skipping and combat. These names are 3.3 interpretations.
3. **Use target metadata for unknown scenes.** Inspect [SceneFlags.h](../../server/Sapphire/src/world/Event/SceneFlags.h) and the precise function in the target script. Check camera calls, chained scenes, shared helpers and skip continuations. For an unknown ordinary interaction preserve the requested mask. For a confirmed cinematic add only target presentation bits. Keep explicit exceptions for inherited transitions. Do not copy all bits from a historical cinematic.
4. **Verify neighboring scenes in both directions.** Test talk → directed shot → talk, skip → continuation and transfer → setup → finish. Assert the hotbar, camera, actors and movement restore after the owning event exits. An individual scene change can retain state.
5. **Treat director defaults as fallbacks.** For instance content, use the specific duty and event type before guessing from scene 1, 3 or 4. April 0x80030002/3 has only 0x400, and all three victory scenes have zero. The 3.3 helper adds presentation for instance scenes 3, 4 and 6. Confirm the target assets before changing those defaults.

### Version comparisons

| Exact handler / scene | April 2013 | June 2013 | January 2016 |
|---|---|---|---|
| 0x10027 / 0 | 0 | 0x2000 | — |
| 0x10027 / 1 | 0xC02 | 0x2C02 | — |
| 0x10027 / 2 | 1 | 0x2000 | — |
| 0x1007C / 50 | 0xEFB | 0x2EFB | — |
| 0x1006B / 11 | — | 0x2EFB | 0xF8402EFB |
| 0x1006C / 0 | — | 0x2000 | 0x2000 |
| 0x1006C / 1 | — | 0x2EFB | 0xF8402EFB |

- 43 of 766 April keys have bit 0x2000, compared with all 334 June keys and all 10 January 2016 keys. OR-ing 0x2000 predicts 9 of 10 shared April/June keys, including five where the bit was already set. Handler 0x10027 scene 2 loses bit 0, so a universal OR would get it wrong.
- All six shared June/January keys agree in their low 16 bits. Only the two cinematic examples acquire 0xF8400000. In 3.3 the resulting 0xF8402EFB equals SET_BASE | HIDE_HOTBAR. This is a useful candidate for a matching cinematic, never a default for all scenes of that quest.
- The CSV camera column checks membership in the local 3.3 CameraScenes.inc for quest, CustomTalk and quest battle keys. Blank means outside those families. Among June quest keys, 19 have both membership and 0x400, 268 neither, four the bit alone and one membership alone. April has 21 discrepancies in each direction. For June 0x10140, scene 15 has 0x2EFB without membership and scene 16 has 0x2000 with membership. Inspect possible scene renumbering before adding an exception. Scene 26 has both. A cross-version mismatch does not establish a bug.

## Reproduction and limits

Run from the project root using Python 3.10 or later. Omit --out for counts only.

```powershell
python -B tools/oldcap_tcp.py
python -B tools/oldcap.py "$HOME\Downloads\oldcap" --out devdocs/oldcap
python -B tools/oldcap_test.py devdocs/oldcap
```

- Scanned 935 pcap, 13 pcapng and 128 XIV_MON_V1 files. One byte-identical duplicate was skipped and eight files yielded no dated IPC. 1,067 distinct inputs had at least one dated IPC. This includes 2010–2012 material and January 2016. Dates are packet dates, not authenticated client builds. Coverage does not imply complete decoding.
- Ethernet/IPv4 TCP streams are reassembled per direction and split on gaps. Overlap favors the later processed segment. Reused connections with identical endpoints may mix. Validate lengths, compression and record counts before interpreting messages. Only complete recognized bundles are used. The scanner is specific to these headers, with a 65,535-byte wire limit and 4 MiB decompression limit. Monitor exports use 16 or 24 byte group headers. Select the more productive layout and recover embedded wire bundles separately. Broken records, unrecognized variants and mid-stream starts may be lost.
- Offsets are little-endian from the body after the 32-byte message header. April combat uses Create 0x190/640 with layout +0 and base +4, cast 0x196/32 with action +0 and +8, float seconds +12, results 0x198/88 or 0x1A9/1192. June has 0x190/512 and 0x146/96 or 0x147/1192. Result IDs repeat at +0/+4 or +8/+12 for multi. Use the header source, since the first multi body word can be a target. HP samples use 0x140 +16/+20 and 0x141 +12/+20 in April. HP columns refer to the final boss, even on add rows.
- Progress is a selected slice of 0x226, not a decoded universal bit field. Transfer rows use 0x142 category 207 with subtype and territory. Control rows use 0x143 with category and arguments after the director ID. Identical transfer rows may be different party members. Times are local to each file and stream order is retained within a TCP run. Server-side rows are selected by message shape. The export does not reconstruct global ordering across connections.
- Play has handler +8, scene +12, flags +16 and count +20. Selected 2013 opcode/body lengths are 0x1C3/32, 0x1C4/40, 0x1C7/152, 0x1C8/280 and 0x1CA/1048. January 2016 uses 0x1C3/40 here. Ignore padding and unused parameter bytes. For scene counts collapse identical handler, scene and mask in one file-second. Action counts collapse identical source, opcode and payload in one file-second. These can undercount simultaneous repeats or overcount overlapping files.
- Action candidates cover April and June sources with high byte 0x40–0x4F. The dungeon timeline further requires a preceding matching Create with high byte 0x44 or 0x45. A Create may reflect visibility or re-entry. No actor identities, chats or packet dumps are exported. No server changes or live validation were performed.
