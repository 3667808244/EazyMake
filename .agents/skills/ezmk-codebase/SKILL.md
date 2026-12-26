---
name: ezmk-codebase
description: EazyMake project architecture — source layout, module responsibilities, data flow, key design patterns, and implementation notes.
---

# EazyMake Codebase

## Directory overview

```
EazyMake/
├── src/
│   ├── main.cpp              # ezmk process entry: startup, top-level dispatch, cleanup
│   ├── commands.cpp          # Top-level help/version/utils handlers
│   ├── common/
│   │   ├── util.cpp, crypto.cpp, file_watcher.cpp, version.cpp, thread_pool.hpp
│   │   ├── cli/              # cli.cpp, argparse.cpp
│   │   ├── build/            # build.cpp, cache.cpp, compile_db.cpp, lockfile.cpp, toolchain.cpp
│   │   ├── i18n/             # i18n.cpp (+ generated locale_data.cpp)
│   │   └── skills/skill_data.cpp  # embedded skill data (generated)
│   ├── project/              # project.cpp, import.cpp, commands.cpp, export/export.cpp
│   ├── pkg/                  # pkg.cpp, commands.cpp
│   ├── config/               # config.cpp, commands.cpp
│   ├── lua_rt/               # lua_api.cpp, ezmk_lua_main.cpp
│   ├── workspace/            # workspace.cpp, workspace_build.cpp, commands.cpp
│   ├── repo/                 # repo.cpp, commands.cpp
│   ├── example/              # example.cpp, commands.cpp (+ generated example_data.cpp)
│   └── vendor/               # Third-party (miniz, Catch2 impl, Lua 5.4.7)
├── include/ezmk/             # Public headers mirroring src/; top-level defines.hpp/commands.hpp
│   ├── i18n-keys.def         # X-macro: single source of truth for all i18n keys
│   └── logo.gen.h, version.hpp # generated headers
├── test/                     # Catch2 unit tests (test_<module>.cpp)
├── docs/online/
│   ├── en/                   # English user documentation
│   └── zh/                   # Chinese user documentation
├── docs/plans/               # Version plans, one directory per series
├── res/
│   ├── locale/               # en.json, zh.json, zh-TW.json
│   ├── examples/             # embedded examples
│   └── static-embed/         # logo.txt, ezmk.zsh completion
├── scripts/                  # Build/check helper scripts (embed-locale.py, check-i18n.py, ...)
├── .agents/skills/           # Agent skills (also embedded user-facing skills)
├── build.sh                  # One-shot build + test script (this repo builds via build.sh, not self-hosted)
├── AGENTS.md                 # AI agent entry point → skill index
├── CHANGES.md                # Changelog index → res/1.x.x_changes.md
└── README.md                 # User-facing documentation
```

## Module responsibilities

### Core pipeline

