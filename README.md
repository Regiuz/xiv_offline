# XIV Offline

Run **XIV_OFFLINE.exe** in this folder on Windows. The launcher defaults to the 3.3 installation at `F:\client3.3`. Select the parent of `game` in Options to use a different installation. The launcher checks the base version and expansion folder. It deliberately ignores the older expansion text marker.

**Optional client executable:** In **Options → Client executable**, choose a trusted local `.exe` to launch instead of `ffxiv_dx11.exe` or `ffxiv.exe`. **Reset** restores automatic selection using your previous Graphics setting. The override is saved as `clientexe` in `local/settings.txt`. It changes only the program launched: game data, navigation and the working directory still come from the selected installation's `game` folder. Changing the executable alone does not require rebuilding navigation.

## Playing

1. Use **Options** for language, DirectX, opening behavior and the game folder. Choose experience rates and rewards under **Rules**. Changes apply to the next game session.
2. With the game closed, choose **Options → Build navigation**. The first run can take a while. Wait for navigation verification to finish. Until then, Home shows **Set up** instead of **Play**.
3. Click Play. The launcher shows progress while it prepares the database, signs in through the API, starts the lobby and loads XIVOffline. On first use it also creates an isolated MariaDB data directory and a local Sapphire account.
4. Before opening the game, the launcher waits for the world to finish loading, verifies that each service owns its port, checks the API session and character list, and requires a keepalive reply from both the world and lobby. A failed response triggers a retry. If the checks still fail, the game stays closed and the status bar identifies the service. Choose Start on the title screen to reach character selection.
5. Closing the game ends the session. Allow the status bar to return to Ready before relaunching. Closing the launcher alone leaves the session manager responsible for cleanup after the game exits.

While the launcher is idle no services are needed. During character selection MariaDB, the API, lobby and world listen on loopback. The world stays in memory until the game exits. Its simulation sleeps on a condition variable when the session list is empty. The network listener stays available for reentry. A dropped connection can take about 20 seconds to expire.

The launcher prefers ports 44990 for MariaDB, 44991 for the API, 44992 for the world and 54994 for the lobby. All four services listen on `127.0.0.1`. If a port is unavailable, the launcher tries 44995 through 45004, then asks Windows for a free port. It passes the selected lobby port to the game.

If startup times out, open **System → Open folder** and check the last attempt in `session.log`. It lists the selected ports and process IDs. The launcher waits up to 60 seconds for each service to listen on its assigned port. The timeout message names the service and its log. A timeout alone does not establish that a firewall blocked a connection.

Each game service check opens a short connection that appears in `local/lobby.out` or `local/server.out`. Use the probe source ports recorded in `local/session.log` to distinguish these checks from the game connection. After clicking Start, look for a second connection and `ReqCharList` in the lobby log.

## Living world

Open **Rules ? Living world** or follow **Living world rules** from Options. Choose a population preset or enter separate town and field limits from 0 to 7. Both start at 5. Zero turns visitors off in that kind of area. Existing installations inherit the previous population setting in both areas.

**Greetings** enables occasional waves and short Say conversations. It starts off. The interval applies to the start of each exchange across all nearby visitors. **Quest routes** and **Duty entrance trips** control local errands and gatherings outside dungeons. **Level progression** pauses future level gains while preserving earned levels.

Visitors have individual schedules, preferred activities and familiar travelling companions. Look for shoppers around market boards and summoning bells, adventurers resting near aetherytes, or crafters working by merchants. Crafting, gathering and harp motions are visual. They don't create items or play live music. Visitors use the local navigation mesh, travel by chocobo on longer outdoor trips from level 20 and stay out of private areas.

Field adventurers start hunts against unclaimed monsters and stay out of private encounters. They keep fighting when you select or attack their target. Contribute to the fight to earn normal kill rewards and progress eligible quest objectives, even if a visitor lands the final blow. Selecting a monster alone gives no credit.

**Join FATEs** lets visitors travel towards nearby active FATEs and participate independently. **Hunt in groups** lets them team up in groups of up to four. Visitors may dodge, retreat, use a potion or stop to heal or raise someone nearby. Use `!vparty raise` to accept a raise. Turning off **Fight monsters** disables field combat, combat assistance and combat errands.

The roster contains 256 identities. The [roster file](server/Sapphire/data/xiv_offline/adventurers.json) defines the first 64 and can override any generated slot from 65 to 256. Keep slot numbers stable. A visitor gains one level per 12 journeys and can advance from a class to a job at level 30. The [company roster](server/Sapphire/data/xiv_offline/companies.json) defines six shared Free Companies. Examine a visitor or matched duty guest to see their company and personal Grand Company rank.

Each Free Company's `members` list uses the same slot numbers as the adventurer roster. The first member is the master. Leave a slot out of every list for no membership. Keep each company key stable when renaming it. Use tags of up to five bytes and names of up to 21 bytes.

Personal Grand Companies are independent of Free Company membership. By default adventurers enlist at a starting level of 20 or higher. In `enlistments` you can set a slot explicitly with `{"slot": 42, "gc": 2, "rank": 3}`. Company numbers 1 through 3 stand for Maelstrom, Order of the Twin Adder and Immortal Flames. Use ranks 1 through 9 or set both values to zero to leave the character unaffiliated. Rebuild and restart the server after editing the source data.

