# AGENTS.md

EazyMake is a simple C/C++ build tool (CLI named `ezmk`), based on GCC/g++ (MSYS2 on Windows). Design philosophy: ease of use over feature richness. **See `README.md` for user-facing documentation.**

DSH loads this file and the skills under `.agents/skills/`. The `.claude/` tree keeps one-line compatibility references only.

## Skills

This project provides the following skills for AI coding agents. Load the relevant skill for your task:

| Skill | File | When to load |
|-------|------|--------------|
| Build | `.agents/skills/ezmk-build/SKILL.md` | Building, modifying `src/` or `build.sh` |
| Test | `.agents/skills/ezmk-test/SKILL.md` | Running/writing tests |
| Codebase | `.agents/skills/ezmk-codebase/SKILL.md` | Understanding architecture, config, CLI flags, subsystems |
| i18n | `.agents/skills/ezmk-i18n/SKILL.md` | Modifying translations or `i18n_keys.def` |
| Planning | `.agents/skills/ezmk-planning/SKILL.md` | Working on version plans (`docs/plans/`, `plan.md`) |
| Workflow | `.agents/skills/ezmk-workflow/SKILL.md` | Executing a version lifecycle — dev / pre / formal-release stages, commit conventions, release gate |
| Repo | `.agents/skills/ezmk-repo/SKILL.md` | Managing packages in the official EazyMake repository |
| Publish | `.agents/skills/ezmk-publish/SKILL.md` | Distributing a release to winget / Homebrew (manifests, formula, submission, pitfalls) |
| Build (user project) | `.agents/skills/ezmk-user-build/SKILL.md` | Building a C/C++ project managed by EazyMake (`ezmk project build`, profiles, parallel compilation) |
| Config (user project) | `.agents/skills/ezmk-user-config/SKILL.md` | Configuring an EazyMake project (`ezmk.toml` structure, sections, common patterns) |
| Pkg (user project) | `.agents/skills/ezmk-user-pkg/SKILL.md` | Managing third-party packages in an EazyMake project (install / update / list / remove) |
| Test (user project) | `.agents/skills/ezmk-user-test/SKILL.md` | Running tests in an EazyMake-managed project (test configuration, Catch2 integration, custom commands) |

## Quick reference

- Build: `bash build.sh`
- Test: `bash build.sh test`
- Build project: `ezmk build` (full: `ezmk project build`)
- Run project tests: `ezmk test` (full: `ezmk project test`)
- Source code: `src/` (core) + `include/ezmk/` (public headers) + `test/` (Catch2 tests)
- Third-party code in `src/vendor/` and `include/vendor/` — do not modify.
