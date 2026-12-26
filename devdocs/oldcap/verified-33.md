# Cross-check against 3.3

The local 3.3/3.35 collection has 203 distinct XML streams. Direct matches cover the three duty movie pairs below, the Gridania event chain and Galvanth. For Haukke and Toto-Rak we have historical combat plus 3.3 client data. No matching 3.3 run was available for either dungeon.

## Returning from a duty movie

All six movies start a GameProgress event (type 13, flags 1, argument 1) and use director handler `0x80030000 | duty`, scene 3 and mask `0x08502403`. The historical ending scene 4 is unsafe to reuse. Arguments are ordered as transmitted.

| Duty | Intro | Victory |
| --- | --- | --- |
| 2, Tam-Tara | 26, 1, 38, 1 | 27, 1, 18, 0 |
| 4, Sastasha | 175, 1, 38, 1 | 176, 1, 18, 0 |
| 37, Sohm Al | 916, 1, 309, 1 | 917, 1, 18, 0 |

Duty completion and the 599-second timer precede the ending. Returning from the movie leaves the party inside for loot. The scripts track viewers separately so a delayed player can see the ending once. The Sohm Al intro uses the existing Tioman arena and idle state. The observed approach falls inside that arena, but the exact retail trigger boundary remains unknown.

## Choosing flags

Decode each version separately. In 3.3 the play-scene body has handler at +8, scene at +12, 64-bit flags at +16, count at +24 and arguments at +28. The older layout uses +20 and +24 for count and arguments. Match handler, scene, entry context and arguments before inferring a mask. Camera metadata alone cannot decide fade, UI and sound behavior.

- For the old default entry request on scene 1, duties 2, 3, 4, 37 and 20001 use `0x0853A401`. Duty 10006 uses `0x08502401`. Sastasha rejoin uses scene 2 and `0x2001`.
- Gridania opening handler `0x130002` plays scenes 0, 40 and 30 with one argument each, respectively 0, 1 and 2. Scene 0 uses `0x004BAC05`, the others `0x2001`.
- Coming to Gridania (65575) scenes 2 and 5 use `0x2000`. Scene 4 uses `0x00402C02`. Aesthetician handler `0xB0094` scene 3 uses `0xF8482EF1`. Preserve these exceptions and any explicitly requested additional bits before applying generic camera defaults elsewhere.

## Shared HUD and character conditions

The global resolver runs for every EventPlay packet size. A local comparison fed all 273 observed handler, scene and mask combinations through the compiled resolver. It preserved all 273. This checks compatibility with known masks. Inferring every bit from a zero request would still require context such as camera choice, audio and whether skipping is allowed.

- Use the hotbar mask for ordinary quest, warp, custom and default talk, taxi, guild order officer and Bahamut guide scenes. Shops, company shops, aetherytes, gimmick accessors, openings after the movie and instance guides also suppress the default camera. Preserve explicit script flags. Crafting, gathering and battle prompts have separate rules.
- Use the shared 3.3 setup template on instance scene 1 when the caller supplied the old default. The guildhest exception remains. Scene 3 has its own presentation. All three city openings request the same special opening mask. Applying these defaults beyond the captured duties and Gridania is an inference from matching scripts.
- Push the event before sending its conditions. Director entry and progress use territory condition 25. City opening uses quest condition 24. Condition 27 applies during the cinematic and clears on return. A nested tutorial inherits the parent lock. A shop still uses condition 23.
- All 25 captured quest range starts have start flags zero. Of these, 24 set bit 56 and one set 24. Among 18 with an observed scene, 17 are spawn notifications with bit 56. The remaining scenario message uses 24. The 3.3 client identifies 449 scenes in 167 quest handlers whose only named operations check enemy ownership and write that log message. Apply bit 56 only to a matching range scene. Preserve any pre-existing owner. Do not infer this from the HUD mask, which can be identical for both kinds of message.
- Quest battle scenes 60000 and 60001 use mask `0x40000` and no arguments in 13 starts and 10 finishes. The earlier start placed the mask in the argument list.

The Gridania regression runs the opening and quest scripts through the cinematic, prompts, quest acceptance, nested tutorial and reward cancellation. The dungeon checks cover return, a delayed viewer and remaining inside after victory. These server checks do not prove that the rendered HUD or physical input recovered.

## Combat and objectives

- **Tam-Tara.** Galvanth layout 1332316 has 33 Water (971), five Drain Touch (988) and one Mind Blast (987) results. The 3.3 client specifies a five-second Mind Blast. Protector spawns sample 5077, 3739 and 1856 HP out of 6329. These support the existing 80/60/30 percent thresholds within sampling error. Retain the current rotation and thresholds.
- **Toto-Rak.** Both historical Deadly Thrust casts came from Graffias. Action 702 uses model 1's motion in the 3.3 client, matching base 259. The tail (base 266) has model 0. Graffias now casts while the attached tail is alive. Tail destruction stops new casts. The two-second cast and 20-second recast come from the client. A regression test holds five photocells, spends four, collects three and spends four again.
- **Haukke Manor.** Four historical lamp sources correspond to the four client lamp layouts. Action 707 has the lamp animation. Each lamp now pulses independently, including after relighting. The 7.2-second interval estimates the observed 7–8 second spacing. Existing damage per lamp stays unchanged.
- **Claviger.** Void Fire II (855) starts at 542, 558 and 574 seconds in the historical run with different targets. The client supplies a three-second cast, 25-yalm range and 15-second recast. The 16-second opening and repeat schedule and random player selection approximate the observed behavior. Exact targeting and damage remain unconfirmed.

## Reproduce

Run from the workspace root with the local XML and client paths. The evidence check verifies movie parameters, selected scene masks, Galvanth results and client action and model data. The Sapphire suite exercises the scripts and encounters separately.

```powershell
python -B tools/oldcap_test.py devdocs/oldcap
python -B tools/oldcap_tcp.py
python -B server/Sapphire/tests/xiv_offline/checkDutyEvidence.py "$HOME/Downloads/packet_caps_censored/3.3_3.35" F:/client3.3/game/sqpack
python -B server/Sapphire/tests/xiv_offline/generateCameraScenes.py F:/client3.3/game/sqpack --check
python -B server/Sapphire/tests/xiv_offline/generateCameraScenes.py F:/client3.3/game/sqpack --notifications --check
```