The server reads old journey files and saves each character's visitor history in `local/party/<character ID>.journeys`. Keep a backup before downgrading. Nearby visitors use real local routes. Away from the player, previously encountered visitors make abstract trips and follow ARR story prerequisites, with up to six trips processed when you return. They never run private scenes or earn rewards for you. The simulation does not keep the server awake.

## Free Companies

The first member of each simulated company is its master, the next two are officers, and the rest are members. WISP favours exploration, PINE dungeons, RILL crafting, DUSK hunting, LARK mentoring and COVE general activities. Company members can greet each other, team up and help one another in the field. Schedules use UTC. Try `!fc info WISP` or `!fc history WISP`. History keeps up to 24 recent activities per observer.

To found a company, reach level 25 and join a Grand Company. Outside a duty, use `!fc create STAR Evening Star` to open a petition. Summon three saved party companions and use `!fc sign First Last` once for each, substituting their actual names. Matched visitors are ineligible. Check `!fc status`, then use `!fc submit 15000` to pay the registration fee. Each saved companion's membership follows its roster slot. Real players must accept an invitation themselves. Native registrar and company windows are experimental.

| Command | Description |
|---|---|
| `!fc info <TAG>` | Show a simulated company's focus, leaders and active hours. |
| `!fc history <TAG>` | Show recently observed meetings, hunts and duties. |
| `!fc create <TAG> <Name>` | Start a petition to create a free company. |
| `!fc sign <First Last>` | Ask a summoned saved companion to sign. |
| `!fc submit 15000` | Submit a petition. Requires 3 signatures and 15,000 gil. |
| `!fc status` | Show your company's status, member count, and credits. |
| `!fc members` | List members of your company. |
| `!fc invite <First Last>` | Invite a companion to your company. |
| `!fc kick <First Last>` | (Master only) Remove a member. |
| `!fc name <Name>` or `!fc tag <TAG>` | Change your company name or tag as master. |
| `!fc leave confirm` | Leave your current company. |
| `!fc cancel confirm` | Cancel a pending petition. |
| `!fc disband confirm` | (Master only) Disband your company. |

## World rules

Use the minus and plus buttons or the up and down arrow keys to change a multiplier by 0.25×. Type an exact value from 0 to 20 with up to two decimals, such as `1.25` or `1,25`. Press Enter or leave the field to save. Escape cancels the edit. When upgrading, battle leves inherit your previous quest EXP and gil rates. FATE rewards start at 1?.

| Rule | Effect |
|---|---|
| Experience | Set independent rates for quest rewards, monster kills, map discovery and completion, hunting log entries and ranks, FATEs and repeatable battle leves. |
| Gathering / Crafting | These rates apply to successful `!gather` and `!craft` actions. Fishing is not supported yet. Quests, kills, exploration and the hunting log use their own rates regardless of the active job. |
| Quest gil and battle leve gil | Scale each source separately. Quests without a gil reward still give zero. |
| FATE gil and seals | Scale the gil and company seals earned for your participation rank. Seals still require Grand Company membership. |
| Gil per kill | Add 0–9,999 gil per credited monster kill. The default is zero. |
| Loot rolls per kill | Roll the monster's matching Sapphire loot table 0–10 times per kill. The default is one. Monsters without a matching table drop no items. Dungeon treasure rolls separately. |

**Era default**, **Relaxed** and **Fast** set the six rates in the Experience column to 1×, 2× and 5× respectively. **Reset all rules** also restores gathering, crafting, currency, loot and Living world defaults. Rewards round down to whole numbers. A zero rate disables the corresponding reward.

## Shroud progression

The Gridania class routes include Lancer, Archer and Conjurer battles through level 30. The job introductions award the Dragoon, Bard and White Mage soul crystals. Keep space for quest rewards. Sapphire checks bag, Armoury Chest and crystal capacity before granting EXP or marking the quest complete.

For **Leves of Bentbranch**, talk to Tierney and accept **Too Close to Home** from her battlecraft list. If the trial is already in your journal, continue from there. Travel northwest to **Central Shroud (X 18.8, Y 19.3)** on a level 10 or higher combat class. Within 40 yalms of the site and out of combat, open **Journal → Levequests → Too Close to Home → Initiate**. Pick a difficulty from +0 to +4. You can lower it during the hunt.

Defeat three Anole Stalkers within 20 minutes. Dodge Frost Breath and pursue the last wounded Stalker. Companion kills count. Use the return prompt or walk back to Tierney. Collect the leve reward first, then select your **Leves of Bentbranch** quest reward. If you cancel the second window, talking to Tierney resumes that choice.

Use `!leve` for directions, progress and remaining time. `!leve 546` starts the accepted trial at base difficulty near the site. Retiring with `!leve cancel`, timing out or disconnecting preserves the trial kills. Select **Initiate** to resume. Abandoning the trial in the journal clears its progress.

