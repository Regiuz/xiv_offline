# Character selection in the 3.3 Windows client

Direct launch research is deferred. The [current Play and Party design](character-parties.md) preserves the client's normal character selection flow.

Static inspection found a way the lobby remembers a character. Neither developer setting provided a verified command to enter the world. The client and server were not run.

## Evidence

The input MD5 values recorded in the IDA databases matched the executables in `F:\client3.3\game`. Addresses below use the original image bases. The DX9 analysis used the matching `ffxiv1.exe.id0` for its more complete references.

| Build | Input MD5 | Configuration getter | Developer settings registration references |
|---|---|---|---|
| DX9 | `d1250f062d15c36a1449d46b9bacf63b` | `0x4BB660` | `0x4C9C77`, `0x4C9DC9` |
| DX11 | `719d9a64ab7f9630ad6d4e631383dbd5` | `0x1400E0110` | `0x1400F209F`, `0x1400F2284` |

Both clients register developer entries 62 (`AutoLogin`) and 67 (`StandAloneLogin`). The connection setup reads entry 61, then 63, skipping 62. No consumer of developer entry 62 was identified in the traced login flow.

Entry 67 is read at DX9 `0x74BE07` and DX11 `0x140416109`. When enabled, the code supplies an empty string in place of the configured World. When disabled, it reads entry 64 (World). In DX11 the expression at `0x14041613A` adds 62 to a register holding 2, yielding 64. The following code considers both Ticket and World when choosing a connection path. No character identifier is supplied by this switch. The separate system entry 67 is ScreenShotImageType.

## Character preference

DX11 startup passes command-line text to the DEV and SYS configuration parsers at `0x140016A47` and `0x140016A61`. The system settings LastLogin0 and LastLogin1 occupy indices 9 and 10. The getter at `0x1400E0EE0` reconstructs a 64-bit value with LastLogin0 in the low half and LastLogin1 in the high half. The corresponding writer is at `0x1400E0F80`. DX9 equivalents are `0x4BC1C0` and `0x4BC250`.

DX11 reads this value at `0x1408E1AF4` and looks it up at `0x1408E1B08`. The lookup compares against the 64-bit field at offset 8 of a character record. The world accessor uses offset 24. Both match [Sapphire CharacterInfo](https://github.com/Regiuz/Sapphire/blob/620aed104d06943b229c1dd2d18e60fd5088d76d/src/common/Network/PacketDef/Lobby/ServerLobbyDef.h). The matching branch saves a world index and character ID at `0x1408E1C06` and `0x1408E1C13`. [Sapphire's lobby](https://github.com/Regiuz/Sapphire/blob/620aed104d06943b229c1dd2d18e60fd5088d76d/src/lobby/GameConnection.cpp) uses the content ID as characterId. The separate playerId and slot are different fields.

## Proposed local validation

1. Use an isolated client profile and a local Sapphire account with two characters. Log in normally as A and exit cleanly. Confirm the saved halves reconstruct A's content ID.
2. Keep the existing local launch arguments and append `SYS.LastLogin0=<low32> SYS.LastLogin1=<high32>` for B as decimal values. This syntax and precedence are unverified for these settings.
3. Check title-screen behavior, highlighted character, confirmation prompt and the server's GameLogin event separately. Only an unprompted GameLogin for B followed by world entry counts as direct launch.
4. Repeat with A and then an absent ID. Never auto-confirm a fallback selection. Restore the isolated profile after the test.
