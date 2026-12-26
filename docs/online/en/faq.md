# FAQ / Troubleshooting

This page collects common problems and their solutions across installation, building, package management, configuration, and cross-platform usage. If you don't find your issue here, check the other docs in `docs/online/en/` or file an issue.

---

## Installation

### Q: `install.sh` fails with "curl: command not found"

**Cause**: `curl` is not installed on your system.

**Solution**:
1. **MSYS2**: `pacman -S curl`
2. **Linux (Debian/Ubuntu)**: `sudo apt install curl`
3. **Linux (Arch)**: `sudo pacman -S curl`
4. **macOS**: `brew install curl`

---

### Q: `install.sh` fails with "Permission denied"

**Cause**: You don't have write permission to the install directory (default: `%LOCALAPPDATA%\ezmk\bin` on Windows, `$HOME/.local/bin` on Linux/macOS).

**Solution**:
1. For a user-local install, pass a writable prefix: `PREFIX=~/.local bash install.sh`
2. For a system-wide install on Linux/macOS, use `sudo PREFIX=/usr/local bash install.sh`
3. On Windows, make sure you're running the terminal as a normal user (not administrator) if installing to your home directory

---

### Q: `build.sh` fails with "g++: command not found"

**Cause**: GCC/g++ is not installed or not in your PATH.

**Solution**:
1. **MSYS2**: `pacman -S mingw-w64-ucrt-x86_64-gcc`
2. **Linux (Debian/Ubuntu)**: `sudo apt install g++`
3. **Linux (Arch)**: `sudo pacman -S gcc`
4. **macOS**: `brew install gcc` (or use Apple Clang with `CXX=clang++ bash build.sh`)

---

### Q: Network errors when running `install.sh`

**Cause**: `install.sh` downloads ezmk and the default repo from GitHub. Firewalls, proxies, or network issues can block this.