The journal holds 16 levequests per character. The first offer grants three allowances. You gain three more at midnight and noon UTC, including while offline, up to 100. Accepting **Too Close to Home**, accepting a repeatable leve or retrying a failed repeatable costs one allowance. Initiating an accepted leve costs nothing extra. Abandoning a leve removes it without a refund.

Finish **Simply the Hest** in any starting region to open **Basic Training — Enemy Parties** in Duty Finder. Clear each guildhest to unlock the next one through **Flicking Sticks and Taking Names**. The first eight cover levels 10, 15, 20 and 25. Returning characters recover their next unlock on login.

After turning in the trial, speak to **Tierney** again at Bentbranch Meadows on a level 10 or higher combat class. Choose **Battlecraft Leves**, select **Going Green** or **Infestation Cessation**, and click **Accept**. You can accept both hunts before leaving. Open **Journal → Levequests** at the site and choose **Initiate**. Tierney's battlecraft hunts are the only repeatable offers currently implemented.

Stay within 60 yalms and finish in 20 minutes. The final defeat awards EXP and gil. Leaving the area, dying, logging out or using `!leve cancel` ends a running hunt and leaves it available for retry. The optional shortcuts `!leve 537` and `!leve 538` give directions from afar and accept or retry the hunt at the site.

Four boss FATEs rotate in each of East, South and North Shroud. Each area allows two active at a time. Encounter waves, timings and reward amounts are provisional.

## Gathering, crafting and gear

Use these commands while alive and out of combat, outside duties and events. The server handles single and batch requests from the 3.3 recipe log for supported normal-quality recipes. The server records completed recipes per character in `local/workshop`. The client may still disable quick synthesis if its crafting log is missing a check mark. Use the batch command below in that case. The synthesis minigame, native harvesting window and melding window are unfinished. Opening the gathering notebook can show nearby resources in chat.

| Command | Effect |
| --- | --- |
| `!frontline` | Queue solo on a level 50+ combat job after joining a Grand Company. In the four-minute offline Secure simulation, hold a point for four seconds, then switch points. Two, three or four captures pay 300, 450 or 600 Wolf Marks respectively. Secure returns you to your starting location about 10 seconds after the payout. |
| `!cactpot buy` | After Scratch It Rich, talk to the Mini Cactpot Broker in the Gold Saucer to play in the native window. This command uses the same tickets. The three daily tickets cost 100, 200 and 300 MGP and reset at 15:00 UTC. |
| Jumbo Cactpot | After Hitting the Cactpot, visit the Jumbo Cactpot Broker in the Gold Saucer to buy one four-digit ticket for 100 MGP per week. Drawings take place on Saturdays at 19:00 UTC. The public countdown starts one minute earlier in the Gold Saucer. The last digit is revealed first. Choose **View past results** at the broker to see the latest 20 jackpot winners. Match the last digits to win. Collect your prize at the Cactpot Cashier before the next drawing for a payout, with a 10% bonus in the first hour. |
| `!cactpot` | Show the current board. Use `!cactpot pick 5` to reveal a cell numbered 1-9 in reading order. Make three picks, then use `!cactpot line 1` with a row (1-3), column (4-6) or diagonal (7-8). |
| `!gather` | With a miner or botanist tool equipped, find the nearest supported point in the Shroud, Thanalan or La Noscea. At the point, list items and required levels. |
| `!gather 5106` | Mine copper ore at Hammerlea (26.6, 25.6) or Spineless Basin (19.1, 25.6). |
| `!gather 5599` | Gather grade 1 carbonized matter at level 20 as a miner at Three-malm Bend (15.6, 9.9) or a botanist at Skull Valley (27.1, 24.0). |
| `!gather 5380` | Collect one maple log at the Central Shroud logging point as a level 3 or higher botanist. A point recovers a minute after four successful strikes. |
| `!recipes 2` | Browse a page of available recipes for your current crafting class. Use `!craft` for the first page. |
| `!craft 1008` | As a carpenter, make one maple lumber from three normal-quality maple logs and one wind shard. Basic recipes through level 50 use normal-quality materials and give normal-quality results. |
| `!craft 1008 5` | Queue five crafts after completing the recipe once and reaching level 10 on a crafting class. Eligible recipes allow 1 to 99 crafts. Moving, changing class or running out of materials stops the batch. |
| `!cancelcraft` | Stop a batch and keep finished items. |
| `!repair self` | Use dark matter for eligible equipped items. The corresponding crafting class must be unlocked and within ten levels of the gear requirement. |
| `!repair` | Quote the gil cost of repairing all equipped gear. Confirm with `!repair all`. A knockout costs one percent durability. |
| `!meld 0 5604` | Meld materia item 5604 from your bags into a free socket in equipped slot 0 (main hand). Slots run from 0 to 12. Complete Waking the Spirit first. The repair class must reach the equipment level. Each guaranteed meld consumes one materia and one fragment of carbonized matter of the same or higher grade. Advanced melding is still unavailable. |

## Party

You start each session solo. In **Say**, type `!vparty call` to summon all companions, including reserves, or use `!vparty light` or `!vparty full` for a saved lineup. Use `!vparty list` to see slots and `!vparty help` for all commands. If you have no companions yet, the login message directs you to the launcher's **Party** page.

