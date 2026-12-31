# Coding Standards

Judgement-call conventions enforced during implementation and code review. Mechanical formatting, lint, and compiler rules live in `.clang-format`, `client/pyproject.toml`, and `Makefile` (`make check`, `make test-san`).

## File Layout & Section Grouping

- Group related constants, types, helpers, and public functions into logical sections within each file.
- Mark sections with a 75-dash banner:

```c
// ---------------------------------------------------------------------------
// <Section Name>
// ---------------------------------------------------------------------------
```

```python
# ---------------------------------------------------------------------------
# <Section Name>
# ---------------------------------------------------------------------------
```

- Keep module responsibilities single-purpose:
  - Keep layout and collision modules (`world`) focused on spatial geometry; place enum stringizers and type helpers with their types.
  - Keep serializers focused on formatting already-computed domain state rather than deriving gameplay state inline.

## Control Flow & Public APIs

- Prefer flat control flow with guard clauses and early returns instead of deeply nested `if` ladders.
- Manage Python resource lifecycles with `with`, `contextlib.ExitStack`, and `contextlib.suppress` instead of boolean init flags or nested `try/finally` blocks.
- Add a concise comment on non-obvious public declarations in `.h` files stating what the function computes or enforces.

## Naming & Types

- Name functions and variables for what they hold or compute while keeping identifiers short and idiomatic (e.g., `sock`, `key_map`, `format_player_status`); avoid vague words (`owner`, `provider`, `normalize`, `hint` for live status) and overly verbose phrase names.
- Verify every function name matches its docstring and return value.
- Replace ambiguous multi-meaning tuples (such as `tuple[int, ButtonMask]` representing two distinct concepts) with a small named `@dataclass(frozen=True)`.

## Issue Scope Discipline

- Implement only what the active issue requires. Omit unreferenced constants, struct fields, helper functions, and package dependencies meant for later issues.

## Commits & Pull Requests

- Split commits cleanly by functional unit rather than one monolithic commit per issue.
- When applying requested formatting or small review cleanups on an open PR, amend the target commit and push with `--force-with-lease`.
- After amending public symbols or control-flow structure on an open PR, update the PR body summary so it stays aligned with the code.
- Keep public issue titles, PR titles, and repository docs free of course-assignment lab labels.
- When a PR includes large lockfiles or generated files (such as `client/uv.lock`), note the core-code vs. generated-file diff breakdown in the PR Summary.
