# Stone Vigil normal

Duty 11 uses territory 168 and layout `r1d1`. The [2018 run](https://www.youtube.com/watch?v=6f4bNWqqks8) shows the sequence and player cues. The local 3.3 layout, action rows and animation timelines determine which actors and effects the server can request. The recording comes from a later client. Fight cadence, HP thresholds, movement speeds, durations of hazards and damage tuning remain estimates.

## Route

The three pack definitions own 20, 18 and 12 ordinary actors. Ten have a server path and need movement enabled. Compare the definitions with the four `LVD_BNPC_*` groups in `data/bnpcs/r1d1/r1d1.json`. Both window groups are separate from these packs. A living party member entering a range triggers it once per instance. The last three wyvern ranges are rotated a quarter turn.

| Section | EventRange | Layouts | Behavior |
|---|---|---|---|
| Before Chudo-Yudo | 4240064 | 4240190 | Blazing Trail |
| Before Chudo-Yudo | 4240075 | 4240192 | Blazing Trail |
| Before Koshchei | 4240078 | 4240197 | Blazing Trail |
| Before Koshchei | 4240080 | 4240201 | Blazing Trail |
| Before Koshchei | 4240100 | 4004499, 4005249, 4005250 | [Three Ice Sprites](https://www.youtube.com/watch?v=6f4bNWqqks8&t=532s) |
| After Koshchei | 4240136 | 4002759, 4002764, 4002766 | Ice Sprites |
| After Koshchei | 4240137 | 4002767, 4002769, 4240155 | Ice Sprites |

Use the wyvern's layout heading for the corridor wind-up (1030). Koshchei has a separate instant Blazing Trail (1021). All nine Ice Sprites use the skill profile for base 1465.

## Boss cues

* [Chudo-Yudo at 5:33](https://www.youtube.com/watch?v=6f4bNWqqks8&t=333s) runs to the edge, turns inward and uses Swinge in succession. Action 903 has a 2.5 second cast and no ground omen in 3.3. Check that the boss holds its facing during both casts below half health and resumes chasing afterward.
* [Koshchei at 10:56](https://www.youtube.com/watch?v=6f4bNWqqks8&t=656s) has three visible Berthas before combat. Each EObj handles interaction while an instance-owned BNpc supplies model 518. Message 1582 announces a single visitor. Firing the matching gun interrupts Snowfall (1028). The shot (1344, timeline 1711) targets the visitor. Its impact is at frame 22 and retreat (1827) runs for 135 frames. Check for a clean departure without a corpse. The guns should remain after victory.
* [Typhoon at 11:50](https://www.youtube.com/watch?v=6f4bNWqqks8&t=710s) moves across the room. Koshchei summons it with 1019 and layout 4257042 moves and pulses 1020. Check the visible vortex against the damaging area.
* [Isgebind around 23:00](https://www.youtube.com/watch?v=6f4bNWqqks8&t=1380s) uses aerial volleys and lingering ice. Check the direction of the 1026 warning (omen 24), then the landing and the exit.

| EObj | Cannon layout | Visitor layout |
|---|---|---|
| 2001884 | 4248984 | 4240177 |
| 2001885 | 4248991 | 4240179 |
| 2001886 | 4248994 | 4240180 |

The first cannon and third visitor had mirrored headings in the server layout. The gun should point away from the interactable handle and through its own window. The visitor should face back into that window at spawn. Use `atan2(target.x - source.x, target.z - source.z)` to check the bearing. Reflecting the exported yaw across the east-west axis preserves the authored angle while correcting the sign of its north-south component. After the 16-bit direction conversion, the first gun's error relative to its target falls from 48.33° to 4.74° and the third visitor's from 45.35° to 0.91°. The test checks both ends of all three lanes before Snowfall can change the facing.

## Timing and checks

For skills missing capture medians, follow the 3.3 Action timeline into `chara/action/mon_sp` and convert the TMB impact frame at 30 fps to the nearest millisecond. Touchdown retains its landing effect at frame 46. See `src/world/Action/NpcTiming.h` and `tests/xiv_offline/testEnemySkills.py` in Sapphire.

Run `python -B server/Sapphire/tests/xiv_offline/testEnemySkills.py` from the workspace. The isolated Sapphire route tests in `EncounterTests.cpp` also exercise the seven triggers, cast direction and recovery, each cannon lane, overlapping HP thresholds, retreat, wipes and progression. Packet and server tests cannot establish the final appearance of client effects.

## Isolated 3.3 client verification, 2026-12-27

The [test setup](isolated-client.md) used a fresh GM character, damage immunity, position changes and controlled HP thresholds. This checked interaction and presentation. It did not measure level-synced balance or the timing of a continuous pull. The following image names refer to local files in `build/vigil-check`.

| Check | Observation | Evidence |
|---|---|---|
| Window ambushes | Three Ice Sprites appeared at each of the three triggers. Returning to the first after clearing it did not spawn another pack. | `visual-window-before.png`, `visual-window-after.png`, `visual-window-two.png`, `visual-window-three.png` |
| Chudo-Yudo | The boss faced back into the room for Swinge. The cast bar appeared without a ground cone, consistent with omen 0. | `visual-swinge.png` |
| Koshchei | All three Berthas appeared before combat and fired from their respective handles. The first and third shots interrupted an active Snowfall. Typhoon moved and applied Windburn. | `visual-bertha.png`, `visual-shot1-close.png`, `visual-shot2.png`, `visual-shot3.png`, `visual-isgebind1.png` |
| Progression | The Strongroom Gate opened. Duty Complete appeared, followed by the coffer and exit. Leaving returned the character to Gridania. | `visual-gate-open.png`, `visual-clear.png`, `visual-exit.png`, `visual-gridania.png` |

### Cauterize

The original cast packet, damage and Frostbite passed server checks while the warning and flyby were invisible (`burst-flight2.png`). With the boss untargetable, a direct cast from the ground showed both. A repeat cast from the same spot showed neither (`burst-direct.png` and `burst-direct2.png`). Takeoff 565 and flyby 1026 both leave the model hidden.

On each approach, set heading, warp to the lane origin and play timeline 4610 (`warp/warp_end`) before the existing 500 ms wait. The isolated test module sent the warp and timeline on the running instance. Both perpendicular passes showed blue lanes before impact, then the boss returned to ground combat (`burst-pass1.png`, `burst-pass2.png`, `visual-recovered.png`). The compiled simulation checks the setup time and heading on each pass. To check for a missing timeline, repeat the visual test after takeoff and again after the first flyby.

### Lingering ice

The client showed impact spikes and applied Frostbite while the 30-second patch was invisible. The 3.3 Status sheet identifies effect 127 (`hyouketu0f`) as the loop on Deep Freeze (487). Sending 127 as a standalone area object failed at both tested scales and heights. The same effect stayed visible on an invisible character model. The local 3.3 captures contained 36 area creates for player fields and no matching Stone Vigil sequence. This is a client-tested reconstruction. The original retail packet is unconfirmed.

The server still owns one area per resolved cast. For each viewer, `IsgebindIce` uses that area's unique ID for an untargetable visual based on helper 4270034. BNpcBase 487 supplies the 5× scale and model 669 provides the invisible body. The separate Status row 487 exists only in the visual packet. Players still get Frostbite (268) within five yalms. Reappearing patches receive the remaining duration. Leaving range, expiry and encounter cleanup release the viewer's actor slot.

The comparison in `visual-size5.png` overlays the five-yalm cast circle. The crystal edges are irregular. The following checks used the rebuilt server and a test module that controlled the encounter without supplying replacement graphics.

| Test | Result | Local screenshots |
|---|---|---|
| Ground Sheet of Ice (1023) | Casts centered at (−4, −247) and (4, −247) stayed in place after movement. Their visuals disappeared separately on the first update after each 30-second deadline. | `visual-both.png`, `visual-onlyone.png`, `visual-expired.png` |
| Aerial Sheet of Ice (1024) | Both volleys produced patches. Ground and aerial ice persisted through Cauterize. Recreating the viewer's visual kept its original expiry. | `visual-aerial.png`, `visual-rejoinice.png`, `visual-aerialafter.png` |
| End of combat | Killing Isgebind removed both remaining patches on the next update. | `visual-beforeclear.png`, `visual-afterclear.png` |