Open **Party** before or during play. After creating a character in the game, click **Refresh characters** to load the new character and party lineup. During play the running session reads the list from its database. You can reopen the launcher while playing. Refresh keeps the selected character and companion slot when they still exist.

Choose the character whose roster you want to edit. Select **Add companion**, enter a unique name, pick a race and job from the dropdowns, and click **Create companion**. Repeat to fill up to seven slots alongside your character. The client still handles character selection.

Sapphire checks for saved changes every half second while your character is in the world. Tactics and spacing update in place. Name, race and job edits refresh the companion's appearance. **To reserve** dismisses a companion and **Rejoin party** calls them. Editing another slot leaves in-game calls and dismissals alone. Changes for other characters load when they enter the world. The usual restrictions for private areas, cities and parties with other players still apply.

All six 3.3 races and all 22 combat classes and jobs are available immediately. Your character's job unlocks and soul crystals don't restrict companions. Names take 2–20 English letters and may include single spaces, apostrophes or hyphens between letters.

Select an existing member to edit their name, race or job and click **Save changes**. **To reserve** and **Rejoin party** save the current edits and update your party during play. Original three-slot lineups are also available to call manually.

Companions always match your current job's effective level, including duty and FATE caps. Leveling up, switching jobs or leaving a level sync refreshes their stats and equipment in place. Reserves use your current level when called. Only your character earns EXP. Older companion progress files are left untouched and ignored.

Blue icons indicate tanks, green icons indicate healers and rose icons indicate DPS. The job picker shows the default role for each job. The roster, gear view and lineups reflect any role overrides you set in **Tactics**. The roster counts active companions and excludes your player character.

In cities, companions wait at the district's main aetheryte plaza. Districts without a main crystal use the nearest local aethernet shard or, if none is available, your zone entry point. Companions stay outside inns, private residences and solo story areas. Use `!vparty list` to see who is waiting. Called members automatically rejoin you in the field and in party duties.

Companions use the first clan and a preset appearance for each race. Sapphire calculates stats from clan, job, effective level and equipped items. Monsters engaged with you can target companions, hit them with area attacks and knock them out. Damage and healing generate enmity through Sapphire's player combat system. Duty eligibility and completion depend on Sapphire content.

### Gridania through Ifrit

After clearing Copperbell Mines, return to Ul'dah for the solo battle in **Into a Copper Hell**. Continue through the Scions and Camp Drybone quests. During **Lord of the Inferno**, interact with the destination and protect the Flame Sergeant through the ambush. If you fail, the quest remains at the battle step.

Speak to the captive Flame Sergeant after the battle to unlock **The Bowl of Embers**. A clear that advances the quest sends you back to Eastern Thanalan when you leave. Speak to Thancred, then return to the Waking Sands. Later clears use your normal return location.

### Grand Companies and mounts

After Ifrit, choose one of the three companies. Complete its recruitment battle and oath. FATE rewards include seals for your active company. Use `!company` to check your rank and balance, `!company promote` for the first three promotions, and `!company issuance` to buy your company's chocobo issuance for 200 seals. Turn it in during **My Little Chocobo**. The offline exchange currently covers the issuance and promotions through corporal. Later ranks, officer missions and full quartermaster inventories are pending.

### Duty Finder

Advance the main story to the dungeon objective, then open Duty Finder on the same character. The server checks the unlock, your combat job, level, equipment and the companions you have called. Accept the invitation within 45 seconds. Declining leaves your party unchanged.

For a temporary party, type `!vparty match` in Say while solo and queue normally for a single-party duty with fixed roles. Visitors you helped or travelled with have priority. They join when you accept and leave on exit. Your saved lineup, companion inventories and loot stay separate. Withdrawing leaves matching enabled for a retry. Type `!vparty match off` to cancel. Undersized queues and parties you call manually work as before.

| Duty | Minimum level | Synced cap |
| --- | ---: | ---: |
| Sastasha | 15 | 18 |
| The Tam-Tara Deepcroft | 16 | 19 |
| Copperbell Mines | 17 | 20 |
| The Bowl of Embers | 20 | 22 |
| The Thousand Maws of Toto-Rak | 24 | 27 |
| Haukke Manor | 28 | 31 |
| Brayflox’s Longstop | 32 | 34 |
| The Navel | 34 | 36 |

These are light parties. Your job fills one of the four places. Sapphire prioritizes called companions from your preferred light party, then fills missing roles from other called slots until the group has one tank, one healer and two damage dealers. A tactics override does not change a job's role. Use `!vparty dismiss <slot>` before registering to leave someone out. Extra called companions wait outside and rejoin on exit. Membership changes from the launcher resume after leaving.

For a smaller group or a solo run, select **Undersized Party**. This relaxes the party size and role checks. This implementation keeps the level requirement and sync cap. If the client blocks registration for a large party, dismiss the extra slots before registering.

During a knockout, use `!vparty raise` to accept a companion's resurrection offer. A wipe restores the lineup admitted to the duty at your entrance or checkpoint. Reserve changes take effect after exit. Leaving early grants no clear. The first clear advances the matching quest objective and awards the configured first-clear EXP and gil. Returning characters recover unlocks and clears from their quest progress.

