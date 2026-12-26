#pragma once

#include <map>
#include <string>
#include <vector>
#include <filesystem>

namespace ezmk::common::build {
namespace fs = std::filesystem;

// ---- Compiler family ----

enum class CompilerFamily { Gcc, Clang, Msvc };

// ---- Toolchain descriptor ----

struct Toolchain {
    CompilerFamily family = CompilerFamily::Gcc;
    fs::path c_compiler;       // cl.exe / gcc / clang
    fs::path cxx_compiler;     // cl.exe / g++ / clang++
    fs::path linker;           // link.exe / g++ / clang++
    fs::path archiver;         // lib.exe / ar
    fs::path vcvars_path;      // path to vcvars64.bat (MSVC only)
    std::string version;       // 1.1.0: compiler version string (first line of --version)
};

// Detect the available toolchain on the current platform.
// Respects $CXX/$CC env vars.
Toolchain detect_toolchain();

// 1.5.0-dev.12 (A-09): first line of `compiler --version` (empty on failure),
// cached per executable path for the process lifetime. Used for the ACTUAL
// compile driver of a project (a C project may use $CC while the toolchain
// descriptor was probed from $CXX).
std::string compiler_version(const fs::path& compiler);

// 1.4.7 M-03: child-process environment for MSVC (PATH/INCLUDE/LIB/... captured
// from vcvars64.bat), loaded once per process. Returns an empty map on
// non-Windows or non-MSVC toolchains.
const std::map<std::string, std::string>& msvc_env(const Toolchain& tc);

// 1.2.0-dev.10: Precompiled-package compiler tag from a detected toolchain.
// Returns "gcc13" / "clang18" / "msvc143" by parsing tc.version (which
// detect_toolchain() already cached — pure function, no subprocess):
//   GCC:   "g++ (GCC) 13.2.0"               → gcc13
//   Clang: "clang version 18.1.8"           → clang18
//          "Apple clang version 15.0.0"     → clang15
//   MSVC:  "...Version 19.43.34808 for x64" → msvc143 (_MSC_VER 1943 → toolset 143)
// Returns "" when the version string cannot be parsed (callers treat it as
// "no compiler tag" — the full tag degrades to os-arch).
std::string compiler_tag(const Toolchain& tc);

// 1.4.0-dev.2: Highest -std= standard this toolchain actually supports, as a
// canonical C++ form ("CPP20" / "CPP17" / ... — parse_language's normalized
// C++ spelling). The C side of the same compiler generation caps at C17
// (gcc >= 8 / clang >= 5) or C11 (older / unknown). Unknown versions →
// conservative floor "CPP11". Segmentation sources are documented at the
// implementation; see docs/plans/1.4.x/1.4.0-dev.2.md §3.1. Pure — no subprocess.
std::string max_supported_std(CompilerFamily family, const std::string& version);

// 1.4.0-pre.1: Highest -std=c standard this toolchain's C compiler supports,
// as a canonical C form ("C17" / "C11") — same-generation caps as
// max_supported_std (gcc >= 8 / clang >= 5 → C17, otherwise C11, incl. MSVC).
// Unknown versions → conservative floor "C11". Pure — no subprocess.
std::string max_supported_c_std(CompilerFamily family, const std::string& version);

// Run vcvars64.bat and capture the resulting environment variables.
// Returns a map of env vars. Windows/MSVC only.
std::map<std::string, std::string> load_msvc_env(const fs::path& vcvars_path);

// ---- Flag translation ----

struct FlagTranslation {
    std::vector<std::string> translated;
    std::vector<std::string> unrecognized;  // warn about these
    // 1.4.2 F-21: flags that WERE translated but with a semantic downgrade
    // (e.g. -std=gnu++17 → /std:c++17 drops the GNU extensions). Callers warn.
    std::vector<std::string> warnings;
};

// Translate GCC-style compile flags to the target compiler family.
FlagTranslation translate_compile_flags(const std::vector<std::string>& gcc_flags,
                                        CompilerFamily target);

// Translate GCC-style link flags to the target compiler family.
FlagTranslation translate_link_flags(const std::vector<std::string>& gcc_flags,
                                      CompilerFamily target);

// 1.1.0-dev.4: Get stdlib-related compile flags based on stdlib choice + compiler family.
// Returns flags like "-stdlib=libc++" (Clang/GCC) or empty (MSVC).
std::vector<std::string> get_stdlib_flags(const std::string& stdlib,
                                           CompilerFamily family);

// ---- MSVC dependency parsing ----

// Parse the output of cl.exe /showIncludes into a list of header paths.
// Format: "Note: including file:  C:\path\to\header.h"
std::vector<fs::path> parse_show_includes(const std::string& compiler_output);

// ---- 1.4.2 F-26: platform key ----
// "{os}_{arch}_{toolchain}" (e.g. "windows_x86_64_msvc"); triple=false gives the
// legacy "{os}_{arch}" form. Shared by repo platform resolution and the
// lockfile `platform` field (which used to be hardcoded to windows).
std::string platform_key(const Toolchain& tc, bool triple = true);

// ---- 1.4.2 F-22: MSVC availability probe ----
// A bare `cl` with no input exits non-zero (D8003: missing source filename), so
// the old "exit == 0" judgement rejected a perfectly good installation. The
// probe now runs `cl /Bv`, which prints the banner/version table and exits 0.
// Both helpers are pure and exposed for unit testing (the real probe needs an
// installed toolchain).
bool msvc_probe_ok(int exit_code, const std::string& output);
// Version line from a cl banner ("... Optimizing Compiler Version 19.38 ..."),
// falling back to the first non-empty line.
std::string parse_msvc_banner_version(const std::string& output);

} // namespace ezmk::common::build
