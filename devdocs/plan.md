# Project plan

## Global scene state and client verification

Trace scene dispatch, input lock, HUD and event completion. Compare the shared rules with the full 3.3 scene distribution and client scripts. Check ordinary dialogue, interactive prompts, cinematics and nested returns, including Gridania and duty exits. Verify isolated Sapphire and launcher tests and attempt a separate desktop and profile for in-client checks. Leave running clients and installed files alone.

## 3.3 duty and event corrections

Compare historical findings against local 3.3/3.35 XML, client assets and existing scripts. Correct only corroborated mechanics and transition or flag mismatches. Verify captured scene tuples, combat and reset boundaries with focused tests and an isolated Sapphire build. Preserve ongoing work and the live install.

## Old capture analysis

Read oldcap locally, classify wire layouts, validate casts against results and scene masks against repeated handler and scene pairs. Trace duty transitions in packet order, distinguish partial runs and keep unverified IDs separate from 3.3. Reproduce with python -B tools/oldcap.py <folder> and synthetic boundary tests. Publish only gameplay evidence. No server changes or installation.

## Current goal

Use Astra as the project lead across sessions. Give DeepSeek workers real source access through Pi, a scoped task and test feedback. Preserve the existing Windows credential and keep session history out of the repository.

## Acceptance criteria

1. A new session at the root or inside Sapphire can find the delegation command and resume from this plan and [progress](progress.md).
2. A read-only explorer can trace relevant code. An implementer can edit named files, observe a failing check, fix it and rerun the check. A separate reviewer can inspect the result.
3. Reject writes through redirected paths and preserve unrelated edits. Require successful checks after modifications when a check is assigned.
4. Verify with a disposable live exercise, offline tool tests and a real project task. Keep the game installation unchanged.

## Next task

When a new request arrives, add a short section for it here. Describe the user-visible result, one example that fails today, boundaries to preserve, the smallest useful test, who owns each file, and how to verify the integrated result. Retire completed sections once the evidence is in [progress](progress.md). Follow [the work cycle](workflow.md) for examples.

## ARR follow-up

The combat tribes, Ixal and allied scripts and the remaining mapped outdoor FATEs passed the integrated server checks. See [progress](progress.md) for coverage and remaining work. Verify the graphical client with an isolated character, including a reconnect between facility access and synthesis. Check that the attendant restores missing materials without duplicating finished components and that Allied characters can still take dailies.
