# .claude/

Project-specific Claude Code configuration. Everything here except `settings.local.json`
is checked in, so any machine that clones the repo gets the same setup.

## What lives where

- **`CLAUDE.md`** — auto-loaded into every conversation. Top-level rules and pointers.
- **`agents/`** — specialised subagents (`esp-idf-expert`, `matter-expert`,
  `embedded-debugger`, `code-reviewer`).
- **`commands/`** — slash commands: `/build`, `/flash`, `/monitor`, `/menuconfig`.
- **`docs/`** — durable project knowledge. `product.md` is the one to read first.
- **`dev/`** — feature notes, `proposed/` → `active/` → `closed/`. Plans live on disk, not
  in chat.
- **`rules/`** — hard rules for generated code.

There is no local `hooks/` folder. Formatting and comment linting come from `claude-kit`.

## claude-kit

`settings.json` registers the `claude-kit` marketplace and enables two plugins:

| Plugin | What it brings |
| --- | --- |
| `core@claude-kit` | `stop-slop`, `grill-me`, `plan-interrogation`, `karpathy-guidelines`, `dev-docs`, the `ponytail` family · MCP: context7, serena |
| `esp-idf@claude-kit` | `comment-style` skill · `format-cpp` and `comment-lint` hooks · `/clean` and `/size` commands · clangd LSP |

Run `/plugin` once after cloning to sync them. `clangd` must be on PATH or the LSP fails
to start and every session logs an error.

Other kit plugins are deliberately off: `pr-review-toolkit` costs about 2k tokens of
always-on context, and `security-guidance` runs an LLM diff review on every Stop. Turn
them on in `settings.json` if the project grows into wanting them.

## Onboarding a new machine

1. Clone the repo.
2. `/plugin` to sync claude-kit.
3. `idf.py set-target esp32s3`, then build — see `docs/build-and-flash.md`.
4. Read `docs/product.md` and `docs/hardware.md`.

## Updating

If you hit a non-obvious bug or settle a convention, write it into `docs/known-issues.md`
or the matching `rules/*.md`. Don't let knowledge live only in chat.
