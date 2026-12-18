# Play and character parties

**First implementation available.** The server self-test covers party creation, job selection, level sync, persistence and owner isolation. Companion gameplay in duties still needs a live test.

Play starts the local database, API, lobby and world. The launcher waits for all four services before opening the client. The world simulation sleeps through the title and character selection screens until a player connects.

The launcher's Party page lets the player choose an existing character and edit that character's virtual party. This choice only determines whose party is being edited. The character selected in the client determines which party Sapphire loads.

## Companion progression

- Companions match their owner's effective level on call and whenever it changes. This includes job switches, duty caps and FATE sync.
- Each owner has seven named companion slots. The player and seven active companions fill the eight-member party. Each companion has a race, a job and a unique name. Reserve members keep their slot.
- All 22 combat classes and jobs are available from the start, regardless of the owner's personal unlocks.
- Companions have no independent EXP. Sapphire ignores legacy job progress files and keeps the existing gear and tactics settings.

### Open world and party content

Companions can accompany their owner in both the open world and party content. Level changes refresh equipment and stats in place, preserving party slots and action cooldowns.

## Launcher behavior

- With no characters, show the character creation instructions. Keep Play available without a party.
- Read the local character list on startup and after closing the client. During play, Refresh characters signals the running session to query its database and replace the character list. A newly opened launcher can reconnect to that session. When offline, a refresh starts only the database.
- Save the lineup and companion settings under the local world's identity and the owner's Sapphire content ID. Scope reads and writes to characters belonging to the current account. Names and character slots can change or be reused.
- On world entry, load only the active character's saved party. Start with an empty party if there is no saved setup. Clear active companions on logout while retaining their saved configuration.
- Apply saved edits for the logged-in character on the next roster check, every half second. Load other characters' edits when they enter the world. Each slot stores its role, follow spacing, target range and three ordered gambits with individual outside-of-combat flags. Older lineups receive role defaults where no gambits were configured. Exact XIVPARTY4 and XIVPARTY5 presets upgrade to the new defaults. Custom gambits keep their saved actions and flags. Saving writes XIVPARTY6.

## In-session changes

The launcher can add, edit and reserve companions while playing. Sapphire keeps the same actor for profile and job changes, uses the owner's level for the new job and preserves cooldowns. Only a change to the saved membership flag overrides a session call or dismissal. Editing tactics leaves party membership untouched.

The launcher sets the default lineup on login. During play, `!vparty list` lists the roster. `!vparty call` and `!vparty dismiss` operate on all companions by default, or on one launcher slot or full name. Calling all includes eligible reserves. Dismissal removes the party entry and visible actor. Recalled companions rejoin at the owner's current effective level. Changes survive territory transitions and reset to the saved lineup on the next login.

## Acceptance checks

The combat checks exercise every available combat class and job at levels 1, 10, 30, 50 and 60. They check opening skills, level requirements, recast groups, combo order and caster-specific effect tracking. A tank circles a large hitbox on open terrain. Circle of Scorn hits an engaged group and spares a nearby neutral enemy. A healer interrupts an eight-second Raise to dodge two overlapping Eruptions, retries after the recast, and revives a companion through the deferred action result. The leader must accept a valid offer and cannot reuse it.

The server smoke test runs a level 20 Gladiator and Conjurer against a hostile NPC in Central Shroud. It checks enmity transfer through Fast Blade and Savage Blade, incoming auto-attacks and Vulcan Burst, Cure enmity, Medica on multiple party members, dismissal during a pending hit, slot reuse, knockout, level sync and logout cleanup. In the client, check the enemy target, cast bars and party HP while pulling a monster with the same lineup.

The server smoke test uses the New Gridania (`f1t1`) and Central Shroud (`f1f1`) meshes to find walkable points separated by an obstacle. Seven agents traverse each route in the party's Detour crowd. The test checks their positions against the mesh, verifies they regroup with clear lines to the destination and checks that agent handles are released. In Central Shroud they also approach a target with a four-yalm radius past another monster. All seven must reach melee range without overlapping either hitbox or moving either territory agent. The test also checks a transition through an unmapped area.

1. Create A through the normal client flow. Refresh the launcher, save A's party, and verify it persists after restarting the world.
2. Leave A selected in the editor and choose B in the client. Verify B starts without A's companions. Save a different lineup for B and switch back to A to verify both remain independent.
3. Rename A while retaining the same content ID and verify the party follows A. Create a new character with a different ID in a previously occupied slot and verify it starts empty.
4. Call a companion for a high-level owner. Check that the levels match even with older progress files present.
5. Assign an advanced job to a companion on both A and B before unlocking it on either character. Verify the player characters' unlocks stay unchanged.
6. Level up with one companion in the field and another in reserve. Verify equipment refreshes and the reserve joins at the new level. Enter and leave a capped duty and verify the party follows the owner's effective level both ways.
7. Fill all seven slots on a fresh owner. Verify that the player and seven companions appear in the party, that the chosen names and races appear in the world and that a ninth member cannot join.
8. Use `!vparty dismiss 2`, verify the actor disappears, then recall by name. Repeat using the party menu's kick action. Dismiss the whole party, cross a zone boundary and call it back. Verify that logging out while solo preserves the launcher lineup.
