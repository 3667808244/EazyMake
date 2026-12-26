#include "ezmk/common/build/toolchain.hpp"
#include "ezmk/config/config.hpp"
#include "ezmk/common/util.hpp"

#include <algorithm>
#include <cctype>
#include <climits>
#include <cstdlib>
#include <cstring>
#include <map>
#include <mutex>
#include <optional>
#include <sstream>
#include <string>

#ifdef EZMK_WIN
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace ezmk::common::build {

// 1.5.0-dev.10: expand ~ and make a configured tool path absolute. Relative
// paths are resolved against the current project root (the build CWD).
static std::string resolve_tool_setting(const std::string& raw) {
    if (raw.empty()) return {};
    std::string s = raw;
    if (s == "~") {
        s = ::ezmk::common::get_home_dir().string();
    } else if (s.size() > 1 && s[0] == '~' && (s[1] == '/' || s[1] == '\\')) {
        s = (::ezmk::common::get_home_dir() / s.substr(2)).string();
    }
    std::filesystem::path p(s);
    if (p.is_relative()) p = std::filesystem::absolute(p);
    return p.string();
}

static bool tool_probe_ok(const std::string& path) {
    auto res = ::ezmk::common::run_command(::ezmk::common::quote_cli_arg(path) + " --version 2>&1");
    return res.exit_code == 0;
}

// ===================================================================
// GCC → MSVC compile flag map
// ===================================================================

namespace {

struct FlagMapEntry {
    const char* gcc_flag;
    const char* msvc_flag;
    bool is_prefix = false; // true → match prefix (e.g. "-I" → "/I")
};

const FlagMapEntry COMPILE_FLAG_MAP[] = {
    // Language standard
    // 1.4.2 F-21: -std= is NOT in this table any more — it is normalized by
    // map_std_value() below, because MSVC only accepts a small set
    // (/std:c++14|c++17|c++20|c++latest, /std:c11|c17). The old entries mapped
    // -std=c++98/-std=c++11 to switches that do not exist (/std:c++98,
    // /std:c++11) and silently dropped every gnu++ / c++2a form.

    // Warning levels
    {"-Wall",        "/W4"},
    {"-Wextra",      "/W4"},
    {"-Werror",      "/WX"},
    {"-w",           "/W0"},

    // Optimization
    {"-O0",          "/Od"},
    {"-O1",          "/O1"},
    {"-O2",          "/O2"},
    {"-O3",          "/Ox"},
    {"-Os",          "/O1"},           // size optimisation → /O1
    {"-Og",          "/Og"},           // 0.2.4+: optimize for debugging

    // Debug
    {"-g",           "/Zi"},
    {"-g3",          "/Zi"},

    // Pedantic / standards conformance
    {"-pedantic",    "/permissive-"},

    // RTTI control (0.2.4+)
    {"-fno-rtti",    "/GR-"},
    {"-frtti",       "/GR"},

    // Exception control (0.2.4+)
    {"-fno-exceptions",  "/EHs-c-"},
    {"-fexceptions",     "/EHsc"},

    // Frame pointer control (0.2.4+)
    {"-fomit-frame-pointer",     "/Oy"},
    {"-fno-omit-frame-pointer",  "/Oy-"},

    // Fast math (0.2.4+)
    {"-ffast-math",  "/fp:fast"},

    // Strict aliasing (0.2.4+)
    {"-fno-strict-aliasing", ""},      // MSVC: no direct equivalent, silently skip
    {"-fstrict-aliasing",    ""},      // MSVC: default behavior

    // Stack protection (0.2.4+)
    {"-fstack-protector",      "/GS"},
    {"-fstack-protector-all",  "/GS"},
    {"-fno-stack-protector",   "/GS-"},

    // C++ inline / EH (0.2.4+)
    {"-finline-functions",     "/Ob2"},   // aggressive inlining
    {"-fno-inline",            "/Ob0"},

    // Character set (0.2.4+)
    {"-finput-charset=UTF-8",  "/utf-8"},

    // PIC — MSVC is always position-independent
    {"-fPIC",        ""},              // ignore (empty = skip without warn)
    {"-fpic",        ""},              // ignore

    // pthread — not applicable on Windows
    {"-pthread",     ""},              // ignore

    // Misc
    {"-c",           "/c"},

    // 0.2.4+: More flags — those without direct MSVC equivalents are skipped
    // silently or generate a warning through the unrecognized pathway.
    {"-march=native",    ""},  // no MSVC equivalent; user should use msvc_flags
    {"-mtune=native",    ""},  // no MSVC equivalent
    {"-rdynamic",        ""},  // Windows has no -rdynamic concept
    {"-s",               ""},  // MSVC strips by default; /PDBSTRIPPED for partial

    // These are prefix-based matches:
    // -D<name>=<value> → /D<name>=<value>
    // -I<path>         → /I<path>
    // -o <file>        → handled specially (compile: /Fo, link: /Fe)
    // -L<path>         → /LIBPATH:<path> (link only)
    // -l<lib>          → <lib>.lib (link only)
};

// Prefix-based GCC → MSVC translations (checked after exact matches)
// Each entry: {gcc_prefix, msvc_prefix, strip_prefix_len}
struct PrefixMapEntry {
    const char* gcc_prefix;
    const char* msvc_prefix;
};

const PrefixMapEntry COMPILE_PREFIX_MAP[] = {
    {"-D", "/D"},
    {"-I", "/I"},
};

const PrefixMapEntry LINK_PREFIX_MAP[] = {
    {"-L", "/LIBPATH:"},
};

// 1.4.2 F-21: normalize the value of a -std= flag to an MSVC switch. Returns an
// empty string when MSVC has no equivalent (c++98 / c++11 / unknown) — the
// caller reports those as unrecognized instead of emitting an invalid switch.
std::string map_std_value(const std::string& v) {
    // C++ — MSVC accepts c++14/17/20 and (via latest) newer drafts.
    if (v == "c++14") return "/std:c++14";
    if (v == "c++17") return "/std:c++17";
    if (v == "c++20") return "/std:c++20";
    if (v == "c++2a") return "/std:c++latest";   // draft spelling of C++20
    if (v == "c++23" || v == "c++2b" || v == "c++26") return "/std:c++latest";
    if (v == "c++03") return "/std:c++14";       // nearest available
    // C — MSVC applies /std:c11 to c89/c99 requests.
    if (v == "c17") return "/std:c17";
    if (v == "c11" || v == "c99" || v == "c89" || v == "c23" || v == "c2x") {
        return "/std:c11";
    }
    // c++98, c++11 and anything unknown: no MSVC equivalent.
    return {};
}

// Map a single GCC compile flag to MSVC. Returns empty string for flags to skip silently.
std::string map_compile_flag(const std::string& flag) {
    // 1. Exact matches
    for (auto& e : COMPILE_FLAG_MAP) {
        if (flag == e.gcc_flag) {
            return e.msvc_flag; // empty string = skip silently (e.g. -fPIC)
        }
    }

    // 2. Prefix matches for compile flags
    for (auto& p : COMPILE_PREFIX_MAP) {
        size_t plen = std::strlen(p.gcc_prefix);
        if (flag.size() > plen && flag.compare(0, plen, p.gcc_prefix) == 0) {
            std::string result = p.msvc_prefix;
            result += flag.substr(plen);
            return result;
        }
    }

    // 3. Not recognized → return empty (caller treats as unrecognized)
    return {};
}

// Map a single GCC link flag to MSVC.
std::string map_link_flag(const std::string& flag) {
    // -l<lib> → <lib>.lib
    if (flag.size() > 2 && flag[0] == '-' && flag[1] == 'l') {
        return flag.substr(2) + ".lib";
    }

    // -L<path> → /LIBPATH:<path>
    for (auto& p : LINK_PREFIX_MAP) {
        size_t plen = std::strlen(p.gcc_prefix);
        if (flag.size() > plen && flag.compare(0, plen, p.gcc_prefix) == 0) {
            std::string result = p.msvc_prefix;
            result += flag.substr(plen);
            return result;
        }
    }

    // -shared → /DLL
    if (flag == "-shared") return "/DLL";

    // -o handled specially by caller

    return {};
}

// Determine if a flag looks like it's already MSVC-style (starts with /).
bool is_msvc_style(const std::string& flag) {
    return !flag.empty() && flag[0] == '/';
}

} // anonymous namespace

// ===================================================================
// Flag translation API
// ===================================================================

FlagTranslation translate_compile_flags(const std::vector<std::string>& gcc_flags,
                                        CompilerFamily target) {
    FlagTranslation result;
    if (target != CompilerFamily::Msvc) {
        result.translated = gcc_flags; // no translation needed
        return result;
    }

    for (auto& f : gcc_flags) {
        // Already MSVC-style → pass through directly
        if (is_msvc_style(f)) {
            result.translated.push_back(f);
            continue;
        }

        // 1.4.2 F-21: -std= flags — MSVC has a narrow, non-GNU standard set.
        //   * -std=gnu++17 → /std:c++17 + a warning (GNU extensions unavailable)
        //   * -std=c++98 / -std=c++11 → no switch at all (MSVC's floor is c++14);
        //     warn instead of emitting the invalid /std:c++98 or /std:c++11.
        if (f.rfind("-std=", 0) == 0) {
            std::string val = f.substr(5);
            bool gnu = val.rfind("gnu", 0) == 0;
            if (gnu) {
                // gnu++17 → ++17 (the 'c' lived in the "c++" spelling),
                // gnu11 → 11. Re-attach the 'c' so map_std_value sees c++17/c11.
                val = val.substr(3);
                if (!val.empty() && val[0] != 'c') val = "c" + val;
            }
            std::string mapped = map_std_value(val);
            if (!mapped.empty()) result.translated.push_back(std::move(mapped));
            if (gnu) {
                result.warnings.push_back(f);
            } else if (mapped.empty()) {
                result.unrecognized.push_back(f);
            }
            continue;
        }

        // Handle -D with embedded quotes (e.g. -DNAME="value with spaces")
        // These come from compile.macros via macros_to_flags in build.cpp.
        // map_compile_flag handles prefix matching for -D correctly.

        auto mapped = map_compile_flag(f);
        if (mapped.empty()) {
            // Check if it was intentionally skipped (in COMPILE_FLAG_MAP with empty value)
            bool intentionally_skipped = false;
            for (auto& e : COMPILE_FLAG_MAP) {
                if (f == e.gcc_flag && e.msvc_flag[0] == '\0') {
                    intentionally_skipped = true;
                    break;
                }
            }
            if (!intentionally_skipped) {
                result.unrecognized.push_back(f);
            }
        } else {
            result.translated.push_back(std::move(mapped));
        }
    }

    return result;
}

FlagTranslation translate_link_flags(const std::vector<std::string>& gcc_flags,
                                      CompilerFamily target) {
    FlagTranslation result;
    if (target != CompilerFamily::Msvc) {
        result.translated = gcc_flags;
        return result;
    }

    for (auto& f : gcc_flags) {
        if (is_msvc_style(f)) {
            result.translated.push_back(f);
            continue;
        }

        auto mapped = map_link_flag(f);
        if (mapped.empty()) {
            result.unrecognized.push_back(f);
        } else {
            result.translated.push_back(std::move(mapped));
        }
    }

    return result;
}

// ===================================================================
// 1.1.0-dev.4: stdlib flags
// ===================================================================

std::vector<std::string> get_stdlib_flags(const std::string& stdlib,
                                           CompilerFamily family) {
    std::vector<std::string> flags;

    // MSVC does not support -stdlib flag — uses STL exclusively
    if (family == CompilerFamily::Msvc) {
        return flags;
    }

    if (stdlib == "libc++") {
        flags.push_back("-stdlib=libc++");
        if (family == CompilerFamily::Gcc) {
            ::ezmk::common::warn("GCC with libc++ has limited support; clang is recommended for libc++");
        }
    } else if (stdlib == "libstdc++" && family == CompilerFamily::Clang) {
        // On some platforms Clang defaults to libc++; explicitly request libstdc++
        flags.push_back("-stdlib=libstdc++");
    }
    // else: libstdc++ + GCC — default, no flag needed

    return flags;
}

// ===================================================================
// MSVC environment loading
// ===================================================================

std::map<std::string, std::string> load_msvc_env(const fs::path& vcvars_path) {
    std::map<std::string, std::string> env;

#ifdef EZMK_WIN
    if (!::ezmk::common::file_exists(vcvars_path)) return env;

    // Strategy: run "vcvars64.bat > NUL && set" to capture the modified environment.
    // The `set` command prints all env vars as KEY=VALUE lines.
    std::ostringstream cmd;
    // 1.1.3 S5: vcvars 路径转义后拼入 cmd /c（1.2.0-dev.11: 改用 cmd 专用转义，
    // escape_shell_arg 不覆盖 cmd 的 % & | < > ^）
    // 1.4.7 M-02: plain quotes for cmd.exe. The escaped form reached cmd with
    // the backslashes intact ("\"C:\...\vcvars64.bat\"" is not recognized).
    cmd << "cmd /c call \"" << ::ezmk::common::escape_cmd_arg(vcvars_path.string()) << "\" > NUL && set";

    auto res = ::ezmk::common::run_command(cmd.str());
    if (res.exit_code != 0) return env;

    // 1.5.4 Q-10: cmd.exe's `set` output uses the console/OEM code page (cp936
    // on Chinese Windows), not UTF-8. Decode it with GetOEMCP() before the
    // cache is fed to utf8_to_wide (CreateProcessW), otherwise TEMP/PATH/
    // INCLUDE become mojibake and cl fails (e.g. D8037 / missing headers).
    std::string decoded = res.out;
    if (!res.out.empty()) {
        // 1.5.4 Q-10: cmd writes `set` in the console output code page it
        // inherited (65001 after chcp 65001); with no console attached use the
        // system OEM code page (cp936 on Chinese Windows).
        UINT cp = GetConsoleOutputCP();
        if (cp == 0) cp = GetOEMCP();
        const int wn = MultiByteToWideChar(cp, 0, res.out.data(),
                                           static_cast<int>(res.out.size()),
                                           nullptr, 0);
        if (wn > 0) {
            std::wstring w(static_cast<size_t>(wn), L'\0');
            MultiByteToWideChar(cp, 0, res.out.data(),
                                static_cast<int>(res.out.size()), w.data(), wn);
            decoded = ::ezmk::common::wide_to_utf8(w);
        }
    }
    // Parse KEY=VALUE lines from `set` output
    std::istringstream stream(decoded);
    std::string line;
    while (std::getline(stream, line)) {
        // 1.4.7 M-03: cmd's set output is CRLF; std::getline leaves the CR, and a
        // stray CR in PATH/TMP/INCLUDE corrupts the child environment (cl then
        // fails with D8037 on a TMP path ending in CR).
        if (!line.empty() && line.back() == '\r') line.pop_back();
        // Skip empty lines
        if (line.empty()) continue;

        auto eq_pos = line.find('=');
        if (eq_pos == std::string::npos) continue;

        std::string key = line.substr(0, eq_pos);
        std::string value = line.substr(eq_pos + 1);

        // Skip noise variables
        if (key.empty()) continue;

        env[std::move(key)] = std::move(value);
    }
#endif

    return env;
}

const std::map<std::string, std::string>& msvc_env(const Toolchain& tc) {
    static const std::map<std::string, std::string> empty;
    static std::map<std::string, std::string> cached;
    static std::once_flag once;
    if (tc.family != CompilerFamily::Msvc) return empty;
    std::call_once(once, [&] {
        cached = load_msvc_env(tc.vcvars_path);
#ifdef EZMK_WIN
        // 1.4.7 M-03: cl.exe writes intermediate .il files into TMP/TEMP. When
        // ezmk is launched from MSYS2 bash those are POSIX paths ("/tmp") that
        // cl cannot use (error D8037); replace them with a real Windows temp.
        auto needs_fix = [&](const char* k) {
            auto it = cached.find(k);
            return it == cached.end() || it->second.empty() || it->second[0] == '/';
        };
        if (needs_fix("TMP") || needs_fix("TEMP")) {
            fs::path tmp;
            const char* local = std::getenv("LOCALAPPDATA");
            const char* prof = std::getenv("USERPROFILE");
            if (local && *local) tmp = fs::path(local) / "Temp";
            else if (prof && *prof) tmp = fs::path(prof) / "AppData" / "Local" / "Temp";
            else tmp = fs::path("C:\\Windows\\Temp");
            std::error_code ec;
            fs::create_directories(tmp, ec);
            cached["TMP"] = tmp.string();
            cached["TEMP"] = tmp.string();
        }
#endif
    });
    return cached;
}

// 1.4.7 M-03: find an executable on an environment's PATH (vcvars prepends the
// MSVC bin dirs). CreateProcessW resolves the program name against the PARENT's
// PATH, not the child env block, so MSVC tools must be invoked by absolute path.
static fs::path find_in_env_path(const std::map<std::string, std::string>& env,
                                 const char* exe) {
    for (const auto& kv : env) {
        std::string k = kv.first;
        for (char& c : k) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        if (k != "path") continue;
        const std::string& p = kv.second;
        size_t start = 0;
        for (;;) {
            size_t sep = p.find(';', start);
            std::string dir = p.substr(
                start, sep == std::string::npos ? std::string::npos : sep - start);
            if (!dir.empty()) {
                std::error_code ec;
                fs::path cand = fs::path(dir) / exe;
                if (fs::exists(cand, ec) && fs::is_regular_file(cand, ec)) return cand;
            }
            if (sep == std::string::npos) break;
            start = sep + 1;
        }
    }
    return {};
}

// 1.5.0-dev.12 (A-09): see toolchain.hpp. Cached because build/test paths may
// ask for the same driver more than once per process.
std::string compiler_version(const fs::path& compiler) {
    static std::map<std::string, std::string> cache;
    const std::string key = compiler.generic_string();
    auto cached = cache.find(key);
    if (cached != cache.end()) return cached->second;
    std::string version;
    auto res = ::ezmk::common::run_command(::ezmk::common::quote_cli_arg(key) + " --version 2>&1");
    if (res.exit_code == 0 && !res.out.empty()) {
        auto nl = res.out.find('\n');
        version = (nl == std::string::npos) ? res.out : res.out.substr(0, nl);
        if (!version.empty() && version.back() == '\r') version.pop_back();
    }
    cache.emplace(key, version);
    return version;
}

// ===================================================================
// Toolchain detection
// ===================================================================

static Toolchain detect_gcc_like(const std::string& cxx, const std::string& cc) {
    Toolchain tc;
    tc.family = CompilerFamily::Gcc;

    // Determine family from compiler name
    std::string cxx_lower = cxx;
    std::transform(cxx_lower.begin(), cxx_lower.end(), cxx_lower.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });

    if (cxx_lower.find("clang") != std::string::npos) {
        tc.family = CompilerFamily::Clang;
    }

    tc.cxx_compiler = fs::path(cxx);
    tc.c_compiler = fs::path(cc);
    // GCC/Clang use the compiler driver for linking
    tc.linker = fs::path(cxx);
    tc.archiver = fs::path("ar");

    // 1.1.0: capture compiler version (first line of --version output)
    // 1.4.11 Q4-06: quote the compiler path (may contain spaces, e.g.
    // "C:/Program Files/LLVM/bin/clang++.exe").
    auto ver_res = ::ezmk::common::run_command(::ezmk::common::quote_cli_arg(cxx) + " --version 2>&1");
    if (ver_res.exit_code == 0 && !ver_res.out.empty()) {
        auto nl = ver_res.out.find('\n');
        tc.version = (nl != std::string::npos)
            ? ver_res.out.substr(0, nl) : ver_res.out;
        // Trim trailing \r
        if (!tc.version.empty() && tc.version.back() == '\r')
            tc.version.pop_back();
    }

    // 1.2.0-dev.11: family by NAME can misjudge macOS, where g++/c++ are
    // Apple Clang aliases — confirm with the --version output (which declares
    // "clang"). Otherwise compiler_tag() would emit "gcc15" for a Clang
    // toolchain and precompiled matching would pick the wrong ABI tag.
    if (tc.family == CompilerFamily::Gcc && !tc.version.empty()) {
        std::string vlow = tc.version;
        std::transform(vlow.begin(), vlow.end(), vlow.begin(),
                       [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        if (vlow.find("clang") != std::string::npos) {
            tc.family = CompilerFamily::Clang;
        }
    }

    // 1.5.0-dev.10: explicit link driver (GCC/Clang only).
    const std::string cfg_linker = resolve_tool_setting(
        ezmk::config::runtime_config().settings.linker);
    if (!cfg_linker.empty()) {
        if (!tool_probe_ok(cfg_linker)) {
            ::ezmk::common::fatal(ezmk::common::i18n::fmt(
                ezmk::common::i18n::I18nKey::toolchain_setting_not_executable,
                {{"setting", "settings.linker"}, {"value", cfg_linker}}));
        }
        tc.linker = fs::path(cfg_linker);
    }

    return tc;
}

#ifdef EZMK_WIN

static fs::path find_vcvars64() {
    // 1. Check common VS 2022 / 2019 installation via vswhere
    const char* vswhere_paths[] = {
        "C:\\Program Files (x86)\\Microsoft Visual Studio\\Installer\\vswhere.exe",
        "C:\\Program Files\\Microsoft Visual Studio\\Installer\\vswhere.exe",
    };

    for (auto* vsw : vswhere_paths) {
        if (!::ezmk::common::file_exists(fs::path(vsw))) continue;

        // 1.4.7 M-01: -products * is required — the default vswhere filter
        // excludes Visual Studio Build Tools (the headless/CI layout), so
        // vswhere printed nothing and MSVC was never detected.
        std::string cmd = std::string("\"") + vsw +
            "\" -latest -products * -property installationPath";
        auto res = ::ezmk::common::run_command(cmd);
        if (res.exit_code != 0 || res.out.empty()) continue;

        // Trim trailing whitespace/newlines
        std::string vs_path = res.out;
        while (!vs_path.empty() && (vs_path.back() == '\n' || vs_path.back() == '\r' ||
                                     vs_path.back() == ' ' || vs_path.back() == '\t')) {
            vs_path.pop_back();
        }

        if (vs_path.empty()) continue;

        fs::path vcvars = fs::path(vs_path) / "VC\\Auxiliary\\Build\\vcvars64.bat";
        if (::ezmk::common::file_exists(vcvars)) return vcvars;
    }

    // 2. Check common installation paths
    const char* common_paths[] = {
        // 1.4.7 M-01: Build Tools installs (no IDE) — absent from the list before.
        "C:\\Program Files\\Microsoft Visual Studio\\2022\\BuildTools\\VC\\Auxiliary\\Build\\vcvars64.bat",
        "C:\\Program Files (x86)\\Microsoft Visual Studio\\2022\\BuildTools\\VC\\Auxiliary\\Build\\vcvars64.bat",
        "C:\\Program Files\\Microsoft Visual Studio\\2022\\Community\\VC\\Auxiliary\\Build\\vcvars64.bat",
        "C:\\Program Files\\Microsoft Visual Studio\\2022\\Professional\\VC\\Auxiliary\\Build\\vcvars64.bat",
        "C:\\Program Files\\Microsoft Visual Studio\\2022\\Enterprise\\VC\\Auxiliary\\Build\\vcvars64.bat",
        "C:\\Program Files (x86)\\Microsoft Visual Studio\\2019\\Community\\VC\\Auxiliary\\Build\\vcvars64.bat",
        "C:\\Program Files (x86)\\Microsoft Visual Studio\\2019\\Professional\\VC\\Auxiliary\\Build\\vcvars64.bat",
        "C:\\Program Files (x86)\\Microsoft Visual Studio\\2019\\Enterprise\\VC\\Auxiliary\\Build\\vcvars64.bat",
        "C:\\Program Files (x86)\\Microsoft Visual Studio\\2017\\Community\\VC\\Auxiliary\\Build\\vcvars64.bat",
        "C:\\Program Files (x86)\\Microsoft Visual Studio\\2017\\Professional\\VC\\Auxiliary\\Build\\vcvars64.bat",
        "C:\\Program Files (x86)\\Microsoft Visual Studio\\2017\\Enterprise\\VC\\Auxiliary\\Build\\vcvars64.bat",
    };

    for (auto* p : common_paths) {
        fs::path candidate(p);
        if (::ezmk::common::file_exists(candidate)) return candidate;
    }

    return {};
}

#endif // EZMK_WIN

// ===================================================================
// 1.2.0-dev.10: precompiled-package compiler tag (compiler_tag)
// ===================================================================

namespace {

// Find the first "<digits>.<digit" sequence (a proper major.minor version) and
// return the leading number. More robust than a bare first-number scan:
// MSYS2's "g++ (Rev2, Built by MSYS2 project) 14.1.0" would yield "2" from
// "Rev2" — "14.1" is the first real major.minor. Returns false when none.
// 1.2.0-dev.11: manual accumulation with overflow guard — a >ULONG_MAX digit
// run (from a $CXX wrapper or odd cl output) must not throw out_of_range out of
// compiler_tag into the install path.
bool first_version_major(const std::string& s, unsigned long& major) {
    size_t i = 0;
    while (i + 2 < s.size()) {
        if (std::isdigit(static_cast<unsigned char>(s[i])) &&
            s[i + 1] == '.' &&
            std::isdigit(static_cast<unsigned char>(s[i + 2]))) {
            size_t start = i;
            while (start > 0 && std::isdigit(static_cast<unsigned char>(s[start - 1]))) --start;
            unsigned long v = 0;
            for (size_t j = start; j <= i; ++j) {
                if (v > (ULONG_MAX - 9) / 10) return false;  // overflow
                v = v * 10 + static_cast<unsigned long>(s[j] - '0');
            }
            major = v;
            return true;
        }
        ++i;
    }
    return false;
}

// 1.2.0-dev.11: parse a digit run at `s[pos..]` with overflow guard (same
// rationale as first_version_major). Returns false on overflow.
bool parse_digits(const std::string& s, size_t& pos, unsigned long& out) {
    if (pos >= s.size() || !std::isdigit(static_cast<unsigned char>(s[pos])))
        return false;
    unsigned long v = 0;
    while (pos < s.size() && std::isdigit(static_cast<unsigned char>(s[pos]))) {
        if (v > (ULONG_MAX - 9) / 10) return false;
        v = v * 10 + static_cast<unsigned long>(s[pos] - '0');
        ++pos;
    }
    out = v;
    return true;
}

// 1.4.0-dev.2: parse "<major>.<minor>" from a cl.exe version line
// ("...Version 19.43.34808 for x64" → major=19, minor=43; zh-CN:
// "用于 x64 的 ... 优化编译器 19.44.35208 版" → same). Shared by
// msvc_toolset_tag (toolset table) and msvc_msc_ver (_MSC_VER segments).
// Language-independent: locate the first "<digits>.<digits>" sequence instead
// of anchoring on the localized "Version"/"版" word — this also skips "x64" /
// "x86" platform tags (a bare first-number scan would grab "64" from "x64").
bool parse_msvc_cl_version(const std::string& version,
                           unsigned long& major, unsigned long& minor) {
    size_t i = 0;
    while (i + 2 < version.size()) {
        if (std::isdigit(static_cast<unsigned char>(version[i])) &&
            version[i + 1] == '.' &&
            std::isdigit(static_cast<unsigned char>(version[i + 2]))) {
            // Backtrack to the start of the major digit run.
            size_t start = i;
            while (start > 0 &&
                   std::isdigit(static_cast<unsigned char>(version[start - 1]))) --start;
            if (!parse_digits(version, start, major)) return false;
            // parse_digits stopped at '.', skip it, then parse the minor.
            if (start >= version.size() || version[start] != '.') return false;
            ++start;
            if (!parse_digits(version, start, minor)) minor = 0;
            return true;
        }
        ++i;
    }
    return false;
}

// Map a cl.exe version line to the MSVC toolset tag.
// cl reports "Version <major>.<minor>.<build>" where the 19.x series maps to
// _MSC_VER = 1900 + <minor> (19.43 → 1943). The toolset lookup uses a table,
// NOT arithmetic (1943 would wrongly compute 140+(1943-1900)/10 = 144).
// VS2022 keeps v143 binary compatibility across 17.x, so >= 1930 collapses to 143.
std::string msvc_toolset_tag(const std::string& version) {
    unsigned long major = 0, minor = 0;
    if (!parse_msvc_cl_version(version, major, minor)) return "";
    if (major != 19) return "";  // only the 19.x (VS2015+) series is mapped
    long msc_ver = 1900L + static_cast<long>(minor);
    if (msc_ver == 1900)                return "msvc140";  // VS 2015
    if (msc_ver >= 1910 && msc_ver <= 1919) return "msvc141";  // VS 2017
    if (msc_ver >= 1920 && msc_ver <= 1929) return "msvc142";  // VS 2019
    if (msc_ver >= 1930)                return "msvc143";  // VS 2022+
    return "";
}

// _MSC_VER from a cl.exe version line (19.43 → 1943). 0 = unparseable or
// outside the 19.x series (max_supported_std treats it as the conservative
// floor, same as msvc_toolset_tag returning "").
long msvc_msc_ver(const std::string& version) {
    unsigned long major = 0, minor = 0;
    if (!parse_msvc_cl_version(version, major, minor)) return 0;
    if (major != 19) return 0;
    return 1900L + static_cast<long>(minor);
}

} // namespace

std::string compiler_tag(const Toolchain& tc) {
    unsigned long major = 0;
    switch (tc.family) {
    case CompilerFamily::Gcc:
        if (!first_version_major(tc.version, major)) return "";
        return "gcc" + std::to_string(major);
    case CompilerFamily::Clang:
        if (!first_version_major(tc.version, major)) return "";
        return "clang" + std::to_string(major);
    case CompilerFamily::Msvc:
        return msvc_toolset_tag(tc.version);
    }
    return "";
}

// 1.4.0-dev.2: toolchain capability table — highest -std= the compiler
// actually supports, as a canonical C++ form ("CPP<n>"). Conservative on every
// boundary: underestimating is safe (a negotiated standard the compiler can't
// handle would fail to compile), overestimating is not. C-side caps of the
// same generation: C17 for gcc >= 8 / clang >= 5, C11 otherwise (incl. MSVC —
// cl supports C11 only via /std:c11 with the C compiler).
std::string max_supported_std(CompilerFamily family, const std::string& version) {
    // GCC — major-version segmentation. Sources: gcc.gnu.org/projects/cxx-status
    // (first release with full support per standard), verified 2026-08 on
    // gcc 13/14 (g++ -std=c++23) and gcc 16 (MSYS2, -std=c++26 works).
    //   < 4.8     → CPP11  (floor, conservative; 4.8.1 has full C++11)
    //   4.8..4.x  → CPP11
    //   5.x..6.x  → CPP14  (5.1 full C++14)
    //   7.x       → CPP14  (7 has partial C++17 — conservative)
    //   8.x..10.x → CPP17  (8 full C++17)
    //   11.x..12.x→ CPP20  (11 full C++20)
    //   >= 13.x   → CPP23  (13 ships -std=c++23; 14/15/16 extend it)
    if (family == CompilerFamily::Gcc) {
        unsigned long major = 0;
        if (!first_version_major(version, major)) return "CPP11";
        if (major >= 13) return "CPP23";
        if (major >= 11) return "CPP20";
        if (major >= 8)  return "CPP17";
        if (major >= 5)  return "CPP14";
        return "CPP11";
    }
    // Clang — same scheme. Sources: clang.llvm.org/cxx_status, verified 2026-08
    // on clang 16/18 (C++23 partial → conservative CPP20).
    //   < 4     → CPP11
    //   4.x     → CPP14  (4 has partial C++17 — conservative)
    //   5.x..10 → CPP17  (5 full C++17)
    //   >= 11.x → CPP20  (11 mostly C++20; 16+ C++23 partial → conservative 20)
    if (family == CompilerFamily::Clang) {
        unsigned long major = 0;
        if (!first_version_major(version, major)) return "CPP11";
        if (major >= 11) return "CPP20";
        if (major >= 5)  return "CPP17";
        if (major >= 4)  return "CPP14";
        return "CPP11";
    }
    // MSVC — _MSC_VER segmentation (same source as msvc_toolset_tag, MSDN
    // "Visual Studio version" table, verified 2026-08):
    //   1900 (VS2015)       → CPP11  (floor)
    //   1910..1919 (VS2017) → CPP17
    //   >= 1920 (VS2019+)   → CPP20  (1920..1929 VS2019 C++20; 1930+ VS2022
    //                           has C++23 partial — conservative CPP20)
    if (family == CompilerFamily::Msvc) {
        long msc = msvc_msc_ver(version);
        if (msc >= 1920) return "CPP20";
        if (msc >= 1910) return "CPP17";
        return "CPP11";  // < 1910 or unparseable
    }
    return "CPP11";
}

// 1.4.0-pre.1: C 侧能力（同代规则见 max_supported_std 头注释）——最高 -std=c
// 标准：gcc >= 8 / clang >= 5 → C17，否则 C11（含 MSVC——cl 仅通过 /std:c11
// 支持 C，且 MSVC 无 C17 支持）。未知版本 → 保守下限 "C11"。
std::string max_supported_c_std(CompilerFamily family, const std::string& version) {
    if (family == CompilerFamily::Gcc) {
        unsigned long major = 0;
        if (!first_version_major(version, major)) return "C11";
        return major >= 8 ? "C17" : "C11";
    }
    if (family == CompilerFamily::Clang) {
        unsigned long major = 0;
        if (!first_version_major(version, major)) return "C11";
        return major >= 5 ? "C17" : "C11";
    }
    // MSVC：一律 C11
    return "C11";
}

Toolchain detect_toolchain() {
    // Cache the result — detect only once per process.
    // 1.4.6 Q-14: guard the cache. Two threads could observe cached_valid false
    // and race the writes to cached; the lock is held for the whole detection
    // (which runs once and does not re-enter detect_toolchain).
    static std::mutex cache_mutex;
    static Toolchain cached;
    static bool cached_valid = false;
    std::lock_guard<std::mutex> cache_lock(cache_mutex);
    if (cached_valid) return cached;

    // 1. Check $CXX/$CC environment variable override
    const char* cxx_env = std::getenv("CXX");
    const char* cc_env = std::getenv("CC");

    if (cxx_env && cxx_env[0] != '\0') {
        std::string cxx(cxx_env);
        auto res = ::ezmk::common::run_command(::ezmk::common::quote_cli_arg(cxx) + " --version 2>&1");
        if (res.exit_code == 0) {
            std::string cc = (cc_env && cc_env[0] != '\0') ? std::string(cc_env)
                : (cxx.find("clang") != std::string::npos ? "clang" : "gcc");
            cached = detect_gcc_like(cxx, cc);
            cached_valid = true;
            return cached;
        }
        ::ezmk::common::warn(std::string("$CXX is set to '") + cxx +
                   "' but it is not executable — falling back to auto-detect");
    }

    // 1.5.0-dev.10: config compiler path (environment CXX/CC already handled).
    {
        const auto& cfg = ezmk::config::runtime_config().settings;
        const std::string cfg_cxx = resolve_tool_setting(cfg.cxx);
        const std::string cfg_cc = resolve_tool_setting(cfg.cc);
        if (!cfg_cxx.empty()) {
            if (!tool_probe_ok(cfg_cxx)) {
                ::ezmk::common::fatal(ezmk::common::i18n::fmt(
                    ezmk::common::i18n::I18nKey::toolchain_setting_not_executable,
                    {{"setting", "settings.cxx"}, {"value", cfg_cxx}}));
            }
            std::string cc = cfg_cc;
            if (cc.empty()) {
                cc = (cfg_cxx.find("clang") != std::string::npos) ? "clang" : "gcc";
            } else if (!tool_probe_ok(cc)) {
                ::ezmk::common::fatal(ezmk::common::i18n::fmt(
                    ezmk::common::i18n::I18nKey::toolchain_setting_not_executable,
                    {{"setting", "settings.cc"}, {"value", cc}}));
            }
            cached = detect_gcc_like(cfg_cxx, cc);
            cached_valid = true;
            return cached;
        }
        // A configured C compiler without an explicit C++ compiler: keep the
        // normal C++ discovery, but pair it with the requested C compiler.
        if (!cfg_cc.empty()) {
            if (!tool_probe_ok(cfg_cc)) {
                ::ezmk::common::fatal(ezmk::common::i18n::fmt(
                    ezmk::common::i18n::I18nKey::toolchain_setting_not_executable,
                    {{"setting", "settings.cc"}, {"value", cfg_cc}}));
            }
            for (const char* cand : {"g++", "clang++"}) {
                if (tool_probe_ok(cand)) {
                    cached = detect_gcc_like(cand, cfg_cc);
                    cached_valid = true;
                    return cached;
                }
            }
        }
    }

    // 1.4.7 M-06: explicit toolchain override, shared by both platforms.
    // Empty = automatic detection. Validated once so a typo fails loudly.
    std::string forced;
    if (const char* tool_env = std::getenv("EZMK_TOOLCHAIN")) {
        for (const char* p = tool_env; *p; ++p)
            forced += static_cast<char>(std::tolower(static_cast<unsigned char>(*p)));
    }
    if (!forced.empty() && forced != "msvc" && forced != "gcc" && forced != "clang") {
        ::ezmk::common::fatal(std::string("invalid EZMK_TOOLCHAIN '") + forced +
                    "' (expected msvc|gcc|clang)");
    }

#ifdef EZMK_WIN
    // 1.4.7 M-04: prefer g++/clang++ (MinGW / system PATH); MSVC is the
    // fallback, so MinGW machines (and CI) stay on g++ even when Visual Studio
    // Build Tools are installed.
    {
        auto try_gcc_like = [&](const std::vector<std::string>& cxxs,
                                const std::vector<std::string>& ccs,
                                const std::string& only) -> std::optional<Toolchain> {
            for (size_t i = 0; i < cxxs.size(); ++i) {
                if (!only.empty() && cxxs[i] != only) continue;
                auto res = ::ezmk::common::run_command(::ezmk::common::quote_cli_arg(cxxs[i]) + " --version 2>&1");
                if (res.exit_code == 0) return detect_gcc_like(cxxs[i], ccs[i]);
            }
            return std::nullopt;
        };
        auto try_msvc = [&]() -> std::optional<Toolchain> {
            fs::path vcvars = find_vcvars64();
            if (vcvars.empty()) return std::nullopt;
            // 1.4.7 M-02: plain quotes for cmd.exe (the escaped form failed).
            std::ostringstream test_cmd;
            test_cmd << "cmd /c call \"" << ::ezmk::common::escape_cmd_arg(vcvars.string())
                     << "\" > NUL && cl /Bv 2>&1";
            auto cl_res = ::ezmk::common::run_command(test_cmd.str());
            if (!msvc_probe_ok(cl_res.exit_code, cl_res.out)) return std::nullopt;
            Toolchain tc;
            tc.family = CompilerFamily::Msvc;
            tc.vcvars_path = vcvars;
            tc.version = parse_msvc_banner_version(cl_res.out);
            // 1.4.7 M-03: absolute tool paths from the vcvars PATH (see
            // find_in_env_path) so the build works without a Developer prompt.
            const auto& env = msvc_env(tc);
            fs::path cl = find_in_env_path(env, "cl.exe");
            fs::path ln = find_in_env_path(env, "link.exe");
            fs::path lb = find_in_env_path(env, "lib.exe");
            tc.cxx_compiler = cl.empty() ? fs::path("cl.exe") : cl;
            tc.c_compiler = tc.cxx_compiler;
            tc.linker = ln.empty() ? fs::path("link.exe") : ln;
            tc.archiver = lb.empty() ? fs::path("lib.exe") : lb;
            return tc;
        };

        if (forced == "msvc") {
            auto tc = try_msvc();
            if (!tc) ::ezmk::common::fatal(ezmk::common::i18n::I18nKey::toolchain_msvc_not_found);
            cached = *tc;
            cached_valid = true;
            ::ezmk::common::info(ezmk::common::i18n::I18nKey::toolchain_msvc_detected);
            return cached;
        }
        if (forced == "gcc" || forced == "clang") {
            const std::string only = (forced == "gcc") ? "g++" : "clang++";
            const std::string cc = (forced == "gcc") ? "gcc" : "clang";
            auto tc = try_gcc_like({only}, {cc}, only);
            if (!tc) ::ezmk::common::fatal(ezmk::common::i18n::fmt(
                ezmk::common::i18n::I18nKey::toolchain_forced_missing,
                {{"tool", forced}}));
            cached = *tc;
            cached_valid = true;
            return cached;
        }

        // Auto: MinGW first...
        if (auto tc = try_gcc_like({"g++", "clang++"}, {"gcc", "clang"}, "")) {
            cached = *tc;
            cached_valid = true;
            return cached;
        }
        // ...then MSVC as the fallback.
        if (auto tc = try_msvc()) {
            cached = *tc;
            cached_valid = true;
            ::ezmk::common::info(ezmk::common::i18n::I18nKey::toolchain_msvc_detected);
            return cached;
        }

        // Nothing found
        std::string msg = "no C/C++ compiler found.\n\n";
        msg += "  Option A: Install MSYS2 MinGW — https://www.msys2.org/\n";
        msg += "    Then: pacman -S mingw-w64-x86_64-gcc\n";
        msg += "  Option B: Install Visual Studio Build Tools — https://visualstudio.microsoft.com/downloads/\n";
        msg += "    (MSVC is used only as a fallback, or with EZMK_TOOLCHAIN=msvc)\n";
        ::ezmk::common::fatal(msg);
    }
#else
    // Linux / macOS: detect GCC or Clang
    std::vector<std::string> cxx_candidates;
    std::vector<std::string> c_candidates;

    // 1.4.7 M-06: honour EZMK_TOOLCHAIN on POSIX too.
    if (forced == "msvc") {
        ::ezmk::common::fatal(ezmk::common::i18n::I18nKey::toolchain_msvc_windows_only);
    }
#ifdef EZMK_MACOS
    if (forced == "gcc")        { cxx_candidates = {"g++"};     c_candidates = {"gcc"}; }
    else if (forced == "clang") { cxx_candidates = {"clang++"}; c_candidates = {"clang"}; }
    else { cxx_candidates = {"g++", "clang++", "c++"}; c_candidates = {"gcc", "clang", "cc"}; }
#else
    if (forced == "gcc")        { cxx_candidates = {"g++"};     c_candidates = {"gcc"}; }
    else if (forced == "clang") { cxx_candidates = {"clang++"}; c_candidates = {"clang"}; }
    else { cxx_candidates = {"g++", "clang++"}; c_candidates = {"gcc", "clang"}; }
#endif

    for (size_t i = 0; i < cxx_candidates.size(); ++i) {
        auto res = ::ezmk::common::run_command(cxx_candidates[i] + " --version 2>&1");
        if (res.exit_code == 0) {
#ifdef EZMK_MACOS
            if (res.out.find("Apple") != std::string::npos ||
                res.out.find("apple") != std::string::npos) {
                ::ezmk::common::info(std::string("detected Apple Clang as '") + cxx_candidates[i] + "'");
            }
#endif
            cached = detect_gcc_like(cxx_candidates[i], c_candidates[i]);
            cached_valid = true;
            return cached;
        }
    }

    // Nothing found
    if (!forced.empty()) {
        ::ezmk::common::fatal(ezmk::common::i18n::fmt(
            ezmk::common::i18n::I18nKey::toolchain_forced_missing,
            {{"tool", forced}}));
    }
    std::string msg = "no C";
    msg += "++ compiler found.\n\n";
#ifdef EZMK_MACOS
    msg += "  Option A: xcode-select --install  (Apple Clang)\n";
    msg += "  Option B: brew install gcc          (GNU GCC)";
#else
    msg += "  Debian/Ubuntu: sudo apt install g++\n";
    msg += "  RHEL/Fedora:   sudo dnf install gcc-c++\n";
    msg += "  Arch:          sudo pacman -S gcc";
#endif
    ::ezmk::common::fatal(msg);
#endif

    return {}; // unreachable
}

// ===================================================================
// 1.4.2 F-26: platform key ("{os}_{arch}_{toolchain}")
// ===================================================================

std::string platform_key(const Toolchain& tc, bool triple) {
    std::string os;
#ifdef EZMK_WIN
    os = "windows";
#elif defined(EZMK_MACOS)
    os = "darwin";
#else
    os = "linux";
#endif

    std::string arch;
#if defined(__x86_64__) || defined(__amd64__) || defined(_M_X64) || defined(_M_AMD64)
    arch = "x86_64";
#elif defined(__aarch64__) || defined(__arm64__) || defined(_M_ARM64)
    arch = "arm64";
#elif defined(__i386__) || defined(__i686__) || defined(_M_IX86)
    arch = "x86";
#else
    arch = "unknown";
#endif

    if (!triple) return os + "_" + arch;

    std::string toolchain_tag;
    switch (tc.family) {
    case CompilerFamily::Msvc:  toolchain_tag = "msvc";  break;
    case CompilerFamily::Clang: toolchain_tag = "clang"; break;
    default:                    toolchain_tag = "gcc";   break;
    }
    return os + "_" + arch + "_" + toolchain_tag;
}

// ===================================================================
// 1.4.2 F-22: MSVC availability probe
// ===================================================================

bool msvc_probe_ok(int exit_code, const std::string& output) {
    if (exit_code == 0) return true;
    // Some environments still surface the D8003 exit code even for an installed
    // compiler — cl exists, it was simply invoked without an input file.
    if (output.find("D8003") != std::string::npos) return true;
    // A recognizable MSVC banner also proves the compiler is there.
    if (output.find("Microsoft (R)") != std::string::npos &&
        output.find("Compiler") != std::string::npos) {
        return true;
    }
    return false;
}

std::string parse_msvc_banner_version(const std::string& output) {
    std::istringstream stream(output);
    std::string line;
    std::string first;
    while (std::getline(stream, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty()) continue;
        if (first.empty()) first = line;
        if (line.find("Version") != std::string::npos) return line;
    }
    return first;
}

// ===================================================================
// MSVC /showIncludes parser
// ===================================================================

// 1.4.2 F-03: does the text after a colon look like a file path? Used as the
// localization-independent fallback for /showIncludes lines. Conservative:
// whitespace disqualifies a candidate, so a diagnostic sentence that merely
// starts with a path is not mistaken for an include note.
static bool looks_like_path(const std::string& s) {
    if (s.empty()) return false;
    if (s.find(' ') != std::string::npos || s.find('\t') != std::string::npos) {
        return false;
    }
    // "C:\dir\file.h" — drive-letter prefix.
    if (s.size() >= 2 && std::isalpha(static_cast<unsigned char>(s[0])) && s[1] == ':') {
        return true;
    }
    // Absolute POSIX path, rooted path or UNC share.
    if (s[0] == '/' || s[0] == '\\') return true;
    // Relative path with at least one separator ("sub/dir/file.h").
    return s.find('/') != std::string::npos || s.find('\\') != std::string::npos;
}

static std::string trim_ws(const std::string& s) {
    size_t start = 0;
    while (start < s.size() && (s[start] == ' ' || s[start] == '\t')) ++start;
    size_t end = s.size();
    while (end > start && (s[end - 1] == ' ' || s[end - 1] == '\t')) --end;
    return s.substr(start, end - start);
}

std::vector<fs::path> parse_show_includes(const std::string& compiler_output) {
    std::vector<fs::path> includes;

    // 1.4.2 F-03: /showIncludes output follows the compiler UI language, so the
    // old hardcoded English prefix made every dependency invisible on a
    // localized (e.g. zh-CN) MSVC — header edits never invalidated the cache.
    // Accept the known en/zh prefixes, then fall back to "the text after the
    // last colon looks like a path" so an unknown localization still parses.
    // Lines that do not look like include notes (ordinary diagnostics) are
    // ignored; the caller passes the rest of stdout through untouched.
    static const char* kKnownPrefixes[] = {
        "Note: including file:",     // en
        "注意: 包含文件:",            // zh-CN (half-width colons)
        "注意：包含文件：",            // zh-CN (full-width colons)
    };

    std::istringstream stream(compiler_output);
    std::string line;
    while (std::getline(stream, line)) {
        // Trim trailing \r (CRLF)
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }

        std::string path_str;
        for (const char* prefix : kKnownPrefixes) {
            auto pos = line.find(prefix);
            if (pos != std::string::npos) {
                path_str = line.substr(pos + std::strlen(prefix));
                break;
            }
        }
        if (path_str.empty()) {
            auto colon = line.rfind(':');
            if (colon == std::string::npos) continue;
            std::string candidate = trim_ws(line.substr(colon + 1));
            // A drive colon ("C:\dir\file.h") splits the path itself: if the
            // text after the colon is a rooted path preceded by a single
            // letter, the path really starts at that letter.
            if (!candidate.empty() && (candidate[0] == '/' || candidate[0] == '\\') &&
                colon > 0 && std::isalpha(static_cast<unsigned char>(line[colon - 1])) &&
                (colon == 1 || line[colon - 2] == ' ' || line[colon - 2] == '\t' ||
                 line[colon - 2] == ':')) {
                candidate = line.substr(colon - 1);
            }
            if (looks_like_path(candidate)) {
                path_str = candidate;
            } else {
                continue;
            }
        }

        std::string trimmed = trim_ws(path_str);
        if (!trimmed.empty()) {
            includes.push_back(fs::path(trimmed));
        }
    }

    return includes;
}

} // namespace ezmk::common::build