| Module | File(s) | Responsibility |
|--------|---------|----------------|
| **main** | `src/main.cpp`, `src/commands.cpp`, `src/*/commands.cpp` | Entry and dispatch layers for the ezmk binary. `src/main.cpp` performs startup/cleanup, parses via `ezmk::common::cli::parse()`, and dispatches command groups through `ezmk::<group>::main()`; each group's `commands.cpp` dispatches to its `cmd_*` handlers. Top-level `cmd_help`/`cmd_version`/`cmd_utils` live in `src/commands.cpp`. (`src/lua_rt/ezmk_lua_main.cpp` is the separate entry point of the `ezmk-lua` runtime — same `COMMON_SRC`, own `main()`.) |
| **cli** | `src/common/cli/cli.cpp` | GNU-style argument parsing. Defines `CliArgs` struct with all command options. Command shorthands (`pb`→`project build`, `ki`→`pkg install`, `wl`→`workspace list`, etc.) expanded here. Global `--color=<mode>` consumed here. |
| **argparse** | `src/common/cli/argparse.cpp` | Low-level argument parser — handles `--flag`, `--key=value`, positional args, `--` pass-through. |
| **config** | `src/config/config.cpp` | Parses `ezmk.toml`. Defines all config structs (`ProjectSection`, `CompileSection`, `LinkSection`, `DependsSection`, `InstallSection`, etc.). Also parses `ezmk.lock.json` (via `ezmk::common::build::lockfile::load()`). |
| **build** | `src/common/build/build.cpp` | Build orchestration: source collection, compilation scheduling (via `ThreadPool`), linking, `ezmk project install`. Calls into `cache.cpp` and `toolchain.cpp`. Also owns `pack_project()` — `ezmk project pack` archive creation (there is **no** `src/pack.cpp`). |
| **cache** | `src/common/build/cache.cpp` | Content-hash-based incremental compilation. Reads/writes `record.json` (v2: includes `compiler`, `compiler_version`, `deterministic` fields). Atomic writes via temp → rename. |
| **toolchain** | `src/common/build/toolchain.cpp` | Compiler auto-detection and toolchain descriptor: `detect_toolchain()` (`$CXX`/`$CC` → system g++/clang++ → MSVC fallback; `EZMK_TOOLCHAIN=gcc\|clang\|msvc` override), the MSVC child environment (`msvc_env()` from `vcvars64.bat` + `find_in_env_path()` for absolute cl/link/lib), GCC→MSVC flag translation, and the compiler capability table. **Contract:** the MSVC environment must be injected via `ezmk::common::merge_env(RunOptions&, …)` at every subprocess site — `run_command()` never reads it implicitly, and `CreateProcessW` resolves the executable with the parent `PATH`, so MSVC tools are addressed by absolute path. |

Namespaces follow the directory layout: shared helpers live in `ezmk::common`, `ezmk::common::cli`, `ezmk::common::build`, `ezmk::common::i18n`, or `ezmk::common::skills`; command groups use `ezmk::project`, `ezmk::pkg`, `ezmk::config`, `ezmk::workspace`, `ezmk::repo`, `ezmk::example`; the Lua runtime uses `ezmk::lua_rt`; small shared types such as `FatalError` live in `ezmk::defines`. Export helpers use `ezmk::project::exporter` (not `export`, a C++ keyword).

### Interop & examples

| Module | File(s) | Responsibility |
|--------|---------|----------------|
| **export** | `src/project/export/export.cpp` | `ezmk project export <cmake\|vscode>` — generates `CMakeLists.txt` / `.vscode/` debug trio from `ezmk.toml` (1.2.0+). |
| **import** | `src/project/import.cpp` | `ezmk project import [--from cmake]` — experimental CMake → `ezmk.toml` importer (1.2.0+). |
| **compile_db** | `src/common/build/compile_db.cpp` | `ezmk project cc` — generates `compile_commands.json` for clangd/IDEs (1.1.1+). |
| **example** | `src/example/example.cpp` | `ezmk example` — built-in example catalog (1.2.3+); the table itself is embedded via generated `example_data.cpp`. |

### Workspace

| Module | File(s) | Responsibility |
|--------|---------|----------------|
| **workspace** | `src/workspace/workspace.cpp` | Workspace command group — `ezmk workspace list/build/test/watch/clean/scan` (1.3.0+, scan 1.4.0-dev.7). Parses `ezmk-workspace.toml`; the `-w` redirect target. |
| **workspace_build** | `src/workspace/workspace_build.cpp` | Member-level orchestration: topological layers (Kahn), parallel member build/test, watch loop, response-file fallback for long command lines (1.3.0-dev.2+). |

### Package & repository

| Module | File(s) | Responsibility |
|--------|---------|----------------|
| **pkg** | `src/pkg/pkg.cpp` | Package install/update/list/remove. Handles precompiled packages, header-only packages, platform-aware `lib/` selection. `detect_install_script()` finds install hooks. |
| **repo** | `src/repo/repo.cpp` | Repository add/update/remove/list. Clones git repos, parses `index.toml`, resolves platform-specific package entries (`os_arch_toolchain` triple keys). |

