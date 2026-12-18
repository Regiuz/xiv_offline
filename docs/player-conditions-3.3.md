# Player conditions in the 3.3 Windows client

The client version is `2016.07.05.0000.0001`. The table records the original image addresses used for this check. Input hashes matched the installed executables.

| IDA database | Input MD5 | Condition setter | Receiver |
|---|---|---|---|
| DX9 `ffxiv1.exe.idb` | `d1250f062d15c36a1449d46b9bacf63b` | `0x80D0E0` | `0xE4BEE0` |
| DX11 `ffxiv_dx11.exe.id0` and `.id1` | `719d9a64ab7f9630ad6d4e631383dbd5` | `0x140501070` | loop at `0x140CBFF9B` |

DX9 dispatch at `0xF3E319` selects case 419 (`0x01A3`). Sapphire sends 12 flag bytes and four padding bytes. A condition at index `i` uses byte `i / 8` and mask `1 << (i % 8)`. The client has 80 condition slots. It reads indices 17 through 79, skipping 40 and 49 and the condition owned by the active local client event. Character mode sets slots 0 through 14 separately at `0x80D270`.

The [Sapphire enum](../server/Sapphire/src/common/Common.h) follows the 3.3 Permission columns and the denial messages at LogMessage row 4500 plus the condition index. Several rows share a message. Numbered variants preserve that distinction. Unidentified rows are left unnamed or marked unknown. A named row alone does not establish when the server should activate it.

## Conditions used in play

| Index | Meaning | Evidence and server behaviour |
|---|---|---|
| 17, 18 | Outside combat, in combat | The local battle update writes both at DX9 `0xE542D3` and `0xE542ED`, DX11 `0x140CC9A22` and `0x140CC9A3A`. Sapphire changes them together on the first aggro and last disengagement. |
| 19 | Casting | Normal actions and timed quest items release their own cast. Finishing a dialogue leaves other casts alone. |
| 20, 21 | Status afflictions | Message rows 4520 and 4521. Event actions use 22. |
| 22 | Event action | DX9 `0xDF279A`, `0xC14785`, `0xDF1E71` cover start, completion and cancellation. |
| 23 | Default talk | Default talk cleanup at `0x91F62D`. Sapphire also uses this as a fallback for other handlers without a verified override. |
| 24, 25 | Quest or custom talk, quest territory entry | DX9 `0x9093CC`, `0x957301` and `0x957226`. Quest event type 15 selects 25. Client scripts can supply other IDs. Sapphire implements the defaults. |
| 26 | Bound by duty | Set on entry to an instance or quest battle, released on director cleanup. The distinct variant at 48 is reserved for a separately verified trigger. |
| 27 | Occupied during a scene | Scene flag `0x400` sets 27 at DX9 `0x91DCF0` and DX11 `0x140651EA5`. Local event cleanup checks 27 at DX9 `0x94C73B`. Server events retain occupation through nested scenes and release it on scene change or completion. |
| 37 | Between areas | Set on login and territory transfers. On login, SetLanguage enables actor visibility. FINISH_LOADING clears the flag and sends updated conditions even though login has no queued warp. |
| 50, 70 | Watching a cutscene | Both denial messages identify cutscenes. Their distinct activation rules remain unverified. Duty readiness and companion behaviour respect either flag as well as 27. |

## Diagnostics

In XIV Offline, type `!conditions` in chat to write the current character's active flag numbers, combat, casting, occupation, cutscene, duty and event count to the server log (`local/server.out`). This command requires no GM rank. With debug logging enabled, each change also produces a `[Conditions]` line with the character name and signed flag number.

Run `powershell -NoProfile -ExecutionPolicy Bypass -File .\launcher\session.ps1 -Smoke` after rebuilding Sapphire. The smoke test uses temporary characters and the real event and action managers. It checks packet bytes, nested events, replacement callbacks, interrupted actions, multi-enemy combat and companion pause and resume. Client-side presentation still needs an in-game check.