These duties use encounter timelines. The routes after Ifrit include timed objectives, rescue targets and boss reinforcements. Some mechanics and timings are approximate. See the [Sapphire duty notes](server/Sapphire/docs/duties.md) for the client mappings, mechanics and test coverage.

### Copperbell boss testing

Enter Copperbell Mines through Duty Finder with your usual party. Once the duty starts, type `!boss` in Say before pulling the first group. You and your companions will move to Gyges's entrance.

| Say command | Start at |
| --- | --- |
| `!boss 1` or `!boss kottos` | Kottos and the opening waves |
| `!boss 2` or `!boss ire` | Ichorous Ire, with the first pinch of firesand |
| `!boss`, `!boss 3` or `!boss gyges` | Gyges the Great |

Use `!boss list` to see the choices. Each fresh run allows one jump. Wipes return the party to the selected checkpoint until you reach a later one. Skipped bosses give no EXP or treasure. Kills, loot and duty completion still count for your character.

### Dungeon treasure

Defeat the encounter, approach the treasure coffer and interact with it. Opening the coffer starts its own five-minute timer. Choose **Need**, **Greed** or **Pass** in the Loot window. The chat commands below act on the first pending item. Use `!loot list` to check that item and the number waiting.

**Leaving a roll unanswered differs from passing.** Explicit Need and Greed rolls take priority. At expiry, if all companions pass, the remaining eligible player receives the item. Passing explicitly removes that chance. A full inventory or an already-owned unique item can prevent receipt. Resolve your rolls before leaving the duty.

The six dungeons from Sastasha through Brayflox use 21 encounter rewards. Their route files bind each reward to a treasure layout in the installed 3.3 client. Each coffer uses the equipment list for its encounter. The underlying sources span multiple patches. The server retains one equal-weight roll per coffer, and exact 3.3 probabilities remain unverified. Where the map has two adjacent coffer positions and the route has one reward, only one coffer appears. Side coffers without a configured reward remain inactive.

| Command | Result |
| --- | --- |
| `!loot need` | Roll for equipment your current job can use. The highest Need roll wins. |
| `!loot greed` | Take the item if no companion needs it. |
| `!loot pass` | Let eligible companions roll. The item is discarded if nobody needs it. |

Called duty companions roll Need for eligible upgrades, save winnings in their gear bags and equip them automatically unless you pinned another item. Open the party Gear tab to review or change the selection.

### Companion equipment

Open **Party**, select a companion and choose **Gear**. The first world startup caches the item catalogue from your 3.3 client. After that the tab works while the world is asleep. Before a companion's first call it previews the set they will receive. Save changes to the job or race on **Profile** before editing gear.

Select an equipment slot to see its spare items, or choose **All items** to browse the whole bag. Select a piece to see its item number, level and attributes. Choose **Equip** to wear it and keep it through future upgrades. To choose a ring for the second hand, select **Ring 2** first. **Keep item** locks the current piece. An asterisk marks a saved choice. **Auto slot** releases one choice and **Auto all** releases every choice for the current job.

Gear buttons save immediately. **Pending** means the world has yet to apply your saved choices. A called companion updates outside combat and casting. Reserve companions apply changes on their next call. The tab also picks up changes made in chat.

Each companion has a separate gear bag saved in `local/party/<character ID>-<zero-based slot>.gear`. Calling an existing companion creates their first set automatically. The set includes armor, a belt, accessories, two rings, a weapon, a shield when compatible and a soul crystal for jobs that use one. The three expansion jobs use their level 30 starting weapons with reduced stats below level 30.

Every five effective levels, companions receive automatic upgrades from the normal-quality combat gear in the 3.3 item data. Old pieces stay in their own bag. This costs no gil and takes nothing from your bags or loot. Equipment choices are saved per job. Level sync temporarily replaces pieces above the cap and restores them when eligible. Change equipment outside combat while the companion is called.

### Tactics

Select a companion and open **Tactics**. New companions start with editable gambits for their role. **Auto** uses the job's typical role. Changing jobs or roles updates the default gambits and preserves custom ones. Click **Role defaults** to replace the current draft with the selected role's gambits. Click **Save changes** to apply your edits.

| Role | Default gambits in priority order |
|---|---|
| Tank | Guard the leader below 60% HP when ready, otherwise pick up loose enemies and maintain enmity. |
| Damage | Auto-attack an enemy below 25% HP first. Otherwise guard the leader below 35% HP when ready, then auto-attack the party target. |
| Healer | Heal the party member with the lowest HP percentage below 70%, including between fights. Otherwise attack during combat. |

Tanks pick up engaged enemies one at a time, prioritizing those attacking healers. Two tanks can split a pull. They avoid competing with another active tank, including you, and reinforce their weakest enmity lead once the group is under control. A tank can take over if the other tank falls or a duty mechanic holds them captive.

Tanks use Provoke when available to recover lost enmity. At range they can use Shield Lob, Tomahawk or Unmend according to their job, synced level and cooldowns. A level 15 Gladiator can use Shield Lob in Sastasha.