**Solution**:
1. Check your internet connection
2. If behind a proxy, set `http_proxy` / `https_proxy` environment variables
3. For offline installation, see [Offline / Air-gapped Usage](#offline--air-gapped-usage)

---

## Building

### Q: "fatal error: xxx.h: No such file or directory"

**Cause**: The compiler can't find a header file in the configured include directories.

**Solution**:
1. Check `ezmk.toml` → `[compile]` → `include_dirs` includes the directory containing the header
2. Verify the header file name is spelled correctly (case-sensitive on Linux/macOS)
3. If the header comes from a dependency package, make sure you've installed it: `ezmk pkg install <name>`
4. For system headers, check that the compiler toolchain is properly installed
5. Try cleaning the cache: delete `.ezmk/cache/` and rebuild

---

### Q: "undefined reference to ..." (linker errors)

**Cause**: The linker can't find a function or symbol definition.

**Solution**:
1. Check that all `.cpp` / `.c` files are in directories listed in `[compile]` → `src_dirs`
2. If the symbol is from a library, add it to `[depends]` → `lib` in `ezmk.toml`
3. If the symbol is from a system library, add `-l<name>` to `[link]` → `flags`
4. Make sure the library is in one of the directories listed in `[link]` → `link_dirs`
5. For C libraries called from C++ code, make sure you have `extern "C"` wrappers

---

### Q: Build succeeds but the program crashes immediately

**Cause**: Common causes include mismatched compile/link flags, stale object files, or runtime dependency issues.

**Solution**:
1. Clean and rebuild: `ezmk clean && ezmk build`
2. Run with `--disable-cache` to force full recompilation
3. Check that `[compile]` → `flags` and `[link]` → `flags` are consistent (e.g., don't mix debug and release flags)
4. On Windows, check that required DLLs are in PATH

---

### Q: Cache seems corrupted — same source compiles differently each time

**Cause**: The build cache (`.ezmk/cache/`) may contain stale or corrupted entries.

**Solution**:
1. Delete the cache directory: `rm -rf .ezmk/cache/` (or `ezmk clean`)
2. Rebuild: `ezmk build`
3. If the problem persists, build with `--disable-cache --verbose` and inspect the compile commands

---

### Q: "ezmk.toml not found" when running build

**Cause**: You're not in a project directory, or the project was not initialized correctly.

**Solution**:
1. Make sure you're in the project root directory (where `ezmk.toml` lives)
2. If you don't have a project yet, create one: `ezmk project new <name>`
3. Check that `ezmk.toml` exists and is readable

---

### Q: Compile flags are not taking effect

**Cause**: Profile flags are appending to base flags, not replacing them. Or you're editing the wrong section.

**Solution**:
1. Base flags go in `[compile]` → `flags`; profile-specific flags go in `[compile.profile.<name>]` → `flags`
2. Profile flags **append** to base flags (they don't replace)
3. Make sure you're passing `--profile <name>` on the command line — when `--profile` is omitted, `[compile].default_profile` from `ezmk.toml` is applied instead (the generated template defaults it to `debug`); a profile stays unapplied only when neither is set
4. Use `--verbose` to see the actual compile commands being run

---

### Q: "src/ directory not found" but my sources are in a different directory

**Cause**: The default `src_dirs` is `["src"]`, but your sources are elsewhere.

**Solution**:
Add your source directories to `ezmk.toml`:
```toml
[compile]
src_dirs = ["src", "lib", "vendor"]
```

---

### Q: Source files in subdirectories are not compiled

**Cause**: `[compile].src_dirs` (and `[test].dirs`) collect only the files **directly inside** each listed directory by default. Files in subdirectories are never discovered.

**Solution** (either works):
1. **1.4.10+**: append `/**` to recurse into the whole subtree:
```toml
[compile]
src_dirs = ["src/**", "lib"]
```
2. List each subdirectory explicitly (works on older versions too), or let `ezmk project import --from cmake` flatten them for you:
```toml
[compile]
src_dirs = ["src", "src/core", "src/ui"]
```

Two traps:
1. `/**` is a directory-level switch, not a glob — `"src/**/*.cpp"` is treated as a literal directory name (a missing directory only warns).
2. Flat mode deduplicates by **filename** (only the first same-named file compiles, with a warning); recursive mode deduplicates by project-root-relative path, so same-named files all compile.

> All platforms watch recursively (1.5.0-dev.12): nested files added under a recursive entry trigger a rebuild.

---

## Package Management

### Q: "Package not found: xxx"

**Cause**: The package name isn't in any registered repository's index.

**Solution**:
1. Check registered repos: `ezmk repo list`
2. If no repos are registered, add the default: `ezmk repo add https://github.com/3667808244/ezmk-repo.git`
3. Update repo indices: `ezmk repo update`
4. Search for the correct package name: `ezmk pkg search <keyword>`
5. For offline/manual install, download the archive and use `ezmk pkg install ./<file>.tar.gz` (the path argument itself is the type criterion — local archives are auto-detected)

---

### Q: SHA-256 verification fails

**Cause**: The downloaded archive doesn't match the expected hash — possible corruption or tampering.

**Solution**:
1. Clear the download cache and retry: `ezmk repo update` then retry install
2. If using `--sha256 <hash>`, double-check the hash value
3. If the package was recently updated in the repo, the index may be stale — run `ezmk repo update`
4. As a last resort, delete the repo cache and re-register: delete the repo directory under the relevant scope's cache, then `ezmk repo remove <name>` followed by `ezmk repo add <url>` again — re-adding an already registered name fails with `already registered`; alternatively just run `ezmk repo update`

---

### Q: Circular dependency detected

**Cause**: Package A depends on B, which depends on A (directly or transitively).

**Solution**:
1. This is a packaging error in one of the packages — check which packages are involved from the error message
2. Report the issue to the package/repo maintainer
3. As a workaround, try to install one of the packages from source or a different repo

---

### Q: Global install fails with permission error

**Cause**: The global install directory requires elevated privileges.

**Solution**:
1. Use user-scope install instead: `ezmk pkg install -u <name>` (installs to `~/.local/ezmk/pkg/` on Linux/macOS, `%LOCALAPPDATA%\ezmk\pkg\` on Windows)
2. Use project-scope install: `ezmk pkg install -p <name>` (installs to `.ezmk/pkg/`)
3. On Linux/macOS, run with `sudo` for global install if you must

> **Why is a global install gated by an extra confirmation?** The global scope
> affects every user on the machine, so ezmk asks again (a secondary
> confirmation) before touching it — never on a single keystroke.

---

### Q: Package installs successfully but headers are not found during build

**Cause**: The package's include directory isn't automatically added to your project.

**Solution**:
1. Make sure the package is listed in `[depends]` → `lib` in your project's `ezmk.toml`
2. After installing, rebuild your project — ezmk automatically discovers includes from dependencies
3. Check that the package scope matches: the build only scans the **project scope** (`./.ezmk/pkg`), so packages installed with `-u` (user) or `-g` (global) are not discovered automatically — install with `-p` instead, or add the package's include/lib paths manually in `ezmk.toml`

---

### Q: `pkg update` says "no updates available" but I know there's a newer version

**Cause**: The repo index may be stale, or the newer version is in a different repo.

**Solution**:
1. Update repo indices: `ezmk repo update`
2. Check which repos are registered: `ezmk repo list`
3. Add the repo containing the newer version if needed

---

## Configuration

### Q: TOML syntax error in ezmk.toml

**Cause**: TOML is strict about syntax — common mistakes include wrong quote types, missing equals signs, or invalid table nesting.

**Solution**:
1. Prefer double quotes for string values: `name = "my-project"` rather than `name = 'my-project'` (single quotes are valid TOML *literal strings*, but double quotes are the recommended style)
2. Section headers use `[brackets]`: `[compile]`, not `(compile)`
3. Inline tables use `{key = value}` with equals signs, not colons
4. Boolean values are lowercase: `true` / `false`
5. Arrays use square brackets: `src_dirs = ["src", "lib"]`
6. Check for trailing commas (not allowed in TOML arrays)

---

### Q: A broken user/global config.toml also breaks --help / version

**Cause**: both `config.toml` layers are loaded before CLI parsing. This fail-fast behavior is intentional: a broken configuration must not silently build with defaults.

**Solution**:
1. Use the escape hatch for diagnostics: `ezmk --no-config --help`, `ezmk --no-config version`
2. Fix the syntax/key/type in `config.toml`, or point `ezmk --config <file>` at a known-good file
3. The error names the file and field; load-time diagnostics are English-only

---

### Q: How do I inspect, edit, or reset the user/global config?

Use `ezmk config show` (effective merged TOML), `ezmk config edit` (open or create the standard file), or `ezmk config reset [--no_backup]` (timestamped backup, delete, and recreate the user template). All three accept `--user` (default) or `--global` and reject `--config`/`--no-config`. They only manage the standard files; see the [`config` command reference](cli.md).

If the config does not parse, it is still loaded before dispatch, so repair the syntax/key/type manually (or remove the file) first; these commands are not a recovery path for a broken file.

---

### Q: "invalid project type" error

**Cause**: The `type` field in `[project]` has an unrecognized value.

**Solution**:
Valid types are:
- `"executable"` — produces an executable binary
- `"static"` — produces a static library (`.a` / `.lib`)
- `"shared"` — produces a shared library (`.dll` / `.so` / `.dylib`)
- `"utils"` — a tools package providing Lua-based utilities

---

### Q: "invalid language format" error

**Cause**: The `language` field must follow the `<Lang><Version>` format.

**Solution**:
Valid examples: `"C++17"`, `"C++20"`, `"C++23"`, `"C11"`, `"C17"`, `"C23"`, `"C99"`.
Version-less forms default: `"C++"` → C++17, `"C"` → C11.
Since 1.3.1 you can also declare a **minimum standard** with range syntax —
`">=C++11"` (at least C++11) or `"C++11..C++17"` (min..max, the max is metadata;
compilation always uses the min). Invalid range forms (e.g. `"C++17..C++11"`,
`">C++11"`, `"C++11+"`) are rejected.

---

### Q: Profile is not being applied

**Cause**: When `--profile` is omitted, `[compile].default_profile` from `ezmk.toml` is applied instead (the generated template defaults it to `debug`); a profile stays unapplied only when neither is set.

**Solution**:
```bash
ezmk build --profile debug
ezmk run --profile release
```

---

### Q: "macro name invalid" error

**Cause**: A macro name in `[compile.macros]` is not a valid C identifier.

**Solution**:
Valid macro names match `[A-Za-z_][A-Za-z0-9_]*`. Examples:
- ✅ `ENABLE_FEATURE`, `BUFFER_SIZE`, `_DEBUG`
- ❌ `123abc`, `my-macro`, `enable feature`

---

## Cross-platform

### Q: Build works on Linux but fails on Windows

**Cause**: Platform-specific API usage, path separators, or compiler differences.

**Solution**:
1. Use forward slashes (`/`) in paths in `ezmk.toml` — ezmk normalizes them on all platforms
2. Use `#ifdef _WIN32` guards for Windows-specific code
3. Check that MSYS2/MinGW toolchain has all required libraries
4. For MSVC builds, use `[compile]` → `msvc_flags` for MSVC-specific flags
5. Make sure you're using portable system APIs (e.g., `std::filesystem` instead of POSIX-only calls)

---

### Q: MSVC flags are being ignored on Linux (or GCC flags are ignored on Windows with MSVC)

**Cause**: `msvc_flags` are only used when MSVC is detected; regular `flags` are translated to MSVC equivalents when using MSVC.

**Solution**:
1. Put GCC/Clang flags in `[compile]` → `flags` — they are automatically translated for MSVC
2. Put MSVC-only flags in `[compile]` → `msvc_flags` — they are silently ignored on non-MSVC toolchains
3. Use `--verbose` to see the actual flags being passed to the compiler

---

### Q: `-lwinhttp` linker error on Linux/macOS

**Cause**: `-lwinhttp` is a Windows-only library.

**Solution**:
If you're building ezmk itself from source on Linux/macOS, use the manual build command without `-lwinhttp`:
```bash
g++ -std=c++17 $(ls src/*.cpp | grep -v ezmk_lua_main.cpp) src/vendor/*.c src/vendor/lua/*.c \
    -I include/ -I include/vendor/ -I include/vendor/lua/ \
    -DLUA_COMPAT_5_3 -o build/ezmk -static
```
`ezmk_lua_main.cpp` also defines a `main()` (for the standalone `ezmk-lua` binary), so it must be excluded or the link fails with duplicate symbols. Also make sure the generated sources exist first: `src/common/i18n/locale_data.cpp`, `src/example/example_data.cpp`, and `include/ezmk/logo.gen.h` are `.gitignore`d and produced by `scripts/embed-locale.py`, `scripts/embed-examples.py`, and `scripts/embed-logo.py`.

---

## Offline / Air-gapped Usage

### Q: How do I use ezmk without internet access?

**Solution**: Three approaches:

**1. Local repository mirror**
```bash
# On a machine with internet, clone the repo
git clone https://github.com/3667808244/ezmk-repo.git /path/to/ezmk-repo

# Copy to the offline machine, then register as a local repo
ezmk repo add /path/to/ezmk-repo
```

**2. Manual package download and install**
```bash
# Download the .tar.gz archive from GitHub Releases on a connected machine
# Transfer to the offline machine, then:
ezmk pkg install ./<pkg>-<version>.tar.gz
```

**3. Pre-staged mirror on USB / network share**
```bash
# Prepare a full repo mirror on USB or a network share
git clone https://github.com/3667808244/ezmk-repo.git /mnt/usb/ezmk-repo

# On each offline machine
ezmk repo add /mnt/usb/ezmk-repo
```

### Q: How do I install ezmk itself offline?

**Solution**:
1. Download the release binary from [GitHub Releases](https://github.com/3667808244/EazyMake/releases) on a connected machine
2. Copy the binary to the offline machine
3. Place it in a directory in your PATH
4. For packages, use one of the offline package methods above

> **Why support fully offline usage?** Not every environment can reach GitHub —
> CI sandboxes, restricted corporate networks, and air-gapped machines. Local
> repo paths (local repos are auto-detected from the path argument) and file
> installs (a local archive path) keep ezmk usable there.

---

## Lua / Utils

### Q: "unknown utils command" error

**Cause**: No installed package provides a tool with that name.

**Solution**:
1. Check which utils are available: look in `.ezmk/pkg/*/utils/`, `~/.local/ezmk/pkg/*/utils/`, and `<ezmk_install>/pkg/*/utils/`
2. Install a utils package: `ezmk pkg install example-utils`
3. Make sure the package has `type = "utils"` and lists the tool name in `[utils].tools`

---

### Q: Lua script fails with "permission denied"

**Cause**: The package's `[utils.permissions]` configuration restricts the requested access.

**Solution**:
1. Check the package's `ezmk.toml` for `[utils.permissions]` settings
2. Add the denied path/command to the appropriate allowlist (`read`, `write`, or `run`)
3. If the package has no `[utils.permissions]` section, it operates in legacy (unrestricted) mode — the denial is from ezmk's hard sandbox limits (e.g., writing outside project root)

> **Why do utils scripts hit sandbox limits?** A utils package is third-party Lua
> code, so ezmk runs it in a restricted sandbox: `os`/`io` are removed and writes
> stay inside the project root — a misbehaving tool can't touch files outside it.

---

### Q: How do I check the Lua API version for compatibility?

**Solution**:
In your Lua script, read `ezmk.api_version`:
```lua
if ezmk.api_version >= 2 then
    -- use newer API
else
    -- fallback for older ezmk
end
```
See [Utils Tool System](utils.md) for the full API reference and versioning policy.
