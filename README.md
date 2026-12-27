# XIV Offline

Play **Final Fantasy XIV 3.3** solo on Windows with a local [Sapphire](https://github.com/Regiuz/Sapphire) server. Recruit up to seven AI companions, run dungeons and trials, and adjust EXP, loot and the number of adventurers you meet. Quest and encounter coverage is partial.

## What you need

- Your own **3.3 client** with `game\sqpack\ffxiv` and `game\sqpack\ex1` (Heavensward). Check that `game\ffxivgame.ver` reads `2016.07.05.0000.0001`. Game files are not included.
- Git, CMake 3.22+, Ninja, Windows PowerShell 5.1 and Visual Studio Build Tools with **Desktop development with C++**, MSVC x64 and a Windows SDK.

## Quick start

Run in PowerShell. The first build downloads MariaDB for local use.

```powershell
git clone --recurse-submodules https://github.com/Regiuz/xiv_offline.git
Set-Location xiv_offline
.\build.cmd
.\XIV_OFFLINE.exe
```

1. In **Options → Installation**, select the folder containing `game`. For `D:\FFXIV\game`, select `D:\FFXIV`.
2. With the game closed, choose **Build navigation**. Wait for **Set up** to change to **Play**.
3. Click **Play**, then **Start** on the title screen. The launcher creates your local database and account automatically.

**Back up** the entire `local` folder with the game and services stopped. It contains saves and credentials.

[Player guide](docs/player-guide.md) · [Party commands](docs/player-guide.md#in-game-companion-controls) · [Troubleshooting](docs/player-guide.md#troubleshooting) · [Build and development](docs/development.md)
