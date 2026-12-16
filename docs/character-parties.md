# Play and character parties

**First implementation available.** The server self-test covers party creation, unlock checks, per-member XP, persistence and owner isolation. Companion gameplay in duties still needs a live test.

Play starts the local database, API, lobby and world. The launcher waits for all four services before opening the client. The world simulation sleeps through the title and character selection screens until a player connects.

The launcher's Party page lets the player choose an existing character and edit that character's virtual party. This choice only determines whose party is being edited. The character selected in the client determines which party Sapphire loads.

## Companion progression

- Every new companion starts at level 1 with zero XP, regardless of the owner's level or the chosen job's usual starting level. The launcher offers no starting-level control. Sapphire sets the initial values on creation.
- Each owner has seven named companion slots. The player and seven active companions fill the eight-member party. Each companion has a race, a job and a unique name. Reserve members keep their slot.
- The eight starting classes are always available. Rogue and advanced jobs depend on the character being edited. Sapphire verifies the owner's unlocks at world entry. Unlocks on another character in the same account do not count.
- A credited party kill awards XP to living, visible companions within 30 units of their owner in the same territory. An individual hit is unnecessary. Reserve companions, solo activity, offline time and background simulation grant no companion XP. The independent companion percentage overrides the player rate when configured.
- Persist earned progression across logout and lineup changes. Level synchronization must never grant permanent levels or copy the owner's progression.

### Open world and party content

Companions can accompany their owner in both the open world and party content. Shared open-world battles count as group content from level 1, so a new companion can earn its first levels before qualifying for a dungeon. The same participation rules apply in both settings.

## Launcher behavior

- With no characters, show the character creation instructions. Keep Play available without a party.
- Read the local character list on startup and after closing the client. During play, Refresh characters signals the running session to query its database and replace the character list. A newly opened launcher can reconnect to that session. When offline, a refresh starts only the database.
- Save the lineup and companion settings under the local world's identity and the owner's Sapphire content ID. Scope reads and writes to characters belonging to the current account. Names and character slots can change or be reused.
- On world entry, load only the active character's saved party. Start with an empty party if there is no saved setup. Clear active companions on logout while retaining their saved configuration.
- Apply saved edits for the logged-in character on the next roster check, every half second. Load other characters' edits when they enter the world. Each slot stores its role, follow spacing, target range and three ordered gambits with individual outside-of-combat flags. Older lineups receive role defaults where no gambits were configured. Exact XIVPARTY4 and XIVPARTY5 presets upgrade to the new defaults. Custom gambits keep their saved actions and flags. Saving writes XIVPARTY6 and retains the original XP paths.

## In-session changes

The launcher can add, edit and reserve companions while playing. Sapphire keeps the same actor for profile and job changes, reloads earned progress when switching jobs, and preserves cooldowns. Only a change to the saved membership flag overrides a session call or dismissal. Editing tactics leaves party membership untouched.

The launcher sets the default lineup on login. During play, `!vparty list` lists the roster. `!vparty call` and `!vparty dismiss` operate on all companions by default, or on one launcher slot or full name. Calling all includes eligible reserves. Dismissal removes the party entry and visible actor, clears participation credit, and preserves earned XP. Changes survive territory transitions and reset to the saved lineup on the next login.

## Acceptance checks

The combat checks exercise every available combat class and job at levels 1, 10, 30, 50 and 60. They check opening skills, level requirements, recast groups, combo order and caster-specific effect tracking. A tank circles a large hitbox on open terrain. Circle of Scorn hits an engaged group and spares a nearby neutral enemy. A healer interrupts an eight-second Raise to dodge two overlapping Eruptions, retries after the recast, and revives a companion through the deferred action result. The leader must accept a valid offer and cannot reuse it.

The server smoke test runs a level 20 Gladiator and Conjurer against a hostile NPC in Central Shroud. It checks enmity transfer through Fast Blade and Savage Blade, incoming auto-attacks and Vulcan Burst, Cure enmity, Medica on multiple party members, dismissal during a pending hit, slot reuse, knockout, level sync and logout cleanup. In the client, check the enemy target, cast bars and party HP while pulling a monster with the same lineup.

The server smoke test uses the New Gridania (`f1t1`) and Central Shroud (`f1f1`) meshes to find walkable points separated by an obstacle. Seven agents traverse each route in the party's Detour crowd. The test checks their positions against the mesh, verifies they regroup with clear lines to the destination and checks that agent handles are released. In Central Shroud they also approach a target with a four-yalm radius past another monster. All seven must reach melee range without overlapping either hitbox or moving either territory agent. The test also checks a transition through an unmapped area.

1. Create A through the normal client flow. Refresh the launcher, save A's party, and verify it persists after restarting the world.
2. Leave A selected in the editor and choose B in the client. Verify B starts without A's companions. Save a different lineup for B and switch back to A to verify both remain independent.
3. Rename A while retaining the same content ID and verify the party follows A. Create a new character with a different ID in a previously occupied slot and verify it starts empty.
4. Create a companion for a high-level owner. Verify it starts at level 1 with zero XP even if the request supplies a higher level.
5. Unlock an advanced job on A alone. Verify B cannot assign it through the launcher or a direct server request. Unlock it on B and refresh the editor to verify it becomes available.
6. Fight alongside a level 1 companion in the open world with another in reserve. Verify only the participant earns XP. Repeat in a dungeon once eligible. Log out and back in to verify earned XP persists and no offline XP accrues.
7. Fill all seven slots on a fresh owner. Verify that the player and seven companions appear in the party, that the chosen names and races appear in the world and that a ninth member cannot join.
8. Use `!vparty dismiss 2`, verify the actor disappears, then recall by name. Repeat using the party menu's kick action. Dismiss the whole party, cross a zone boundary and call it back. Verify that logging out while solo preserves the launcher lineup.
