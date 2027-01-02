# CLI Reference

Authoritative reference for the `ezmk` command line and environment variables.
This document is the single source of truth; the README command tables are a
quick-start subset. For behavior details see the per-topic docs
(`pkg.md`, `repo.md`, `utils.md`, `project-config.md`, `cache.md`, `safety.md`).

## Synopsis

```
ezmk <command> [subcommand] [options] [arguments]
ezmk <shorthand> [options] [arguments]
```

Global options may appear on any command (see [Global options](#global-options)).

---

## Installation

### Linux / macOS / MSYS2

```bash
curl -fsSL https://raw.githubusercontent.com/3667808244/EazyMake/main/install.sh | bash
```

Builds from source and installs `ezmk` to `$HOME/.local/bin`. See [README](../../../README.md#quick-start) for customization options and environment variables.

The Unix installer also installs the manual pages — `man ezmk`, `man 1 ezmk-lua`, `man 5 ezmk.toml` and `man 5 ezmk-workspace.toml` — under `$PREFIX/share/man/man1` and `$PREFIX/share/man/man5`. Set `EZMK_NO_MAN=1` to skip them; with a non-standard `PREFIX` the installer prints the `MANPATH` line to add. See [Man Pages](technical.md#man-pages).

### Windows (winget)

```powershell
winget install EazyMake.EazyMake
```

Installs the portable `ezmk.exe` from the Windows release zip and exposes the `ezmk` command on your `PATH` (no admin required; the manifest is published in the community `microsoft/winget-pkgs` repository). Update with `winget upgrade EazyMake.EazyMake`. The same zip carries `ezmk-lua.exe`. Windows ships no `man` command, so no manual pages are installed.

### Windows (native, no MSYS2)

```powershell
# Download and run the PowerShell installer:
.\install.ps1

# Or one-line remote execution:
irm https://raw.githubusercontent.com/3667808244/EazyMake/main/install.ps1 | iex
```

Downloads the prebuilt `ezmk.exe` from GitHub Releases, verifies SHA-256, installs to `%LOCALAPPDATA%\ezmk\bin`, and configures user PATH. Supports `-Version`, `-InstallDir`, `-NoPath`, `-DryRun` parameters. See [README](../../../README.md#quick-start) for details.

### Behind restricted networks (Gitee mirror)

On some networks (e.g. mainland China) GitHub's `raw` and release assets are unreachable. Swap the installer URL for the Gitee mirror — the script falls back to Gitee for binary downloads, the source `git clone`, and official repo registration automatically.

```bash
# Linux / macOS / MSYS2
curl -fsSL https://gitee.com/egglzh/EazyMake/raw/main/install.sh | bash
```

```powershell
# Windows
irm https://gitee.com/egglzh/EazyMake/raw/main/install.ps1 | iex
```

Set `EZMK_INSTALL_MIRROR` to point at your own mirror; set it to an empty string to use GitHub only.

---

## Top-level aliases (1.1.0+)

For convenience, the most-used `project` subcommands are also available as
top-level commands:

| Alias | Full form |
|-------|-----------|
| `ezmk build` | `ezmk project build` |
| `ezmk run` | `ezmk project run` |
| `ezmk clean` | `ezmk project clean` |
| `ezmk watch` | `ezmk project watch` |
| `ezmk install` | `ezmk project install` |
| `ezmk test` | `ezmk project test` |
| `ezmk pack` | `ezmk project pack` |

Both forms are equivalent — all flags and arguments work the same way. The short
forms are recommended for daily use; the full `project <action>` forms are kept for
scripting and muscle memory.

> **Why two forms?** The aliases were introduced (1.1.0-pre.1) to lower the barrier
> for newcomers — `ezmk build` beats `ezmk project build` for daily use. The full
> form is kept so scripts and habits stay unambiguous and unbroken.

---

## `project` — build your code

| Command | Description |
|---|---|
| `ezmk project new <name> [--type <t>]` | Scaffold a new project |
| `ezmk build [build-opts]` | Incremental build (full: `ezmk project build`) |
| `ezmk run [build-opts] [-- <program args>]` | Build and execute (full: `ezmk project run`) |
| `ezmk clean` | Remove cache and temp files (full: `ezmk project clean`) |
| `ezmk install [install-opts]` | Install build artifacts to prefix, 1.1.0+ (full: `ezmk project install`) |
| `ezmk pack [--output <dir>] [--precompiled] [--format <tar.gz\|tgz\|zip>]` | Package as `.tar.gz` (default: **source package**, platform-independent; `--precompiled` produces a prebuilt archive, `static` only; `--format zip` picks the zip archiver, 1.3.5+; `tgz` = `tar.gz` alias, 1.4.0-dev.5+), 1.1.0+ (full: `ezmk project pack`) |
| `ezmk watch [build-opts] [--no-build-on-start]` | Watch sources and auto-rebuild (full: `ezmk project watch`) |
| `ezmk test [test-opts]` | Build and run project tests, 1.1.0+ (full: `ezmk project test`) |
| `ezmk project cc [-o <path>] [--profile <p>]` | Generate `compile_commands.json` for clangd/LSP, 1.2.0+ |
| `ezmk project export <cmake\|vscode> [flags]` | Generate build config from `ezmk.toml` (single-direction snapshot) — `cmake`: `CMakeLists.txt`, 1.2.0+; `vscode`: `.vscode/` debug trio, 1.4.0-dev.1+ |
| `ezmk project import [--from <fmt>] [--overwrite]` | Import a CMake project into `ezmk.toml` (experimental, single-direction snapshot), 1.2.0+ |

**`--type <t>`** (for `new`): `executable` (default) · `static` · `shared` · `utils`.

**`ezmk.toml` upward search (1.2.0-dev.7+):** every command that needs a project
config (`build` / `run` / `clean` / `install` / `pack` / `watch` / `test` /
`project cc` / `project export`, …) looks for `ezmk.toml` by walking **up at most
5 parent directories** from the current directory — so `ezmk build` / `ezmk test`
work straight from a subdirectory, just like `git`. The found directory is the
project root; artifacts, caches and `.ezmk/*` (cache / pkg / repo) all live under
it. If none is found within 5 levels, commands that require a config fail with a
clear message (`clean` falls back to the current directory). Creation commands
like `project new` / `project import` do not depend on an existing config.

**`project import`** converts the current directory's `CMakeLists.txt` into a
fresh `ezmk.toml` (single-direction snapshot — after import, `ezmk.toml` is the
source of truth). `--from` defaults to `cmake` and is case-insensitive. It
refuses to overwrite an existing `ezmk.toml` unless `--overwrite` is given, and
aborts (without writing anything) on unsupported non-standard CMake constructs
(custom commands, generator expressions, `function()`/`macro()`,
`pkg_check_modules`). **Experimental** — verify library links and platform
macros after import. See [migrate-from-cmake.md](migrate-from-cmake.md) for
supported/unsupported constructs and manual migration steps.

**Language standard is imported (1.4.0-dev.4+):** `CXX_STANDARD N` /
`C_STANDARD N` (from `set_target_properties`) and `cxx_std_N` / `c_std_N`
(from `target_compile_features`) map to a range `[project].language =
">=CPP<N>"` (or `">=C<N>"`; `CXX_EXTENSIONS ON` → the `GNU` prefix
`">=GNUCPP<N>"`) — CMake's "at least N" semantics, compatible with 1.3.1
ranges. Without a declared standard, the `LANGUAGES` fallback stays
(`CXX` → `C++17`, `C` → `C17`).

**`project export cmake` confirms the toolchain capability (1.4.0-dev.4+):**
when the exported `CXX_STANDARD` / `C_STANDARD` exceeds the target toolchain's
capability (`max_supported_std`), the generated CMakeLists.txt carries a
comment (`# CXX_STANDARD 17 exceeds the target toolchain capability (CPP11)`)
instead of silently changing the value — the CMake project decides.

**`project export vscode` (1.4.0-dev.1+)** generates the VS Code debug config
trio under `.vscode/` from `ezmk.toml` — `launch.json`, `tasks.json` and
`settings.json` (single-direction snapshot; regenerate, don't hand-edit):

- **launch.json** picks the debugger per platform/toolchain: Windows+MSVC →
  `cppvsdbg` (requires the VS Code C++ extension / Visual Studio); Linux
  (GCC/Clang) and Windows (GCC/Clang) → `cppdbg` with `miDebuggerPath` set to
  `gdb`/`lldb` by the detected compiler; macOS (Clang) → `lldb`. `program` points
  at `${workspaceFolder}/build/<name>` (`.exe` on Windows), and `preLaunchTask:
  "ezmk-build"` triggers an incremental build before debugging.
- **tasks.json** defines the `ezmk-build` shell task (`ezmk build`, plus
  `--profile <name>` when `--profile` was given — including the
  `[compile].default_profile` fallback). Dependency include paths/macros are not
  hardcoded: `ezmk build` injects them at build time (single source of truth).
- **settings.json** prefers `compile_commands.json` (when
  `[compile].compile_commands = true` or the file exists) via `clangd.arguments`;
  otherwise it falls back to `C_Cpp.default.includePath` (project includes +
  `-I` dirs + installed package includes) and `C_Cpp.default.defines` (EZMK_*
  standard macros + `[compile].macros`).

Existing files are refused unless `--overwrite` is given. The cmake-only flags
(`-o` / `--resolve` / `--glob` / `--no-glob`) are rejected for this target.
See [project-config.md](project-config.md) for the config fields these files mirror.

**Companion runtime: `ezmk-lua` (1.2.0-dev.8+).** `ezmk project export cmake`
maps `[hooks]` `pre_build` / `post_build` to `add_custom_command` calls that
invoke the standalone `ezmk-lua` binary, which ships alongside `ezmk` in every
install channel:

```
ezmk-lua <hook.lua> [--project-root <dir>] [--profile <name>] [--output <path>]
```

It runs the hook in an **unrestricted** Lua environment (a strict superset of the
build sandbox) and builds the `ctx` table (`output` / `project_root` / `profile`)
from the CLI flags. The generated CMake locates it via
`find_program(EZMK_LUA ezmk-lua)` and falls back to a `message(WARNING)` when it
is not installed (hook post-processing is skipped, never fatal). `on_failure`
has no CMake equivalent and is not exported. See the `hooks` section in
[project-config.md](project-config.md) for the full mapping.

**`build-opts`** (shared by `build` / `run` / `watch`):

| Flag | Purpose |
|---|---|
| `--disable-cache` | Force recompilation; writes no cache entries and empties the record (1.4.2) |
| `--verbose` / `-v` | Show full compile commands and cache hits |
| `-j <N>` / `--jobs <N>` | Parallel compile jobs; `0` = auto (`hardware_concurrency`), the default |
| `--profile <name>` | Apply a build profile from `[compile.profile.<name>]` / `[link.profile.<name>]` |
| `--auto-update` | Run `ezmk repo update -pug` before building (default off) |
| `--compile-commands` | **1.1.1+** Write `compile_commands.json` after a successful link for this invocation only (same as `[compile].compile_commands = true`). Since 1.99.0-dev.3 generation also happens by default via `[settings].auto_update_compile_command = true`; this flag still forces it when the global/user setting is `false` |

> **Why `-j 0` is the default?** Auto-parallelism (`hardware_concurrency`) gives a
> good speedup with zero configuration. Note also that since 1.4.2
> `--disable-cache` writes **no** cache entries and leaves `record.json` empty —
> it is a one-shot escape hatch to a clean incremental state, not a cold-cache
> mode; the following build simply starts from scratch again.

> **Build timing detail (1.2.0+):** `ezmk build -v` always prints a per-file
> compile-time breakdown, slowest first. Without `-v`, a build that takes over
> 5s automatically prints the 10 slowest units. No config, no extra flags — only
> actually-compiled (non-cached) files are listed. Both the breakdown and the
> total-time line require the parallel path (more than one job **and** more than
> one source); with `-j 1` or a single-source build, no timing output is printed.

**`new`-only flags:**

| Flag | Purpose |
|---|---|
| `--disable-git-init` | Skip `git init` |
| `--disable-gitignore` | Skip `.gitignore` generation |

**Generated template (1.2.0+):** `project new` scaffolds a template with built-in
`[compile.profile.debug]` (`-g -O0` / `/Zi /Od`) and `[compile.profile.release]`
(`-O2 -DNDEBUG` / `/O2 /DNDEBUG`) profiles and sets `default_profile = "debug"` — so a
plain `ezmk build` is debuggable out of the box, and `ezmk build --profile release`
switches to the optimized build. Base `[compile].flags` are warnings-only (`-Wall -Wextra`). **1.4.9+:** the `release` profile also enables `export_objs = true`, so `ezmk build --profile release` additionally produces `build/obj_files.zip`.

**Per-type source templates (1.2.1+):** `project new` now generates sources
differently depending on `--type`:

| `--type` | Generated files |
|---|---|
| `executable` (default) | `src/main.cpp` (Hello world entry, unchanged) |
| `static` / `shared` | `include/<name>.hpp` (sample public API) + `src/<name>.cpp` (implementation), **no `main.cpp`** |
| `utils` | No C++ code — only the `utils/` directory (for Lua scripts) |

Library templates **keep the original project name in file names** (`my-lib` →
`include/my-lib.hpp` + `src/my-lib.cpp`), and the C++ **namespace replaces `-` / `.` /
spaces with `_`** (`my-lib` → `namespace my_lib`); headers are guarded with
`#pragma once`. The generated `ezmk.toml` also ends with a **commented-out `[test]`
example section** (`# [test]` / `# framework` / `# dirs` / `# default_profile` /
`# include_dirs` / `# link_targets`) — uncomment and fill it in to use `ezmk test`;
pure comments have zero parse impact, and the fields match the `[test]` config
exactly (including the 1.2.0-dev.12 additions; the deprecated `flags` is
deliberately not shown).

**`watch`-only flags:**

| Flag | Purpose |
|---|---|
| `--no-build-on-start` | Skip the initial build; wait for the first change |
| `--run` / `-r` | **1.3.4+** Run the executable after each **successful** rebuild (blocking); watch resumes when the program exits |

**`watch --run` (1.3.4+):** after every successful rebuild the freshly built executable runs **blockingly** on the watcher thread — change detection is naturally paused while the program runs and resumes when it exits (zero process management). Non-zero exits only **warn** (watch keeps looping). Only valid for `executable` projects (`static`/`shared`/`utils` + `--run` → startup error). The **initial** build does not run — the first run happens after the first change. Behavior without `--run` is unchanged. Ctrl+C terminates the child and watch together (same foreground process group). A long-running program (server/GUI) pauses watching until it exits — press Ctrl+C to stop.

**`watch --run -- <args>` (1.4.0-dev.5+):** arguments after `--` are passed to the watched executable on **every** run — `ezmk watch --run -- --verbose input.txt` runs the rebuilt program as `./exe --verbose input.txt`. Without `--`, the program runs with no arguments (behavior unchanged). `--` terminates flag parsing first (GNU convention), so the args may themselves start with `-`.

**Watch robustness semantics (1.4.2):**
- **A failure is no longer a silent hang.** If the platform watch thread dies on a
  hard error (or no watched directory can be opened at all), `ezmk watch` prints
  `file watcher stopped unexpectedly; leaving watch mode` and exits with **status
  1** instead of spinning as if it were still watching. A clean Ctrl+C stop still
  exits 0.
- **Disappearing directories recover.** A watched directory that is deleted or
  renamed at runtime loses its kernel watch; a repair pass retries every **2
  seconds** and re-arms it once the directory is back (one warning per
  directory).
- **The watcher never rebuilds because of its own output.** `build/`, `.ezmk/`
  and `.o` / `.d` / `.tmp` artifacts are ignored, so a build cannot trigger the
  next build.
- **Recursive watching (1.5.0-dev.12).** Linux/macOS now watch the whole
  subtree: every existing subdirectory gets its own watch, and new
  subdirectories are discovered by the 2-second repair pass. Hidden
  ('.'-prefixed) and `build/` directories are pruned, and directory symlinks
  are never followed. Windows keeps `ReadDirectoryChangesW` subtree watching.

**`install`-only flags:**

| Flag | Purpose |
|---|---|
| `--prefix <path>` | Override `[install].prefix` |
| `--dry-run` | Show what would be installed without copying |
| `--no-headers` | Skip header installation |
| `--no-data` | Accepted but currently a **no-op** — data-file installation is not implemented; only binary, libraries and headers are installed |

**`pack`-only flags:**

| Flag | Purpose |
|---|---|
| `--output <dir>` | Output directory (default `.`); usable by every project type |
| `--precompiled` | **1.2.5+** Produce a prebuilt archive (`include/` + `lib/` + marker) instead of the default platform-independent source package — **`type = "static"` only** |
| `--format <tar.gz\|tgz\|zip>` | **1.3.5+** Archive format (default `tar.gz`, unchanged; `zip` uses the vendored miniz writer). **1.4.0-dev.5+** `tgz` is a case-insensitive alias for `tar.gz` (normalized at parse time; the archive name stays `name-version.tar.gz`). All formats contain the same files (identical stage contents) and ship a `<archive>.sha256` sidecar |

> **`pack` writes a `.sha256` sidecar (1.3.5+):** every successful pack writes `<archive>.sha256` (`<hash>  <filename>`) — same format for `tar.gz` and `zip`; a pure add-on that does not affect existing consumers. `.deb` / `.rpm` are deliberately out of scope (use `fpm` + `ezmk project install --prefix <staging>`).

**`test`-only flags:**

| Flag | Purpose |
|---|---|
| `--framework` / `-f <catch2\|ezmk>` | Temporarily override `test.framework` |
| `--filter <pattern>` | Filter test names (Catch2: test name; ezmk: plain **filename substring** — no glob/wildcards) |
| `--profile <name>` | **1.2.0-dev.12+** Temporarily override `test.default_profile` (symmetric with `ezmk build --profile`) |
| `--verbose` / `-V` | Print the test build's compile/link commands and each test's own stdout. Catch2 is deliberately **not** given `-s`, so passing cases are never listed individually |
| `--report <fmt>[:<path>]` | **1.3.2+** Write a machine-readable test report. Format `junit` (default path `<proj_root>/.ezmk/test-results/junit.xml`); a custom relative `<path>` resolves against the project root. **Catch2** additionally accepts any Catch2 reporter name (`json`, `xml`, `sonarqube`…) — forwarded as `-r <fmt>::out=<file>`, with the console summary untouched. The **EZMK** built-in framework supports only `junit` (other formats error with a hint to use Catch2). The report is an add-on: it never changes the test exit code. `--filter` and `--report` compose (the report covers only the filtered cases). `ezmk workspace test --report ...` forwards the flag to every member, each writing its own report file |

`ezmk run` (and its full form `ezmk project run`) passes everything after `--` to the built program.

> **`test` always builds first (1.3.0+):** `ezmk test` always runs an **incremental build** before collecting/compiling/running tests — near-zero cost when artifacts are fresh (one info line + cache hit); this removes the stale-artifact trap where tests ran against old objects after sources changed. `utils` projects have no compiled artifact and skip the build.

> **`pack --precompiled` always builds first (1.3.0+):** `--precompiled` runs an **incremental build** before packing, so the archive is always packed from fresh artifacts; the post-build artifact check stays — a build that fails to produce the archive does not silently pack a stale one. The default source package (platform-independent, compiled on the consumer side) does not trigger a build.

---

## `workspace` — manage a set of projects (1.3.0+)

A workspace is a **collection of independent projects (members) under one directory**: `ezmk-workspace.toml` declares the members and `ezmk workspace build / test / clean` manages them in batch. Members may declare **one-way acyclic dependencies**; builds are topologically ordered with intra-layer parallelism and sibling artifacts injected automatically — covering the most common monorepo shape: a shared base library plus several executables.

| Command | Description |
|---|---|
| `ezmk workspace list` | List members (name / type / workspace deps); invalid members show their reason |
| `ezmk workspace build [-j N] [--stop-on-error] [--member <name>...]` | Build all members topologically (dependency layers first, parallel within a layer) |
| `ezmk workspace test [-j N] [--stop-on-error] [--member <name>...] [--report <fmt>[:<path>]]` | Run member tests; members without tests are skipped (not an error). **1.3.2+** `--report` is forwarded to every member — each writes its own report file |
| `ezmk workspace watch [-j N] [--stop-on-error] [--member <name>...] [-r]` | **1.4.0-dev.5+** Watch **all** members and rebuild on change (member-level watch; Ctrl+C stops every member watcher together) |
| `ezmk workspace clean [--member <name>...]` | Clean members in reverse dependency order (same semantics as single-project `ezmk clean`: caches/temp only, `build/` artifacts kept) |
| `ezmk workspace scan [<dir>] [--dry-run] [-y]` | **1.4.0-dev.7+** Scan a directory tree for ezmk projects; create or merge-update `ezmk-workspace.toml` (one-shot adoption of existing projects) |

The config file is **`ezmk-workspace.toml`** (independent of `ezmk.toml`; a root may be both a project and a workspace):

```toml
[workspace]
name = "my-ws"                    # optional
members = ["apps/tool-a", "apps/tool-b", "libs/strutil"]   # required, non-empty

[workspace.options]
default_jobs = 4                  # optional, default 0 = auto (hardware concurrency)
stop_on_error = false             # optional, default false
```

Each member keeps its own `ezmk.toml`; declaring a sibling dependency is one line (nothing else changes in the member's config):

```toml
[depends]
workspace = ["strutil"]           # sibling member (basename or full relative path)
```

Dependency constraints: **one-way acyclic** (cycles / self-loops rejected at config time) + the depended-on member must be `type = "static"` (its `build/lib<name>.a` is reused); no versions (develop-and-use; version/snapshot semantics belong to packages). See the `[depends]` section of [`project-config.md`](project-config.md).

**`-w` / `--workspace` redirect (on `build` / `test` / `watch` / `clean`):** `ezmk build -w` ≡ `ezmk workspace build`, `ezmk watch -w` ≡ `ezmk workspace watch` (the workspace root is located upward from any subdirectory). It is **not** "build both the project and the workspace"; without `-w`, a member-internal `ezmk build` keeps single-project semantics (builds only the current member, injecting **already-existing** sibling artifacts).

**`--member <name>` = target member + dependency closure:** builds only the named member and its **dependencies** (dependencies build first in topological order so artifacts are fresh); `--member apps/tool-a` and `--member tool-a` (basename) are equivalent. To build **a single member without the closure** → `cd <member> && ezmk build`. An unknown member is an error.

**`--stop-on-error` (`build` / `test`):** after the first failure the scheduler **stops dispatching new tasks** — not-yet-started members of the current layer and all later layers are marked `skipped`; members already running **finish naturally, never killed**. The summary reports succeeded / failed / skipped; any failure gives a non-zero exit. Without the flag, all members run and failures are summarized. `clean` does **not** support the flag (no dependency semantics).

**`workspace watch` (1.4.0-dev.5+):** runs `ezmk watch` in **every selected member** concurrently (member-level watch — each member keeps its own project semantics, incremental cache and output). Member output is aggregated with a `[member]` prefix. All selected members' watchers start together and stop together on Ctrl+C (each member watch handles its own SIGINT) — since 1.4.2 `-j` is **accepted but does not limit watch concurrency** (watch tasks are long-lived, so one thread per member is started; `-j` only still appears in the start message). `--member <name>` selects the member + its dependency closure; `--run`/`-r` is forwarded to **executable** members only (`static` members watch without `--run` — the flag has no meaning for a library). **Concurrency caveat:** a dependent member reads the depended-upon member's `build/` artifacts during its own rebuilds — while the depended-upon member is rebuilding, a dependent may briefly see a half-written sibling artifact (the next rebuild self-heals). Members are started in topological order (dependencies first) to minimize the window; if this causes link flakiness, watch only the needed subset with `--member`.

**`-j N` / `--jobs N`:** intra-layer parallelism; precedence `-j` > `[workspace.options].default_jobs` > hardware concurrency.

**Sibling artifact injection (member self-discovery, zero environment variables):** the member's build process locates the workspace, resolves its own `[depends] workspace`, and injects `-I <ws>/<m>/include` (only if it exists) + `-L <ws>/<m>/build -l<m>` (only if `lib<m>.a` exists) — **no `EZK_WS_*` environment variable is read**, so injection size does not grow with workspace size. The injected `-I` enters the compile signature: injected parameters change → dependents recompile automatically. When a sibling artifact is missing (standalone build), a hint to run `ezmk workspace build` first is printed and the build continues — a missing link will fail naturally.

**Incremental semantics:** changing a library `.cpp` → the library rebuilds + dependents **relink only**; changing a library `.h` → dependents **recompile automatically** (their depfile tracks the injected headers). No manual `clean` needed.

**Pure container root:** a directory with only `ezmk-workspace.toml` (no `ezmk.toml`) makes `ezmk build` print a hint to use `ezmk workspace build` (or `ezmk build -w`); when the root is also a project, behavior is unchanged.

**`workspace scan` (1.4.0-dev.7+):** one-shot adoption of an existing directory tree — recursively scans for subdirectories containing `ezmk.toml` and writes/updates `ezmk-workspace.toml`, so you never hand-write `members` again. Key points:

- **Locate:** `<dir>` defaults to the current directory; if a workspace root exists at `<dir>` or upward, that root is scanned (running `scan` inside a member subdirectory updates the root file); otherwise `<dir>` becomes a new workspace root.
- **Skip rules:** hidden entries (`.` prefix, e.g. `.git`/`.ezmk`) are **skipped silently**; **nested workspace roots** (the whole subtree containing its own `ezmk-workspace.toml`) and directories escaping the root via symlink are **printed with their skip reason**. The scan root itself is never a member, even when it has its own `ezmk.toml`.
- **Write:** file absent → created (`[workspace] members = [...]`); **file present → merged** — `name` / `[workspace.options]` / existing members / comments are preserved, only missing members are appended (deduped, existing order kept), so re-scanning acts as a sync. Vanished members are **not** removed (removal is a manual operation).
- **Confirmation:** merging prompts interactively ([y/N]); `-y` accepts, `--dry-run` previews without writing. An empty scan reports nothing found and writes nothing.
- **Shorthand:** `ws` → `workspace scan`. Member dependencies (`[depends] workspace`) are **not** auto-inferred — that is user intent; declare them by hand after adopting.
- Examples: `ezmk ws` (create at cwd), `ezmk ws -y` (merge without prompting), `ezmk workspace scan some/dir --dry-run` (preview).

---

## `pkg` — manage packages

| Command | Description |
|---|---|
| `ezmk pkg install [scope] [pkg-opts] <file\|url\|name>` | Install a package |
| `ezmk pkg remove [scope] <name>` | Remove a package |
| `ezmk pkg search [scope] <name>` | Search registered repos |
| `ezmk pkg info [scope] <name>` | Show package details |
| `ezmk pkg list [scope]` | List installed packages (0.2.3+) |
| `ezmk pkg update [scope] <name>` | Update a package from repos (0.2.3+) |
| `ezmk pkg update [scope] --all` | Update all installed packages (0.2.4+) |

**`install` options** (`-y` is also accepted by `pkg update`, 1.4.2+; `--sha256`, `--locked`, `--no-lock`, `--branch` remain install-only):

| Flag | Purpose |
|---|---|
| `--sha256 <hash>` | Verify archive integrity before installing |
| `-y` / `--yes` | Skip confirmation prompts (non-interactive) — also accepted by `pkg update` |
| `--locked` | Install only against the existing `ezmk.lock.json` — error on mismatch (1.1.0+) |
| `--no-lock` | Skip `ezmk.lock.json` generation (1.1.0+) |
| `--branch <ref>` | Git URL sources: clone this branch/tag/commit (1.4.1+) — beats the URL's `#<ref>` fragment |

> **`pkg update` (1.4.2+):** accepts `-y` / `--yes` for unattended updates, and exits
> **non-zero** when any update failed; `--all` counts each package as updated /
> cancelled / failed (a cancelled package is not counted as updated).

**`install` source argument** can be a local file/archive, a local directory, a
download URL, a registered-repo **name**, or a **git repository URL** (1.4.1+):
`git@host:user/repo.git`, `git://host/repo.git`, `file:///path/repo.git`, or any
`…repo.git` URL — with an optional `#<ref>` fragment for branch/tag/commit
selection. Git sources are pinned by their commit SHA and recorded in
`ezmk.lock.json` as `source = "git"` (see [`pkg.md`](pkg.md)).

**Local-archive `.sha256` sidecar auto-verification (1.4.0-dev.5+):** when installing a **local** archive (`pkg install <file>.tar.gz`) **without** an explicit `--sha256` (or index-provided hash), and a sibling `<archive>.sha256` sidecar exists (the `ezmk project pack` output format `<hash>  <filename>`), the hash is read from the sidecar and verified automatically — `ezmk pkg install mylib-1.0.0.tar.gz` gains full integrity checking for free. Precedence and safety: an explicit `--sha256` / index.toml `sha256` always wins (a sidecar only fills an **empty** expected hash); URL installs never trust a companion sidecar (only explicit `--sha256`); a **missing or malformed** sidecar (not 64 hex chars) simply skips verification — it never blocks the install.

See [`pkg.md`](pkg.md) for the package format and dependency resolution.

---

## `repo` — manage repositories

| Command | Description |
|---|---|
| `ezmk repo add [scope] <git_url\|path> [--name <n>] [--branch <b>] [--trust_level <no\|normal\|full>]` | Register and clone |
| `ezmk repo remove [scope] <name>` | Unregister and delete cache |
| `ezmk repo update [scope] [<name>]` | `git pull` to refresh (all if `<name>` omitted) |
| `ezmk repo list [scope]` | List registered repos |
| `ezmk repo info [scope] <name>` | Show repo details (packages, versions) |

Local directories are supported via `type = "local"`. See [`repo.md`](repo.md).

**Official default repository:** `install.sh` automatically pre-registers the official
repo (user scope, `--name official`) so `ezmk pkg install` works by name out of the box.
Set `EZMK_NO_DEFAULT_REPO=1` to skip this during install.

> **Why pre-register a default repo?** So `ezmk pkg install <name>` works right
> after install, before the user has set up any repository. The opt-out
> (`EZMK_NO_DEFAULT_REPO=1`) keeps offline/self-hosted installs clean.

| URL | Target |
|-----|--------|
| `https://github.com/3667808244/ezmk-repo.git` | GitHub (global) |
| `https://gitee.com/egglzh/ezmk-repo.git` | Gitee mirror (China) |

Manual registration (if skipped during install, or to add the mirror as a fallback):

```bash
ezmk repo add -u https://github.com/3667808244/ezmk-repo.git --name official
ezmk repo update -u official
```

The registration is user-scoped (`-u`) so it can be removed with `ezmk repo remove -u official`.

---

## `config` — inspect and edit configuration (1.5.5+)

| Command | Description |
|---|---|
| `ezmk config show [--user\|--global]` | Print the effective TOML configuration to stdout |
| `ezmk config edit [--user\|--global] [--editor=<command>]` | Open the config file in an editor, creating a template when it is missing |
| `ezmk config reset [--user\|--global] [--no_backup]` | Back up and delete the config file, then recreate the user template |

`--user` is the default and `--user` / `--global` are mutually exclusive. This
group only manages the standard user-level and global-level `config.toml`
files; it ignores project `ezmk.toml` files. `--config` and `--no-config` are
rejected with this group so that an edit cannot silently target the wrong file.

`show` merges built-in defaults, the global file, then the user file;
`--global` stops after the global layer. Runtime overrides (project config, CLI
options, environment variables such as `EZMK_CI_MODE`) are not included. Every
key is printed, including defaults, with a stable order: `[settings]` keys in
their documented order followed by `[base_dir]`. Output is plain TOML (no ANSI
escape sequences, and not wrapped in JSON even in `jsonl` mode), suitable for
pipes and diffing.

`edit` opens the selected file and passes it as the editor's only argument. A
missing file is created from the all-commented template first (the user-level
template keeps its 0600 permissions). The editor is resolved in this order:
`--editor`, `EZMK_EDITOR`, `VISUAL` then `EDITOR` on Linux/macOS only, the
`[settings].editor` value, then the platform candidate list (Linux: `nano`,
`nvim`, `vim`, `vi`, `micro`, `hx`, `emacs`; Windows: `edit`, `nvim`, `nano`,
`vim`, `vi`, `micro`, `notepad`). `--editor` is one command name or path, not a
shell command line; values containing whitespace are rejected unless they name
an existing executable (use a wrapper script for extra arguments). When CI mode
is active (`[settings].ci_mode` or `EZMK_CI_MODE` is not `off`), `edit` prints
the target path and exits 0 without creating a file or starting an editor. A
non-zero editor exit code is propagated.

`reset` first copies an existing file to the same directory as
`config.toml.bak.YYYYMMDD-HHMMSS` (UTC; a numeric suffix is added if that name
already exists, so earlier backups are never overwritten). It then deletes the
file and recreates the user-level template for `--user`; `--global` only
deletes the global file. A missing global file reports that there is nothing
to reset and exits 0; a missing user file creates the template. `--no_backup`
skips the backup. Project settings, installed packages, repositories and caches
are never touched.

---

## `utils` — Lua-based tools (0.2.0+)

| Command | Description |
|---|---|
| `ezmk utils <name> [args...]` | Run a Lua tool from an installed `type = "utils"` package |

Everything after `<name>` is passed through to the tool. Tools are looked up in
project → user → global scope.

## `example` — built-in examples (1.2.3+)

| Command | Description |
|---|---|
| `ezmk example` / `ezmk example list` | List all built-in examples (name + one-liner) |
| `ezmk example <name> [-o <dir>]` | Scaffold an example into `./<name>/` (or `<dir>/<name>/`) |

Six examples ship inside the binary (hello / greeter / with-packages / with-tests /
with-hooks / cmake-interop), one-to-one with the tutorial chapters, embedded at
build time from the repo's `res/examples/` source dir — **offline-ready** and versioned
with the binary. Each scaffold is a complete buildable project:
`cd <name> && ezmk build`. Two of them declare a package dependency —
`with-packages` (`fmt`) and `with-tests` (`catch2`) — so their first build installs
it and needs network access; `hello`, `greeter`, `with-hooks` and `cmake-interop`
have no dependencies. An **unknown name** is an error that lists the available
examples; an **existing target directory** is an error that reports that path.
Index: `res/examples/README.md` in the repo.

### Official tools (`ezmk-official-utils` package, 1.1.0+)

The installer automatically pre-installs `ezmk-official-utils` (global scope), which
provides the following tools:

| Command | Description |
|---|---|
| `ezmk utils cc [--output <path>]` | Generate `compile_commands.json` (clangd-compatible) — **deprecated since 1.2.0**, use `ezmk project cc` (removed in 2.0.0) |
| `ezmk utils link add <name> <path>` | Add a `.ezmk/links.json` link |
| `ezmk utils link remove <name>` | Remove a link |
| `ezmk utils link list` | List all links |
| `ezmk utils link show <name>` | Show link details |
| `ezmk utils gen-build-package [--output <dir>] [--name <name>]` | Generate a self-contained `.tar.gz` build package |

Manual install: `ezmk pkg install -g ezmk-official-utils -y`

### `.ezmk/links.json` and `@link:` syntax (1.1.0+)

The `.ezmk/links.json` file in the project root defines cross-directory link mappings
(name → relative path) for sharing source files across projects. Reference them in
`ezmk.toml` via the `@link:<name>` syntax:

```toml
[compile]
src_dirs = ["src", "@link:shared/src"]
include_dirs = ["include", "@link:shared/include"]
```

Chain resolution (A→B→C, depth limit 10) and cycle detection are supported. Link
values must be relative paths (no absolute paths) to keep projects portable.

> **Why relative paths only?** Links may point outside the project root; absolute
> paths would embed machine-specific locations and break portability when the
> project is shared or moved. The depth limit and cycle detection guard against
> misconfigured link chains.

See [`utils.md`](utils.md) for the plugin API.

---

## `version` · `help`

| Command | Description |
|---|---|
| `ezmk version` / `-V` / `--version` / `v` | Print version |
| `ezmk help` / `-h` / `--help` / `h` | Print usage |
| `ezmk help --all` | Print the complete command and option reference |

**Layered help (1.5.6+):** `ezmk help` is the short default page (common commands, global commands, command-group names and global options). For a group's commands use its own help command — for example `ezmk project help` (also `ezmk pkg help`, `ezmk repo help`, `ezmk workspace help`, `ezmk config help`; `--help`/`-h` in the same position are equivalent). `ezmk help --all` prints the complete reference, and any other argument after `ezmk help` is an error.

---

## Scope flags

| Flag | Scope | Install path |
|---|---|---|
| `-p` | Project | `<project>/.ezmk/pkg/` |
| `-u` | User | `~/.local/ezmk/pkg/` (Unix) · `%LOCALAPPDATA%\ezmk\pkg\` (Windows) |
| `-g` | Global | `<ezmk_install_dir>/pkg/` |

`pkg install` and `repo add` accept **only one** scope flag, and default to
**project** scope when none is given. Every other scoped command accepts combined
flags like `-pug` (equivalent to `-p -u -g`) and defaults to **all three scopes** —
`ezmk pkg list` with no flag lists project + user + global.

> **Why only one scope for `install`/`add`?** These write to a concrete location
> (project / user / global) — the target must be unambiguous. Query commands
> (`list` / `info` / `search`) are read-only, so they can aggregate across scopes
> with combined flags like `-pug`.

---

## Command shorthands (0.2.6+)

Aliases apply only at the command position (`argv[1]`); `ezmk project pn` is still an
unknown subcommand. Shorthands are typing sugar and are **not** part of zsh completion.

> **Why `argv[1]`-only and not in completion?** Shorthands are typing sugar for
> interactive use; restricting them to the command position keeps the subcommand
> namespace unambiguous. Completion shows the canonical names so the list stays
> discoverable and does not double in size.

| Alias | Expands to | Alias | Expands to | Alias | Expands to |
|---|---|---|---|---|---|
| `pn` | `project new` | `ki` | `pkg install` | `ra` | `repo add` |
| `pb` | `project build` | `kr` | `pkg remove` | `rr` | `repo remove` |
| `pr` | `project run` | `ks` | `pkg search` | `rl` | `repo list` |
| `pc` | `project clean` | `kn` | `pkg info` | `ru` | `repo update` |
| `pi` | `project install` | `kl` | `pkg list` | `ri` | `repo info` |
| `pw` | `project watch` | `ku` | `pkg update` | | |
| `pp` | `project pack` | | | | |
| `pt` | `project test` | | | | |
| `wl` | `workspace list` (1.3.3+) | `wc` | `workspace clean` (1.3.3+) | | |
| `wb` | `workspace build` (1.3.3+) | `ww` | `workspace watch` (1.4.0-dev.5+) | | |
| `wt` | `workspace test` (1.3.3+) | `ws` | `workspace scan` (1.4.0-dev.7+) | | |
| `u` | `utils` | | | `h` / `v` | `help` / `version` |

> **Workspace shorthands (1.3.3+):** `wl`/`wb`/`wt`/`wc` (and `ww`, 1.4.0-dev.5+; `ws`,
> 1.4.0-dev.7+) expand at the command
> position exactly like the p/k/r shorthands (`ezmk wb` ≡ `ezmk workspace build`;
> `ezmk workspace wb` is still an unknown subcommand). They are orthogonal to the
> `-w` redirect flag (a build/test/watch/clean *option*). `w` alone and the `example`
> group deliberately have **no** shorthand — see the 1.3.3 plan.

---

## Option syntax (GNU conventions)

- **Long options:** `--flag=value` and `--flag value` are equivalent.
- **Short grouping:** `-pug` equals `-p -u -g`.
- **Attached values:** `-j4` equals `-j 4`.
- **Interleaving:** options and positional arguments can be freely mixed.
- **`--` terminator:** everything after `--` is a positional argument (pass-through
  for `utils` and `project run`).

---

## Global options

These may appear on any command and are consumed before per-command parsing.

### `--color=<mode>` (0.2.6+)

| Mode | Aliases | Behavior |
|---|---|---|
| `always` | `enable` / `on` / `16colors` / `256colors` / `truecolor` | Force color (also enables VT100 on legacy Windows terminals) |
| `auto` | `default` | Color only on an interactive terminal (**default**) |
| `never` | `disable` / `off` | Disable color |

Values are case-insensitive. Both `--color=always` and `--color always` are accepted.
An explicit `always` / `never` overrides `NO_COLOR`; only `auto` honors it (matching
git/ls). Tokens after `--` are left untouched for pass-through.

> **Why does only `auto` honor `NO_COLOR`?** An explicit `--color=always|never` is a
> stronger user intent than the ambient environment variable, so it wins (matching
> git/ls). `auto` is where the environment variable takes effect.

### `--config <file>` / `--no-config` (1.5.0+)

`--config <file>` replaces the **user-level** `config.toml` for this invocation (the global file still applies); a missing file is a fatal error. `--no-config` skips both levels and uses the built-in defaults. They are mutually exclusive.

### `--lang <tag>` (1.5.0+)

Overrides the UI language for this invocation. It takes precedence over `EZMK_LANG` and `[settings].natural_language`. **An invalid/unbundled tag is ignored**, then the normal fallback continues: `EZMK_LANG` → `[settings].natural_language` → system language; English is the final fallback.

---

## Environment variables

| Variable | Scope | Purpose |
|---|---|---|
| `EZMK_LANG` | runtime | UI language (`en` / `zh` / variant tags like `zh-TW`, 1.3.0+), overrides system detection (`src/common/i18n/i18n.cpp`) |
| `EZMK_CI_MODE` | runtime | CI mode: `off` / `normal` / `jsonl` (case-insensitive), overrides `[settings].ci_mode`; unset falls back to it. `normal` denies implicit prompts; `jsonl` also emits one JSON object per log line (1.5.1+) |
| `EZMK_GLOBAL_CONFIG_DIR` | runtime | Directory containing the global `config.toml` (default `/etc/ezmk` / `C:\.ezmk\config`, 1.5.0+) |
| `EZMK_USER_CONFIG_DIR` | runtime | Directory containing the user-level `config.toml` (default `$XDG_CONFIG_HOME/ezmk` / `%USERPROFILE%\.ezmk\config`, 1.5.0+) |
| `XDG_CONFIG_HOME` | runtime | Base directory for the default Unix user config path (1.5.0+) |
| `NO_COLOR` | runtime | Disable colored output (honored only by `--color=auto`) (`src/common/util.cpp`) |
| `CXX` / `CC` | runtime + build | Override compiler detection (0.1.8+) |
| `EZMK_TOOLCHAIN` | runtime + build | Force the toolchain: `gcc` / `clang` / `msvc` (1.4.7+); unset = auto (GCC/Clang first, MSVC fallback) (`src/common/build/toolchain.cpp`) |
| `CXXFLAGS` | build | Extra compiler flags, passed through by `build.sh` |
| `SOURCE_DATE_EPOCH` | build | Deterministic-build timestamp for `[compile] deterministic = true`. Resolution order: `[compile].source_date_epoch` → this variable → git HEAD commit time → `ezmk.toml` mtime (`src/common/build/cache.cpp`) |
| `EDITOR` / `VISUAL` | runtime | Editor opened to review legacy **shell** install hooks (`[utils.permissions]`-gated Lua hooks are never opened; `-y` skips the editor entirely). On Unix also fallback editors for `ezmk config edit` after `EZMK_EDITOR` |
| `EZMK_EDITOR` | runtime | Highest-priority environment editor for `ezmk config edit` (after `--editor`, before `VISUAL`/`EDITOR`); one command name or path, not split into arguments (1.5.5+) |
| `EZMK_VERSION` | build | Version string baked into the binary (`build.sh`) |
| `PREFIX` | install | Install prefix; binary goes to `$PREFIX/bin` (default `$HOME/.local`) (`install.sh`) |
| `EZMK_REF` | install | git tag/branch/commit to build (`install.sh`) |
| `EZMK_NO_COMPLETIONS` | install | Set to `1` to skip zsh completion install (`install.sh`) |
| `EZMK_NO_MAN` | install | Set to `1` to skip manual page install (`install.sh`) |
| `EZMK_NO_DEFAULT_REPO` | install | Set to `1` to skip official repo pre-registration (`install.sh`) |
| `EZMK_TEST_BIN` | test | Path to the `ezmk` binary for integration tests (default `build/ezmk[.exe]`) |

**UI language variants (1.3.0+):** `EZMK_LANG` accepts BCP-47-style tags and normalizes them — `zh_CN` / `zh-CN` / `zh_CN.UTF-8` / mixed case all map to a canonical form (e.g. `zh-CN`). A variant tag (e.g. `zh-TW`) selects the corresponding variant text (`res/locale/zh-TW.json`); keys it does not translate **inherit** the base language. The fallback chain is **variant → base language → English**, silently degrading at any missing step — `{???}` never appears. When unset, system detection (Windows locale / POSIX `$LANG`) goes through the same normalization — a `zh-TW` system automatically gets Traditional Chinese.

---

## Related documents

- [`project-config.md`](project-config.md) — full `ezmk.toml` spec
- [`pkg.md`](pkg.md) — package format and management
- [`repo.md`](repo.md) — repository system
- [`utils.md`](utils.md) — Lua plugin API
- [`cache.md`](cache.md) — build cache algorithm
- [`safety.md`](safety.md) — security model (confirmations, sha256, sandbox)
