# XIV Offline

Play **Final Fantasy XIV 3.3** solo on Windows with a local [Sapphire](https://github.com/Regiuz/Sapphire) server. Recruit up to seven AI companions, run dungeons and trials, and customize rewards. Quest and encounter coverage is partial.

## Download for Windows x64

**[Get the latest release](https://github.com/Regiuz/xiv_offline/releases/latest)**. Run the setup executable or extract the portable ZIP into a writable folder and open `XIV_OFFLINE.exe`.

**If Windows blocks a script** or the client update prompt never appears, the launcher clears a script's download mark right before running it, but only when its bytes match a hash embedded in the executable. If a warning still appears, use the Setup installer or verify the portable ZIP's SHA-256 against `checksums.sha256` from the official release. If it matches, right-click the ZIP, select **Properties → Unblock → Apply**, then extract it again into a fresh folder. Keep your existing `local` folder safe if you already have saves. Leave PowerShell's execution policy unchanged.

Bring your own Windows game client. With your approval, the launcher automatically upgrades supported older clients to **3.3**, including missing Heavensward data. It keeps the original as a backup.

For builds between known patches, the launcher offers to try the next available patch. Compatibility depends on the files in your installation. The launcher checks the updated copy against the 3.3 file hashes before replacing your game.

## Quick start

1. In **Options → Installation**, select the folder containing `game`. For `D:\FFXIV\game`, select `D:\FFXIV`.
2. Close the game for any required update. Then choose **Build navigation** on Home and wait for **Play**.
3. Click **Play**, then **Start** on the title screen. The launcher creates your local database and account automatically.

**Back up** the entire `local` folder with the game and services stopped. It contains saves and credentials.

Open **Updates** to check for new releases, read the changelog or restore a backup.
