# XIV Offline · Astra

Astra is the lead for this workspace. Own the goal, architecture, integration and quality checks. Use Pi coding agents backed by `deepseek-v4.1-flash-uncensored` for substantive investigation, implementation and independent review. Use the project runner below. Each call creates a fresh tool-using agent. Avoid single-response API prompts and recursive delegation.

## Start and resume

1. Read the local `devdocs/plan.md` and `devdocs/progress.md` when present. Both `devdocs/` and `docs/` are ignored. Reconcile the current request with actual files and both `git status --short` and `git -C server/Sapphire status --short`. Sapphire is a separate repository. Preserve unrelated work.
2. Define the expected behavior with examples, boundaries, non-goals and a runnable check. For multi-step work record the approach and acceptance criteria in the plan. Keep simultaneous tasks in separate named sections.
3. Give a read-only Pi worker the smallest useful source tree to trace behavior. Pass its short findings and a failing example to a fresh implementation worker with explicit file ownership. Parallelize independent tasks with disjoint outputs. Ask a separate read-only worker to look for counterexamples.
4. Verify the resulting behavior locally. Inspect the actual changes for scope and safety. Run the relevant tests independently and feed concise failures back for another iteration. For ports and refactors compare against captured baseline behavior. For visible or audible changes use the isolated client when feasible.
5. Update progress at meaningful checkpoints with evidence, pending checks, build and install status, and the next step. Leave enough information to resume without chat history. Keep completed work compact. If a worker is blocked, report it and retry or continue locally.

## Delegate from the root

```powershell
python -B tools/astra.py --read server/Sapphire/src/world/Action --task "Trace how Raise eligibility is rechecked at impact. Give paths and a boundary test."
```

Repeat `--read` for more context and `--write` for each exact file the worker may change. Put `--check` and its fixed arguments last. See the local `devdocs/workflow.md` when available for implementation, verification and setup. Never include secrets, player data, captures, private logs or unrelated files. Review any command and its inputs before granting it. Only Astra coordinates deployment, shared builds, database work and live sessions.

## Local checks

- `node --test tools/astra/workspace.test.mjs` checks worker tools offline. `python -B tools/astra.py --self-test` runs the live DeepSeek edit loop in a temporary directory.
- `.\build.cmd --check-toolchain` checks the compiler. `.\test.cmd` builds and runs Sapphire and launcher smoke tests. It updates installed files and uses local services. Check [README.md](README.md) and use an isolated stage when the live installation must stay unchanged. Never stop a running game to make a test pass.
