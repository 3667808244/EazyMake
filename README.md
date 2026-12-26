# EazyMake

[中文](README_ZH.md) · English

**Write C++ — without writing CMake.**

A simple C/C++ build tool — `ezmk`. Supports GCC, Clang, and MSVC.

**Design philosophy:** ease of use over feature richness. For [complex builds](docs/online/en/complex-builds.md), use CMake.

> **Stable public API as of v1.1.0.** Breaking changes are introduced only in `2.0.0`, preceded by deprecation warnings in at least one minor version. See [CHANGES.md](res/1.x.x_changes.md#api-stability).

## Contents

- [Quick start](#quick-start)
- [Install](#install)
- [Commands at a glance](#commands-at-a-glance)
- [Advanced features](#advanced-features)
- [Documentation](#documentation)

## Why EazyMake

- **Zero config** — `ezmk project new my_app && cd my_app && ezmk build` and you're running
- **Built-in package manager** — `ezmk pkg install fmt` downloads, compiles, and links automatically
- **Cross-compiler** — same `ezmk.toml` works with GCC, Clang, and MSVC
- **Extensible** — Lua scripting for custom build logic and utility tools

## Quick start

### Your first project

```bash
ezmk project new hello
cd hello
ezmk build                # compile + link
ezmk run                  # build + run
```

> **Build from a subdirectory too (1.2.0+):** `ezmk build` / `ezmk test` and
> friends locate `ezmk.toml` by walking **up at most 5 parent directories** from
> the current directory — drop into `src/` and run directly, just like `git`.

### Install a package

```bash
ezmk pkg install fmt      # by name — official repo pre-registered
ezmk pkg install ./mylib  # from a source directory (1.2.0+, no packing needed)
ezmk pkg install https://github.com/user/mylib.git  # from a git repo (1.4.1+)
```

## Install

**macOS / Linux — recommended (Homebrew):**

```bash
brew tap 3667808244/eazymake && brew install ezmk
```

> Homebrew covers macOS (Apple Silicon) and Linux x64. macOS Intel has no prebuilt binary yet — use the script below.

**Arch Linux / MSYS2 — pacman (1.2.0+):**

```bash
# Arch Linux
curl -fsSL https://raw.githubusercontent.com/3667808244/EazyMake/main/res/publish/arch/PKGBUILD -o PKGBUILD
makepkg -si

# MSYS2 (MINGW64 shell)
curl -fsSL https://raw.githubusercontent.com/3667808244/EazyMake/main/res/publish/arch/PKGBUILD -o PKGBUILD
makepkg -si --nodeps
```

> Source build (statically linked); requires `base-devel` (Arch) or the MINGW64 toolchain (MSYS2; `--nodeps` skips the dependency check). Not on AUR yet (registration unavailable) — self-serve `res/publish/arch/PKGBUILD` + `makepkg -si` for now.

**Windows — winget:**

```powershell
winget install EazyMake.EazyMake
```

> Installs the portable `ezmk.exe` from the Windows release zip and puts the `ezmk` command on your `PATH` (no admin required; the manifest is published in the community `microsoft/winget-pkgs` repository). Update with `winget upgrade EazyMake.EazyMake`. The same zip carries `ezmk-lua.exe`; Windows has no `man` command, so no manual pages are installed.

**Alternative — install script:**

**Linux / macOS / MSYS2:**

```bash
curl -fsSL https://raw.githubusercontent.com/3667808244/EazyMake/main/install.sh | bash
```

**Windows (native, no MSYS2):**

```powershell
irm https://raw.githubusercontent.com/3667808244/EazyMake/main/install.ps1 | iex
```

**Behind restricted networks:** on some networks (e.g. mainland China) GitHub's `raw` and release assets are unreachable. Swap the URL for the Gitee mirror — the installer then falls back to Gitee for binary downloads, the source `git clone`, and official repo registration automatically.

```bash
# Linux / macOS / MSYS2
curl -fsSL https://gitee.com/egglzh/EazyMake/raw/main/install.sh | bash
```

```powershell
# Windows
irm https://gitee.com/egglzh/EazyMake/raw/main/install.ps1 | iex
```

Set `EZMK_INSTALL_MIRROR` to point at your own mirror; set it to an empty string to use GitHub only.

Customize with `PREFIX`, `EZMK_REF`, `EZMK_VERSION`, `EZMK_NO_DEFAULT_REPO`, `EZMK_NO_COMPLETIONS`, `EZMK_NO_MAN`, `EZMK_INSTALL_MIRROR`. See [install options](#install-options). On Linux / macOS / MSYS2 the installer also ships the manual pages, so `man ezmk` and `man 5 ezmk.toml` work offline.

### Install options

| Variable / Flag | Purpose | Default |
|-----------------|---------|---------|
| `PREFIX` | Install prefix (binary → `$PREFIX/bin`) | `$HOME/.local` |
| `EZMK_REF` | git tag/branch/commit to build | default branch |
| `EZMK_VERSION` | Version string baked into the binary | `git describe --tags` of the checkout |
| `EZMK_NO_DEFAULT_REPO` | Set to `1` to skip official repo registration | (registers) |
| `EZMK_NO_COMPLETIONS` | Set to `1` to skip zsh completion install | (installs when zsh is present) |
| `EZMK_NO_MAN` | Set to `1` to skip manual page install | (installs `man ezmk` / `man 5 ezmk.toml`) |
| `EZMK_INSTALL_MIRROR` | Mirror base URL for source clone and binary download; empty string disables it | the Gitee mirror |
| `-Version` (PS) | Version tag to install — **`v`-prefixed**, e.g. `"v1.4.5"` | `"latest"` |
| `-InstallDir` (PS) | Root install directory (binary → `<InstallDir>\bin`) | `$env:LOCALAPPDATA\ezmk` |
| `-NoPath` (PS) | Do not modify the user `PATH` | (PATH is configured) |
| `-DryRun` (PS) | Preview without making changes | (off) |

## vs CMake

| EazyMake | CMake |
|----------|-------|
| `ezmk project new app && cd app && ezmk build` | `mkdir build && cd build && cmake .. && make` |
| `ezmk pkg install fmt` | `find_package(fmt)` + manual install |
| 1 TOML file | 1+ `CMakeLists.txt` files |
| Auto-detects compiler | `-DCMAKE_CXX_COMPILER=...` |

## Configuration

```toml
[project]
name = "myapp"
type = "executable"     # executable | static | shared | utils
version = "0.1.0"
language = "C++17"

[compile]
flags = ["-Wall", "-Wextra", "-O2"]
include_dirs = ["include"]

[link]
targets = ["pthread"]

[depends]
lib = ["fmt", "zlib"]           # hard dependencies
want = ["sqlite3"]              # optional dependencies
```

Full reference: [`docs/online/en/project-config.md`](docs/online/en/project-config.md)

Besides the project file, a user-level and a global `config.toml` can supply personal or machine-wide defaults without touching the project:

```toml
# User: %USERPROFILE%\.ezmk\config\config.toml (Windows)
#       $XDG_CONFIG_HOME/ezmk/config.toml (Linux/macOS)
# Global: C:\.ezmk\config\config.toml (Windows) / /etc/ezmk/config.toml (Linux/macOS)
[settings]
default_jobs = 4
pack_format = "zip"

[base_dir]
logs = "~/ezmk/logs"
```

Merge order is **built-in < global < user < project < CLI/env**. Use `--config <file>` to replace the user layer, `--no-config` to skip both layers, and `--lang <tag>` to override the UI language. Full schemas: [User config](docs/online/en/user-config.md) and [Global config](docs/online/en/global-config.md).

1.5.0 adds more `[settings]` defaults while keeping existing behavior: `compiler_output` / `linker_output`, `gen_agent_skills`, `cxx` / `cc` / `linker`, `use_cache`, `network_timeout` / `retries` / `proxy`, and `install_prefix`. The first run without any config also generates a fully commented template (`EZMK_NO_AUTO_CONFIG=1` disables it).

## Commands at a glance

```bash
# Daily
ezmk build [flags]              # incremental build
ezmk run [flags] [-- args]      # build and run
ezmk clean                      # clear cache
ezmk watch [flags]              # auto-rebuild on change
ezmk install [flags]            # install artifacts to prefix
ezmk test [flags]               # run project tests
ezmk pack [flags]               # create distributable archive (full: ezmk project pack; --format zip|tar.gz (1.3.5+) | tgz (1.4.0-dev.5+))

# Project
ezmk project new <name>         # scaffold new project
ezmk project cc [flags]         # generate compile_commands.json for clangd
ezmk project export <cmake|vscode> [flags]  # generate CMakeLists.txt / .vscode/ debug trio from ezmk.toml (vscode: 1.4.0-dev.1+)
ezmk project import [flags]     # import a CMake project into ezmk.toml (experimental)

# Packages
ezmk pkg install <pkg>          # install a package
ezmk pkg search <pkg>           # search registered repos
ezmk pkg list                   # list installed packages
ezmk pkg update <pkg>           # update to latest (or --all for every installed package)

# Repos
ezmk repo add <url>             # register a repo
ezmk repo update                # refresh repo indices

# Utilities
ezmk utils cc                   # generate compile_commands.json (deprecated since 1.2.0 → ezmk project cc)

# Examples (1.2.3+)
ezmk example list               # list built-in examples
ezmk example hello              # scaffold an example into ./hello/

# Workspaces (1.3.0+) — manage a set of projects as one unit
ezmk workspace list             # list workspace members
ezmk workspace build [flags]    # build all members (topological, parallel)
ezmk workspace test [flags]     # run member tests
ezmk workspace watch [flags]    # watch all members and rebuild on change (1.4.0-dev.5+)
ezmk workspace clean [flags]    # clean member caches
ezmk workspace scan [<dir>]     # adopt existing projects: create/update ezmk-workspace.toml (1.4.0-dev.7+)
# build/test/watch/clean accept -w to redirect: ezmk build -w ≡ ezmk workspace build
```

Global options (any command): `--config <file>`, `--no-config`, `--lang <tag>`, `--color=<mode>`.

Help is layered: `ezmk help` shows the common commands, global commands, command-group index and global options; run `ezmk project help` (or `ezmk <group> help`) for a group's commands, and `ezmk help --all` for the complete reference.

Full reference: [`docs/online/en/cli.md`](docs/online/en/cli.md)

## Advanced features

| Feature | One-liner | Links |
|---------|-----------|-------|
| Semantic version constraints | `[depends]` entries like `fmt@1.2.3` / `^1.0` / `~1.2` / `>=1.0` pin dependency versions precisely | [`docs/online/en/project-config.md`](docs/online/en/project-config.md) · Tutorial [Pkg 02](docs/tutorial/en/packages/02-version-lockfile.md) |
| `ezmk.lock.json` deterministic builds | Lock dependency versions and content hashes; `--locked` gives reproducible CI builds | [`docs/online/en/project-config.md`](docs/online/en/project-config.md) · Tutorial [Pkg 02](docs/tutorial/en/packages/02-version-lockfile.md) |
| Multi-platform / multi-toolchain precompiled packages | One package ships `win-x64-msvc143` / `linux-x64-gcc13-abi11` artifacts, auto-selected for the current toolchain | [`docs/online/en/package-authoring.md`](docs/online/en/package-authoring.md) · Tutorial [Interop 02](docs/tutorial/en/interop/02-precompiled-packages.md) |
| Third-party / private repos | `ezmk repo add <url>` wires in git-repo third-party sources | [`docs/online/en/repo.md`](docs/online/en/repo.md) · Tutorial [Pkg 03](docs/tutorial/en/packages/03-third-party-repos.md) |
| CMake interop | `project export cmake` to export / `project import --from cmake` to import (experimental) | [`docs/online/en/cli.md`](docs/online/en/cli.md) · Tutorial [Interop 01](docs/tutorial/en/interop/01-import-cmake.md) |
| compile_commands | `project cc` generates compile_commands.json for clangd/IDEs | [`docs/online/en/cli.md`](docs/online/en/cli.md) · Tutorial [Dev 02](docs/tutorial/en/dev/02-utils.md) |
| Workspace batch management (1.3.0+) | `ezmk-workspace.toml` declares a member set; `workspace build/test/watch/clean` (watch: 1.4.0-dev.5+) with topological ordering + parallelism; one-way acyclic member deps with automatic static-library artifact injection | [`docs/online/en/cli.md`](docs/online/en/cli.md) · Tutorial [Dev 05](docs/tutorial/en/dev/05-workspace.md) |

## Documentation

| Document | Topic |
|----------|-------|
| [Tutorial](docs/tutorial/en/) | Hands-on, zero-to-productive guide |
| [CLI Reference](docs/online/en/cli.md) | Full command & environment variable reference |
| [Project Config](docs/online/en/project-config.md) | Complete `ezmk.toml` specification |
| [User Config](docs/online/en/user-config.md) | User-level `config.toml` |
| [Global Config](docs/online/en/global-config.md) | Global-level `config.toml` |
| [Package Management](docs/online/en/pkg.md) | Package format and lifecycle |
| [Repository System](docs/online/en/repo.md) | Git-based repo system |
| [Lua Plugins](docs/online/en/utils.md) | Plugin tool system and API reference |
| [FAQ / Troubleshooting](docs/online/en/faq.md) | Common questions and fixes |
| [Technical Details](docs/online/en/technical.md) | Dependencies, build from source, compiler support |
| [Glossary](docs/online/en/glossary.md) | Terminology reference |
| [Non-Goals](docs/online/en/non-goals.md) | Features EazyMake deliberately won't design |
| [Changelog](CHANGES.md) | Version history |

## Related links

- [Build from source & tests](docs/online/en/technical.md#building-eazymake)
- [MSVC support](docs/online/en/technical.md#using-msvc)
- [zsh completion](docs/online/en/technical.md#shell-completion-zsh)
- [Repository](https://github.com/3667808244/ezmk-repo) — official package repository
- [Gitee mirror](https://gitee.com/egglzh/EazyMake) — main repo mirror (auto-synced from GitHub, for China access)