Gambits can check the companion's MP, a dispellable debuff on the companion, enemy casting, three or more engaged enemies, or a priority duty target. Melee companions use the next skill's flank or rear bonus when choosing reachable positions. Avoiding an incoming attack takes priority.

The first matching usable gambit wins. **Outside of combat** allows that row to run between fights as well as during combat. Unchecked rows and the role's fallback behavior only run during combat. Companions share your combat state while following. Attacks require a living enemy already engaged with you. Heals and guards work without an enemy target. Companions waiting in town or outside a private area do not act.

**Auto-attack party target** follows your selected, engaged enemy. Switching targets preserves the attack timer. Selecting a neutral enemy, losing your target or leaving combat stops automatic attacks. Physical jobs time swings by weapon delay independently of their skills.

Both attack gambits select job actions using synced level, available resources, recasts, combo progress and active effects. Jobs with supported area attacks can switch to them when the attack would hit at least three engaged enemies, including your target. Advanced job mechanics such as pet commands and mudras are still incomplete.

**Positioning** uses the zone navmesh. When a tank holds enmity it tries to take the opposite side of the enemy from you. Leave it room to circle. Companions can interrupt casts to escape overlapping circles, cones and line attacks. They still take damage if they cannot reach safety before the hit. Instant attacks and mechanics without a known cast area give them no warning.

**Guard leader** absorbs part of one hit within five seconds and has a ten-second cooldown.

**Party HP** checks the lowest HP percentage among living allies in healing range and line of sight, including the healer. **Heal lowest HP** targets that ally. If at least two allies are below 70% and the lowest is within the area, the healer can cast Medica, Succor or Helios when their job, effective level and MP allow it. **Heal leader** remains available for a dedicated leader heal. Ordinary healing cannot revive a fallen companion.

**Resurrection** is automatic for healer-role companions with a healing gambit. Enable **Outside of combat** on a healing row for recovery between pulls. Conjurers and White Mages learn Raise at 12 and can cast it in combat at 28. Astrologians learn Ascend at 12 and can cast it in combat at 20. Arcanists, Scholars and Summoners learn Resurrection at 22. Companions accept immediately. If you fall, use `!vparty raise` within 60 seconds of the offer to get back up in place. Returning to your home point cancels the offer.

**Follow spacing** controls how tightly a companion follows you. **Target range** sets the preferred distance from the edge of the enemy's hitbox. Close aims for 1.8 yalms. Mid and Max aim for 2.6 and 3.5 yalms for melee jobs or 14 and 26.5 yalms for ranged jobs. Companions move closer when terrain, line of sight or action range requires it.

In the field and in party duties, a companion who falls more than 30 yalms behind teleports to safe ground near you, even during combat. Nearby companions keep their positions. Companions waiting in town stay at their meeting point.

When you ride your Company Chocobo in the field, active companions ride their own chocobos and dismount with you. Companions called along the way arrive mounted. Attacks and support actions pause while riding.

### Preferred parties

Open **Party → Lineups** and select up to three companions for Light and up to seven for Full. Your character takes the remaining place. Choices save immediately for the selected character. Both columns can include the same companion. Preferences follow slots, so replacing a companion in a selected slot changes that lineup too. Clear a column to restore automatic duty selection.

Use **Say** to switch outside combat, events and duties. Calling a saved party dismisses companions outside that lineup. Duty Finder prioritizes eligible called slots from the matching column. It never summons a reserve you left at home.

### In-game companion controls

Type these commands in **Say** chat. The server handles them privately. Slot numbers match the launcher, even after other companions leave.

| Command | Effect |
|---|---|
| `!vparty` or `!vparty list` | List your companions, their slot numbers and their current status. |
| `!vparty switch` | Toggle between two distinct saved lineups. If your current group matches neither, choose a lineup explicitly. |
| `!vparty switch light` / `!vparty switch full` | Switch to a saved lineup. The shortcuts `!vparty light` and `!vparty full` and the existing `call light` and `call full` commands also work. |
| `!vparty save light` / `!vparty save full` | Save your current companions in the selected column. |
| `!vparty call` | Bring in all eligible companions, including reserves. |
| `!vparty dismiss` | Send all companions home and continue solo. |
| `!vparty call 2` | Call the companion in slot 2. |
| `!vparty call Lyrielle Voss` | Call one companion by full name. |
| `!vparty dismiss 2` | Dismiss the companion in slot 2. |
| `!vparty dismiss Edric Valmont` | Dismiss one companion by full name. |
| `!vparty gear 2` | Inspect slot 2's equipment, item numbers and average item level. |
| `!vparty bag 2 1` | See the first page of spare gear for slot 2. Omit the page for page 1. |
| `!vparty equip 2 15` | Equip item #15 from that companion's inventory and keep it for this job. Append `2` for the second ring slot. |
| `!vparty equip 2 auto` | Clear all manual equipment choices for this job. |

Call and dismiss accept a slot from 1 to 7, a full name without quotes, or `all`. Names ignore capitalization. Omitting the target means everyone. You can put a command such as `/say !vparty call 2` or `/say !vparty dismiss all` in an in-game macro for a hotbar button. You can also use the party menu's kick action to dismiss one companion.