### Cross-cutting

| Module | File(s) | Responsibility |
|--------|---------|----------------|
| **util** | `src/common/util.cpp` | Path normalization, process execution (`run_command()`), color output, SHA-256, `detect_platform_tag()`, `create_targz()`/`create_zip()`, string/vector helpers. |
| **i18n** | `src/common/i18n/i18n.cpp` | Locale loading, `key_name()` mapping (from `i18n-keys.def`), `audit_missing_keys()` debug check. |
| **lua_api** | `src/lua_rt/lua_api.cpp` | Lua C++ API bridge — 23 sandboxed functions. Shared `run_lua_script_with_ctx()` used by build hooks and install hooks. |
| **crypto** | `src/common/crypto.cpp` | SHA-256 hashing (used for cache hashes, package verification, lockfile). |
| **file_watcher** | `src/common/file_watcher.cpp` | Cross-platform file monitoring. Windows: `ReadDirectoryChangesW` + IOCP; Linux: `inotify`; macOS: `kqueue`. 300ms debounce. |
| **project** | `src/project/project.cpp` | `ezmk project new` — scaffolds project from templates. |
| **version** | `src/common/version.cpp` | Version comparison utilities. |
| **lockfile** | `src/common/build/lockfile.cpp` | `ezmk.lock.json` generation, loading, verification. Resolves the active lockfile path (`lockfile_path()` / `legacy_lockfile_path()` / `active_path()`); the legacy `ezmk.lock` (TOML) is read-only fallback and is migrated on the next write. |

## Data flow

```
CLI (cli.cpp) → config (config.cpp) → build (build.cpp) → cache (cache.cpp) → toolchain (toolchain.cpp)
                   ↑                        ↓
              ezmk.toml              pkg/repo (pkg.cpp, repo.cpp)
                                          ↓
                                    Lua hooks (lua_api.cpp)
```

1. **CLI** parses user command → fills `CliArgs`
2. **Config** loads `ezmk.toml` → fills `ProjectConfig`
3. **Build** orchestrates: collect sources → for each source: check cache → if miss, compile via toolchain → link
4. **Cache** checks `record.json`: source hash + header hashes + compile flags → hit (reuse `.o`) or miss (recompile)
5. **Toolchain** provides compiler abstraction: GCC/Clang/MSVC flag translation, platform detection
6. **Pkg/Repo** manage external dependencies — resolved before build

## Key design patterns

### X-macro (i18n)
`include/ezmk/i18n-keys.def` is the single source of truth for all translatable string keys. It generates both the `I18nKey` enum and the `key_name()` mapping at compile time — they can never drift. See `ezmk-i18n` skill for details.

### RAII
Resources managed via RAII throughout: `std::ifstream`/`std::ofstream`, `ThreadPool` (destructor joins), file handles in `FileWatcher`.

### Atomic write (temp → rename)
Cache files (`.o`, `record.json`) are written to temp files first, then renamed — prevents corruption on mid-build failure.

### Thread safety
`ThreadPool` (fixed-size) for parallel compilation. Console output uses a global `std::mutex` for clean interleaved messages. Cache loaded once before compilation, saved once after all tasks complete.

## Files you should NOT modify

- **`src/vendor/**`** — third-party code (miniz, Catch2 impl, Lua 5.4.7)
- **`include/vendor/**`** — third-party headers (Catch2, Lua)
- **`include/ezmk/version.hpp`** — auto-generated by `build.sh`
- **`include/ezmk/logo.gen.h`** — auto-generated by `scripts/embed-logo.py`
- **`src/common/i18n/locale_data.cpp`** — auto-generated by `scripts/embed-locale.py`
- **`src/example/example_data.cpp`** — auto-generated by `scripts/embed-examples.py` (1.2.3+)

## CLI flags not in README

These implementation-relevant flags are not documented in the README command table (the full reference is `docs/online/en/cli.md`):

