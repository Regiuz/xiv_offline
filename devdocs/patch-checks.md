# Patch acceptance matrix

Target base 2016.07.05.0000.0001 with EX1 2016.05.21.0000.0001. See [replay evidence and remaining manual tests](patching.md). Run `powershell.exe -NoProfile -File tests/patch.ps1` for the offline fixtures. These rows describe expected behavior.

| ID | Scenario | Setup | Expected |
| --- | --- | --- | --- |
| T1 | Previously rejected base | Base 2014.06.21.0000.0001 without ex1, supported bootstrap available | After consent reach both targets, require new navigation before Play |
| T2 | Supported older base | Supported base older than target, current EX1 | Offer only the remaining base route, leave EX1 unchanged |
| T3 | Current target | Target base and ex1 present | Launch without reinstalling |
| T4 | Navigation contention | Play reaches navigation block while worker patches | Lock serializes work, only an already current preflight resumes Play |
| T5 | Stale ex1 marker | Verified current EX1 indexes with 2015.07.03.0000.0002 marker | Accept offline without rewriting the existing marker |
| T6 | Missing ex1 | Ex1 absent, bootstrap proof passes | Bootstrap allowed and ex1 installed |
| T7 | Missing marker | Nonempty EX1 folder without marker | Rejected with clear reason, install unchanged |
| T8 | Offline no-op | Network unavailable, valid local state or no cached patch | No download and no mutation |
| T9 | User declines | Installer prompt declined | No installer run, files unchanged |
| T10 | Invalid patch | Malformed header or broken CRC | Native worker exits nonzero and the marker stays unchanged |
| T11 | Cleanup | Two successful patches | First download removed before second starts, second removed on success, archive intact |
| T12 | Recovery | Block each rename in turn by holding a file open | Restore original, retain verified stage, retry without new downloads |
| T12a | Saved update | Decline retry, modify a staged file, introduce an unexpected extra file | Decline preserves both copies and changed files block promotion |
| T12b | Interrupted swap | Stop between renames or after promotion | Restore missing original before retry, preserve unrelated navigation |
| T12c | Directory in use | Deny the first directory rename with all files available | Move original files to backup, install staged files, publish base marker last |
| T12d | Interrupted file moves | Interrupt the backup or installation partway through | Restore the original and retain the saved update for retry |
| T13 | Unsupported | Newer, unknown, mixed or damaged data | Explain the mismatch, no downgrade or speculative writes |
| T14 | Download integrity | Truncate response or change one byte | Reject before installer, clean bad download, allow retry |
| T15 | Progress and cancellation | Slow download and slow install | Show bytes, phase and patch count, stop safely at a patch boundary |
| T16 | Busy client | Running game or concurrent session | Refuse update, leave existing process alone |
