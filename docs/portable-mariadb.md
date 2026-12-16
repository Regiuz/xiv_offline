# Portable MariaDB for XIV Offline

**Implemented and tested with MariaDB 11.4.14 x64.** The [launcher service manager](../launcher/session.ps1) runs against a private data directory.

The launcher manages a private MariaDB process for Sapphire. Players do not need to register a Windows service, supply credentials or run SQL manually.

## Building and repairing the runtime

`build.cmd` runs [InstallMariaDB.cmake](../cmake/InstallMariaDB.cmake) before configuration. It checks for the server, tools, DLLs, headers, import library and shared data files under `runtime/mariadb`. A complete runtime skips the download.

For an offline build with the Git dependencies already present, copy the [Windows x64 ZIP](https://archive.mariadb.org/mariadb-11.4.14/winx64-packages/mariadb-11.4.14-winx64.zip) to `build/downloads/mariadb-11.4.14-winx64.zip`. CMake verifies cached and downloaded archives against the pinned [MariaDB SHA-256 checksum](https://archive.mariadb.org/mariadb-11.4.14/winx64-packages/sha256sums.txt) before extraction.

If a required file is missing or empty, close the launcher and run `build.cmd` again. The installer checks the replacement in a staging directory and preserves the incomplete installation under `runtime/mariadb-backup-<suffix>`. A failed download or checksum check stops the build and leaves the existing runtime in place. The build never initializes or migrates `local/database`.

## Lifecycle

1. On first Play or character refresh, initialize a private data directory in writable storage. Keep saved world data separate from replaceable runtime files. Never initialize over an existing or partially initialized world.
2. On Play, lock the selected world, choose an available loopback port and start MariaDB bound to `127.0.0.1`. Leave any existing MySQL or MariaDB instance alone.
3. Verify that the launched process is running and that an authenticated query reaches the expected data directory. Create the Sapphire schema and application account on first use. Keep administrative credentials private to the launcher.
4. Populate the `[Database]` section of Sapphire's generated `config/global.ini` with `Host`, `Port`, `Database`, `Username` and `Password`. Back up existing worlds before migrations. Start Sapphire only after schema setup succeeds.
5. On exit, stop Sapphire and allow pending saves to finish before gracefully stopping the database process the launcher owns. Handle failed launches in the same order.

## Acceptance checks

- Start on a clean Windows machine without a system database installation.
- Start while an unrelated database owns port 3306. Verify it stays untouched on launch and exit.
- Save a character, close the launcher, disconnect from the internet and reopen the same world. Verify the character persists.
- Confirm failed migrations preserve the backup and prevent Sapphire from starting.

The [XI Forever launcher](https://github.com/Hurami89/xi-forever-offline/blob/bdd0a52ab2c9797828d7117deaaefdff19d2aa75/launcher_setup.py#L475-L530) provides the process management reference. The [Regiuz Sapphire configuration](https://github.com/Regiuz/Sapphire/blob/620aed104d06943b229c1dd2d18e60fd5088d76d/config/global.ini.default#L1-L8) defines the database connection fields.
