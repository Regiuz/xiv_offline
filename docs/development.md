# Development

[Quick start](../README.md) · [Player guide](player-guide.md) · [Integration tests](#integration-tests) · [Navigation](#navigation)

The Sapphire fork keeps XIV Offline code in [src/xiv_offline](https://github.com/Regiuz/Sapphire/tree/b27f5fa6983f01353bb1ff27a5b766e1580c3d95/src/xiv_offline). Its [CMake file](https://github.com/Regiuz/Sapphire/blob/b27f5fa6983f01353bb1ff27a5b766e1580c3d95/src/xiv_offline/CMakeLists.txt) assigns each source to the Sapphire target that uses it. The launcher includes `OfflineRoster.h` and `OfflineGear.h` from the same directory so both programs use the same save formats and equipment rules.

| Area | Files in `src/xiv_offline` |
|---|---|
| World startup, sleep and lobby wake-up | `OfflineSession`, `OfflineEvents`, `OfflineMode` |
| Character profile IDs | `OfflineCharacterId` |
| Companion behavior and progression | `OfflineParty`, `OfflineRoster` |
| Equipment and inventory | `CompanionGear`, `OfflineGear` |
| Movement and collision data | `CompanionNavigation`, `GroundMesh` |
| Reward multipliers | `OfflineRules` |

Keep feature logic in this directory. Sapphire's existing components call it when processing player events, chat, combat, rewards and service startup. Shared engine fixes remain in their original components.

## Building from source

The [XIV Offline repository](https://github.com/Regiuz/xiv_offline) pins [Sapphire](https://github.com/Regiuz/Sapphire) at `server/Sapphire`, RmlUi 6.1 at `deps/RmlUi`, and FreeType 2.13.3 at `deps/freetype`. On Windows, install Git, CMake 3.22 or newer, Ninja, MSVC x64 and the Windows SDK. Then build from PowerShell.

```powershell
git clone --recurse-submodules https://github.com/Regiuz/xiv_offline.git
Set-Location xiv_offline
.\build.cmd
```

On a plain clone, `build.cmd` initializes missing top-level submodules and their dependencies. It leaves existing checkouts in place. After pulling an update, run `git submodule update --init --recursive` to match the new pins.

### Toolchain checks

These Universal CRT headers ship with the Windows SDK. In Visual Studio Installer, choose **Modify** for your Visual Studio or Build Tools installation. Select **Desktop development with C++** and verify that the MSVC x64/x86 build tools and a Windows 10 or 11 SDK are installed. Repair the SDK if its headers are missing.

Open a fresh **x64 Native Tools Command Prompt** in the project directory and run `build.cmd --check-toolchain`. This compiles a header check without downloading dependencies or building the game. If it passes, run `build.cmd` in that same prompt. When invoking Ninja or `cmake --build` directly, use the developer prompt for every build so the compiler inherits the SDK include paths.

To update a dependency, check out the desired published revision in its submodule, then stage that path in the parent repository and commit the new pin. For Sapphire development, switch to a branch in `server/Sapphire` before making changes. Push the server commit first, then run `git add server/Sapphire` from the project root and commit the new revision alongside any launcher changes.

For changes under `server/Sapphire`, follow Sapphire's [contribution guide](https://github.com/Regiuz/Sapphire/blob/b27f5fa6983f01353bb1ff27a5b766e1580c3d95/CONTRIBUTING.md), [formatter configuration](https://github.com/Regiuz/Sapphire/blob/b27f5fa6983f01353bb1ff27a5b766e1580c3d95/.clang-format) and [editor settings](https://github.com/Regiuz/Sapphire/blob/b27f5fa6983f01353bb1ff27a5b766e1580c3d95/.editorconfig). Match nearby code for naming, namespaces and use of shared helpers. Format new files in full and limit formatting in existing files to the changed sections. Run `git -C server/Sapphire diff --check` before testing.

Use `build.cmd` from the project directory with the game and launcher closed. The build uses CMake, Ninja, MSVC x64, Windows SDK, RmlUi 6.1 and FreeType 2.13.3. Use the Sapphire revision pinned by this checkout. Run `git submodule status server/Sapphire` to check it. The launcher uses the native RmlUi Win32/OpenGL backend and Windows PowerShell 5.1 for process management.

The first build downloads the [portable MariaDB 11.4.14 Windows x64 ZIP](https://archive.mariadb.org/mariadb-11.4.14/winx64-packages/mariadb-11.4.14-winx64.zip) (about 93 MiB), verifies its SHA-256 checksum and installs the runtime under `runtime/mariadb`. Later builds reuse it offline. The launcher creates the private database under `local/database` on first use. See [Portable MariaDB](portable-mariadb.md) for offline setup and recovery.

- `XIV_OFFLINE.exe --preview` renders UI snapshots into `build`, tests startup progress, rule inputs, presets, dropdowns and the party editor with temporary settings and a temporary lineup, then exits. The Gear tab test uses the equipment catalogue created on the first world startup.
- `XIV_OFFLINE.exe --play` invokes the same Play action as the button.
- `powershell.exe -NoProfile -File launcher/session.ps1 -Refresh` tests database setup and character refresh without starting the game. It requires the configured 3.3 client.

## Integration tests

Close the launcher and game, then run `test.cmd` to build and run the [Sapphire suites](https://github.com/Regiuz/Sapphire/tree/b27f5fa6983f01353bb1ff27a5b766e1580c3d95/tests/xiv_offline) and [launcher checks](../tests/smoke.ps1). You need the configured 3.3 client and the `f1t1` and `f1f1` [navigation meshes](#navigation). The game stays closed.

The default build skips the `xiv_offline_tests` executable. Use `build.cmd --tests` to build it and `powershell.exe -NoProfile -File launcher/session.ps1 -Smoke` to rerun without rebuilding.

The runner uses the configured local database for startup, temporary reward rates and a synthetic party under `build`. After the runner exits, the launcher starts the regular services with your saved settings, checks readiness, character refresh, ID allocation and idle sleep, then shuts down. See `local/xiv_offline_tests.out` for suite results and `local/session.log` for service checks.

## Navigation

`build.cmd` builds the navigation exporter. For an existing configured build without `nav_export.exe`, run `cmake --build build/server --target nav_export` in the x64 developer prompt.

Select the client folder and choose **Options → Build navigation** with the game closed. The launcher lists the maps in the selected client, checks existing navigation, and generates only missing or invalid maps. Progress appears in Options and on Home. Setup uses a temporary folder under `build`, installs the four runtime files per map in `server/Sapphire/bin/navi`, and verifies the entire set without starting the database or game. If interrupted, retry to reuse completed maps. Closing the launcher does not stop the worker; reopen it to see progress.

Play (including `--play`) requires successful verification. `local/navigation.tsv` records the selected client, map count, file sizes and modification times for fast checks on subsequent launches. Changing the client or losing a file requires setup again. Use **Verify and repair** to recheck the actual map data. For failures, see `local/session.log`, `local/navigation.out` and `local/navigation.err`.

Companions use the territory's navmesh with their own Detour crowd. They steer around nearby monsters without pushing them. Sapphire checks the original collision triangles for the closest floor within 1.25 game units of the route. On slopes where that search misses, companions check for a continuation of the previous floor within walking distance. They limit vertical movement across small gaps in the collision data. Companions wait in the party when a zone has no mesh and reappear on entering a mapped area.

The local 3.3 installation has 439 territories sharing 193 maps. The other 29 territory records have no level file in this client. Run the following in PowerShell from the project directory. Substitute your own client path for `F:\client3.3` in both examples.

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

Omit zone names to export all maps. Copy the matching `.nav`, `.navmesh_cache`, `.ground` and `.visibility` files from each `navi/<zone>` directory into the corresponding folder under `server/Sapphire/bin/navi`. The intermediate `.obj` is only used during generation. Run the exporter with `--ground` in the scratch directory to rebuild ground data from existing OBJ files without rebuilding the routes.