Calls and dismissals last until logout. Your launcher lineup returns at the next login. Saved Light and Full preferences persist until you edit them. Dismissed members keep their progress and earn no XP while absent. If you have joined a different party, leave it before calling companions.

## Local data

Keep the entire `local` folder together. It contains the private database, its credentials, launcher settings, party lineups and companion gear. Back it up with all services closed. The manager creates a database dump before pending Sapphire migrations. These dumps cover SQL data only. Do not share `local` or generated `server/Sapphire/bin/config/*.ini` files. The client also uses the standard FFXIV folder in Documents.

New characters created through XIV Offline use profile folders beginning with `FFXIV_CHR0040FF14`. The launcher checks existing profile names and companion files at startup. Sapphire allocates the next free ID above those and the saved offline characters. Existing characters keep their original IDs and folders, including any settings they already share with another installation.

### GM access

New offline characters have GM rank zero. Existing character ranks are preserved. Native GM operations, server debug commands and the condition dump require GM privileges. Gameplay commands such as `!vparty` and `!loot` remain available.

Close the game and let the local services stop. Open **System** in the launcher and choose **Refresh characters**. Under **GM access**, select the character, choose **Game Master** (rank 90) or **Player** (rank 0), then click **Apply**. The launcher checks the saved rank. You can view ranks during play. Changing the selection in System leaves your Party editor selection unchanged.

For command-line use, look up the character ID in `local/characters.tsv` and replace 12345 in the command below. Run one command from the project directory to enable rank 90 or restore rank zero for that offline character only.

~~~powershell
powershell -NoProfile -ExecutionPolicy Bypass -File launcher/session.ps1 -GmCharacterId 12345 -GmAccess Enable
powershell -NoProfile -ExecutionPolicy Bypass -File launcher/session.ps1 -GmCharacterId 12345 -GmAccess Disable
~~~

### Diagnostics

**System → Open console** follows `local/server.out` in a separate window. Offline debug and developer warning messages go to the server log. Party command replies remain in chat. **System → Open folder** shows the session history and individual service output. Sapphire writes more detail in `server/Sapphire/bin/log`. A partially initialized database is preserved on failure. Avoid removing it or running a second database process against it.

## Development

The Sapphire fork keeps XIV Offline code in [src/xiv_offline](server/Sapphire/src/xiv_offline). Its [CMake file](server/Sapphire/src/xiv_offline/CMakeLists.txt) assigns each source to the Sapphire target that uses it. The launcher includes `OfflineRoster.h` and `OfflineGear.h` from the same directory so both programs use the same save formats and equipment rules.

| Area | Files in `src/xiv_offline` |
|---|---|
| World startup, sleep and lobby wake-up | `OfflineSession`, `OfflineEvents`, `OfflineMode` |
| Character profile IDs | `OfflineCharacterId` |
| Companion behavior and progression | `OfflineParty`, `OfflineRoster` |
| Equipment and inventory | `CompanionGear`, `OfflineGear` |
| Movement and collision data | `CompanionNavigation`, `GroundMesh` |
| Reward multipliers | `OfflineRules` |

Keep feature logic in this directory. Sapphire's existing components call it when processing player events, chat, combat, rewards and service startup. Shared engine fixes remain in their original components.

