# Configuration File `ezmk.toml`

> This page documents the **project-level** `ezmk.toml` only. See [user-config.md](user-config.md) for the user-level `config.toml` and [global-config.md](global-config.md) for the global level.

---

## `project` Section

| Field | Type | Required | Default | Description |
|-------|------|----------|---------|-------------|
| `name` | string | Yes | — | Project name; **required since 1.5.0** (a missing name fails at parse time). Must be a safe basename (no path separators, `..`, or drive letter) because it is used as a build-artifact and install path segment |
| `type` | string | No | `"executable"` | Project type: `"executable"` / `"static"` / `"shared"` / `"utils"` |
| `version` | string | Yes | — | Project version; SemVer format recommended (e.g. `"0.1.0"`) |
| `language` | string | No | `"C++17"` | Language standard, e.g. `"C++17"`, `"C11"`, `"GNUCPP17"`. Case-insensitive; `C++`/`CXX`/`CPP` unified. **1.3.1+** range syntax: `">=C++11"` (minimum) / `"C++11..C++17"` (min..max) |
| `stdlib` | string | No | `"libstdc++"` | **1.1.0-dev.4+** Standard library: `"libstdc++"` (default) or `"libc++"`. Aliases: `"glibcxx"` / `"gnu"` → `libstdc++`; `"llvm"` → `libc++`. Case-insensitive |
| `precompiled_strict` | bool | No | `false` | **1.2.0-dev.10+** Precompiled-package strict mode: L2/L1 toolchain fallback (possibly ABI-incompatible) becomes a fail-fast error. Only affects packages (with `precompiled = true`); see [Package Authoring Guide](package-authoring.md#33-precompiled-package-precompiled--true-097) |
| `build_dir` | string | No | `""` (inherit global) | **1.5.0+** Project build directory; empty = use `[settings].build_dir` (default `build`) |
| `output_name` | string | No | `""` (project name) | **1.5.0+** Artifact basename; affects executable / static / shared, install and pack. Must be a safe basename (no path separators) |

> **Why is `type` a string instead of an enum?** So adding a project type later
> (e.g. `"header-only"`) only introduces a new string value — existing `ezmk.toml`
> files keep parsing unchanged. Strings also read naturally in a declarative config.

### `type` Values

| Value | Output | Requires main.cpp? |
|-------|--------|--------------------|
| `"executable"` | Executable file | Yes |
| `"static"` | Static library `lib<name>.a` | No |
| `"shared"` | Dynamic library `lib<name>.dll` / `lib<name>.so` | No |
| `"utils"` | Utils package (no compile output, or `lib<name>.a`) | No |

### `language` Format

Format is `<language><version>`. The parser normalizes the value case-insensitively and accepts multiple variant spellings:

| User input | Normalized | `-std=` flag | Compiler |
|------------|-----------|-------------|----------|
| `C++17` / `c++17` / `cpp17` / `cxx17` | `CPP17` | `-std=c++17` | `g++` |
| `C11` / `c11` | `C11` | `-std=c11` | `gcc` |
| `C++` (no version) | `CPP17` | `-std=c++17` | `g++` |
| `C` (no version) | `C11` | `-std=c11` | `gcc` |

- Language: `C++` / `CXX` / `CPP` (all map to C++), or `C`
- Version: `89` / `98` / `99` / `03` / `11` / `14` / `17` / `20` / `23` / `26`
- Default version: C++ → `17`, C → `11`

> **Why accept so many spellings?** Users type `c++17` / `cpp17` / `cxx17`
> interchangeably. Normalizing to one canonical value (e.g. `CPP17`) makes the value
> comparable internally and lets it be baked into the `EZMK_LANG` macro with a
> stable form.

#### GNU Extensions (1.1.0-dev.4+)

Prefix `GNU` before the language to enable GNU compiler extensions:

| User input | Normalized | `-std=` flag | Warning |
|------------|-----------|-------------|---------|
| `GNUCPP17` / `gnuc++17` | `GNUCPP17` | `-std=gnu++17` | non-ISO warning |
| `GNU11` / `gnu11` | `GNU11` | `-std=gnu11` | non-ISO warning |

> A warning will be emitted when GNU extensions are used, suggesting standard alternatives (e.g. `language = "CPP17"`).

> **Why warn on GNU extensions?** GNU extensions are non-portable — code that relies
> on them may not compile under a strict or different compiler. The warning nudges
> users toward the standard spelling rather than forbidding the feature.

#### Range Syntax (1.3.1+)

Declare a **minimum compatibility standard** — useful for library authors whose
code supports a baseline standard (optionally up to a documented upper bound):

| User input | min | max | Effective `-std=` | Meaning |
|------------|-----|-----|-------------------|---------|
| `C++11` | 11 | — | `-std=c++11` | exact standard (unchanged behavior) |
| `>=C++11` | 11 | — | `-std=c++11` | at least C++11 |
| `C++11..C++17` | 11 | 17 | `-std=c++11` | C++11 minimum, C++17 documented upper bound |
| `>=GNUCPP11` | 11 | — | `-std=gnu++11` | at least GNU C++11 |
| `>=C` | 11 | — | `-std=c11` | at least C11 (missing-version defaults apply) |

- The **minimum** is the *effective* standard: compilation always uses `min`, for
  maximum predictability and artifact compatibility.
- The **maximum** (range form only) is **metadata**: it documents how far the
  project is known to work, but never changes the compile flags or the cache
  signature (a max-only edit does not trigger a rebuild).
- `EZMK_LANG` keeps the min canonical form (`">=C++11"` → `"CPP11"`) — identical to
  the exact spelling, so existing `#ifdef` code is unaffected.
- Invalid forms are rejected: `C++17..C++11` (max < min), `>C++11` (only `>=` is
  supported), `C++11+` (no `+` suffix), empty range ends (`C++11..` / `..C++17`),
  `>=C++11..C++17`, and mixed-family ranges (`C11..C++17`).

> **When to use a range?** Package authors should declare the *lowest* standard
> their code compiles at (e.g. `">=C++11"` when C++11 is the baseline and newer
> standards are optional). Since 1.3.1, the install-time standard compatibility
> check warns when a package requires a higher minimum than the consuming project
> compiles at — see [Package Authoring Guide](package-authoring.md) and
> [Packages](pkg.md).
>
> **Compile negotiation (1.4.0-dev.3+):** a *source* package's effective compile
> standard is `min( max(pkg_min, consumer_min), max_supported_std, pkg_max )` —
> the consumer's higher standard is used when the compiler supports it and the
> package declares it (its range **max** is a commitment boundary: consumers
> above it never push the package past it). See
> [Package Authoring Guide](package-authoring.md) for the full semantics.
>
> **Imported from CMake (1.4.0-dev.4+):** `ezmk project import` maps
> `CXX_STANDARD N` / `cxx_std_N` to `">=CPP<N>"` (a single-sided range) — CMake's
> "at least N" semantics, so the range form is the natural target. See
> [cli.md](cli.md).

---

## `compile` Section

| Field | Type | Required | Default | Description |
|-------|------|----------|---------|-------------|
| `flags` | string[] | No | `[]` | Compile flags (e.g. `-Wall`, `-O2`). GCC/Clang format, auto-translated under MSVC |
| `msvc_flags` | string[] | No | `[]` | **0.2.1+** MSVC-specific compile flags (not translated, only appended when using MSVC toolchain) |
| `include_dirs` | string[] | No | `["include"]` | `-I` search paths during compilation, relative to project root; also honored for packages (1.2.0-dev.9+, resolved relative to the package root, order-preserving dedup against the default `include/`). `<proj_root>/include` is always added to `-I` whenever it exists, whether or not `include_dirs` lists it; an explicit `include_dirs = []` silently falls back to `["include"]` (asymmetric with `src_dirs = []`, which errors). **1.5.3+:** glob entries (`*`, `?`, `**`, `[]`) expand to directories; matched files warn and are skipped; literal entries are unchanged |
| `src_dirs` | string[] | No | `["src"]` | **0.2.2+** Source file search directories; supports multiple directories (e.g. `["src", "lib"]`). Explicitly setting to `[]` causes an error; also honored for packages (1.2.0-dev.9+, package sources are collected from these directories, missing dirs warn + skip). **Flat by default** — only files **directly inside** each directory are collected; an entry ending in `/**` is recursive. **1.5.3+:** entries with `*`, `?`, `**` or `[]` are globs: matched files are selected, matched directories contribute their direct sources (see the note below) |
| `ezmk_macros` | bool | No | `true` | **0.2.2+** Whether to auto-inject `EZMK_*` standard preprocessor macros (`EZMK`/`EZMK_VERSION`/`EZMK_PROJECT_*`) |
| `compile_commands` | bool | No | `false` | **1.1.1+** Auto-generate `compile_commands.json` (clangd index) after a successful build. Since 1.99.0-dev.3 the global/user `[settings].auto_update_compile_command` (default `true`) also triggers generation; either being true is enough |
| `default_profile` | string | No | `""` | **1.2.0+** Profile applied when no `--profile` is passed. When set, a plain `ezmk build` merges that profile (same lookup/merge/error path as an explicit `--profile`); when empty, no profile applies |
| `deterministic` | bool | No | `false` | **1.1.0+** Deterministic (reproducible) builds: injects `-ffile-prefix-map` / `-frandom-seed` (GCC/Clang) or `/Brepro` (MSVC), and makes a missing or hash-mismatched `ezmk.lock.json` a **fatal error** |
| `source_date_epoch` | integer | No | `0` | **1.1.0+** Deterministic build timestamp (`0` = resolve automatically; negative values are rejected) |
| `jobs` | int | No | unset (internal -1, inherit global) | **1.5.0+** Project parallelism; `0` = auto; max 1024; unset uses `[settings].default_jobs`. **Do not write -1 explicitly**: -1 is an internal sentinel and is rejected by range validation |

Note: Legacy field `include_dir` (singular) is deprecated; if encountered during parsing, it is automatically mapped to `include_dirs`.

> **Source-directory patterns (1.4.10 / 1.5.3):** `src_dirs` (and `[test].dirs`) collect only the source files **directly inside** each listed directory by default; an entry ending in `/**` is recursive. A 1.5.3 glob entry uses `*`, `?`, `**` and `[]`:
>
> ```toml
> [compile]
> src_dirs = ["src", "lib/*/src", "platform/**/src", "generated/**/*.cpp"]
> include_dirs = ["include", "lib/*/include"]
> ```
>
> Rules and boundaries:
> - Literal directories stay flat. `/**` stays recursive (legacy, unchanged). A glob entry is expanded at build/test/pack time.
> - `*` / `?` match within one path segment; `**` matches zero or more whole segments; `[]` is a character class. Brace expansion and `!` negation are not supported. Escape a literal meta character with a backslash; use `/` as the separator on every platform.
> - A matched **directory** contributes its direct source files (flat); a matched **file** is included when its extension is a source extension. Paths are sorted and deduplicated by project-relative path.
> - `**` must be a whole segment; malformed patterns (unclosed `[`, `a**`, `..` escapes) fail at config parse time.
> - Scanning prunes `.`-prefixed directories (`.git` / `.ezmk`, ...) and any directory named `build`, never follows directory symlinks, and caps one expansion at 100,000 hits.
> - `include_dirs` globs expand to directories only; a file hit warns and is skipped. Missing literal include directories warn and are skipped; the default `include/` rule is unchanged.
> - `ezmk project pack` copies the expanded source set for glob entries (project-relative layout preserved); a literal/`/**` entry keeps the old subtree copy. Consumers decide which files they compile.
> - All platforms watch recursively (1.5.0-dev.12); changing the match set invalidates the compile cache through the expanded include signature.

> **`source_date_epoch` resolution priority (only when `deterministic = true`):**
> `[compile].source_date_epoch` → environment variable `SOURCE_DATE_EPOCH` →
> git HEAD commit time → `ezmk.toml` mtime.

> **`compile_commands` (1.1.1+):** When `true`, `ezmk build` writes `compile_commands.json`
> after a successful link. The index is produced from the same command construction as
> the build (single source of truth), so it can never drift from the real compile flags —
> `-D` macros, include dirs, `@link:` resolutions, and the active profile are all reflected.
> Equivalent to CMake's `CMAKE_EXPORT_COMPILE_COMMANDS`. `ezmk utils cc` generates it on
> demand, and the `--compile-commands` build flag enables it for a single invocation
> without changing the config. Since 1.99.0-dev.3, `[settings].auto_update_compile_command` (global/user
> `config.toml`, default `true`) regenerates the project-root `compile_commands.json` after every
> successful build with the same content as `ezmk project cc`; setting it to `false`
> disables only that default trigger. Generation is a logical OR of all three switches.

> **Why a separate, untranslated `msvc_flags`?** The GCC→MSVC auto-translation can't
> cover every difference (e.g. `/Zi`, `/Od` have no GCC equivalent). `msvc_flags` is
> passed verbatim so MSVC users get precise control without fighting the translator.

### `[compile.macros]` Subsection (0.2.2+)

A standalone subsection that defines preprocessor macros. More semantic than using `-D` in `flags`, and auto-translated to `/D` under MSVC.

| TOML syntax | Generated flag(s) (GCC) | Generated flag(s) (MSVC) | Description |
|-------------|-------------------------|---------------------------|-------------|
| `DEBUG = ""` | `-DDEBUG` | `/DDEBUG` | Empty value → define symbol only |
| `VERSION = "0.2.0"` | `-DVERSION="0.2.0"` | `/DVERSION="0.2.0"` | String value → key=value |
| `MAX_SIZE = 4096` | `-DMAX_SIZE=4096` | `/DMAX_SIZE=4096` | Integer value → no quotes |
| `ENABLED = true` | `-DENABLED=1` | `/DENABLED=1` | Boolean true → 1 |
| `ENABLED = false` | (not generated) | (not generated) | Boolean false → skip |

- Key must be a valid C identifier (`[A-Za-z_][A-Za-z0-9_]*`); error on invalid
- Macro resolution order: `ezmk_macros` (standard macros) → `-D` in `flags` → `[compile.macros]` → want.lib missing macros. Later definitions override earlier ones with the same name

> **Why this resolution order?** Later definitions win, so the most specific source
> overrides the most general: your `[compile.macros]` overrides `-D` in `flags`,
> which overrides the standard `EZMK_*` macros. This gives a predictable precedence
> chain.

### Standard Predefined Macros (when `ezmk_macros = true`)

| Macro name | Type | Example value | Description |
|------------|------|---------------|-------------|
| `EZMK` | integer | `1` | Always defined as `1`; identifies the build system as EazyMake |
| `EZMK_VERSION` | string | `"1.4.5"` | EazyMake's own version number |
| `EZMK_PROJECT_NAME` | string | `"myapp"` | `[project].name` |
| `EZMK_PROJECT_VERSION` | string | `"1.0.0"` | `[project].version` |
| `EZMK_PROJECT_TYPE` | string | `"executable"` | `[project].type` |
| `EZMK_LANG` | string | `"CPP17"` | **1.1.0-dev.4+** Normalized `[project].language` (e.g. `c++17` → `CPP17`) |
| `EZMK_STDLIB` | string | `"libstdcxx"` | **1.1.0-dev.4+** `[project].stdlib` with `++` replaced by `xx` (`libstdc++` → `libstdcxx`) |

Setting `ezmk_macros = false` fully disables standard macro injection.

---

## `link` Section

| Field | Type | Required | Default | Description |
|-------|------|----------|---------|-------------|
| `flags` | string[] | No | `[]` | Link flags |
| `msvc_flags` | string[] | No | `[]` | **0.2.1+** MSVC-specific link flags (not translated, only appended when using MSVC toolchain) |
| `link_dirs` | string[] | No | `[]` | `-L` search paths during linking, relative to project root |
| `targets` | string[] | No | `[]` | System libraries to link (e.g. `"pthread"`, `"m"`). The legacy `system_target` key is still read with a warning (removed in 2.0.0); `targets` wins when both are set (1.5.1+) |

---

## `depends` Section

| Field | Type | Required | Default | Description |
|-------|------|----------|---------|-------------|
| `lib` | string[] | No | `[]` | List of hard dependency library names. Missing → build fails |
| `want` | string[] | No | `[]` | **0.2.2+** List of optional dependency library names. Missing → warn + define `EZMK_LIB_MISS_<NAME>` macro, does not block the build |
| `workspace` | string[] | No | `[]` | **1.3.0+** Workspace sibling-member dependencies (develop-and-use, source-level) |

> **Why warn instead of failing?** `want` expresses an optional dependency. Instead
> of blocking the build, a missing lib defines `EZMK_LIB_MISS_<NAME>` so the code
> can `#ifdef` around the optional feature and degrade gracefully.

### Workspace sibling dependencies (`workspace`, 1.3.0+)

`workspace` declares a dependency on another member (sibling project) of the **same workspace** — develop-and-use against source, with the sibling's static-library artifact injected automatically at build time:

```toml
[depends]
workspace = ["strutil"]          # sibling member (basename or full relative path, e.g. "libs/strutil")
```

- **Prerequisite**: the project must be a member of some workspace (`ezmk-workspace.toml`); workspace declaration and discovery are in the [`cli.md`](cli.md) `workspace` section.
- **Constraints**: the dependency graph must be **one-way acyclic** (cycles / self-loops rejected at config time); the depended-on member must be `type = "static"` (its `build/lib<name>.a` is reused); no versions (version/snapshot semantics belong to packages — see `lib` above).
- **Injection**: building the member injects `-I <ws>/<m>/include` + `-L <ws>/<m>/build -l<m>` (existence-gated, zero environment variables); changing a library `.cpp` → dependents relink only, changing a library `.h` → dependents recompile automatically.
- **Non-member project** declaring `workspace` with no workspace found upward → build warns and skips injection (does not block).
- Full commands (`workspace build / test / clean`, `-w` redirect, `--member`) are in [`cli.md`](cli.md).

> **Config generated by `ezmk project import` (1.2.0+)** — the CMake importer
> writes `find_package` hits as **commented** `[depends]` entries (e.g.
> `# lib = ["boost@1.82"]`) with a `# TODO:` line. Uncomment and adjust them,
> then run `ezmk pkg install <name>`. The generated file also carries a header
> comment block noting it is auto-generated and experimental. See
> [migrate-from-cmake.md](migrate-from-cmake.md).

### Version Constraints (0.9.6+)

Each dependency entry can optionally include a version constraint using one of the following operators:

| Syntax | Meaning | Example |
|--------|---------|---------|
| `pkg@1.2.3` | Exact version | `fmt@10.2.1` |
| `pkg^1.2.3` | Compatible (same major) | `spdlog^1.14.0` → `>=1.14.0, <2.0.0` |
| `pkg~1.2.3` | Approximate (same minor) | `nlohmann_json~3.11.0` → `>=3.11.0, <3.12.0` |
| `pkg>=1.2.3` | Greater-than-or-equal | `zlib>=1.2.0` |
| `pkg>1.2.3` | Strictly greater-than | `boost>1.80.0` |
| `pkg` | No constraint (latest) | `fmt` — takes the highest available version |

**Design notes:**
- **Backward compatible**: entries without operators (`"fmt"`) behave exactly as in previous versions (take latest).
- **Lockfile (`ezmk.lock.json`, 1.1.0+)**: version resolution happens at install time, then `ezmk.lock.json` pins the exact versions that were actually installed. See the Lockfile subsection below.
- **Constraint unsatisfied**: if no available version satisfies the constraint, installation fails with an error listing all available versions.

> **Why backward compatible?** Bare entries (`"fmt"`) keep their old
> "latest wins" meaning so existing configs don't change behavior. The lockfile
> (1.1.0+) sits on top of that: install resolution still honors `[depends]`
> constraints, but once written, `ezmk.lock.json` records exactly what was installed
> for reproducible builds.

**Example:**
```toml
[depends]
lib = [
    "fmt",              # no constraint — latest version
    "spdlog@1.14.1",    # exact version
    "catch2^3.6.0",     # compatible: >=3.6.0, <4.0.0
    "nlohmann_json~3.11" # approximate: >=3.11.0, <3.12.0
]
want = [
    "sqlite3",          # optional, no constraint
    "yaml-cpp>=0.8.0"   # optional with GTE constraint
]
```

When the same package name appears in both `lib` and `want`, `lib` takes priority (as a hard dependency) and a warning is issued about redundant configuration.

Conversion rules from `want` package name to macro name:
- Uppercase conversion
- `-` / `.` / space → `_`
- Remove other special characters
- Examples: `sqlite3` → `EZMK_LIB_MISS_SQLITE3`, `boost-filesystem` → `EZMK_LIB_MISS_BOOST_FILESYSTEM`

### Lockfile (`ezmk.lock.json`) (1.1.0+)

`ezmk pkg install` writes `ezmk.lock.json` (JSON) in the project root, pinning each installed package's **exact version**, `sha256`, platform, and dependency graph for reproducible builds.

- **Written**: automatically on every `ezmk pkg install`.
- **Verified**: `ezmk build` checks it at startup:
  - `[compile] deterministic = true` → a missing or failing lockfile is an **error**; the lockfile hash is part of the compile-cache signature.
  - otherwise → changed dependencies / sha256 mismatch are just **warnings**.
- **Flags**: `ezmk pkg install --locked` (install only against the lockfile, error on mismatch); `--no-lock` (skip lockfile generation).
- **Do not hand-edit**: `ezmk.lock.json` is auto-generated — edit `[depends]` in `ezmk.toml` and reinstall instead.
- **Format and migration (1.4.5+)**: `ezmk.lock.json` (JSON). The pre-1.4.5 `ezmk.lock` (TOML) is still readable and is migrated automatically to `ezmk.lock.json` on the next write (`ezmk pkg install`), which removes the old file. **Downgrade caveat**: 1.4.4 and earlier only recognize `ezmk.lock`, so after reverting to an older version `deterministic = true` fails with a fatal "missing lockfile" error — restore the old TOML file from version control.

```json
{
  "metadata": {
    "version": 1,
    "generated_by": "ezmk 1.4.5",
    "generated_at": "2026-09-27T10:00:00Z",
    "toolchain": "gcc",
    "toolchain_version": "g++ (GCC) 14.2.0",
    "direct_deps": ["fmt", "spdlog@^1.14.0"]
  },
  "packages": [
    {
      "name": "fmt",
      "version": "10.2.1",
      "source": "repo",
      "source_url": "ezmk-official",
      "sha256": "…",
      "lib_sha256": "…",
      "archive_sha256": "…",
      "type": "static",
      "scope": "project",
      "platform": "windows_x86_64_gcc",
      "dependencies": ["zlib"]
    }
  ]
}
```

**Two hashes, two meanings (1.4.2):** `archive_sha256` identifies the archive the
package was *downloaded from* and is what `--locked` re-verifies when it
reinstalls; `lib_sha256` identifies the *installed artifact* and is what
`ezmk build`'s lockfile verification compares. Before 1.4.2 both checks read the
same single `sha256` field, so `--locked` could never match a compiled package
(archive ≠ built library) and failed unconditionally; the loader still accepts a
legacy `sha256` as the artifact hash. `platform` is likewise now the real
`os_arch_toolchain` triplet of the toolchain that installed the package instead
of a fixed placeholder.

**`source` vs `source_url`:** `source` records the provenance *type* — `"repo"`,
`"url"` or `"local"` (`"archive"` when no provenance marker is present) — while
the concrete origin (URL, absolute path, or repository name) is written to
`source_url`.

**`scope`:** records the **scope** the package was installed into (`"project"` /
`"user"` / `"global"`); a lockfile is a project-level file, so it only records
packages installed in **project** scope.

**Header-only packages:** `lib_sha256` (and its legacy alias `sha256`) is the hash
of the `include/` **manifest** — the sorted `relpath\n<file hash>\n` concatenation
hashed as a whole, not a single-file digest. Note that 1.4.2 still writes the
`sha256` alias into newly generated lockfiles, so it is not a pre-1.4.2-only field.

---

## `compile.profile.<name>` Section (0.2.3+)

Build configuration activated via `--profile <name>`. Profile name must be alphanumeric (supports `-` and `_`); spaces are not allowed.

| Field | Type | Required | Default | Description |
|-------|------|----------|---------|-------------|
| `flags` | string[] | No | `[]` | Compile flags appended after `[compile].flags` |
| `msvc_flags` | string[] | No | `[]` | MSVC-specific flags appended after `[compile].msvc_flags` |
| `macros` | table | No | `{}` | Macro definitions merged into `[compile.macros]`; same-name keys are overridden |
| `export_objs` | bool \| string | No | `false` | **1.4.9+** Object-archive export: `true` uses the default `build/obj_files.zip`; a string is the archive path (relative to the project root) whose suffix selects the format (`.zip` / `.tar.gz` / `.tgz`); other suffixes are a config-time error |

Merging rules:
- `flags` / `msvc_flags`: profile flags are **appended** after base flags (GCC/Clang behavior: later overrides earlier)
- `macros`: merged into the base macro table; **profile keys override base keys with the same name**

**Object-archive export (1.4.9+):** with `export_objs` enabled, a build of this profile packs every project object file into a single archive after compiling and before linking (archive entries mirror the source tree, e.g. `src/main.o`). The default path is `build/obj_files.zip`; a string value sets a custom path whose suffix (`.zip` / `.tar.gz` / `.tgz`) selects the format. An existing archive is overwritten, and because only the objects of this build are included, stale objects from deleted sources never linger. The template generated by `ezmk project new` enables it by default on the `release` profile (`export_objs = true`).

Example:

```toml
[compile.profile.debug]
flags = ["-g", "-O0"]
msvc_flags = ["/Zi", "/Od"]

[compile.profile.debug.macros]
DEBUG = "1"

[compile.profile.release]
flags = ["-O3", "-DNDEBUG"]
msvc_flags = ["/O2", "/DNDEBUG"]
export_objs = true
```

Profiles do **not** auto-apply by default — without a `default_profile`, the user must explicitly pass `--profile <name>`.

**`default_profile` (1.2.0+) is the one exception.** If `[compile].default_profile` is set (e.g. `default_profile = "debug"`), a plain `ezmk build` **does** apply that profile automatically. Resolution priority:

1. explicit `--profile <name>` — always wins
2. `[compile].default_profile` — applied when non-empty and no `--profile` is given
3. base-only — neither set

> **Why the exception?** `default_profile` is *declared state*, not hidden state — the
> project author chooses the default build shape explicitly, so users get a sensible
> out-of-the-box build (e.g. debuggable) while still being able to override with
> `--profile release`. When the field is absent, the old explicit-only rule still holds:
> profiles never auto-apply and each invocation stays deterministic.

---

## `link.profile.<name>` Section (0.2.3+)

Link-phase configuration corresponding to `compile.profile`, activated by the same `--profile <name>`.

**Prerequisite:** the profile name **must** exist in `[compile.profile.<name>]` — defining only `[link.profile.X]` fails the build with a fatal `unknown profile` error, because profile lookup only consults `[compile.profile.*]`.

| Field | Type | Required | Default | Description |
|-------|------|----------|---------|-------------|
| `flags` | string[] | No | `[]` | Link flags appended after `[link].flags` |
| `msvc_flags` | string[] | No | `[]` | MSVC-specific link flags appended after `[link].msvc_flags` |

Merging rules are the same as compile profile: profile flags are appended after base flags.

Example:

```toml
[link.profile.debug]
flags = []

[link.profile.release]
flags = ["-flto"]
```

> **Note:** a `[link.profile.<name>]` entry alone is not enough — the same name must
> also be defined under `[compile.profile.<name>]`, otherwise the build fails with
> `unknown profile`.

---

## `hooks` Section (0.2.3+)

Build lifecycle hooks — execute Lua scripts at key points of compilation/linking. Hook scripts receive a `ctx` table (`ctx.output`, `ctx.project_root`, `ctx.profile`) and run in a sandboxed Lua environment. `ctx.profile` is the **resolved active profile** (an explicit `--profile` wins, otherwise `[compile].default_profile`; empty when neither is set). Script not found → warn + skip (non-fatal). Only effective for user projects; not executed during package compilation.

> **Why sandboxed and non-fatal?** Hooks run arbitrary code inside your build, so the
> sandbox (and package-side exclusion) limits the damage a third-party hook can do.
> A missing script is a configuration slip, not a build failure — warn and continue.

| Field | Type | Required | Default | Description |
|-------|------|----------|---------|-------------|
| `pre_build` | string | No | `""` | Path to Lua script executed before compilation begins (relative to project root) |
| `post_build` | string | No | `""` | Path to Lua script executed after successful linking |
| `on_failure` | string | No | `""` | Path to Lua script executed on **link** failure (a compile failure does not trigger it) |

Example:

```toml
[hooks]
pre_build = "scripts/pre.lua"
post_build = "scripts/post.lua"
on_failure = "scripts/fail.lua"
```

See `utils.md` (Lua API reference) and AGENTS.md (build hook implementation details).

> **CMake export (1.2.0-dev.8+):** `ezmk project export cmake` maps `pre_build` /
> `post_build` to `add_custom_command(TARGET ... PRE_BUILD/POST_BUILD)` that invokes
> the **standalone `ezmk-lua` runtime** (`find_program(EZMK_LUA ezmk-lua)`) with
> `--project-root`, `--output $<TARGET_FILE:...>` and the export profile. `ezmk-lua`
> runs the hook in an *unrestricted* Lua environment (a strict superset of the build
> sandbox) and ships alongside `ezmk` in every distribution channel. If `ezmk-lua` is
> not on `PATH`, the generated CMake falls back to a `message(WARNING)` (best-effort —
> hook post-processing is skipped, never fatal). `on_failure` has no CMake equivalent
> and is not exported. To keep behavior identical under both `ezmk build` (sandboxed)
> and the exported CMake build, write hooks against the `ezmk.*` API subset only.

---

## `install` Section (1.1.0+)

Controls where `ezmk install` copies build artifacts. Per-invocation override: `--prefix <path>`.

| Field | Type | Required | Default | Description |
|-------|------|----------|---------|-------------|
| `prefix` | string | No | `~/.local` (Unix) · `%LOCALAPPDATA%\ezmk` (Windows) | Install root directory; supports `~` expansion |
| `bindir` | string | No | `"bin"` | Subdirectory for executables (relative to `prefix`) |
| `libdir` | string | No | `"lib"` | Subdirectory for static/shared libraries |
| `includedir` | string | No | `"include"` | Subdirectory for headers |
| `sharedir` | string | No | `"share"` | **Reserved / not yet implemented** — the value is parsed (default `"share"`) but never used: install only copies executables, libraries, and headers, never data files |

Install layout:
- `executable` → `<bindir>/`
- `static` → `<libdir>/`
- `shared` → `<bindir>/` (DLL) + `<libdir>/` (import library)
- Headers → `<includedir>/<name>/`

> **Why DLL to `bindir` but import lib to `libdir`?** On Windows the DLL must be
> reachable at load time, i.e. on the PATH (`bin`), while the import library is a
> link-time artifact that belongs in `lib` alongside other libraries.

Example:

```toml
[install]
prefix = "~/.local"
bindir = "bin"
libdir = "lib"
includedir = "include"
sharedir = "share"
```

Corresponding CLI command: `ezmk install` (alias of `ezmk project install`).

---

## `test` Section (1.1.0+)

Configuration for `ezmk test` (build and run project tests).

| Field | Type | Required | Default | Description |
|-------|------|----------|---------|-------------|
| `dirs` | string[] | No | `["test"]` | Test source file directories (**not recursive** by default; use a `/**` suffix or a 1.5.3 glob entry to recurse) |
| `framework` | string | No | `"catch2"` | Test framework: `"catch2"` or `"ezmk"` (case-insensitive) |
| `default_profile` | string | No | `""` | **1.2.0-dev.12+** Profile applied when no `--profile` is given (reuses `[compile.profile.<name>]` / `[link.profile.<name>]`, symmetric with `[compile].default_profile`) |
| `include_dirs` | string[] | No | `[]` | **1.2.0-dev.12+** Test-only `-I` directories (resolved relative to the project root, missing dirs skipped); does not pollute the main build |
| `link_targets` | string[] | No | `[]` | **1.2.0-dev.12+** Test-only `-l` link targets; does not pollute the main build |
| `timeout` | int | No | unset (internal -1, inherit global) | **1.5.0+** Test timeout in seconds; `0` = no timeout; unset uses `[settings].test_timeout`. **Do not write -1 explicitly** (same as `[compile].jobs`). Catch2 keeps no timeout unless configured explicitly (dev.6 R-03); the built-in ezmk framework defaults to 30s |
| `report_dir` | string | No | `""` (inherit global) | **1.5.0+** Default test report directory (relative to the project root); an explicit `--report` path still wins |
| `flags` | string[] | No | `[]` | ⚠️ **Deprecated (1.2.0-dev.12+, removed in 2.0.0)** — still honored but warns; use `default_profile` + `[compile.profile.<name>]`, or `include_dirs` / `link_targets` |

Example:

```toml
[test]
dirs = ["test"]
framework = "catch2"
default_profile = "release"        # 1.2.0-dev.12+: run tests with the release profile by default
include_dirs = ["test/helpers"]    # 1.2.0-dev.12+: test-only header directories
link_targets = ["pthread"]         # 1.2.0-dev.12+: test-only link libraries
```

Corresponding CLI command: `ezmk test` (alias of `ezmk project test`), with `--framework <name>`, `--filter <pattern>`, `--profile <name>` (1.2.0-dev.12+, overrides `default_profile`), and `-V` (verbose output).

---

## `utils` Section [version >= 0.2.0]

Only valid when `[project].type = "utils"`.

| Field | Type | Required | Default | Description |
|-------|------|----------|---------|-------------|
| `tools` | string[] | No | `[]` | List of tool names provided by this package; each corresponds to `utils/<name>.lua`. Read but not validated — an empty array is accepted |

Example:

```toml
[utils]
tools = ["cc", "compile-commands"]
```

See `utils.md`.

---

## `watch` Section (1.5.0+)

| Field | Type | Required | Default | Description |
|-------|------|----------|---------|-------------|
| `debounce_ms` | int | No | `0` (inherit global) | Debounce in ms; `0` falls back to `[settings].watch_debounce_ms` (default 300); explicit values 50..5000 |
| `ignore` | string[] | No | `[]` | Extra ignored prefixes (relative to the project root), **appended** to `[settings].watch_ignore`; built-in build/.ezmk/.o/.d/.tmp still apply and a project cannot clear the global entries |

## `pack` Section (1.5.0+)

| Field | Type | Required | Default | Description |
|-------|------|----------|---------|-------------|
| `format` | string | No | `""` (inherit global) | `tar.gz` / `zip` / `tgz` (alias) |
| `output_dir` | string | No | `""` (inherit global) | Output directory; relative to the process CWD |
| `name` | string | No | `""` (`<name>-<version>`) | Archive basename; must be a safe basename |
| `exclude` | string[] | No | `[]` | Extra excluded directory names / extensions, **appended** to `[settings].pack_exclude`; built-in exclusions still apply and a project cannot clear the global entries |

## `pkg` Section (1.4.0-dev.2+)

Package-management configuration. Optional — all fields default to the
informative (non-failing) behavior.

| Field | Type | Required | Default | Description |
|-------|------|----------|---------|-------------|
| `strict_std_check` | bool | No | `false` | **1.4.0-dev.2+** Escalate the install-time standard compatibility check (1.3.1) from a warning to a **fatal error** when a package's minimum standard exceeds the project's |
| `auto_install` | bool | No | `true` (inherit global) | **1.5.0+** Auto-install missing dependencies; `false` fails and lists the missing packages |

> **When to enable?** With `strict_std_check = true`, installing a package whose
> minimum standard is higher than your `[project].language` compiles at **fails**
> (instead of warning and continuing). Use it in CI or requirement-tight projects
> where an ABI/source mismatch must block the install. To resolve a failure: raise
> `[project].language` — or set `strict_std_check = false` to downgrade back to the
> 1.3.1 warning. The default stays a warning because a strict error would break the
> existing package ecosystem (opt-in only).

```toml
[pkg]
strict_std_check = true   # warn → fatal (default: false)
```

---

## Full Examples

### Normal Project (0.2.3)

```toml
[project]
name = "myapp"
type = "executable"
version = "0.1.0"
language = "C++17"

[compile]
flags = ["-Wall", "-Wextra", "-O2"]
msvc_flags = []
include_dirs = ["include"]
src_dirs = ["src", "lib"]
ezmk_macros = true

[compile.macros]
DEBUG = ""
VERSION = "0.1.0"
MAX_CONNECTIONS = 64

[compile.profile.debug]
flags = ["-g", "-O0"]

[compile.profile.debug.macros]
DEBUG = "1"

[compile.profile.release]
flags = ["-O3", "-DNDEBUG"]
export_objs = true

[link]
flags = []
msvc_flags = []
link_dirs = []
targets = ["pthread"]

[link.profile.release]
flags = ["-flto"]

[depends]
lib = ["foo", "bar"]
want = ["sqlite3", "zlib"]

[hooks]
pre_build = "scripts/pre.lua"
post_build = "scripts/post.lua"
on_failure = "scripts/fail.lua"
```

### Utils Package

```toml
[project]
name = "ezmk-cc"
version = "0.1.0"
type = "utils"

[utils]
tools = ["cc", "compile-commands"]
```
