# Client updates to XIV Offline 3.3

## Native engine verification

The native Release build applied the archived patches to two fresh game copies without EX1. The replay driver verified each patch against its pinned SHA-256, ran the headless launcher, checked the replacement files and advanced the corresponding marker. Both routes reached the two target versions and matched all 86 reference files, including every DAT.

The engine supports the ZiPatch v3 commands used by this release. It checks chunk CRCs, applies complete or split files, writes archive headers and data, clears obsolete extents and creates empty blocks. The index metadata records accompany complete index replacements on these routes. The reader rejects unknown commands and limits writes to allowed names in an isolated stage. DEFLATE decoding uses statically compiled sources from Sapphire's zlib dependency.

Run `python -B tests/zipatch.py` for native parser tests, including malformed inputs and linked destinations. Run `powershell.exe -NoProfile -File tests/patch.ps1` for worker tests. A real June patch also passed through the PowerShell handoff on a reduced fixture, including output checks, marker replacement and download removal.

## Verified remote upgrades, 26 December 2026

| Base marker | Base patches | EX1 patches | Matching files |
| --- | ---: | ---: | ---: |
| `2014.06.21.0000.0001` | 19 | 8 | 86/86 |
| `2014.06.25.0000.0001` | 18 | 8 | 86/86 |

Both source folders lacked EX1. The second input matched all 24 full-file checks from the first June patch and retained both pre-update 0c0000 indexes. It starts with D2014.06.25.0001.0000.patch. The 2.28 copy included the stock game files, omitting unrelated tools, patch downloads and dumps.

All 27 remote bodies matched the sizes and SHA-256 values in the [local archive inventory](patch-candidates.csv). The replay reused the same verified SE downloads for both copies and applied all remaining game patches in order, then EX1. Both reached game 2016.07.05.0000.0001 and EX1 2016.05.21.0000.0001. All 86 expected files per copy matched the reference by SHA-256, including 74 SqPack files, both game executables, both Bink DLLs, fileinfo.fiin and seven movie files. Both version markers were checked separately. Neither source nor the reference was changed. Removed the test downloads after comparison.

```powershell
# Substitute the upgraded and reference game directories.
python -B tools/verify_patch_route.py D:\Upgraded\game D:\Reference33\game
```

The verifier's optional `--quick` skips hashing DATs and BK2 movies. The reference has the old EX1 marker 2015.07.03.0000.0002. Check all 18 current EX1 indexes to distinguish it from genuine older expansion data. Preserve this compatible marker on preflight.

## Runtime

- [patches.json](../launcher/patches.json) is the packaged release. Last versions in each array are the independent targets. Each entry describes one ordered transition with pinned download size, digest and expected full-file outputs. The initial indexes and executable, cumulative outputs and final data digests cover the 86 checked files. Only publish additions after replaying them against known inputs. Archive filenames alone cannot establish prerequisites.
- [download.ps1](../launcher/download.ps1) reads 4 MiB ranges from the [base endpoint](http://patch-dl.ffxiv.com/game/4e9a232b/D2014.06.25.0000.0000.patch) or [EX1 endpoint](http://patch-dl.ffxiv.com/game/ex1/6b936f08/D2015.03.16.0000.0000.patch). Reject redirects, malformed ranges and mismatched SHA-256. Integrity depends on the trusted local manifest because transport is HTTP.
- [patch.ps1](../launcher/patch.ps1) invokes [the native engine](../launcher/zipatch.cpp) through the same executable's private `--apply-zipatch` mode, before UI and mutex initialization. It reads percentage progress from the worker based on patch bytes consumed. A parse or write error stops the update. Verify output before atomically updating the affected 20-byte marker and deleting each download. Fully hash the staged target before promotion.
- [session.ps1](../launcher/session.ps1) runs preflight under the session lock. Exit 20 means current and allows the pending Play or navigation action to continue. Exit 0 ends the operation after decline or update. Errors exit 1. Refresh, smoke and normal service invocations cannot start an update. The launcher can reconnect to the worker or signal cancellation. A running installer finishes on the private copy before cancellation takes effect.

## Recovery and verification limits

The client-specific lock covers staging and promotion. Leave free space for the staged client, extra local files, one download and scratch. A failed download or failed initial verification discards the incomplete stage. After verification the launcher records the stage ID in `.xivoffline-recovery` and retains `.xivoffline-<id>/game` until promotion succeeds. A hard shutdown during initial staging can leave an unrecorded copy.

Windows can deny a directory rename while Explorer has the folder open. The worker retries briefly. If the first rename stays blocked, it checks that every file in both trees can be opened exclusively. It then moves the originals to `game.before-<id>` and the verified files into the existing game folder without overwriting files. The base version leaves first and returns last. Phase markers in the work folder let preflight reverse an interrupted backup or installation and recognize a completed one.

If the first directory rename succeeded but the second fails, the worker restores the original directory. Preflight can also restore it after an interruption. If files were locked, close apps holding them, choose Play and confirm the saved update. The worker checks the source, local extras, staged markers and release hashes under the lock before retrying the swap. Declining preserves the saved update. No patches are downloaded on this path. Success clears the recovery record and invalidates navigation belonging to this installation.

To roll back manually with the client and worker closed, preserve the current game folder under a separate name, rename the corresponding `game.before-<id>` to `game` and rebuild navigation.

Full replay tests used a harness. The isolated UI preview and current-client preflight passed. The [acceptance matrix](patch-checks.md) also covers manual checks. No full interactive update through the dialog, in-game login, live navigation rebuild or full server suite was run.

## Repeat the local archive check

```powershell
$archive = 'D:\Patches' # Contains the game and ex1 patch directories.
$rows = Import-Csv devdocs/patch-candidates.csv
if ($rows.Count -ne 27) { throw 'Unexpected inventory' }
foreach ($row in $rows) {
    $file = Get-Item -LiteralPath "$archive\$($row.repository)\$($row.filename)" -ErrorAction Stop
    if ($file.Length -ne [long]$row.bytes -or (Get-FileHash -LiteralPath $file.FullName -Algorithm SHA256).Hash -ne $row.sha256) { throw $file.Name }
}
$rows | Group-Object repository | Select-Object Name,Count
```