The [XIV Offline repository](https://github.com/Regiuz/xiv_offline) pins [Sapphire](https://github.com/Regiuz/Sapphire) at `server/Sapphire`, RmlUi 6.1 at `deps/RmlUi`, and FreeType 2.13.3 at `deps/freetype`. On Windows, install Git, CMake 3.22 or newer, Ninja, MSVC x64 and the Windows SDK. Then build from PowerShell.

```powershell
git clone --recurse-submodules https://github.com/Regiuz/xiv_offline.git
Set-Location xiv_offline
.\build.cmd
```

On a plain clone, `build.cmd` initializes missing top-level submodules and their dependencies. It leaves existing checkouts in place. After pulling an update, run `git submodule update --init --recursive` to match the new pins.

**Missing `math.h` or `stdlib.h` in Recast**

These Universal CRT headers ship with the Windows SDK. In Visual Studio Installer, choose **Modify** for your Visual Studio or Build Tools installation. Select **Desktop development with C++** and verify that the MSVC x64/x86 build tools and a Windows 10 or 11 SDK are installed. Repair the SDK if its headers are missing.

Open a fresh **x64 Native Tools Command Prompt** in the project directory and run `build.cmd --check-toolchain`. This compiles a header check without downloading dependencies or building the game. If it passes, run `build.cmd` in that same prompt. When invoking Ninja or `cmake --build` directly, use the developer prompt for every build so the compiler inherits the SDK include paths.

To update a dependency, check out the desired published revision in its submodule, then stage that path in the parent repository and commit the new pin. For Sapphire development, switch to a branch in `server/Sapphire` before making changes. Push the server commit first, then run `git add server/Sapphire` from the project root and commit the new revision alongside any launcher changes.

For changes under `server/Sapphire`, follow Sapphire's [contribution guide](server/Sapphire/CONTRIBUTING.md), [formatter configuration](server/Sapphire/.clang-format) and [editor settings](server/Sapphire/.editorconfig). Match nearby code for naming, namespaces and use of shared helpers. Format new files in full and limit formatting in existing files to the changed sections. Run `git -C server/Sapphire diff --check` before testing.

Use `build.cmd` from the project directory with the game and launcher closed. The build uses CMake, Ninja, MSVC x64, Windows SDK, RmlUi 6.1 and FreeType 2.13.3. This launcher was tested with [Sapphire revision 049e342](https://github.com/Regiuz/Sapphire/commit/049e3422a450925e6c9567bda4d7d2178a049407) and its submodules. The launcher uses the native RmlUi Win32/OpenGL backend and Windows PowerShell 5.1 for process management.

The first build downloads the [portable MariaDB 11.4.14 Windows x64 ZIP](https://archive.mariadb.org/mariadb-11.4.14/winx64-packages/mariadb-11.4.14-winx64.zip) (about 93 MiB), verifies its SHA-256 checksum and installs the runtime under `runtime/mariadb`. Later builds reuse it offline. The launcher creates the private database under `local/database` on first use. See [Portable MariaDB](docs/portable-mariadb.md) for offline setup and recovery.

- `XIV_OFFLINE.exe --preview` renders UI snapshots into `build`, tests startup progress, rule inputs, presets, dropdowns and the party editor with temporary settings and a temporary lineup, then exits. The Gear tab test uses the equipment catalogue created on the first world startup.
- `XIV_OFFLINE.exe --play` invokes the same Play action as the button.
- `powershell.exe -NoProfile -File launcher/session.ps1 -Refresh` tests database setup and character refresh without starting the game. It requires the configured 3.3 client.

## Integration tests

Close the launcher and game, then run `test.cmd` to build and run the [Sapphire suites](server/Sapphire/tests/xiv_offline) and [launcher checks](tests/smoke.ps1). You need the configured 3.3 client and the `f1t1` and `f1f1` [navigation meshes](#navigation). The game stays closed.

The default build skips the `xiv_offline_tests` executable. Use `build.cmd --tests` to build it and `powershell.exe -NoProfile -File launcher/session.ps1 -Smoke` to rerun without rebuilding.

The runner uses the configured local database for startup, temporary reward rates and a synthetic party under `build`. After the runner exits, the launcher starts the regular services with your saved settings, checks readiness, character refresh, ID allocation and idle sleep, then shuts down. See `local/xiv_offline_tests.out` for suite results and `local/session.log` for service checks.

## Navigation

`build.cmd` builds the navigation exporter. For an existing configured build without `nav_export.exe`, run `cmake --build build/server --target nav_export` in the x64 developer prompt.

Select the client folder and choose **Options → Build navigation** with the game closed. The launcher lists the maps in the selected client, checks existing navigation, and generates only missing or invalid maps. Progress appears in Options and on Home. Setup uses a temporary folder under `build`, installs the three runtime files per map in `server/Sapphire/bin/navi`, and verifies the entire set without starting the database or game. If interrupted, retry to reuse completed maps. Closing the launcher does not stop the worker; reopen it to see progress.

Play (including `--play`) requires successful verification. `local/navigation.tsv` records the selected client, map count, file sizes and modification times for fast checks on subsequent launches. Changing the client or losing a file requires setup again. Use **Verify and repair** to recheck the actual map data. For failures, see `local/session.log`, `local/navigation.out` and `local/navigation.err`.

Companions use the territory's navmesh with their own Detour crowd. They steer around nearby monsters without pushing them. Sapphire checks the original collision triangles for the closest floor within 1.25 game units of the route. On slopes where that search misses, companions check for a continuation of the previous floor within walking distance. They limit vertical movement across small gaps in the collision data. Companions wait in the party when a zone has no mesh and reappear on entering a mapped area.

The local 3.3 installation has 439 territories sharing 193 maps. The other 29 territory records have no level file in this client. To check coverage against the client from the project directory, run the following in PowerShell.

```powershell
Push-Location server/Sapphire/bin
.\tools\nav_export.exe 'F:\client3.3\game\sqpack' 4 --verify
Pop-Location
```

Each row shows the map code, walkable polygon count and how many polygon centres matched collision ground. The check fails for missing or invalid maps, including maps with no matches. Use `--list` to see which territory IDs share each map and whether the client contains its level file.

For manual troubleshooting only, the exporter accepts territory names after the worker count. Run it from a scratch directory with the game closed, for example from the project's `build` directory in PowerShell. Use the launcher setup afterwards to verify the installed maps and unlock Play.

```powershell
..\server\Sapphire\bin\tools\nav_export.exe 'F:\client3.3\game\sqpack' 4 f1f4
```

Omit zone names to export all maps. Copy the matching `.nav`, `.navmesh_cache` and `.ground` files from each `navi/<zone>` directory into the corresponding folder under `server/Sapphire/bin/navi`. The intermediate `.obj` is only used during generation. Run the exporter with `--ground` in the scratch directory to rebuild ground data from existing OBJ files without rebuilding the routes.
