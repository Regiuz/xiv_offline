# Portable MariaDB for XIV Offline

**Implemented and tested with MariaDB 11.4.14 x64.** The [launcher service manager](../launcher/session.ps1) runs against a private data directory.

The launcher will manage a private MariaDB server for the integrated Sapphire instance. Players will not need to install a database, register a Windows service, supply database credentials or run SQL manually. MariaDB runs as a separate local process while the world is running.

## Lifecycle

1. On first setup, provision a pinned portable MariaDB runtime and initialize a private data directory in writable storage. Keep saved world data separate from replaceable runtime files. Never initialize over an existing or partially initialized world.
2. On Play, lock the selected world, choose an available loopback port and start MariaDB bound to `127.0.0.1`. Leave any existing MySQL or MariaDB instance alone.
3. Verify that the launched process is running and that an authenticated query reaches the expected data directory. Create the Sapphire schema and application account on first use. Keep administrative credentials private to the launcher.
4. Populate the `[Database]` section of Sapphire's generated `config/global.ini` with `Host`, `Port`, `Database`, `Username` and `Password`. Back up existing worlds before migrations. Start Sapphire only after schema setup succeeds.
5. On exit, stop Sapphire and allow pending saves to finish before gracefully stopping the database process the launcher owns. Handle failed launches in the same order.

## Acceptance checks

- Start on a clean Windows machine without a system database installation.
- Start while an unrelated database owns port 3306. Verify it stays untouched on launch and exit.
- Save a character, close the launcher, disconnect from the internet and reopen the same world. Verify the character persists.
- Confirm failed migrations preserve the backup and prevent Sapphire from starting.

The [XI Forever launcher](https://github.com/Hurami89/xi-forever-offline/blob/bdd0a52ab2c9797828d7117deaaefdff19d2aa75/launcher_setup.py#L475-L530) provides the process management reference. The [Regiuz Sapphire configuration](https://github.com/Regiuz/Sapphire/blob/620aed104d06943b229c1dd2d18e60fd5088d76d/config/global.ini.default#L1-L8) defines the database connection fields. The portable runtime is included in this workspace. The launcher creates the data directory on first Play.