| Flag | Command(s) | Purpose |
|---|---|---|
| `--disable-git-init` | `project new` | Skip `git init` |
| `--disable-gitignore` | `project new` | Skip `.gitignore` generation |
| `--sha256 <hash>` | `pkg install` | Verify package integrity |
| `-y` | `pkg install`, `workspace scan` | Skip confirmation prompts |
| `--locked` | `pkg install` | Install from lockfile only, error on mismatch |
| `--no-lock` | `pkg install` | Skip lockfile generation |
| `--prefix <path>` | `project install` | Override `[install].prefix` |
| `--dry-run` | `project install`, `workspace scan` | Show what would be done, don't write |
| `--no-headers` | `project install` | Skip header installation |
| `--no-data` | `project install` | Skip data file installation |
| `-j` / `--jobs <N>` | `project build/run/watch`, `workspace build/test/watch` | Parallel compile jobs (0=auto, default) |
| `--profile <name>` | `project build/run/watch` | Apply a build profile (e.g. debug/release) |
| `--no-build-on-start` | `project watch` | Skip initial build in watch mode |
| `-w` / `--workspace` | `project build/test/watch/clean` | Redirect to the workspace command group (watch since 1.4.0-dev.5) |
| `--run` / `-r` | `watch`, `workspace watch` | Run the rebuilt executable after each successful rebuild (1.3.4+; `--` args pass-through 1.4.0-dev.5+) |
| `--format <tar.gz\|zip\|tgz>` | `pack` | Archive format (1.3.5+; `tgz` alias 1.4.0-dev.5+) |

`watch --run` / `-r` (1.3.4+, see `docs/plans/1.3.x/1.3.4.md` and `docs/online/en/cli.md`): after each successful rebuild, the freshly built executable runs **blockingly** on the watcher thread — only valid for `executable` projects (`static`/`shared`/`utils` + `--run` → startup error), and the initial build does not run. 1.4.0-dev.5+: `ezmk watch --run -- <args>` passes everything after `--` to the program on every run.

Commands previously listed here as "not yet in README" are now documented: `ezmk install` (full: `ezmk project install`), `ezmk pkg list` / `ezmk pkg update`, and the lockfile modes (`--locked` / `--no-lock`) are in the README command / advanced-features tables, with full detail in `docs/online/en/cli.md`.

Scope flags (`-p`/`-u`/`-g`): `install` and `repo add` accept only one; others accept combined flags like `-pug`.

### Command shorthands

`ezmk::common::cli::parse()` expands top-level aliases in `argv[1]` before any other parsing. **Source of truth: `k_aliases` table in `src/common/cli/cli.cpp`.** They only apply at the command position — `ezmk project pn` is still an unknown subcommand. Deliberately **not** added to the zsh completion source `res/static-embed/ezmk.zsh`.

- **Single-letter (3)**: `u`→`utils`, `h`→`help`, `v`→`version`
- **Two-letter — Project (8)**: `pn` new · `pb` build · `pr` run · `pc` clean · `pi` install · `pp` pack · `pw` watch · `pt` test
- **Two-letter — Pkg (6)**: `ki` install · `kr` remove · `ks` search · `kn` info · `kl` list · `ku` update
- **Two-letter — Repo (5)**: `ra` add · `rr` remove · `rl` list · `ru` update · `ri` info
- **Two-letter — Workspace (6)**: `wl` list · `wb` build · `wt` test · `wc` clean (all 1.3.3) · `ww` watch (1.4.0-dev.5) · `ws` scan (1.4.0-dev.7)
- **Natural-language top-level aliases (1.1.0-pre.1, same table)**: `build`/`run`/`clean`/`watch`/`install`/`test`/`pack` → `project *`

`example` (1.2.3) will **never** get shorthands (deliberate decision: low-frequency one-shot command; `e`/`ex` collide with shell conventions — see `docs/plans/1.3.x/1.3.3.md` §3.5). `-w` on `project build/test/watch/clean` is a *flag* redirect to the workspace command group (watch since 1.4.0-dev.5) — orthogonal to command-position aliases.

