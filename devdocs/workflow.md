# Delegating with Astra

Astra is the coordinating session. The project follows [Duncan Ogilvie’s Vibe Engineering](https://x.com/mrexodia/status/2010157660885176767). Keep goals and test evidence in this directory. Give workers a small code surface and a way to observe failures.

## Setup on a fresh checkout

Use Python 3.10+ and Node.js 22.19+ with npm. From the project root on Windows run

```powershell
npm.cmd ci --prefix tools/astra --ignore-scripts --no-audit --no-fund
node --test tools/astra/workspace.test.mjs
python -B tools/astra.py --self-test
```

The runner uses the existing project credential in Windows Credential Manager. For a new account use `python -B tools/astra.py --configure` from an interactive terminal. It verifies a real edit before saving. An existing `XIV_GLM_API_KEY` environment variable overrides the saved key. Keep credentials out of prompts and files. A catalog listing alone does not establish access to chat. The self-test makes real requests through the configured LiteLLM service.

## A work cycle

Start from the user’s example and the smallest reproducible failure. Ask an explorer to find the code and tests that explain it. Have a separate worker edit the assigned files. Use the commands below as examples for a change to the worker tools. Choose paths and checks appropriate to the task.

```powershell
python -B tools/astra.py --read tools/astra/workspace.mjs --read tools/astra/workspace.test.mjs --task "Trace how a write reaches disk. Identify one uncovered boundary and the expected outcome."

@'
Fix the reproduced boundary case described in the plan. Preserve normal edits.
Inspect the relevant tests, edit only the assigned file, check syntax and report remaining risks.
'@ | python -B tools/astra.py --read devdocs/plan.md --read tools/astra/workspace.test.mjs --write tools/astra/workspace.mjs --check node --check tools/astra/workspace.mjs

python -B tools/astra.py --read tools/astra/workspace.mjs --read tools/astra/workspace.test.mjs --task "Review the implementation against the tests. Look for an unexpected write outside the assignment. Cite evidence."
node --test tools/astra/workspace.test.mjs
```

Workers use Pi’s agent loop, coding tools and OpenAI-compatible provider. They can search and read assigned source, make precise edits or create assigned files, and invoke one fixed check repeatedly. Progress goes to stderr. The final handoff goes to stdout. A failed worker may have partial changes on disk. Check them before retrying. Each invocation starts with fresh context. Pass a short failure excerpt and relevant paths when continuing.

## Boundaries

- The worker reads files on demand. Requested content and check results go to DeepSeek. Grant only relevant source paths. Keep original captures and private data local. Use small sanitized fixtures when necessary.
- Writes occur in this checkout. Only assign exact files to one writer at a time. The check runs as the local user and can execute project code. This is not an OS sandbox. Choose a trusted executable and fixed arguments. Use syntax-only checks or an isolated environment when new code has not been reviewed. Do not grant a general shell.
- Run slow builds and database tests once after integration. Preserve failing examples. For compatibility changes compare stable packet fields or deterministic simulation outcomes and document any ignored differences. Distinguish tests passing, installation and in-game verification.
- Keep handoffs concise. Record the goal, affected paths, checks and first remaining failure. Do not paste whole transcripts, builds or logs into devdocs.
