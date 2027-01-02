# User-level config `config.toml`

> Project-level config (`ezmk.toml`) lives in [project-config.md](project-config.md); the global level is documented in [global-config.md](global-config.md).

The user-level file affects only the current user and is the middle layer of `global < user < project`. If it does not exist, behaviour is unchanged.

## Location

| Platform | Default |
|----------|---------|
| Linux | `$XDG_CONFIG_HOME/ezmk/config.toml`, or `~/.config/ezmk/config.toml` when `XDG_CONFIG_HOME` is unset |
| Windows | `%USERPROFILE%\.ezmk\config\config.toml` |
| Override | `config.toml` inside the directory named by `EZMK_USER_CONFIG_DIR` |

`ezmk --config <file>` replaces the user-level file for one invocation (the global file still applies); `--no-config` skips both levels.

On the first run where neither the global nor the user file exists, EazyMake writes an **all-commented template** to the user location above. It never overwrites an existing file, never writes the global location, and does not change any default because every key is commented out. `--no-config`, an explicit `--config`, an existing global/user file, or `EZMK_NO_AUTO_CONFIG=1` disables this. If the template cannot be written, EazyMake warns and continues.

## Managing config from the CLI (1.5.5+)

- `ezmk config show [--user|--global]` prints the effective, fully expanded TOML (built-in defaults, then global, then user) to stdout. `--global` stops after the global layer. Runtime overrides such as project settings, `--config` and environment variables are intentionally excluded. Output is ordered and diff-friendly, with no ANSI escapes.
- `ezmk config edit [--user|--global] [--editor=<command>]` opens the standard user/global file and creates an all-commented template when missing. The editor order is `--editor` → `EZMK_EDITOR` → Unix `VISUAL`/`EDITOR` → `[settings].editor` → platform candidates; Windows skips `VISUAL`/`EDITOR`. In CI mode the command is a no-op that creates no file and starts no editor.
- `ezmk config reset [--user|--global] [--no_backup]` copies an existing file to a timestamped `config.toml.bak.<UTC time>` first, then deletes it. `--user` recreates the all-commented template; `--global` only deletes. Backups never overwrite an existing backup file.

These commands manage the standard user/global files only, reject `--config`/`--no-config`, and never touch project settings, packages, repositories or caches. See the [`config` command reference](cli.md) for details.

## Merge order

Lowest to highest:

1. Built-in defaults
2. Global `config.toml`
3. User `config.toml` (this file)
4. Project `ezmk.toml` (only the keys listed below)
5. CLI / environment (`--config`, `--lang`, `--color`, `-j`, ...)

`[settings]` and `[future]` are merged key by key; `[base_dir]` keeps separate values per scope.

## `[base_dir]`

| Key | Type | Meaning |
|-----|------|---------|
| `installed_packages` | string | User-scope package install root (`pkg install -u` / `pkg list -u`) |
| `repo_cache` | string | User-scope repository cache root |
| `examples` | string | Output root for `ezmk example` when `-o` is omitted |
| `logs` | string | File-log directory; writes `<logs>/ezmk.log` |

Path rules:

- Relative paths resolve against the **directory containing config.toml**, not the current working directory.
- `~`, `~/` and `~\` are expanded.
- User `examples` / `logs` override the global level; `installed_packages` / `repo_cache` are per scope.

## `[settings]`

| Key | Type | Default | Meaning |
|-----|------|---------|---------|
| `natural_language` | string | `"auto"` | UI language; `auto` detects the system. Precedence: `--lang` > `EZMK_LANG` > this key > system |
| `color_mode` | string | `"auto"` | `auto` / `off` / `16colors` / `256colors` / `truecolor` |
| `color_theme` | string | `"default"` | Reserved; only `default` is accepted today |
| `log_level` | string | `"info"` | `off` / `error` / `warn` / `info` / `debug`; `fatal` is never filtered |
| `ci_mode` | string | `"off"` | CI mode: `off` / `normal` / `jsonl` (case-insensitive). `normal` denies implicit prompts (explicit `-y` still confirms); `jsonl` also emits one JSON object per log line. `EZMK_CI_MODE` overrides this key (1.5.1+) |
| `compiler_output` | string | `"warning"` | Successful compile diagnostics: `always` / `warning` / `error`. `warning` shows the output only when it contains a warning; `error` suppresses successful compile output; failed compiles always show diagnostics |
| `linker_output` | string | `"warning"` | Successful link/archive diagnostics: `always` / `warning` / `error`. `warning` shows the output only when it contains a warning; `error` suppresses successful link output; failed links always show diagnostics |
| `cxx` | string | empty | C++ compiler path; empty = `$CXX` / auto-detect. Relative paths resolve against the project root |
| `cc` | string | empty | C compiler path; empty = `$CC` / auto-detect |
| `linker` | string | empty | Link driver for GCC/Clang; empty = use `cxx` |
| `use_cache` | bool | `true` | Global cache switch; `false` is equivalent to `--disable-cache` for build and test compilation |
| `network_timeout` | int | `0` | Per-operation network timeout in seconds; `0` = no timeout for HTTP downloads, while **git clone/pull falls back to 300 s** when 0. Range 0..3600. Non-TTY runs set `GIT_TERMINAL_PROMPT=0` |
| `retries` | int | `0` | Retries after a network failure for HTTP downloads and git clone/pull; range 0..10 |
| `proxy` | string | empty | HTTP/HTTPS proxy URL for downloads and git clone/pull; empty = inherit environment/system. Environment variables take precedence |
| `install_prefix` | string | empty | User-level install prefix; empty = platform default. CLI `--prefix` and project `[install].prefix` override |
| `initial_commit` | bool / string | unset | `true` uses the default message; a string is the commit message; runs only after a successful `git init` |
| `auto_init_git` | bool | `true` | Whether `ezmk project new` runs `git init` |
| `gen_gitignore` | bool | `true` | Generate `.gitignore` |
| `gen_readme` | bool | `true` | Generate `README.md` |
| `gen_agent_md` | bool | `true` | Generate `AGENTS.md`; when `gen_agent_skills` is also enabled, append a skill list with descriptions and generated directories |
| `gen_agent_skills` | bool / string | `true` | Generate the four `ezmk-user-*` skills under `.claude/skills`, `.github/skills`, `.agents/skills`. `true` = all (default: `claude,copilot,agents`); a string is a comma list of `claude` / `copilot` / `agents` / `all` (aliases: `claude-code`, `github`, `codex`, `gemini`). Empty string or `false` disables |
| `default_project_type` | string | `"executable"` | Default `project new` type when `--type` is omitted |
| `default_language` | string | `"C++17"` | Default language standard; invalid values fail at load time |
| `default_project_version` | string | `"0.1.0"` | Default new-project version; must not be empty |
| `default_compile_flags` | string[] | `["-Wall", "-Wextra"]` | Default `[compile].flags` for new projects |
| `build_dir` | string | `"build"` | Default build directory; `[project].build_dir` overrides it. **Must be relative** (to the project root); an absolute path fails at load time to avoid sharing object directories between projects |
| `default_jobs` | int | `0` | Default parallelism; `0` = auto; max 1024 |
| `test_timeout` | int | `30` | Default test timeout in seconds; `0` = no timeout. The built-in ezmk framework defaults to 30s; Catch2 keeps **no timeout** unless configured explicitly (dev.6 R-03) |
| `test_report_dir` | string | `".ezmk/test-results"` | Default report directory (relative to the project root) |
| `watch_debounce_ms` | int | `300` | Watch debounce in ms; `0` falls back to 300; explicit values 50..5000 |
| `watch_ignore` | string[] | `[]` | Extra ignored prefixes (relative to the project root); `[watch].ignore` is **appended** after these |
| `pack_format` | string | `"tar.gz"` | `tar.gz` / `zip` / `tgz` |
| `pack_output_dir` | string | `"."` | Default pack output directory (relative to the process CWD) |
| `pack_name` | string | empty | Archive basename; empty = `<name>-<version>` |
| `pack_exclude` | string[] | `[]` | Extra excluded directory names / extensions; `[pack].exclude` is **appended** after these and built-in exclusions still apply |
| `default_pkg_scope` | string | `"project"` | Default `pkg install` scope: `project` / `user` / `global` |
| `auto_install_deps` | bool | `true` | Auto-install missing dependencies; `false` fails instead |
| `scan_skip_dirs` | string[] | `[]` | Extra directory names skipped by `workspace scan` |
| `git_path` | string | `"git"` | Git executable path |
| `editor` | string | empty | Editor executable; `EDITOR`/`VISUAL` take precedence, otherwise auto-detect. The whole string is treated as one executable path, so **arguments are not supported** (e.g. `"code -w"`); use an `EDITOR` wrapper script when arguments are needed |
| `auto_pack` | bool | `false` | `static` projects auto-pack after a successful `build`/`run` |
| `extra_lang_dir` | string | empty | Flat directory of custom locale files (`<lang>.json`). Same-name entries override built-in locale strings; a missing/non-directory path or invalid JSON warns and falls back to built-in locales. Loaded once at startup; no hot reload. Relative paths resolve against the directory containing config.toml |
| `custom_files` | string | empty | Directory whose contents are copied into the new project root by `ezmk project new`. The path must exist and be a directory. Entries with the same path as a file or directory generated by `project new` fail the command instead of overwriting. Relative paths resolve against the directory containing config.toml |
| `auto_update_compile_command` | bool | `true` | Regenerate the project-root `compile_commands.json` after each successful build, with the same content as `ezmk project cc`. Explicit `false` disables this trigger; `[compile].compile_commands = true` and `--compile-commands` still trigger generation |

## Project-level overrides / appends

| User key | Project override / append |
|----------|------------------|
| `build_dir` | `[project].build_dir` |
| `default_jobs` | `[compile].jobs` (`0` = auto) |
| `test_timeout` | `[test].timeout` |
| `test_report_dir` | `[test].report_dir` |
| `watch_debounce_ms` / `watch_ignore` | `[watch].debounce_ms` / `[watch].ignore` |
| `pack_format` / `pack_output_dir` / `pack_name` / `pack_exclude` | `[pack].format` / `.output_dir` / `.name` / `.exclude` |
| `auto_install_deps` | `[pkg].auto_install` |
| `scan_skip_dirs` | `[workspace.options].scan_skip` |

Artifact naming (`[project].output_name`) is project-level only. Scalar keys **override**; `ignore` / `pack_exclude` are **appended** after the user/global values (a project cannot clear them).

## `[future]`

Experimental feature switches live in a `[future]` table, a sibling of `[settings]` in the global and user `config.toml` only. Project `ezmk.toml` does not accept this table. All switches default to off (explicit opt-in); the user level overrides the global level key by key.

`[future]` is forward-compatible: unknown keys produce a warning and are ignored, while known keys keep strict type checking. Every other section keeps its strict validation.

| Key | Type | Default | Meaning |
|-----|------|---------|---------|
| `cmake_import` | bool | `false` | Reserved gate for the CMake importer (`ezmk project import --from cmake`, dev.6). Pure configuration in the current version |
| `vcpkg` | bool | `false` | Reserved vcpkg integration switch (dev.7). Pure configuration in the current version |
| `vcpkg_root` | string | empty | Reserved vcpkg root override; empty = not set. Relative paths resolve against the directory containing config.toml |
| `vcpkg_triplet` | string | empty | Reserved vcpkg triplet override; empty = not set |

## Example

~~~toml
[base_dir]
installed_packages = "~/ezmk/pkg"
repo_cache = "~/ezmk/repo"
examples = "~/ezmk/examples"
logs = "~/ezmk/logs"

[settings]
natural_language = "en"
color_mode = "auto"
log_level = "info"
default_jobs = 4
test_timeout = 60
watch_debounce_ms = 300
pack_format = "zip"
default_pkg_scope = "user"
auto_install_deps = true
git_path = "git"

[future]
cmake_import = true
~~~

## Notes

- Loading config creates no directories and writes no files; `logs` and friends are created only when used.
- Unknown keys, wrong types, invalid enums and out-of-range values fail immediately, except unknown keys in `[future]`, which warn and are ignored.
- A failed file-log write warns once and degrades to stderr-only; it never changes the command result.