### Global `--color=<mode>`

Consumed by `strip_color_option()` at the top of `ezmk::common::cli::parse()`. Values (case-insensitive): `always`/`enable`/`on`/`16colors`/`256colors`/`truecolor`, `auto`/`default`, `never`/`disable`/`off`. Tokens after `--` are left for pass-through. Sets `ezmk::common::set_color_mode()`; explicit `always`/`never` override `NO_COLOR` (only `auto` honors it). `always` also runs `init_console()` for Windows VT100.

### Global config / language (1.5.0)

`ezmk::config::load_runtime_config(argc, argv)` runs in `main()` **before** `ezmk::common::cli::parse()` and reads two optional files:

- global: `<EZMK_GLOBAL_CONFIG_DIR>/config.toml` (default `/etc/ezmk` / `C:\.ezmk\config`)
- user: `<EZMK_USER_CONFIG_DIR>/config.toml` (default `$XDG_CONFIG_HOME/ezmk` / `%USERPROFILE%\.ezmk\config`)

Merge order: built-in < global < user < project < CLI/env. `[base_dir]` is kept per scope (user `examples`/`logs` override global; `installed_packages`/`repo_cache` stay scope-bound). `--config <file>` replaces the user layer (missing file is fatal), `--no-config` skips both, `--lang <tag>` overrides `EZMK_LANG` and `[settings].natural_language`. Consumers read `ezmk::config::runtime_config()`; do not parse `config.toml` ad hoc.

Docs: `docs/online/en/user-config.md`, `docs/online/en/global-config.md`, `docs/online/en/project-config.md`.

## Configuration system (`ezmk.toml`)

See `README.md` for the TOML example and `docs/online/en/project-config.md` for the full spec. Key sections:

- `[project]` — `name`, `type` (`"executable"` / `"static"` / `"shared"` / `"utils"`), `version` (required), `language` (default `"C++17"`); 1.5.0 adds `build_dir` (empty = global default) and `output_name` (safe basename, empty = name)
- `[compile]` — `flags`, `msvc_flags`, `include_dirs` (default `["include"]`), `src_dirs` (default `["src"]`), `ezmk_macros` (bool, default `true`), `deterministic` (bool, default `false`), `source_date_epoch` (uint64, optional), `jobs` (1.5.0; `0` = auto, unset = global). Sub-table `[compile.macros]` for semantic macro definitions (key-value, supports string/int/bool).
- `[link]` — `flags`, `msvc_flags`, `link_dirs`, `system_target`
- `[depends]` — `lib` (hard deps, missing → error), `want` (optional deps)
- `[utils]` — `tools` array (only for `type = "utils"`)
- `[compile.profile.<name>]` — profile-specific `flags`, `msvc_flags`, `macros` (sub-table). Flags append to base; macros override base on key conflict.
- `[link.profile.<name>]` — profile-specific link `flags`, `msvc_flags`
- `[hooks]` — `pre_build`, `post_build`, `on_failure`: paths to Lua hook scripts
- `[install]` — `prefix`, `bindir`, `libdir`, `includedir`, `sharedir`: install layout
- `[test]` — 1.5.0 adds `timeout` and `report_dir` (unset = global)
- `[pkg]` — 1.5.0 adds `auto_install` (unset = global)
- `[watch]` — 1.5.0: `debounce_ms` (0 = global), `ignore` (appended to global)
- `[pack]` — 1.5.0: `format`, `output_dir` (relative CWD), `name` (safe basename), `exclude` (appended to global)

## Package management

