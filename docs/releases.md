# XIV Offline releases

## Install or upgrade

Download a setup executable from [GitHub Releases](https://github.com/Regiuz/xiv_offline/releases) or extract the portable ZIP into a new writable directory. Keep the launcher separate from the FFXIV client. Both packages run as the current Windows user. The setup wizard offers a desktop shortcut and startup checks.

Choose **Setup** for the simplest installation. The automatic GitHub source archives omit compiled programs and submodules. If you prefer the **Portable** ZIP, extract the entire archive and run `XIV_OFFLINE.exe` from that folder. Keep the launcher scripts beside it.

To check a download, compare the SHA-256 printed by PowerShell with the matching entry in `checksums.sha256` for that release. Substitute the filename you downloaded.

```powershell
Get-FileHash .\XIV_Offline_Setup_0.1.0.exe -Algorithm SHA256
```

If Windows blocks the portable scripts, check the ZIP's origin and checksum first. For a trusted ZIP, open **Properties → Unblock** if available, then extract it again to a fresh folder. You can also use Setup.

Choose **Set up** and select the parent of the client's `game` folder. Accept any required client patches, then choose **Build navigation**. The first Play creates the local database. A compatible client can stay offline. Client patches and XIV Offline releases are separate downloads.

Open **Updates** to turn startup checks on or off, check now, or view the release notes. The launcher checks the public stable GitHub release asynchronously. Downloading and installing each require a click. After verification, close the game, wait for the local session to close and choose **Install and restart**. The same setup handles both distributions. Portable upgrades skip shortcuts and uninstaller registration.

Starting with v0.2.0, **Updates** shows a short changelog beside the download button. **Release notes** opens the full GitHub release. When upgrading from v0.1.0, use that link before downloading. The new launcher shows the bundled notes after restart, even offline.

## Saves and recovery

Close the launcher, game and local services before a manual upgrade or restore. Setup snapshots the files listed in `package.txt` and the contents of `local` before replacing a packaged installation. The three most recent completed snapshots are kept in `backups`. Treat them like your saves. They include database credentials. Keep a separate offline copy of `local` before moving your installation. Never post saves, runtime configuration files or backups on GitHub.

Use **Updates → Restore backup** or run `Restore.cmd` from the application folder. This restores the last program and save snapshot, including the character progress from that date. It first snapshots the current state. Verify navigation again before playing. Uninstall leaves saves, backups and generated maps in place. To reinstall after uninstalling, install to a fresh folder and copy your saved `local` directory after setup with everything closed.

The launcher backs up the database before applying pending Sapphire migrations on the next session. Generated navigation under `server/Sapphire/bin/navi` stays outside the package. Increment `navigation.version` only when existing navigation needs revalidation. A format change invalidates the receipt. The exporter checks individual maps and repairs incompatible files. Keep the exporter's cache validation current when changing formats.

## Build a release

Use the [Windows build toolchain](development.md#building-from-source), Python 3.10+, Inno Setup 6.7 or later, and a prepared 3.3 client with matching navigation for the isolated smoke tests. Use the Windows signing account. Build from a consistent checkout with no other edits in progress.

~~~powershell
.\release.cmd
.\release.cmd 0.2.1 --client "D:\FFXIV" --navigation "D:\test-maps\navi"
~~~

The first form builds the current `VERSION`. The second example advances it and selects different test inputs. A failed build leaves the selected version in place for a retry. The default test inputs are `F:\client3.3` and `server\Sapphire\bin\navi`. Allow space for a separate copy of the navigation cache and database. Smoke tests run in a disposable copy. The installer test uses a new directory, without shortcuts or uninstaller registration.

Use a new major.minor.patch number for each public release. Increment patch for fixes, minor for features and major for breaking changes. Reset lower components to zero. Never reuse a published version. Commit `VERSION` with the release changes. Keep the matching Sapphire revision and launcher sources together. Use a matching tag such as `v0.1.0`. Only stable tags are recognized. The build refuses an existing output directory.

The public release repository is configured in `launcher/repository.txt`. Existing launchers use the address they shipped with. If the repository moves, first publish a transition build at the old address. No GitHub token belongs in the launcher.

Before building, update [launcher/changelog.txt](../launcher/changelog.txt) with up to three short plain-text bullets. Start the GitHub release body with the same bullets. The launcher shows the first three nonblank lines, limited to 96 characters each. Put extra details below them. Mention any required save or navigation steps.

Upload all four files in `dist\vX.Y.Z` together to a draft release. Publish as the latest stable release when ready. The script does not commit, tag, upload or publish anything.

- `XIV_Offline_Setup_X.Y.Z.exe` is the full installer and launcher upgrade.
- `XIV_Offline_Portable_X.Y.Z.zip` contains the same runtime for a fresh portable installation.
- `checksums.sha256` lists both files with their exact versioned names.
- `checksums.sha256.sig` is a detached RSA/SHA-256 signature over the checksum file.

## Signing identity

The release script uses the current user's Windows cryptographic key container `XIV Offline Release Signing v1`. Only the public key in `launcher/release-public.xml` belongs in source control. The existing private key must be securely backed up before changing Windows accounts or moving to a build machine. Keep recovery material outside this repository. Losing the key prevents already-installed launchers from trusting future automatic updates.

`tools/sign-release.ps1 -Initialize` is for establishing a new project identity only. Existing builds require the matching key. Plan a key rotation as a transition release signed by the existing key. This detached signature protects upgrades from an already trusted installation. It does not provide Windows Authenticode publisher verification for the first installer.

For isolated troubleshooting, run `powershell.exe -NoProfile -File tests\release.ps1` on the signing account. Setup test logs go to `build\installer-test.log`. Smoke failures leave diagnostics under `build\release-*`. Inspect local logs before sharing any excerpts.
