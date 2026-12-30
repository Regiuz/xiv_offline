# XIV Offline

Play **Final Fantasy XIV 3.3** solo on Windows with a local [Sapphire](https://github.com/Regiuz/Sapphire) server. Recruit up to seven AI companions, run dungeons and trials, and customize rewards. Quest and encounter coverage is partial.

## Download for Windows x64

**[Get the latest release](https://github.com/Regiuz/xiv_offline/releases/latest)**. Run the setup executable or extract the portable ZIP into a writable folder and open `XIV_OFFLINE.exe`.

**If Windows blocks a script** or the client update prompt never appears, the launcher clears a script's download mark right before running it, but only when its bytes match a hash embedded in the executable. If a warning still appears, use the Setup installer or verify the portable ZIP's SHA-256 against `checksums.sha256` from the official release. If it matches, right-click the ZIP, select **Properties → Unblock → Apply**, then extract it again into a fresh folder. Keep your existing `local` folder safe if you already have saves. Leave PowerShell's execution policy unchanged.

Bring your own Windows game client. With your approval, the launcher automatically upgrades supported older clients to **3.3**, including missing Heavensward data. It keeps the original as a backup.

For builds between known patches, the launcher offers to try the next available patch. Compatibility depends on the files in your installation. The launcher checks the updated copy against the 3.3 file hashes before replacing your game.

## Wine (experimental)

Run the Windows x64 launcher in the same Wine prefix as the client. Keep the whole release together in a writable folder. In **Options**, choose the client folder as it appears inside Wine. A current 3.3 client avoids the initial patch download.

Under Wine, the launcher uses bundled fonts and a native service manager. Windows keeps its usual fonts and PowerShell session manager when available. Set `XIV_OFFLINE_NATIVE=1` to test the native manager on Windows or `XIV_OFFLINE_NATIVE=0` to use PowerShell where installed. Clear the variable to restore automatic detection.

If the UI is blank or misaligned, include `local/renderer.log` with your Wine version and a screenshot. That file records the OpenGL driver, window size, scale, fonts and artwork. Keep `local/keys.json` and database files private.

## Quick start

1. In **Options → Installation**, select the folder containing `game`. For `D:\FFXIV\game`, select `D:\FFXIV`.
2. Close the game for any required update. Then choose **Build navigation** on Home and wait for **Play**.
3. Click **Play**, then **Start** on the title screen. The launcher creates your local database and account automatically.

**Back up** the entire `local` folder with the game and services stopped. It contains saves and credentials.

Open **Updates** to check for new releases, read the changelog or restore a backup.

## Rendered benchmarks (Windows, developer builds)

Build the launcher **and its pinned Sapphire server**. Use the same Options and
navigation setup as ordinary play. Close any running session. From `cmd.exe`:

```bat
start /wait "" XIV_OFFLINE.exe --benchmark skirmish --client retail
start /wait "" XIV_OFFLINE.exe --benchmark skirmish --client both --xiv-rev "C:\CodeBlocks\xiv_rev\build\RelWithDebInfo\xiv_rev.exe"
start /wait "" XIV_OFFLINE.exe --benchmark-suite renderer --client both --reverse
```

`--client` accepts `retail`, `xiv_rev` or `both`. Without `--xiv-rev` the native
executable must be set in Options. `both` runs retail first unless reversed.
Use the same graphics settings and processor affinity for comparisons. The
worker sends keyboard messages directly to the owned game window for login,
movement and exit. You can use other applications while it runs. Leave the
game window unminimized; it can be covered. Use windowed mode, default key
bindings and a 1249×720-capable display. Windows must permit the DXGI event
trace. No live game service is involved. Retail explicitly tries to activate
its window on startup. A Windows CBT callback in `launcher/XIV_benchmark_window.dll`
blocks programmatic activation on that new UI thread only during startup.
It allows mouse activation and is removed when the menu appears. You can
click either game or switch to it normally. Normal Play does not use this helper.

Each leg uses a new local database, an ordinary level-10 test character and
a private server directory. The regular offline character is not selected.
The clients still use their usual Windows graphics settings and can create
local profile files. Allow several GB of temporary space for the server and
navigation copy. After a successful run the temporary world is removed.

- `baseline`, `field`, `crowded-city`: stationary observer, then six field
  travelers or a 24-person city crowd.
- `skirmish`, `party-battle`, `mass-combat`: four attackers plus travelers,
  a mixed-role group, or several simultaneous groups.
- `traversal`, `camera-orbit`, `transition`: move through the field, rotate
  the camera, or change territory during the measurement.

The server holds the start until the observer joins and the client warms up.
Each measured window is 30 seconds of real simulation, not a fixed number of
game frames. `benchmarks/<run>/report.json` summarizes passing legs, workload
differences and failures. Each leg retains its `benchmark.json`, `summary.json`
and `frames.csv`. Frame times are intervals between DXGI Present starts for
the game PID, including both intervals crossing the measured window edges.
These are not GPU durations. The 3D engine samples are independent and
may be unavailable. Compare actor, movement, action, impact and attacker
counts before interpreting timing deltas. `presents.csv` keeps the per-PID raw
timestamps, including warmup and intervals on failed measured legs. Completion
checks the scenario, not performance stability. Other host activity and
background throttling can distort timings. Equal counts do not prove equal
visual work. A nonzero process exit means the run did not finish normally.