Packages are `.zip` or `.tar.gz` archives compiled to static libraries. Install paths by scope:
- Global: `<ezmk_install_dir>/pkg/`
- User: `~/.local/ezmk/pkg/` (Unix) / `%LOCALAPPDATA%\ezmk\pkg\` (Windows)
- Project: `<project_dir>/.ezmk/pkg/`

**MSVC-aware:** `compile_package()` selects archiver based on `tc.family`: MSVC → `lib.exe`, GCC/Clang → `ar rcs`.

**Header-only packages:** `header_only = true` in the package's own `ezmk.toml` (parsed as `[project].header_only`, `src/config/config.cpp`) skips compilation — only `include/` is copied.

**Platform mapping:** `index.toml`'s `[platform]` section supports `os_arch_toolchain` triple keys with fallback to legacy `os_arch` double keys. `resolve_platform_prefix()` in `repo.cpp` tries triple → double → empty.

See `docs/online/en/pkg.md` for full details.

## Repository management

A repo is a git repository containing `index.toml` + `packages/` directory. `ezmk repo add` clones to local cache; `ezmk repo update` does `git pull`. Local directories supported (`type = "local"`).

Repo registries (JSON, `list.json`) per scope — 1.4.5+; the legacy `list.toml` is still readable and is migrated on the next write (new file written, old file deleted):
- Global: `<ezmk_install_dir>/repo/list.json`
- User: `~/.local/ezmk/repo/list.json` (Unix) / `%LOCALAPPDATA%\ezmk\repo\list.json` (Windows)
- Project: `.ezmk/repo/list.json`

See `docs/online/en/repo.md` for full details.

## Deterministic builds

`[compile]` section supports `deterministic = true` and optional `source_date_epoch` (uint64 Unix timestamp). When enabled:
- **GCC/Clang**: injects `-ffile-prefix-map=<proj_root>=.` + `-frandom-seed=<src_filename>` + sets `SOURCE_DATE_EPOCH`
- **MSVC**: injects `/Brepro` + sets `SOURCE_DATE_EPOCH`
- **Resolution priority**: `[compile].source_date_epoch` in `ezmk.toml` → `SOURCE_DATE_EPOCH` environment variable → git HEAD commit timestamp → `ezmk.toml` mtime

## Lockfile (`ezmk.lock.json`)

JSON file pinning exact dependency versions and content hashes. Written as TOML (`ezmk.lock`) before 1.4.5 — that legacy file is still read, and the next write migrates it to `ezmk.lock.json` (new file written, old file deleted).
- **API**: `ezmk::common::build::lockfile::load()` / `ezmk::common::build::lockfile::save()` / `ezmk::common::build::lockfile::verify()` / `ezmk::common::build::lockfile::depends_changed()` / `ezmk::common::build::lockfile::lockfile_path()` / `ezmk::common::build::lockfile::legacy_lockfile_path()` / `ezmk::common::build::lockfile::active_path()` (the legacy name `ezmk.lock` is a read-only fallback path, removed in 2.0.0)
- **Strict mode**: when `deterministic = true` — missing lockfile or sha256 mismatch → fatal error
- **`--locked` mode**: requires lockfile to exist and match `ezmk.toml`; used in CI to prevent accidental dependency drift

## Safety requirements

See `docs/online/en/safety.md`:
- Global package installs require secondary confirmation
- Installations that would overwrite existing files require secondary confirmation
- Install hook scripts (`.lua`/`.sh`/`.ps1`/`.bat`) are detected via `detect_install_script()` (`include/ezmk/pkg/pkg.hpp`)

## Internationalization (i18n)

String keys live in `include/ezmk/i18n-keys.def` (X-macro). Both `I18nKey` enum and `key_name()` mapping are generated from it. Adding a key = one line in `i18n-keys.def` + a string in `res/locale/en.json` **and** `res/locale/zh.json`, then rebuild. Debug builds run `audit_missing_keys()`. See `ezmk-i18n` skill for the full workflow.

## Workflow rules (for contributors)

1. **Commit per phase** — after completing each execution phase, make a Git commit. Do NOT squash unrelated phases.
2. **All phases done** → update `AGENTS.md`, `CHANGES.md`, `plan.md`, `docs/plans/README.md`
3. **Push** after documentation is current.
