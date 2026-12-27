# Isolated client test session

Tested with the 3.3 DX11 client, Sandboxie Plus 1.14.6 and Windows build 26300. These settings apply only to a disposable test box.

## Symptom

After Proceed, the game stayed at Connecting to data center for over two minutes. The staged lobby accepted the launcher's readiness check and a TCP connection from the box. Neither came from the game. Comparing thread stacks before and after Proceed showed a worker waiting in `IcmpSendEcho2Ex` before the first lobby connection. A single loopback ping in the box also hung past its 700 ms timeout. Outside the box it returned in under a millisecond.

## Separate disposable test box only

Set `ClosedFilePath=ffxiv_dx11.exe,\Device\Nsi` in the test box. This denies the game access to the Windows network store interface. A matching probe got immediate access denied (error 5) for ICMP and could still connect over TCP. The game continued to the lobby. Keep the restriction out of live profiles.

For side-by-side testing, bind the isolated lobby to `127.0.0.2:54994`. With all eight port overrides set to 54996 the client still connected to an existing listener on 54994. We stopped that attempt and changed the address. Match all eight `DEV.LobbyHost` and `DEV.LobbyPort` pairs, the staged lobby and global configs, listener owner checks, readiness and keepalive probes to the isolated endpoint.

Also add `NetworkAccess=ffxiv_dx11.exe,Block;Port=54994,54995,54996;Address=127.0.0.1;Protocol=TCP` to the test box. Leave zone and API on their own ports.

## Verification

Before selecting a character, check that the game's PID has an established connection to the exact address and port and the listener belongs to the staged lobby PID. Stop the test if either differs. With the synthetic character selected, verify the world socket separately. On 2026-12-27 the game connected to the isolated lobby, then to the staged world on `127.0.0.1:44992`, entered Gridania, completed duty 11 and returned to Gridania.

Close the synthetic game normally. Wait for its launcher and services to exit, remove the disposable box registration and verify the original game and listeners are still running. The staged launcher for this run is `build/vigil-check/launcher/vigil-ip.ps1`. Build artifacts are local and may be absent on a fresh checkout.
