#include "ezmk/common/build/build.hpp"
#include "ezmk/common/build/cache.hpp"
#include "ezmk/common/build/compile_db.hpp"
#include "ezmk/config/config.hpp"
#include "ezmk/common/crypto.hpp"
#include "ezmk/common/build/lockfile.hpp"
#include "ezmk/lua_rt/lua_api.hpp"
#include "ezmk/pkg/pkg.hpp"
#include "ezmk/common/thread_pool.hpp"
#include "ezmk/common/build/toolchain.hpp"
#include "ezmk/common/util.hpp"
#include "ezmk/version.hpp"
#include "ezmk/workspace/workspace.hpp"   // 1.3.0-dev.2: sibling member self-discovery

#include <chrono>
#include <iomanip>
#include <sstream>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <set>
#include <sstream>

namespace ezmk::common::build {

// ---- helpers ----

// 1.5.0-dev.9: shared policy for successful compiler/linker diagnostics.
static bool should_emit_diagnostics(const std::string& mode,
                                    const std::string& output) {
    if (output.empty()) return false;
    if (mode == "always") return true;
    return mode == "warning" && ::ezmk::common::build::has_diagnostic_warning(output);
}


// 1.2.4-fix: the test-compile cache was never signature-validated — the
// record's compile_options_signature stayed empty, so every test source
// recompiled on each `ezmk test`. Mirror the build path: set the signature
// and drop cached entries when it changes.
static void validate_test_cache_signature(::ezmk::common::build::CacheRecord& record,
                                          const ::ezmk::common::build::CompileInput& cin) {
    auto cur_sig = ::ezmk::common::build::compile_options_signature(cin.compile, cin.extra_includes,
                                                    cin.lang.std_flag, cin.stdlib,
                                                    cin.use_pic, cin.proj_root);
    bool invalidate = false;
    if (record.compile_options_signature != cur_sig) {
        record.compile_options_signature = cur_sig;
        invalidate = true;
    }
    // 1.4.11 Q4-11: mirror the build path (compile_phase) — a compiler change
    // (upgrade / $CXX switch) must invalidate test objects too, or they get
    // linked against freshly built project objects.
    if (!record.compiler_version.empty() &&
        record.compiler_version != cin.tc.version) {
        invalidate = true;
    }
    record.compiler_version = cin.tc.version;
    // 1.1.0 / 1.4.11: the deterministic toggle invalidates like the build path.
    if (record.deterministic != cin.compile.deterministic) {
        if (!record.files.empty()) invalidate = true;
        record.deterministic = cin.compile.deterministic;
    }
    if (invalidate) record.files.clear();
}

// 0.2.2+: Check if a string is a plain integer (no quoting needed for -D flags)
static bool is_plain_integer(const std::string& s) {
    if (s.empty()) return false;
    size_t i = 0;
    if (s[0] == '-') i++;
    if (i >= s.size()) return false;
    for (; i < s.size(); ++i) {
        if (!std::isdigit(static_cast<unsigned char>(s[i]))) return false;
    }
    return true;
}

// 0.2.2+: Escape a macro value for use in -D flag.
// Plain integers and empty strings are used as-is; strings get quoted with
// internal " and \ escaped.
static std::string escape_macro_value(const std::string& val) {
    if (val.empty() || is_plain_integer(val)) return val;
    std::string escaped;
    for (char c : val) {
        if (c == '"' || c == '\\') escaped += '\\';
        escaped += c;
    }
    return "\"" + escaped + "\"";
}

// 0.2.2+: Convert a macros map to -D flag vector.
// Empty value → -DKEY; non-empty → -DKEY=VALUE.
std::vector<std::string> macros_to_flags(
    const std::map<std::string, std::string>& macros) {
    std::vector<std::string> result;
    for (auto& [key, val] : macros) {
        if (val.empty()) {
            result.push_back("-D" + key);
        } else {
            result.push_back("-D" + key + "=" + escape_macro_value(val));
        }
    }
    return result;
}

// 0.2.2+: Generate standard EZMK_* preprocessor macros from project config.
std::vector<std::string> generate_ezmk_macros(const config::EzConfig& cfg) {
    std::vector<std::string> result;
    result.push_back("-DEZMK=1");
    result.push_back("-DEZMK_VERSION=\"" EZMK_VERSION "\"");
    if (!cfg.project.name.empty()) {
        result.push_back("-DEZMK_PROJECT_NAME=\"" +
            ::ezmk::common::escape_shell_arg(cfg.project.name) + "\"");
    }
    if (!cfg.project.version.empty()) {
        result.push_back("-DEZMK_PROJECT_VERSION=\"" +
            ::ezmk::common::escape_shell_arg(cfg.project.version) + "\"");
    }
    if (!cfg.project.type.empty()) {
        result.push_back("-DEZMK_PROJECT_TYPE=\"" +
            ::ezmk::common::escape_shell_arg(cfg.project.type) + "\"");
    }
    if (!cfg.project.language.empty()) {
        // 1.1.0-dev.4: Use normalized form for EZMK_LANG
        auto lang_info = config::parse_language(cfg.project.language);
        result.push_back("-DEZMK_LANG=\"" +
            ::ezmk::common::escape_shell_arg(lang_info.normalized_lang) + "\"");
    }
    // 1.1.0-dev.4: EZMK_STDLIB — replace ++ with xx in macro value
    if (!cfg.project.stdlib.empty()) {
        std::string stdlib_macro = cfg.project.stdlib;
        // Replace "++" with "xx" to avoid + being misinterpreted
        size_t pos = 0;
        while ((pos = stdlib_macro.find("++", pos)) != std::string::npos) {
            stdlib_macro.replace(pos, 2, "xx");
            pos += 2;
        }
        result.push_back("-DEZMK_STDLIB=\"" +
            ::ezmk::common::escape_shell_arg(stdlib_macro) + "\"");
    }
    return result;
}

// 0.2.2+: Convert a package name to the EZMK_LIB_MISS_* macro name.
// Uppercase, replace -/. /space with _, drop other special chars.
std::string want_to_macro_name(const std::string& pkg_name) {
    std::string result = "EZMK_LIB_MISS_";
    for (char c : pkg_name) {
        if (std::isalnum(static_cast<unsigned char>(c))) {
            result += static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        } else if (c == '-' || c == '.' || c == ' ') {
            result += '_';
        }
        // other special characters are dropped
    }
    return result;
}

// 0.2.2+: Collect source files from multiple src_dirs.
// Returns deduplicated list; warns on missing/empty directories.
// Throws if no source files found across all directories.
// 1.2.0-dev.9: `require_main` — only enforce the main.cpp requirement for
// executables when true (packages pass false; they are always static libs).
// 1.4.10: `recursive` is index-aligned with `src_dirs` (missing/short = flat).
std::vector<fs::path> collect_sources(
    const std::vector<std::string>& src_dirs,
    const std::vector<bool>& recursive,
    const fs::path& proj_root,
    const std::string& project_type,
    bool require_main) {
    static const std::vector<std::string> kSourceExts = {".c", ".cc", ".cpp", ".cxx"};
    std::vector<fs::path> result;
    std::set<std::string> seen_names;  // flat mode: filename dedup (0.2.2+ semantics)
    std::set<std::string> seen_paths;  // 1.4.10: project-root-relative path dedup
    bool any_dir_exists = false;
    bool any_glob = false;  // 1.5.3: at least one glob entry was declared

    auto rel_key = [&](const fs::path& f) {
        std::error_code ec;
        fs::path rel = fs::relative(f, proj_root, ec);
        return ec ? f.lexically_normal().string() : rel.generic_string();
    };

    for (size_t i = 0; i < src_dirs.size(); ++i) {
        const std::string& d = src_dirs[i];
        const bool rec = i < recursive.size() && recursive[i];

        // 1.5.3: glob entry. Matched directories contribute their direct
        // sources (flat); matched source files are taken as-is. The expansion
        // prunes hidden/build directories and directory symlinks like the
        // existing "/**" recursion.
        if (::ezmk::common::has_glob_meta(d)) {
            any_glob = true;
            auto hits = ::ezmk::common::expand_glob(proj_root, d);
            if (hits.empty()) {
                ::ezmk::common::warn(std::string("source glob matched nothing, skipping: ") + d);
                continue;
            }
            for (const auto& hit : hits) {
                if (hit.is_dir) {
                    any_dir_exists = true;
                    for (const auto& f : ::ezmk::common::list_files(hit.path, kSourceExts)) {
                        if (seen_paths.insert(rel_key(f)).second) result.push_back(f);
                    }
                } else {
                    std::string ext = hit.path.extension().string();
                    if (std::find(kSourceExts.begin(), kSourceExts.end(), ext) ==
                        kSourceExts.end()) {
                        continue;
                    }
                    if (seen_paths.insert(rel_key(hit.path)).second) {
                        result.push_back(hit.path);
                    }
                }
            }
            continue;
        }

        fs::path dir = d;
        if (dir.is_relative()) dir = proj_root / dir;

        if (!::ezmk::common::file_exists(dir)) {
            ::ezmk::common::warn(std::string("source directory not found, skipping: ") + d);
            continue;
        }
        any_dir_exists = true;

        auto files = rec ? ::ezmk::common::list_files_recursive(dir, kSourceExts)
                         : ::ezmk::common::list_files(dir, kSourceExts);
        for (auto& f : files) {
            if (rec) {
                // 1.4.10: recursive entries dedup by project-root-relative path
                // — same-named files in different subdirectories all compile.
                if (seen_paths.insert(rel_key(f)).second) result.push_back(f);
                continue;
            }
            // Flat entries keep the 0.2.2 filename dedup + warning verbatim.
            std::string fname = f.filename().string();
            if (!seen_names.insert(fname).second) {
                ::ezmk::common::warn(std::string("duplicate source filename '") + fname +
                          "' — using first occurrence");
                continue;
            }
            if (seen_paths.insert(rel_key(f)).second) result.push_back(f);
        }
    }

    if (!any_dir_exists && !any_glob) {
        ::ezmk::common::fatal(ezmk::common::i18n::I18nKey::src_dir_missing);
    }

    if (any_glob) {
        std::sort(result.begin(), result.end());
    }

    if (result.empty()) {
        ::ezmk::common::fatal(ezmk::common::i18n::I18nKey::no_source_files);
    }

    // Check main requirement for executables (1.2.0-dev.9: skipped when
    // require_main=false — package compilation, which is always a static lib).
    // 1.4.11 Q4-12: accept any collected source whose stem is "main" — main.cc /
    // main.cxx were collected but never recognized.
    if (require_main && project_type == "executable") {
        bool has_main = false;
        for (auto& f : result) {
            if (f.stem().string() == "main") {
                has_main = true;
                break;
            }
        }
        if (!has_main) {
            ::ezmk::common::fatal(ezmk::common::i18n::I18nKey::main_missing);
        }
    }

    return result;
}

// 1.4.10: backwards-compatible entry point — every entry is scanned flat.
std::vector<fs::path> collect_sources(
    const std::vector<std::string>& src_dirs,
    const fs::path& proj_root,
    const std::string& project_type,
    bool require_main) {
    return collect_sources(src_dirs, {}, proj_root, project_type, require_main);
}

std::string detect_compiler(const std::string& language) {
    bool is_cxx = (language == "C++");

    // Cache: probe only once per language per process
    static std::string cached_cxx;
    static std::string cached_c;
    std::string& cached = is_cxx ? cached_cxx : cached_c;
    if (!cached.empty()) return cached;

    // 1. Check environment variable override ($CXX / $CC)
    const char* env = is_cxx ? std::getenv("CXX") : std::getenv("CC");
    if (env && env[0] != '\0') {
        std::string candidate(env);
        // 1.5.0-pre.1 (A-05): a compiler path with spaces must be quoted.
        auto res = ::ezmk::common::run_command(::ezmk::common::quote_cli_arg(candidate) +
                                     " --version 2>&1");
        if (res.exit_code == 0) {
            cached = candidate;
            return cached;
        }
        ::ezmk::common::warn(std::string("$") + (is_cxx ? "CXX" : "CC") +
                   " is set to '" + candidate + "' but it is not executable — falling back to auto-detect");
    }

    // 1.5.0-dev.10: [settings].cxx / .cc (environment still wins).
    {
        const auto& st = config::runtime_config().settings;
        std::string cfg = is_cxx ? st.cxx : st.cc;
        if (!cfg.empty()) {
            if (cfg == "~") {
                cfg = ::ezmk::common::get_home_dir().string();
            } else if (cfg.size() > 1 && cfg[0] == '~' &&
                       (cfg[1] == '/' || cfg[1] == '\\')) {
                cfg = (::ezmk::common::get_home_dir() / cfg.substr(2)).string();
            }
            fs::path p(cfg);
            if (p.is_relative()) p = fs::absolute(p);
            cfg = p.string();
            auto res = ::ezmk::common::run_command(::ezmk::common::quote_cli_arg(cfg) +
                                         " --version 2>&1");
            if (res.exit_code != 0) {
                ::ezmk::common::fatal(std::string("configured ") +
                            (is_cxx ? "settings.cxx" : "settings.cc") +
                            " is not executable: " + cfg);
            }
            cached = cfg;
            return cached;
        }
    }

    // 2. Platform-specific candidate list
    std::vector<std::string> candidates;
#ifdef EZMK_WIN
    // MSVC (cl.exe) is now handled by ::ezmk::common::build::detect_toolchain() (0.2.1+).
    // When MSVC is the active toolchain, detect_compiler() is not called —     // this function only serves GCC/Clang detection for non-MSVC builds.
    candidates = is_cxx
        ? std::vector<std::string>{"g++", "clang++"}
        : std::vector<std::string>{"gcc", "clang"};
#else
    // macOS and Linux share the same candidate list
    candidates = is_cxx
        ? std::vector<std::string>{"g++", "clang++", "c++"}
        : std::vector<std::string>{"gcc", "clang", "cc"};
#endif

    // 3. Probe each candidate
    for (auto& c : candidates) {
        auto res = ::ezmk::common::run_command(c + " --version 2>&1");
        if (res.exit_code == 0) {
#ifdef EZMK_MACOS
            // Detect Apple Clang alias
            if (res.out.find("Apple") != std::string::npos ||
                res.out.find("apple") != std::string::npos) {
                ::ezmk::common::info(std::string("detected Apple Clang as '") + c + "'");
            }
#endif
            cached = c;
            return cached;
        }
    }

    // 4. None found — fatal with platform-specific install instructions
    std::string msg = "no C";
    msg += (is_cxx ? "++" : "");
    msg += " compiler found.\n\n";
#ifdef EZMK_WIN
    msg += "  Install MSYS2: https://www.msys2.org/\n";
    msg += "  Then: pacman -S mingw-w64-x86_64-gcc";
#elif defined(EZMK_MACOS)
    msg += "  Option A: xcode-select --install  (Apple Clang)\n";
    msg += "  Option B: brew install gcc          (GNU GCC)";
#else // Linux
    msg += "  Debian/Ubuntu: sudo apt install g++\n";
    msg += "  RHEL/Fedora:   sudo dnf install gcc-c++\n";
    msg += "  Arch:          sudo pacman -S gcc";
#endif
    ::ezmk::common::fatal(msg);
    return {}; // unreachable
}

// GCC/Clang link command builder. 1.3.0-dev.2: builds an argv and runs it
// through ::ezmk::common::build::join_args_with_response_file (command >16K → `g++ @<rsp>`);
// rsp_dir is where the transient response file is written (callers must keep
// the returned JoinedCommand's rsp_file alive during the run, then remove it).
static ::ezmk::common::build::JoinedCommand make_gcc_link_cmd(
    const std::vector<fs::path>& objs,
    const std::vector<fs::path>& archives,
    const fs::path& output,
    const config::LinkSection& link,
    const ::ezmk::defines::LanguageInfo& lang,
    const fs::path& rsp_dir,
    bool shared = false,
    const fs::path& linker = {}) {
    std::vector<std::string> args;
    // 1.5.0-dev.12 (A-08): [settings].linker used to be detected and validated
    // but never used — the GCC/Clang link always went through the compiler
    // driver. Prefer the configured driver; an empty value keeps the previous
    // behavior (detected compiler).
    if (!linker.empty()) {
        args.push_back(linker.string());
    } else {
        args.push_back(lang.detected_compiler.empty() ? lang.compiler
                                                      : lang.detected_compiler);
    }

    // Raw args — ::ezmk::common::build::join_shell_args applies quoting/escaping when building
    // the command line, and the response-file path writes each arg verbatim.
    for (auto& o : objs) {
        args.push_back(o.string());
    }
    for (auto& a : archives) {
        args.push_back(a.string());
    }

    args.push_back("-o");
    args.push_back(output.string());

    if (shared) {
        args.push_back("-shared");
    }

    for (auto& f : link.flags) {
        args.push_back(f);
    }
    for (auto& d : link.link_dirs) {
        args.push_back("-L" + d);
    }
    for (auto& t : link.targets) {
        args.push_back("-l" + t);
    }

    return ::ezmk::common::build::join_args_with_response_file(args, rsp_dir);
}

// 1.3.0-dev.2: RAII cleanup for a transient GCC response file — removed on
// scope exit, including exception unwinding from execute_link's fatal.
struct RspGuard {
    fs::path path;
    ~RspGuard() {
        if (!path.empty()) {
            std::error_code ec;
            fs::remove(path, ec);
        }
    }
};

// 1.5.0-dev.12 (A-20): MSVC command assembly with a response-file fallback.
// A command line longer than the shared threshold (thousands of objects / long
// paths) exceeds the Windows 32767-character CreateProcess limit, so the
// arguments are written to an @file instead. Each argument is MSVCRT-quoted,
// which link.exe/lib.exe accept in a response file.
static ::ezmk::common::build::JoinedCommand make_msvc_invocation(std::vector<std::string> args,
                                                 const fs::path& rsp_dir) {
    const std::string joined = ::ezmk::common::build::join_shell_args(args);
    if (joined.size() <= ::ezmk::common::build::kResponseFileThreshold || rsp_dir.empty()) {
        return {joined, {}};
    }
    static std::atomic<unsigned> rsp_seq{0};
    fs::path rsp = rsp_dir / ("ezmk-msvc-rsp-" +
                              std::to_string(rsp_seq.fetch_add(1)) + ".rsp.tmp");
    std::string content;
    for (size_t i = 1; i < args.size(); ++i) {
        content += ::ezmk::common::quote_windows_arg(args[i]);
        content += "\r\n";
    }
    std::error_code ec;
    fs::create_directories(rsp_dir, ec);
    if (!::ezmk::common::file_write(rsp, content)) return {joined, {}};
    return {::ezmk::common::build::join_shell_args({args[0], "@" + rsp.string()}), rsp};
}

// MSVC link command builder — executable
static ::ezmk::common::build::JoinedCommand make_msvc_exe_cmd(
    const std::vector<fs::path>& objs,
    const std::vector<fs::path>& archives,
    const fs::path& output,
    const config::LinkSection& link,
    const fs::path& rsp_dir) {
    std::vector<std::string> args;
    // 1.4.7 M-03: absolute link.exe (CreateProcess does not search the child
    // vcvars PATH). 1.4.6 Q-20: args are MSVCRT-quoted at join time.
    args.push_back(::ezmk::common::build::detect_toolchain().linker.string());
    args.push_back("/OUT:" + output.string());
    for (auto& o : objs) args.push_back(o.string());
    for (auto& a : archives) args.push_back(a.string());

    auto translated = ::ezmk::common::build::translate_link_flags(link.flags,
        ::ezmk::common::build::CompilerFamily::Msvc);
    for (auto& f : translated.translated) args.push_back(f);
    for (auto& f : link.msvc_flags) args.push_back(f);
    // System targets: -l<name> → <name>.lib (before /LIBPATH is fine).
    for (auto& t : link.targets) args.push_back(t + ".lib");
    for (auto& d : link.link_dirs) args.push_back("/LIBPATH:" + d);

    return make_msvc_invocation(std::move(args), rsp_dir);
}

// MSVC link command builder — shared library (DLL)
static ::ezmk::common::build::JoinedCommand make_msvc_dll_cmd(
    const std::vector<fs::path>& objs,
    const std::vector<fs::path>& archives,
    const fs::path& output_dll,
    const fs::path& output_implib,
    const config::LinkSection& link,
    const fs::path& rsp_dir) {
    std::vector<std::string> args;
    args.push_back(::ezmk::common::build::detect_toolchain().linker.string());
    args.push_back("/DLL");
    args.push_back("/OUT:" + output_dll.string());
    args.push_back("/IMPLIB:" + output_implib.string());
    for (auto& o : objs) args.push_back(o.string());
    for (auto& a : archives) args.push_back(a.string());

    auto translated = ::ezmk::common::build::translate_link_flags(link.flags,
        ::ezmk::common::build::CompilerFamily::Msvc);
    for (auto& f : translated.translated) args.push_back(f);
    for (auto& f : link.msvc_flags) args.push_back(f);
    for (auto& t : link.targets) args.push_back(t + ".lib");
    for (auto& d : link.link_dirs) args.push_back("/LIBPATH:" + d);

    return make_msvc_invocation(std::move(args), rsp_dir);
}

// MSVC static library command builder (lib.exe)
static ::ezmk::common::build::JoinedCommand make_msvc_lib_cmd(const std::vector<fs::path>& objs,
                                             const fs::path& output,
                                             const fs::path& rsp_dir) {
    std::vector<std::string> args;
    // 1.4.7 M-03: absolute lib.exe.
    args.push_back(::ezmk::common::build::detect_toolchain().archiver.string());
    args.push_back("/OUT:" + output.string());
    for (auto& o : objs) args.push_back(o.string());
    return make_msvc_invocation(std::move(args), rsp_dir);
}

// ===================================================================
// 0.2.3+: Profile merging
// ===================================================================

config::CompileSection merge_compile_profile(
    const config::CompileSection& base,
    const config::ProfileConfig& profile) {
    config::CompileSection result = base;

    // Append profile flags after base flags (later overrides earlier)
    result.flags.insert(result.flags.end(),
                        profile.flags.begin(), profile.flags.end());

    // Append profile MSVC flags
    result.msvc_flags.insert(result.msvc_flags.end(),
                             profile.msvc_flags.begin(), profile.msvc_flags.end());

    // Merge macros: profile macros override base macros with the same key
    for (auto& [key, val] : profile.macros) {
        result.macros[key] = val;
    }

    return result;
}

config::LinkSection merge_link_profile(
    const config::LinkSection& base,
    const config::ProfileLinkConfig& profile) {
    config::LinkSection result = base;

    // Append profile flags after base flags
    result.flags.insert(result.flags.end(),
                        profile.flags.begin(), profile.flags.end());

    // Append profile MSVC flags
    result.msvc_flags.insert(result.msvc_flags.end(),
                             profile.msvc_flags.begin(), profile.msvc_flags.end());

    return result;
}


// ===================================================================
// Build — internal helpers
// ===================================================================

namespace {

// Shared state that flows through the build phases.
struct BuildState {
    fs::path proj_root;
    fs::path temp_dir;
    fs::path build_dir;
    fs::path cache_obj_dir;
    config::CompileSection compile_cfg;
    config::LinkSection link_cfg;
    ::ezmk::defines::LanguageInfo lang;
    ::ezmk::common::build::Toolchain tc;
    std::string stdlib;  // 1.1.0-dev.4: standard library (libstdc++ / libc++)
    std::string active_profile;  // 1.4.9: resolved profile name ("" = none)
    bool is_msvc = false;
    bool use_pic = false;
    std::vector<fs::path> pkg_archives;
    std::vector<fs::path> extra_includes;
    std::vector<std::string> pkg_link_flags;
    std::vector<std::string> pkg_link_dirs;
    std::vector<std::string> pkg_system_targets;
};

// 0.2.4+: Unified hook execution — runs a Lua hook script if configured.
void run_hook(const std::string& hook_path_cfg, const fs::path& proj_root,
              const fs::path& hook_output, const std::string& profile,
              ezmk::common::i18n::I18nKey info_key) {
    if (hook_path_cfg.empty()) return;
    fs::path hook_path = hook_path_cfg;
    if (hook_path.is_relative()) hook_path = proj_root / hook_path;
    if (::ezmk::common::file_exists(hook_path)) {
        ::ezmk::common::info(info_key, {{"path", hook_path_cfg}});
        int rc = ::ezmk::lua_rt::run_hook_script(::ezmk::lua_rt::state(), hook_path,
                                      hook_output, proj_root, profile);
        if (rc != 0) {
            ::ezmk::common::warn(ezmk::common::i18n::I18nKey::hook_nonzero,
                       {{"path", hook_path_cfg},
                        {"code", std::to_string(rc)}});
        }
    } else {
        ::ezmk::common::warn(ezmk::common::i18n::I18nKey::hook_not_found,
                   {{"path", hook_path_cfg}});
    }
}

// 1.2.0-dev.12: Resolve the active profile (CLI > default) and merge it into
// compile/link configs. Shared by the build path (prepare_build_state) and the
// test path (run_tests) so test compilation/linking honors exactly the same
// profile semantics as a build. Unknown profile → fatal with closest-match
// suggestions. Behavior preserved byte-for-byte from the former inline block.
struct AppliedProfile {
    config::CompileSection compile;
    config::LinkSection link;
    // 1.4.9: resolved profile name ("" = no profile applies). Consumers that
    // need to report/act on the active profile (build hooks, object export)
    // must use this, not the raw CLI value in opts.profile.
    std::string active_profile;
};

static AppliedProfile apply_profile(const config::EzConfig& cfg,
                                    const std::string& cli_profile,
                                    const std::string& default_profile) {
    AppliedProfile r;
    r.compile = cfg.compile;
    r.link = cfg.link;
    std::string active_profile =
        config::resolve_profile_name(cli_profile, default_profile);
    r.active_profile = active_profile;
    if (active_profile.empty()) return r;

    auto it = cfg.compile_profiles.find(active_profile);
    if (it != cfg.compile_profiles.end()) {
        r.compile = merge_compile_profile(r.compile, it->second);
    } else if (cfg.link_profiles.find(active_profile) == cfg.link_profiles.end()) {
        // 1.4.6 Q-31: fatal only when NEITHER a compile nor a link profile
        // matches. A link-only profile is valid — link profiles are listed as
        // suggestions just below, so the bare else wrongly rejected it.
        // 0.9.4+: collect available profile names + suggest closest matches
        std::vector<std::string> profile_names;
        for (const auto& [name, _] : cfg.compile_profiles) profile_names.push_back(name);
        for (const auto& [name, _] : cfg.link_profiles)
            if (std::find(profile_names.begin(), profile_names.end(), name) == profile_names.end())
                profile_names.push_back(name);
        std::sort(profile_names.begin(), profile_names.end());

        // 1.2.0-dev.11: error text moved to i18n (was hardcoded English).
        std::string hint;
        auto matches = ::ezmk::common::closest_match(active_profile, profile_names, 2);
        if (!matches.empty()) {
            std::string suggestion = matches[0];
            for (size_t i = 1; i < matches.size() && i < 3; ++i)
                suggestion += ", " + matches[i];
            hint = "Did you mean: " + suggestion + "?";
        } else if (profile_names.empty()) {
            hint = "No profiles defined in ezmk.toml.";
        } else {
            std::string avail;
            for (size_t i = 0; i < profile_names.size(); ++i) {
                if (i > 0) avail += ", ";
                avail += profile_names[i];
            }
            hint = "Available: " + avail;
        }
        ::ezmk::common::fatal(ezmk::common::i18n::fmt(ezmk::common::i18n::I18nKey::profile_unknown,
                    {{"profile", active_profile}, {"hint", hint}}));
    }
    auto lit = cfg.link_profiles.find(active_profile);
    if (lit != cfg.link_profiles.end()) {
        r.link = merge_link_profile(r.link, lit->second);
    }
    return r;
}

// 1.2.0-dev.11: package include dirs for one installed package root —
// <pkg>/include plus each [compile].include_dirs resolved against the package
// root (missing dirs skipped, dedup against the default include/). Shared by
// prepare_build_state (build path) and run_tests so tests see the same
// dependency includes as a real build.
static std::vector<fs::path> package_include_dirs(const fs::path& pkg_root,
                                                  const config::EzConfig& pkg_cfg) {
    std::vector<fs::path> dirs;
    auto pkg_include = pkg_root / "include";
    if (::ezmk::common::file_exists(pkg_include)) dirs.push_back(pkg_include);
    // 1.5.3: package include_dirs may be globs; resolve against the package
    // root. Keep the default include/ dedup.
    for (auto& resolved : ::ezmk::common::expand_include_dirs(pkg_root,
                                                    pkg_cfg.compile.include_dirs)) {
        if (resolved != pkg_include) dirs.push_back(resolved);
    }
    return dirs;
}

// 1.4.2 F-11: link inputs contributed by one installed dependency package —
// archives built under build/ plus the platform-selected precompiled archive
// from lib/. Shared by prepare_build_state (build path) and run_tests so
// `ezmk test` links the same dependency archives as a real build.
static std::vector<fs::path> collect_package_archives(const fs::path& pkg_root,
                                                      bool is_msvc) {
    std::vector<fs::path> archives;
    auto pkg_build = config::effective_build_dir_for(pkg_root);
    if (::ezmk::common::file_exists(pkg_build)) {
        for (auto& f : fs::directory_iterator(pkg_build)) {
            auto ext = f.path().extension().string();
            if (ext == ".a" || (is_msvc && ext == ".lib")) {
                archives.push_back(f.path());
            }
        }
        // 1.4.6 Q-19: stable archive order (directory_iterator is unsorted).
        std::sort(archives.begin(), archives.end());
    }
    // 0.9.7+: also collect precompiled archives from lib/
    // 1.1.0-dev.2: platform-aware — select only the archive for current platform
    auto pkg_lib = pkg_root / "lib";
    if (::ezmk::common::file_exists(pkg_lib)) {
        try {
            archives.push_back(pkg::select_precompiled_archive(
                pkg_lib, pkg_root.filename().string()));
        } catch (const std::exception& e) {
            // 1.2.0-dev.10: precompiled_strict mismatch is a deliberate
            // fail-fast (ezmk::defines::fatal_error) — propagate instead of degrading to
            // a skip warning.
            if (dynamic_cast<const ezmk::defines::fatal_error*>(&e)) throw;
            ::ezmk::common::warn(std::string("skipping precompiled archive for '") +
                       pkg_root.filename().string() + "': " + e.what());
        }
    }
    return archives;
}

// Phase 1: Setup + package scanning + pre-build hook.
// Returns fully initialized build state with effective compile flags.
BuildState prepare_build_state(const config::EzConfig& cfg,
                               const ::ezmk::common::cli::BuildOptions& opts) {
    BuildState st;

    // 1.2.0-dev.7: proj_root is the located project root (upward search) so
    // builds work from any subdirectory; falls back to CWD when no ezmk.toml.
    st.proj_root = ::ezmk::common::locate_project_root(fs::current_path()).value_or(fs::current_path());
    st.temp_dir = st.proj_root / ".ezmk/temp";
    st.build_dir = config::effective_build_dir(cfg, st.proj_root);
    st.cache_obj_dir = st.proj_root / ".ezmk/cache/obj";

    // Language + toolchain detection
    st.lang = config::parse_language(cfg.project.language);
    st.stdlib = cfg.project.stdlib;  // 1.1.0-dev.4
    st.tc = ::ezmk::common::build::detect_toolchain();
    st.is_msvc = (st.tc.family == ::ezmk::common::build::CompilerFamily::Msvc);
    if (!st.is_msvc) {
        st.lang.detected_compiler = detect_compiler(
            st.lang.compiler == "g++" ? "C++" : "C");
    }

    // 1.4.0-pre.1: [compile].language 超出检测到的工具链能力 → 配置期警告
    // （在 profile 应用前、工具链探测后）。prepare_build_state 也被 test 等
    // 路径调用，static bool 去重保证每进程只 warn 一次（参考 pkg.cpp 的
    // consumer_std_ctx 模式）。
    {
        static bool g_warned_lang_exceeds_cap = false;
        auto warn_once = [&](const std::string& msg) {
            if (!g_warned_lang_exceeds_cap) {
                g_warned_lang_exceeds_cap = true;
                ::ezmk::common::warn(msg);
            }
        };
        // C 标准 → 序数（年份不是单调序）：C89→0、C99→1、C11→2、C17→3。
        auto c_ordinal = [](int ver) -> int {
            switch (ver) {
                case 89: return 0;
                case 99: return 1;
                case 11: return 2;
                case 17: return 3;
                default: return -1;
            }
        };
        if (st.lang.compiler == "gcc") {
            // C 侧：仅当 min_ver ∈ {89,99,11,17} 时比较（其它不在能力表域内，跳过）。
            int decl_ord = c_ordinal(st.lang.min_ver);
            if (decl_ord >= 0) {
                const std::string cap =
                    ::ezmk::common::build::max_supported_c_std(st.tc.family, st.tc.version);
                int cap_ver = 0;
                try {
                    if (cap.size() > 1) cap_ver = std::stoi(cap.substr(1));  // "C17" → 17
                } catch (...) {}
                int cap_ord = c_ordinal(cap_ver);
                if (cap_ord >= 0 && decl_ord > cap_ord) {
                    warn_once(ezmk::common::i18n::fmt(
                        ezmk::common::i18n::I18nKey::build_warn_lang_exceeds_capability,
                        {{"lang", cfg.project.language},
                         {"std", st.lang.normalized_lang},
                         {"cap", cap}}));
                }
            }
        } else {
            // C++ 侧：仅当 min_ver ∈ [11, 26] 时比较（98/03 等旧标准不在
            // 能力表域内，跳过）；cap 数字从 max_supported_std 解析（"CPP17" → 17）。
            if (st.lang.min_ver >= 11 && st.lang.min_ver <= 26) {
                const std::string cap =
                    ::ezmk::common::build::max_supported_std(st.tc.family, st.tc.version);
                int cap_ver = 0;
                try {
                    if (cap.size() > 3) cap_ver = std::stoi(cap.substr(3));
                } catch (...) {}
                if (cap_ver > 0 && st.lang.min_ver > cap_ver) {
                    warn_once(ezmk::common::i18n::fmt(
                        ezmk::common::i18n::I18nKey::build_warn_lang_exceeds_capability,
                        {{"lang", cfg.project.language},
                         {"std", st.lang.normalized_lang},
                         {"cap", cap}}));
                }
            }
        }
    }

    // Apply build profile (1.2.0-dev.12: shared apply_profile helper —
    // CLI --profile > [compile].default_profile; test path uses the same logic)
    {
        auto applied = apply_profile(cfg, opts.profile, cfg.compile.default_profile);
        st.active_profile = std::move(applied.active_profile);
        st.compile_cfg = std::move(applied.compile);
        st.link_cfg = std::move(applied.link);
    }

    // 1.1.0: deterministic build — resolve SOURCE_DATE_EPOCH
    if (st.compile_cfg.deterministic && st.compile_cfg.source_date_epoch == 0) {
        // Priority: env → git HEAD commit time → ezmk.toml mtime (fallback)
        // 1.4.0-dev.5: guard the env parse — a malformed SOURCE_DATE_EPOCH used
        // to throw out of run_command into the top-level catch (mirrors the
        // 1.1.3 C1 fix in cache.cpp's resolve_source_date_epoch).
        const char* env_sde = std::getenv("SOURCE_DATE_EPOCH");
        if (env_sde && env_sde[0]) {
            try {
                st.compile_cfg.source_date_epoch = static_cast<uint64_t>(std::stoull(env_sde));
            } catch (...) {
                ::ezmk::common::warn("invalid SOURCE_DATE_EPOCH: " + std::string(env_sde) +
                           " — using 0");
            }
        } else {
            // Try git HEAD commit timestamp
            std::error_code ec;
            auto git_dir = st.proj_root / ".git";
            if (fs::exists(git_dir, ec)) {
                auto git_res = ::ezmk::common::run_command(
                    ::ezmk::common::quote_cli_arg(::ezmk::common::git_executable()) +
                    " log -1 --format=%ct 2>&1");
                if (git_res.exit_code == 0 && !git_res.out.empty()) {
                    try {
                        st.compile_cfg.source_date_epoch = static_cast<uint64_t>(std::stoull(git_res.out));
                    } catch (...) {}
                }
            }
            // Fallback: ezmk.toml modification time
            if (st.compile_cfg.source_date_epoch == 0) {
                auto toml_path = st.proj_root / "ezmk.toml";
                if (fs::exists(toml_path, ec)) {
                    auto ftime = fs::last_write_time(toml_path, ec);
                    if (!ec) {
                        auto sctp = std::chrono::system_clock::from_time_t(
                            std::chrono::system_clock::to_time_t(
                                std::chrono::time_point_cast<std::chrono::system_clock::duration>(
                                    ftime - fs::file_time_type::clock::now()
                                    + std::chrono::system_clock::now())));
                        st.compile_cfg.source_date_epoch = static_cast<uint64_t>(
                            std::chrono::system_clock::to_time_t(sctp));
                    }
                }
            }
        }
    }

    // Collect sources + validate
    collect_sources(st.compile_cfg.src_dirs, st.compile_cfg.src_dirs_recursive,
                    st.proj_root, cfg.project.type);

    fs::create_directories(st.temp_dir);
    fs::create_directories(st.build_dir);
    fs::create_directories(st.cache_obj_dir);

    // Build effective compile flags (order: ezmk_macros → flags → macros)
    std::vector<std::string> effective_flags;
    if (st.compile_cfg.ezmk_macros) {
        auto em = generate_ezmk_macros(cfg);
        effective_flags.insert(effective_flags.end(), em.begin(), em.end());
    }
    effective_flags.insert(effective_flags.end(),
                           st.compile_cfg.flags.begin(),
                           st.compile_cfg.flags.end());
    auto macro_flags = macros_to_flags(st.compile_cfg.macros);
    effective_flags.insert(effective_flags.end(),
                           macro_flags.begin(), macro_flags.end());

    st.compile_cfg.flags = std::move(effective_flags);
    st.use_pic = (cfg.project.type == "shared");

    // Scan installed packages
    std::set<std::string> installed_pkgs;
    // 0.9.6+: Track installed versions for constraint validation
    std::map<std::string, std::string> installed_versions;
    fs::path pkg_dir = st.proj_root / ".ezmk/pkg";
    if (::ezmk::common::file_exists(pkg_dir)) {
        // 1.4.6 Q-19: deterministic order — the scan appends package -I dirs,
        // link flags and archives, so filesystem order decided which package's
        // headers won and the static-lib link order.
        std::vector<fs::path> pkg_entries;
        for (auto& entry : fs::directory_iterator(pkg_dir)) {
            if (entry.is_directory()) pkg_entries.push_back(entry.path());
        }
        std::sort(pkg_entries.begin(), pkg_entries.end());
        for (auto& pkg_path : pkg_entries) {
            fs::directory_entry entry(pkg_path);
            if (!entry.is_directory()) continue;
            auto pkg_toml = entry.path() / "ezmk.toml";
            if (::ezmk::common::file_exists(pkg_toml)) {
                try {
                    auto pkg_cfg = config::parse_config(pkg_toml);
                    installed_pkgs.insert(pkg_cfg.project.name);
                    installed_versions[pkg_cfg.project.name] = pkg_cfg.project.version;
                    // 1.2.0-dev.11: shared helper (also used by run_tests)
                    auto incs = package_include_dirs(entry.path(), pkg_cfg);
                    st.extra_includes.insert(st.extra_includes.end(),
                                             incs.begin(), incs.end());
                    for (auto& f : pkg_cfg.link.flags)
                        st.pkg_link_flags.push_back(f);
                    for (auto& d : pkg_cfg.link.link_dirs)
                        st.pkg_link_dirs.push_back(d);
                    for (auto& t : pkg_cfg.link.targets)
                        st.pkg_system_targets.push_back(t);
                } catch (...) {
                    ::ezmk::common::warn(std::string("failed to parse ezmk.toml for dependency package: ") +
                               entry.path().filename().string() + " — skipping");
                }
            } else {
                auto pkg_include = entry.path() / "include";
                if (::ezmk::common::file_exists(pkg_include)) {
                    st.extra_includes.push_back(pkg_include);
                }
            }
            // Collect built + precompiled archives (1.4.2 F-11: shared helper,
            // also used by run_tests).
            {
                auto archives = collect_package_archives(entry.path(), st.is_msvc);
                st.pkg_archives.insert(st.pkg_archives.end(),
                                       archives.begin(), archives.end());
            }
        }
    }

    // 1.3.0-dev.2: sibling artifact injection = member self-discovery (§3.4).
    // Only active when this project declares [depends] workspace; otherwise
    // zero impact (single-project path unchanged). The injected -I dirs enter
    // st.extra_includes → compile_options_signature, so a change to the
    // injected parameters recompiles the member automatically (dev.2 §3.6).
    if (!cfg.depends.workspace.empty()) {
        auto inj = resolve_ws_injection(st.proj_root, cfg.depends.workspace,
                                        st.is_msvc);
        if (!inj.error.empty()) {
            ::ezmk::common::warn(ezmk::common::i18n::I18nKey::workspace_inject_load_failed,
                       {{"member", cfg.project.name}, {"reason", inj.error}});
        } else {
            st.extra_includes.insert(st.extra_includes.end(),
                                     inj.include_dirs.begin(),
                                     inj.include_dirs.end());
            for (const auto& d : inj.link_dirs) {
                st.pkg_link_dirs.push_back(d.string());
            }
            for (const auto& n : inj.link_names) {
                st.pkg_system_targets.push_back(n);
            }
            for (const auto& a : inj.msvc_archives) {
                st.pkg_archives.push_back(a);
            }
            for (const auto& miss : inj.missing) {
                // 独立构建时兄弟产物可能还没构建 —— 提示后继续（链接失败会自然
                // 报错，且带着上面的提示）。
                ::ezmk::common::warn(ezmk::common::i18n::I18nKey::workspace_inject_missing,
                           {{"member", cfg.project.name}, {"dep", miss}});
            }
        }
    }

    // want.lib: process optional dependencies
    {
        std::set<std::string> lib_set;
        for (auto& entry : cfg.depends.libs) lib_set.insert(entry.name);
        for (auto& want_entry : cfg.depends.want) {
            auto& want_name = want_entry.name;
            if (lib_set.count(want_name)) {
                ::ezmk::common::warn(std::string("package '") + want_name +
                           "' is in both [depends].lib and [depends].want — treating as hard dependency");
                continue;
            }
            if (installed_pkgs.find(want_name) == installed_pkgs.end()) {
                ::ezmk::common::warn(std::string("optional dependency not installed: ") + want_name);
                st.compile_cfg.flags.push_back("-D" + want_to_macro_name(want_name));
            }
        }
    }

    // 1.1.0-dev.7: Hard dependency pre-check — catch missing deps before
    // the compiler produces cryptic "file not found" / "cannot find -l" errors.
    {
        std::vector<std::string> missing_hard_deps;
        for (auto& entry : cfg.depends.libs) {
            if (installed_pkgs.find(entry.name) == installed_pkgs.end()) {
                missing_hard_deps.push_back(entry.name);
            }
        }

        if (!missing_hard_deps.empty()) {
            // Check registered repos to see which ones are installable
            std::vector<std::string> installable;
            for (auto& name : missing_hard_deps) {
                if (pkg::package_available(name)) {
                    installable.push_back(name);
                }
            }

            std::string msg = ezmk::common::i18n::get(ezmk::common::i18n::I18nKey::missing_dep_at_build);
            for (size_t i = 0; i < missing_hard_deps.size(); ++i) {
                if (i > 0) msg += ", ";
                msg += "'" + missing_hard_deps[i] + "'";
            }
            msg += ".";

            if (!installable.empty()) {
                msg += " " + ezmk::common::i18n::get(ezmk::common::i18n::I18nKey::missing_dep_install_hint);
                for (size_t i = 0; i < installable.size(); ++i) {
                    if (i > 0) msg += " ";
                    msg += installable[i];
                }
            } else {
                msg += " " + ezmk::common::i18n::get(ezmk::common::i18n::I18nKey::missing_dep_no_repo);
            }

            ::ezmk::common::fatal(msg);
        }
    }

    // 0.9.6+: Validate installed package versions against declared constraints
    for (auto& entry : cfg.depends.libs) {
        if (entry.constraint.op == ::ezmk::defines::VersionConstraint::None) continue;
        auto it = installed_versions.find(entry.name);
        if (it == installed_versions.end()) continue; // not installed → handled by missing_dep later
        if (!pkg::satisfies_version_constraint(it->second, entry.constraint)) {
            ::ezmk::common::fatal(ezmk::common::i18n::fmt(ezmk::common::i18n::I18nKey::pkg_constraint_unsatisfied,
                        {{"pkg", entry.name},
                         {"constraint", entry.constraint.version},
                         {"available", it->second}}));
        }
    }
    for (auto& entry : cfg.depends.want) {
        if (entry.constraint.op == ::ezmk::defines::VersionConstraint::None) continue;
        auto it = installed_versions.find(entry.name);
        if (it == installed_versions.end()) continue; // want dep not installed is OK
        if (!pkg::satisfies_version_constraint(it->second, entry.constraint)) {
            ::ezmk::common::warn(ezmk::common::i18n::fmt(ezmk::common::i18n::I18nKey::pkg_constraint_unsatisfied,
                       {{"pkg", entry.name},
                        {"constraint", entry.constraint.version},
                        {"available", it->second}}));
        }
    }

    // 1.1.0: lockfile verification
    auto lf = ::ezmk::common::build::load(st.proj_root);
    if (lf.has_value()) {
        if (::ezmk::common::build::depends_changed(cfg, *lf)) {
            ::ezmk::common::warn(ezmk::common::i18n::get(ezmk::common::i18n::I18nKey::lock_depends_changed));
        }
        auto mismatches = ::ezmk::common::build::verify(st.proj_root, *lf);
        if (!mismatches.empty()) {
            if (st.compile_cfg.deterministic) {
                std::string names;
                for (auto& m : mismatches) {
                    if (!names.empty()) names += ", ";
                    names += m;
                }
                ::ezmk::common::fatal(ezmk::common::i18n::fmt(ezmk::common::i18n::I18nKey::lock_integrity_fail,
                                             {{"pkgs", names}}));
            } else {
                for (auto& m : mismatches) {
                    ::ezmk::common::warn(ezmk::common::i18n::fmt(ezmk::common::i18n::I18nKey::lock_sha256_mismatch,
                                                {{"pkg", m}}));
                }
            }
        }
    } else if (st.compile_cfg.deterministic) {
        ::ezmk::common::fatal(ezmk::common::i18n::get(ezmk::common::i18n::I18nKey::lock_missing_deterministic));
    }

    // Pre-build hook
    run_hook(cfg.hooks.pre_build, st.proj_root, "" /* no output yet */,
             st.active_profile, ezmk::common::i18n::I18nKey::pre_build_hook);

    return st;
}

// 1.1.1: Build a ::ezmk::common::build::CompileInput from prepared build state.
// Shared by the build's compile_phase and compile_commands.json generation
// (prepare_compile_input), so the index can never drift from a real build.
::ezmk::common::build::CompileInput make_compile_input(BuildState& st, const ::ezmk::common::cli::BuildOptions& opts) {
    ::ezmk::common::build::CompileInput cin;
    cin.sources = collect_sources(st.compile_cfg.src_dirs,
                                  st.compile_cfg.src_dirs_recursive, st.proj_root,
                                  "utils" /* skip main.cpp check — already done */);
    cin.obj_dir = st.temp_dir;
    cin.dep_dir = st.temp_dir;
    cin.proj_root = st.proj_root;
    cin.compile = st.compile_cfg;
    cin.lang = st.lang;
    cin.extra_includes = st.extra_includes;
    cin.cache_obj_dir = st.cache_obj_dir;
    cin.disable_cache =
        opts.disable_cache || !config::runtime_config().settings.use_cache;
    cin.use_pic = st.use_pic;
    cin.verbose = opts.verbose;
    cin.tc = st.tc;
    cin.stdlib = st.stdlib;  // 1.1.0-dev.4
    return cin;
}

// 1.2.0-dev.6: per-file compile time diagnostics.
// Slow-build auto-detection threshold (seconds of total wall-clock elapsed) and
// the number of slowest units shown in the default (non-verbose) path. Kept as
// named constants, not config fields, to preserve the zero-config surface.
constexpr double BUILD_TIME_SLOW_THRESHOLD = 5.0;
constexpr int BUILD_TIME_TOP_N = 10;

// Phase 2: Compile all sources (cache check + compilation).
// Returns the list of compiled object paths.
std::vector<fs::path> compile_phase(BuildState& st, const ::ezmk::common::cli::BuildOptions& opts) {
    // 1.5.0-dev.10: [settings].use_cache is a global default; CLI --disable-cache
    // still wins for this invocation.
    const bool cache_disabled =
        opts.disable_cache || !config::runtime_config().settings.use_cache;
    // Load cache
    auto record = ::ezmk::common::build::load_record();

    // 1.1.0: check compiler version — if changed, invalidate all caches
    // 1.5.0-dev.10: include the full compiler path, not just its filename —
    // switching between two g++ installs with the same version must rebuild.
    std::string compiler_id = st.tc.cxx_compiler.generic_string();
    std::string compiler_version = st.tc.version;
    // 1.5.0-dev.12 (A-09): a C project is compiled by $CC/settings.cc, not by
    // the $CXX driver the Toolchain descriptor was probed from. Record the
    // ACTUAL driver + its version, otherwise switching CC alone kept old .o
    // files that were produced by a different compiler.
    if (!st.is_msvc && !st.lang.detected_compiler.empty()) {
        const fs::path driver(st.lang.detected_compiler);
        if (driver != st.tc.cxx_compiler) {
            compiler_id = driver.generic_string();
            compiler_version = ::ezmk::common::build::compiler_version(driver);
        }
    }
    if ((!record.compiler.empty() && record.compiler != compiler_id) ||
        (!record.compiler_version.empty() && record.compiler_version != compiler_version)) {
        ::ezmk::common::info(ezmk::common::i18n::I18nKey::cache_compiler_changed);
        record.files.clear();
    }
    record.compiler = compiler_id;
    record.compiler_version = compiler_version;

    // 1.1.0: track deterministic flag — toggling triggers full rebuild
    if (record.deterministic != st.compile_cfg.deterministic) {
        if (!record.files.empty()) {
            ::ezmk::common::info(ezmk::common::i18n::I18nKey::compile_options_changed);
            record.files.clear();
        }
        record.deterministic = st.compile_cfg.deterministic;
    }

    auto cur_sig = ::ezmk::common::build::compile_options_signature(st.compile_cfg, st.extra_includes,
                                                    st.lang.std_flag,
                                                    st.stdlib, st.use_pic, st.proj_root);
    // 1.1.0: deterministic build — include lockfile hash in signature
    // 1.4.5: hash the ACTIVE lockfile (ezmk.lock.json, else the legacy ezmk.lock)
    // so the save side and cache.cpp's check side always hash the same file.
    if (st.compile_cfg.deterministic) {
        auto lock_path = ::ezmk::common::build::active_path(st.proj_root);
        if (::ezmk::common::file_exists(lock_path)) {
            cur_sig += ":" + ::ezmk::common::sha256_file(lock_path);
        }
    }
    if (record.compile_options_signature != cur_sig) {
        if (!record.compile_options_signature.empty()) {
            ::ezmk::common::info(ezmk::common::i18n::I18nKey::compile_options_changed);
        }
        record.compile_options_signature = cur_sig;
        record.files.clear();
    }

    // Clean stale temps
    {
        std::error_code ec;
        for (auto& e : fs::directory_iterator(st.temp_dir, ec)) {
            auto& p = e.path();
            if (p.extension() == ".tmp") {
                ::ezmk::common::warn(ezmk::common::i18n::I18nKey::clean_stale, {{"path", p.string()}});
                fs::remove(p, ec);
            }
        }
    }

    // Build compile input (re-collect sources — already validated in prepare)
    auto cin = make_compile_input(st, opts);

    // 1.5.0-dev.5: -j > [compile].jobs > [settings].default_jobs > hardware.
    // 1.5.0: fall back to the config only when -j was NOT given — an explicit
    // -j 0 means auto and used to be overridden by the configured value.
    int num_jobs = opts.jobs;
    if (num_jobs <= 0 && !opts.jobs_explicit) {
        int configured = st.compile_cfg.jobs;
        if (configured < 0) {
            configured = config::runtime_config().settings.default_jobs;
        }
        num_jobs = configured;
    }
    if (num_jobs <= 0) {
        num_jobs = static_cast<int>(std::thread::hardware_concurrency());
        if (num_jobs <= 0) num_jobs = 1;
    }
    if (num_jobs > 1024) num_jobs = 1024;

    const std::string& output_mode =
        config::runtime_config().settings.compiler_output;
    auto emit_compiler_output = [&](const std::string& out) {
        if (should_emit_diagnostics(output_mode, out)) {
            ::ezmk::common::raw_diagnostics(out);
        }
    };

    ::ezmk::common::build::CompileResult comp_result;
    std::vector<::ezmk::common::build::SingleCompileResult> single_results;
    single_results.reserve(cin.sources.size());
    // 1.2.0-dev.6: per-file compile times (ms), indexed by source so each
    // parallel worker writes a distinct element — no cross-thread
    // synchronization needed; the future's get() below orders the reads after
    // the write. Only the parallel path populates it.
    std::vector<double> compile_times(cin.sources.size(), 0.0);
    auto build_start = std::chrono::steady_clock::now();

    // INVARIANT: In parallel mode, compile_one_source() only reads from
    // `record` (const ref). record.files is updated below after all
    // threads complete, so no concurrent write occurs.
    if (num_jobs > 1 && cin.sources.size() > 1) {
        // 0.9.6+: Use \r in-place refresh when non-verbose and stderr is a TTY
        bool use_inplace = !opts.verbose && ::ezmk::common::stderr_is_tty();
        if (opts.verbose) {
            ::ezmk::common::info(ezmk::common::i18n::I18nKey::parallel_jobs_info,
                       {{"jobs", std::to_string(num_jobs)},
                        {"total", std::to_string(cin.sources.size())}});
        }
        ::ezmk::common::ThreadPool pool(static_cast<size_t>(num_jobs));
        std::vector<std::future<::ezmk::common::build::SingleCompileResult>> futures;
        futures.reserve(cin.sources.size());
        std::atomic<int> task_index{0};
        int total = static_cast<int>(cin.sources.size());
        for (size_t i = 0; i < cin.sources.size(); ++i) {
            futures.push_back(pool.submit([&cin, &record, &task_index, total, i, use_inplace, &compile_times]() {
                auto t0 = std::chrono::steady_clock::now();
                auto result = ::ezmk::common::build::compile_one_source(cin.sources[i], cin, record);
                compile_times[i] = std::chrono::duration<double, std::milli>(
                    std::chrono::steady_clock::now() - t0).count();
                // 1.4.2 F-37: the sequence number is taken at COMPLETION, not at
                // task start. With more sources than workers the old numbering
                // followed start order, so the printed "[n/total]" counter ran
                // backwards (e.g. [7/100] then [5/100]) and looked like lost or
                // duplicated work in the progress display.
                auto idx = task_index.fetch_add(1) + 1;
                // 0.9.6+: Always show progress in parallel mode
                std::string msg = std::string("[") + std::to_string(idx) +
                    "/" + std::to_string(total) + "] " + result.rel_src;
                if (result.cache_hit) {
                    msg += "  (cached)";
                }
                if (use_inplace) {
                    ::ezmk::common::progress(msg);
                } else {
                    ::ezmk::common::info(msg);
                }
                return result;
            }));
        }
        for (auto& f : futures) {
            single_results.push_back(f.get());
        }
        // 0.9.6+: Move to next line after in-place progress
        if (use_inplace) {
            ::ezmk::common::progress_newline();
        }
    } else {
        // 1.4.11 Q4-13: a failing source throws out of compile_sources; persist
        // the successfully merged entries first.
        try {
            comp_result = ::ezmk::common::build::compile_sources(cin, record);
        } catch (...) {
            if (!cache_disabled) ::ezmk::common::build::save_record(record);
            throw;
        }
    }

    // Serial path: diagnostics were collected by compile_sources().
    if (single_results.empty()) {
        for (const auto& out : comp_result.compiler_outputs) emit_compiler_output(out);
    }

    // Process parallel results
    if (!single_results.empty()) {
        bool has_failure = false;
        int error_count = 0;
        for (auto& sr : single_results) {
            if (sr.cache_hit) {
                comp_result.objects.push_back(sr.object);
                ++comp_result.cache_hits;
            } else if (sr.success) {
                emit_compiler_output(sr.compiler_output);
                comp_result.objects.push_back(sr.object);
                ++comp_result.cache_misses;
                // 1.4.2 F-09: --disable-cache must not merge entries into the
                // in-memory record either (an emptied record is saved below).
                if (!cache_disabled) {
                    // 1.4.6 Q-30: look up BEFORE inserting. operator[] default-
                    // inserts, which made old_it != end() unconditionally true
                    // and reported a bogus include-structure change for every
                    // brand-new file (the serial path did the find first).
                    auto old_it = record.files.find(sr.rel_src);
                    if (old_it != record.files.end() &&
                        !::ezmk::common::build::same_dependency_paths(old_it->second.dependencies, sr.new_deps)) {
                        ::ezmk::common::info(ezmk::common::i18n::I18nKey::include_structure_changed,
                                   {{"file", sr.rel_src}});
                    }
                    record.files[sr.rel_src] = std::move(sr.record_entry);
                }
            } else {
                has_failure = true;
                ++error_count;
                ::ezmk::common::error(sr.error_msg);
            }
        }
        if (has_failure) {
            // 0.9.6+: Build failure summary before fatal exit
            std::string summary = std::to_string(comp_result.cache_hits) + " cached, " +
                                  std::to_string(comp_result.cache_misses) + " compiled, " +
                                  std::to_string(error_count) + " error(s)";
            ::ezmk::common::error(ezmk::common::i18n::fmt(ezmk::common::i18n::I18nKey::build_failed_summary,
                                        {{"summary", summary}}));
            // 1.4.11 Q4-13: persist the successful entries before aborting so a
            // single bad file does not discard the whole run's cache updates.
            if (!opts.disable_cache) ::ezmk::common::build::save_record(record);
            ::ezmk::common::fatal(ezmk::common::i18n::I18nKey::build_failed);
        }
    }

    // 1.4.2 F-09: --disable-cache means "escape the incremental state". The
    // record is emptied before saving so a build that bypassed the cache cannot
    // leave stale entries behind for the next (normal) build to trust.
    if (cache_disabled) {
        record.files.clear();
    }
    ::ezmk::common::build::save_record(record);

    // 0.9.6+: Build completion summary with elapsed time
    {
        auto elapsed = std::chrono::duration<double>(
            std::chrono::steady_clock::now() - build_start).count();
        if (comp_result.cache_hits > 0 || comp_result.cache_misses > 0) {
            ::ezmk::common::info(ezmk::common::i18n::I18nKey::cache_summary,
                       {{"cached", std::to_string(comp_result.cache_hits)},
                        {"compiled", std::to_string(comp_result.cache_misses)}});
        }
        // 0.9.6+: Always show total elapsed time in parallel mode
        if (num_jobs > 1 && cin.sources.size() > 1) {
            std::ostringstream elapsed_str;
            elapsed_str << std::fixed << std::setprecision(1) << elapsed << "s";
            ::ezmk::common::info(ezmk::common::i18n::fmt(ezmk::common::i18n::I18nKey::build_elapsed_time,
                        {{"time", elapsed_str.str()}}));
        }

        // 1.2.0-dev.6: per-file compile time detail (parallel path only).
        // Only cache-miss files are timed (cache hits cost ~0); serial path
        // (`compile_sources`) has no per-file timing and shows no detail.
        if (num_jobs > 1 && cin.sources.size() > 1 && !single_results.empty()) {
            struct TimeEntry { std::string rel_src; double ms; };
            std::vector<TimeEntry> timed;
            timed.reserve(single_results.size());
            for (size_t i = 0; i < single_results.size(); ++i) {
                if (!single_results[i].cache_hit) {
                    timed.push_back(TimeEntry{single_results[i].rel_src, compile_times[i]});
                }
            }
            if (!timed.empty()) {
                std::sort(timed.begin(), timed.end(),
                          [](const TimeEntry& a, const TimeEntry& b) { return a.ms > b.ms; });
                double total_ms = 0.0;
                for (const auto& t : timed) total_ms += t.ms;
                auto fmt_secs = [](double ms) {
                    std::ostringstream os;
                    os << std::fixed << std::setprecision(1) << (ms / 1000.0) << "s";
                    return os.str();
                };
                size_t compiled = timed.size();
                // -v: full sorted detail; default: top-N only when build is slow.
                if (opts.verbose || elapsed > BUILD_TIME_SLOW_THRESHOLD) {
                    size_t limit = opts.verbose
                        ? compiled
                        : std::min(static_cast<size_t>(BUILD_TIME_TOP_N), compiled);
                    ::ezmk::common::info(ezmk::common::i18n::I18nKey::build_time_header,
                               {{"compiled", std::to_string(compiled)},
                                {"time", fmt_secs(total_ms)}});
                    for (size_t i = 0; i < limit; ++i) {
                        ::ezmk::common::info(ezmk::common::i18n::I18nKey::build_time_entry,
                                   {{"time", fmt_secs(timed[i].ms)},
                                    {"file", timed[i].rel_src}});
                    }
                    if (!opts.verbose && limit < compiled) {
                        ::ezmk::common::info(ezmk::common::i18n::I18nKey::build_time_truncated,
                                   {{"shown", std::to_string(limit)},
                                    {"compiled", std::to_string(compiled)}});
                    }
                }
            }
        }
    }

    return comp_result.objects;
}

// 1.4.9: profile-driven object export. When the active profile opted into
// `export_objs`, pack every project object file into an archive. Runs after a
// successful compile and before linking, so the archive is a pure compile
// product (a link failure must not discard it). Staging holds exactly this
// build's objects, so stale objects from deleted sources can never leak in.
void export_object_archive(const config::EzConfig& cfg,
                           const BuildState& st,
                           const std::vector<fs::path>& objects) {
    if (st.active_profile.empty()) return;
    auto it = cfg.compile_profiles.find(st.active_profile);
    if (it == cfg.compile_profiles.end() || !it->second.export_objs) return;

    // Resolve the output archive: explicit path, else build/obj_files.zip.
    fs::path out;
    const std::string& configured = it->second.export_objs_path;
    if (configured.empty()) {
        out = st.build_dir / "obj_files.zip";
    } else {
        out = configured;
        if (out.is_relative()) out = st.proj_root / out;
    }

    // Format by (case-insensitive) suffix — parsing already rejected others,
    // but resolve defensively so a hand-edited config cannot pick neither.
    auto ends_with_ci = [](const std::string& s, const std::string& suffix) {
        if (s.size() < suffix.size()) return false;
        size_t off = s.size() - suffix.size();
        for (size_t i = 0; i < suffix.size(); ++i) {
            if (std::tolower(static_cast<unsigned char>(s[off + i])) !=
                std::tolower(static_cast<unsigned char>(suffix[i])))
                return false;
        }
        return true;
    };
    const std::string out_str = out.string();
    const bool as_zip = !ends_with_ci(out_str, ".tar.gz") && !ends_with_ci(out_str, ".tgz");

    auto fail = [&](const std::string& msg) {
        ::ezmk::common::fatal(ezmk::common::i18n::fmt(ezmk::common::i18n::I18nKey::obj_export_failed,
                                    {{"file", out_str}, {"msg", msg}}));
    };

    // Fresh staging dir under the build temp dir (mirrors the source tree).
    fs::path stage = st.temp_dir / "obj_export_stage";
    std::error_code ec;
    fs::remove_all(stage, ec);
    fs::create_directories(stage, ec);
    if (ec) fail(ec.message());

    size_t copied = 0;
    for (const auto& obj : objects) {
        std::error_code rel_ec;
        fs::path rel = fs::relative(obj, st.temp_dir, rel_ec);
        if (rel_ec || rel.empty() || rel.is_absolute() ||
            *rel.begin() == "..") {
            // Sources outside the project root fall back to an absolute object
            // path (cache.cpp safe_relative); skip them rather than escaping.
            ::ezmk::common::warn(ezmk::common::i18n::fmt(ezmk::common::i18n::I18nKey::obj_export_skipped_outside_root,
                                       {{"path", obj.string()}}));
            continue;
        }
        fs::path dest = stage / rel;
        std::error_code cec;
        fs::create_directories(dest.parent_path(), cec);
        fs::copy_file(obj, dest, fs::copy_options::overwrite_existing, cec);
        if (cec) {
            fs::remove_all(stage, ec);
            fail(cec.message());
        }
        ++copied;
    }

    if (copied == 0) {
        ::ezmk::common::warn(ezmk::common::i18n::fmt(ezmk::common::i18n::I18nKey::obj_export_empty,
                                   {{"profile", st.active_profile}}));
        fs::remove_all(stage, ec);
        return;
    }

    fs::create_directories(out.parent_path(), ec);
    if (ec) {
        fs::remove_all(stage, ec);
        fail(ec.message());
    }

    try {
        if (as_zip) ::ezmk::common::create_zip(stage, out);
        else        ::ezmk::common::create_targz(stage, out);
    } catch (const std::exception& e) {
        fs::remove_all(stage, ec);
        fail(e.what());
    }

    fs::remove_all(stage, ec);
    ::ezmk::common::info(ezmk::common::i18n::fmt(ezmk::common::i18n::I18nKey::obj_export_written,
                               {{"count", std::to_string(copied)},
                                {"file", out_str}}));
}

// Execute a link/archive command with standard error handling and atomic rename.
// Returns the final output path on success; throws ::ezmk::defines::fatal_error on failure.
static fs::path execute_link(
    const std::string& cmd,
    const fs::path& output,
    const fs::path& output_tmp,
    bool verbose,
    ezmk::common::i18n::I18nKey action_key,
    const std::string& target_name,
    ezmk::common::i18n::I18nKey fail_key,
    const ::ezmk::common::build::Toolchain& tc,
    bool show_stdout = false)
{
    std::error_code ec;
    fs::remove(output_tmp, ec);

    ::ezmk::common::info(action_key, {{"target", target_name}});
    if (verbose) ::ezmk::common::info("    cmd: " + cmd);

    // 1.4.7 M-03: MSVC link/lib need the vcvars environment.
    ::ezmk::common::RunOptions run_opts;
    ::ezmk::common::merge_env(run_opts, ::ezmk::common::build::msvc_env(tc));
    auto res = ::ezmk::common::run_command(cmd, run_opts);
    if (res.exit_code != 0) {
        fs::remove(output_tmp, ec);
        ::ezmk::common::error(fail_key, {{"code", std::to_string(res.exit_code)}});
        ::ezmk::common::error("  cmd: " + cmd);
        if (!res.err.empty()) ::ezmk::common::error(res.err);
        if (show_stdout && !res.out.empty()) ::ezmk::common::error(res.out);
        ::ezmk::common::fatal(ezmk::common::i18n::I18nKey::build_failed);
    }

    // 1.5.0-dev.9: successful link/archive diagnostics follow linker_output.
    {
        std::string diag = res.err;
        if (!res.out.empty()) {
            if (!diag.empty() && diag.back() != '\n') diag += '\n';
            diag += res.out;
        }
        if (should_emit_diagnostics(
                config::runtime_config().settings.linker_output, diag)) {
            ::ezmk::common::raw_diagnostics(diag);
        }
    }

    // 1.1.2 C1: check the atomic-rename result — a failed rename (locked target)
    // previously still printed build_success with a stale/missing output.
    ::ezmk::common::atomic_rename(output_tmp, output);
    ::ezmk::common::info(ezmk::common::i18n::I18nKey::build_success, {{"path", output.string()}});
    return output;
}

// Phase 3: Link objects into the final output.
fs::path link_phase(const BuildState& st,
                    const std::vector<fs::path>& objects,
                    const ::ezmk::common::cli::BuildOptions& opts,
                    const config::EzConfig& cfg) {
    // 1.5.0-dev.5: [project].output_name (empty = project name).
    const std::string out_name = config::project_output_name(cfg);
    // Merge package link options
    config::LinkSection merged_link = st.link_cfg;
    for (auto& f : st.pkg_link_flags) merged_link.flags.push_back(f);
    for (auto& d : st.pkg_link_dirs) merged_link.link_dirs.push_back(d);
    for (auto& t : st.pkg_system_targets) merged_link.targets.push_back(t);
    // 1.4.2 F-12: relative link dirs and path-carrying link flags resolve
    // against the project root when the build runs from a subdirectory, so the
    // link line no longer depends on the process CWD. At the project root the
    // commands stay byte-identical.
    if (!::ezmk::common::cwd_is(st.proj_root)) {
        merged_link.link_dirs = ::ezmk::common::resolve_relative_paths(merged_link.link_dirs, st.proj_root);
        merged_link.flags = ::ezmk::common::resolve_relative_path_flags(merged_link.flags, st.proj_root);
    }

    // Helper: try to link; on failure, run on_failure hook before re-throwing.
    auto try_link = [&](auto&& link_fn) -> fs::path {
        try {
            return link_fn();
        } catch (...) {
            run_hook(cfg.hooks.on_failure, st.proj_root, "" /* no output */,
                     st.active_profile, ezmk::common::i18n::I18nKey::on_failure_hook);
            throw;
        }
    };

    if (cfg.project.type == "static") {
        if (st.is_msvc) {
            return try_link([&]() -> fs::path {
                fs::path lib = st.build_dir / (out_name + ".lib");
                fs::path lib_tmp = st.build_dir / (out_name + ".lib.tmp");
                // 1.5.0-dev.12 (A-20): lib.exe gets the same response-file
                // fallback as the archiver/linker (long object lists on Windows).
                auto jc = make_msvc_lib_cmd(objects, lib_tmp, st.temp_dir);
                RspGuard rsp_guard{jc.rsp_file};
                return execute_link(jc.cmd, lib, lib_tmp,
                                    opts.verbose, ezmk::common::i18n::I18nKey::archiving,
                                    lib.filename().string(), ezmk::common::i18n::I18nKey::archive_failed, st.tc);
            });
        } else {
            return try_link([&]() -> fs::path {
                fs::path lib = st.build_dir / ("lib" + out_name + ".a");
                fs::path lib_tmp = st.build_dir / ("lib" + out_name + ".a.tmp");
                // 1.5.0-dev.12 (A-20): response-file fallback for the archiver
                // too — thousands of long object paths hit the Windows
                // CreateProcess command-line limit. GNU ar supports @file on
                // both MinGW and POSIX.
                std::vector<std::string> ar_args;
                ar_args.push_back(st.tc.archiver.empty()
                                      ? std::string("ar")
                                      : st.tc.archiver.string());
                ar_args.push_back("rcs");
                ar_args.push_back(lib_tmp.string());
                for (auto& o : objects) ar_args.push_back(o.string());
                auto jc = ::ezmk::common::build::join_args_with_response_file(ar_args, st.temp_dir);
                RspGuard rsp_guard{jc.rsp_file};
                return execute_link(jc.cmd, lib, lib_tmp, opts.verbose,
                                    ezmk::common::i18n::I18nKey::archiving,
                                    lib.filename().string(), ezmk::common::i18n::I18nKey::archive_failed, st.tc);
            });
        }
    } else if (cfg.project.type == "shared") {
        if (st.is_msvc) {
            return try_link([&]() -> fs::path {
                fs::path dll = st.build_dir / (out_name + ".dll");
                fs::path implib = st.build_dir / (out_name + "_implib.lib");
                fs::path dll_tmp = st.build_dir / (out_name + ".dll.tmp");
                auto jc = make_msvc_dll_cmd(objects, st.pkg_archives, dll_tmp,
                                            implib, merged_link, st.temp_dir);
                RspGuard rsp_guard{jc.rsp_file};
                return execute_link(jc.cmd, dll, dll_tmp, opts.verbose,
                                    ezmk::common::i18n::I18nKey::linking,
                                    dll.filename().string(), ezmk::common::i18n::I18nKey::link_failed, st.tc, true);
            });
        } else {
            return try_link([&]() -> fs::path {
                std::string lib_name = "lib" + out_name;
#ifdef EZMK_WIN
                lib_name += ".dll";
#else
                lib_name += ".so";
#endif
                fs::path lib = st.build_dir / lib_name;
                fs::path lib_tmp = st.build_dir / (lib_name + ".tmp");
                // 1.3.0-dev.2: response-file fallback (command >16K).
                auto jc = make_gcc_link_cmd(
                    objects, st.pkg_archives, lib_tmp, merged_link, st.lang,
                    st.temp_dir, true,
                    config::runtime_config().settings.linker.empty()
                        ? fs::path{} : st.tc.linker);
                RspGuard rsp_guard{jc.rsp_file};
                return execute_link(jc.cmd, lib, lib_tmp, opts.verbose,
                                    ezmk::common::i18n::I18nKey::linking,
                                    lib.filename().string(), ezmk::common::i18n::I18nKey::link_failed, st.tc, true);
            });
        }
    } else {
        // Default: executable
        if (st.is_msvc) {
            return try_link([&]() -> fs::path {
                fs::path exe = st.build_dir / (out_name + ".exe");
                fs::path exe_tmp = st.build_dir / (out_name + ".exe.tmp");
                auto jc = make_msvc_exe_cmd(objects, st.pkg_archives, exe_tmp,
                                            merged_link, st.temp_dir);
                RspGuard rsp_guard{jc.rsp_file};
                return execute_link(jc.cmd, exe, exe_tmp, opts.verbose,
                                    ezmk::common::i18n::I18nKey::linking,
                                    exe.filename().string(), ezmk::common::i18n::I18nKey::link_failed, st.tc, true);
            });
        } else {
            return try_link([&]() -> fs::path {
                fs::path exe = st.build_dir / out_name;
#ifdef EZMK_WIN
                exe += ".exe";
#endif
                fs::path exe_tmp = st.build_dir / (out_name + ".tmp");
#ifdef EZMK_WIN
                exe_tmp += ".exe";
#endif
                // 1.3.0-dev.2: response-file fallback (command >16K).
                auto jc = make_gcc_link_cmd(
                    objects, st.pkg_archives, exe_tmp, merged_link, st.lang,
                    st.temp_dir, false,
                    config::runtime_config().settings.linker.empty()
                        ? fs::path{} : st.tc.linker);
                RspGuard rsp_guard{jc.rsp_file};
                return execute_link(jc.cmd, exe, exe_tmp, opts.verbose,
                                    ezmk::common::i18n::I18nKey::linking,
                                    exe.filename().string(), ezmk::common::i18n::I18nKey::link_failed, st.tc, true);
            });
        }
    }
}

} // anonymous namespace

// 1.3.0-dev.2: sibling artifact injection = member self-discovery (dev.2 §3.4).
// Public (declared in build.hpp) so unit tests can exercise the injection
// resolution directly. Locate + load the workspace from `start_dir` (reusing
// dev.1 validation), then resolve each `[depends] workspace` ref to its
// member's include dir and built static archive — both existence-gated. Zero
// environment variables: the workspace file is the single source of truth, so
// the injected command line does not grow with workspace size (pit 1).
WsInjection resolve_ws_injection(const fs::path& start_dir,
                                 const std::vector<std::string>& ws_deps,
                                 bool is_msvc) {
    WsInjection out;
    if (ws_deps.empty()) return out;

    std::optional<workspace::Workspace> ws;
    try {
        ws = workspace::load_from(start_dir);
    } catch (const std::exception& e) {
        out.error = e.what();
        return out;
    }
    if (!ws) {
        out.error = "no ezmk-workspace.toml found upward from " +
                    start_dir.string();
        return out;
    }

    for (const auto& ref : ws_deps) {
        auto idx = workspace::resolve_member_ref(*ws, ref);
        if (!idx) {
            out.error = "unknown workspace member '" + ref + "'";
            return out;
        }
        const auto& m = ws->members[*idx];
        if (!m.valid) {
            out.error = "sibling member '" + m.name + "' is invalid" +
                        (m.error.empty() ? "" : " (" + m.error + ")");
            return out;
        }
        // Defensive re-check of the dev.1 "dependency must be static" rule.
        if (m.type != "static") {
            out.error = "sibling member '" + m.name + "' has type '" + m.type +
                        "' — only 'static' members can be workspace dependencies";
            return out;
        }

        auto inc = m.path / "include";
        if (::ezmk::common::file_exists(inc)) out.include_dirs.push_back(inc);

        fs::path member_build = config::effective_build_dir_for(m.path);
        std::string member_out = m.basename;
        try {
            member_out = config::project_output_name(
                config::parse_config(m.path / "ezmk.toml"));
        } catch (...) {
            // Fall back to the member directory basename.
        }
        fs::path lib = is_msvc ? member_build / (member_out + ".lib")
                               : member_build / ("lib" + member_out + ".a");
        if (::ezmk::common::file_exists(lib)) {
            if (is_msvc) {
                out.msvc_archives.push_back(lib);
            } else {
                out.link_dirs.push_back(lib.parent_path());
                out.link_names.push_back(member_out);
            }
        } else {
            out.missing.push_back(m.basename);
        }
    }
    return out;
}

// ===================================================================
// Build — public entry point
// ===================================================================


// 1.5.0-dev.3: automatic source package for static builds (build/run only).
// Guarded against pack → build recursion.
static void maybe_auto_pack(const config::EzConfig& cfg,
                            const ::ezmk::common::cli::BuildOptions& opts,
                            const fs::path& proj_root) {
    if (!opts.allow_auto_pack || opts.no_auto_pack) return;
    if (cfg.project.type != "static") return;
    if (!config::runtime_config().settings.auto_pack) return;
    static thread_local bool active = false;
    if (active) return;
    active = true;
    try {
        ::ezmk::common::cli::ProjectPackOptions pack_opts;
        pack_opts.verbose = opts.verbose;
        // 1.5.0-dev.5: leave format/output empty so [pack] / global defaults apply.
        pack_project(cfg, pack_opts, proj_root);
    } catch (const std::exception& e) {
        ::ezmk::common::warn(std::string("auto-pack failed: ") + e.what());
    }
    active = false;
}

fs::path build_project(const config::EzConfig& cfg, const ::ezmk::common::cli::BuildOptions& opts) {
    // Phase 1: Setup, config merge, package scan, pre-build hook
    auto st = prepare_build_state(cfg, opts);

    // 1.1.1: progress message lives here (not in prepare_build_state) so
    // compile-db reuse via prepare_compile_input() doesn't print it.
    ::ezmk::common::info(ezmk::common::i18n::I18nKey::building,
               {{"name", cfg.project.name},
                {"type", cfg.project.type},
                {"lang", cfg.project.language}});

    // Phase 2: Compile all sources
    auto objects = compile_phase(st, opts);

    // 1.4.9: profile-driven object archive — export after compiling, before
    // linking, so the objects survive a link failure.
    export_object_archive(cfg, st, objects);

    // Phase 3: Link
    auto output = link_phase(st, objects, opts, cfg);

    // 1.1.1: auto-generate compile_commands.json after a successful link.
    // Reuses the build-time state (make_compile_input) so the index matches
    // this build's flags/includes/profile entry-for-entry. Failure is
    // non-blocking (warning) — the build itself already succeeded.
    if (st.compile_cfg.compile_commands || opts.compile_commands) {
        try {
            auto cin = make_compile_input(st, opts);
            ::ezmk::common::build::generate_compile_db(cin, st.proj_root, {});
        } catch (const std::exception& e) {
            ::ezmk::common::warn(ezmk::common::i18n::I18nKey::compile_db_generate_failed,
                       {{"msg", e.what()}});
        }
    }

    // Post-build hook
    run_hook(cfg.hooks.post_build, st.proj_root, output, st.active_profile,
             ezmk::common::i18n::I18nKey::post_build_hook);

    maybe_auto_pack(cfg, opts, st.proj_root);
    return output;
}

// 1.1.1: Prepare a ::ezmk::common::build::CompileInput exactly as a real build would — include
// collection, profile merge, macro folding, package extra_includes. Shared by
// compile_commands.json generation (`ezmk utils cc` interception).
::ezmk::common::build::CompileInput prepare_compile_input(const config::EzConfig& cfg,
                                          const ::ezmk::common::cli::BuildOptions& opts) {
    auto st = prepare_build_state(cfg, opts);
    return make_compile_input(st, opts);
}

// 1.2.0-dev.11: single source of truth for built-artifact file names.
// Mirrors link_phase() exactly so install/pack never guess wrong:
//   static + MSVC → <name>.lib            (no "lib" prefix)
//   static + GCC  → lib<name>.a
//   shared + MSVC → <name>.dll + <name>_implib.lib
//   shared + Win  → lib<name>.dll
//   shared + Unix → lib<name>.so
//   exe   + WIN   → <name>.exe
//   exe   + Unix  → <name>
struct ProjectArtifacts {
    fs::path primary;      // executable / shared library / static archive
    fs::path import_lib;   // MSVC shared: <name>_implib.lib (empty otherwise)
};

ProjectArtifacts project_artifact_paths(const fs::path& build_dir,
                                        const std::string& name,
                                        const std::string& type,
                                        bool is_msvc) {
    ProjectArtifacts a;
    if (type == "executable") {
        a.primary = build_dir / name;
#ifdef EZMK_WIN
        a.primary += ".exe";
#endif
    } else if (type == "static") {
        a.primary = is_msvc ? build_dir / (name + ".lib")
                            : build_dir / ("lib" + name + ".a");
    } else if (type == "shared") {
        if (is_msvc) {
            a.primary = build_dir / (name + ".dll");
            a.import_lib = build_dir / (name + "_implib.lib");
        } else {
            std::string lib_name = "lib" + name;
#ifdef EZMK_WIN
            lib_name += ".dll";
#else
            lib_name += ".so";
#endif
            a.primary = build_dir / lib_name;
        }
    }
    return a;
}

// 1.1.0: install_project — copy build artifacts to install prefix
void install_project(const config::EzConfig& cfg,
                     const ::ezmk::common::cli::ProjectInstallOptions& opts,
                     const fs::path& proj_root) {
    auto& inst = cfg.install;

    // Resolve prefix (CLI override takes priority)
    fs::path prefix = opts.prefix.empty() ? fs::path(inst.prefix) : fs::path(opts.prefix);
    // 1.5.0: expand "~" for the CLI override too — config.toml already did, so
    // `--prefix ~/opt` used to create a literal "~" directory in the project.
    {
        std::string ps = prefix.string();
        if (ps == "~") {
            prefix = ::ezmk::common::get_home_dir();
        } else if (ps.size() > 1 && ps[0] == '~' && (ps[1] == '/' || ps[1] == '\\')) {
            prefix = ::ezmk::common::get_home_dir() / ps.substr(2);
        }
    }
    // 1.5.0-dev.10: relative install prefixes resolve against the project root.
    if (prefix.is_relative()) prefix = proj_root / prefix;

    // Resolve subdirectories
    auto bindir     = prefix / inst.bindir;
    auto libdir     = prefix / inst.libdir;
    auto includedir = prefix / inst.includedir;

    std::string name = cfg.project.name;
    std::string out_name = config::project_output_name(cfg);
    std::string type = cfg.project.type;
    fs::path build_dir = config::effective_build_dir(cfg, proj_root);

    // 1.5.0: --dry-run must not touch the filesystem (this used to leave
    // bin/lib/include/<name> behind under the install prefix).
    if (!opts.dry_run) {
        fs::create_directories(bindir);
        fs::create_directories(libdir);
        if (!opts.no_headers) fs::create_directories(includedir / name);
    }

    int files_copied = 0;
    size_t total_bytes = 0;

    auto copy_file = [&](const fs::path& src, const fs::path& dst) {
        if (!::ezmk::common::file_exists(src)) {
            ::ezmk::common::warn(std::string("artifact not found, skipping: ") + src.string());
            return;
        }
        if (opts.verbose) {
            ::ezmk::common::info(std::string("  ") + dst.string());
        }
        if (!opts.dry_run) {
            std::error_code ec;
            fs::copy_file(src, dst, fs::copy_options::overwrite_existing, ec);
            if (ec) {
                ::ezmk::common::warn(std::string("failed to copy: ") + src.string() + " → " + dst.string() + ": " + ec.message());
            } else {
                files_copied++;
                total_bytes += fs::file_size(dst, ec);
            }
        } else {
            files_copied++;
        }
    };

    // 1.2.0-dev.11: artifact names come from link_phase() via the shared
    // helper. The old hand-rolled lookups silently missed MSVC outputs
    // (static → <name>.lib, shared import lib → <name>_implib.lib) and
    // MinGW shared (lib<name>.dll).
    bool is_msvc = (::ezmk::common::build::detect_toolchain().family ==
                    ::ezmk::common::build::CompilerFamily::Msvc);
    auto arts = project_artifact_paths(build_dir, out_name, type, is_msvc);

    if (type == "executable") {
        copy_file(arts.primary, bindir / arts.primary.filename());
    } else if (type == "static") {
        copy_file(arts.primary, libdir / arts.primary.filename());
    } else if (type == "shared") {
        copy_file(arts.primary, bindir / arts.primary.filename());
        if (!arts.import_lib.empty()) {
            copy_file(arts.import_lib, libdir / arts.import_lib.filename());
        }
    }

    // Copy headers
    if (!opts.no_headers) {
        auto include_src = proj_root / "include";
        if (::ezmk::common::file_exists(include_src)) {
            auto include_dst = includedir / name;
            if (!opts.dry_run) fs::create_directories(include_dst);
            for (auto& entry : fs::recursive_directory_iterator(include_src)) {
                if (entry.is_regular_file()) {
                    auto rel = fs::relative(entry.path(), include_src);
                    auto dst = include_dst / rel;
                    if (!opts.dry_run) fs::create_directories(dst.parent_path());
                    copy_file(entry.path(), dst);
                }
            }
        }
    }

    // Summary
    std::string size_str;
    if (!opts.dry_run && total_bytes > 0) {
        if (total_bytes < 1024) size_str = ", " + std::to_string(total_bytes) + " B";
        else if (total_bytes < 1024 * 1024) size_str = ", " + std::to_string(total_bytes / 1024) + " KB";
        else size_str = ", " + std::to_string(total_bytes / (1024 * 1024)) + " MB";
    }
    std::string summary = ezmk::common::i18n::fmt(ezmk::common::i18n::I18nKey::install_summary,
        {{"name", name},
         {"version", cfg.project.version},
         {"prefix", prefix.string()},
         {"files", std::to_string(files_copied)},
         {"size", size_str}});
    // 1.5.0: make it explicit that nothing was written (the old dry-run printed
    // the normal "Installed ..." summary).
    if (opts.dry_run) summary += ezmk::common::i18n::get(ezmk::common::i18n::I18nKey::install_dry_run);
    ::ezmk::common::info(summary);
}

// 1.5.0-pre.1 (A-03): remove a pack staging tree on every exit path,
// including exceptions (the normal path also removes it explicitly).
struct PackStageGuard {
    fs::path path;
    ~PackStageGuard() {
        std::error_code ec;
        fs::remove_all(path, ec);
    }
};

// 1.2.5: copy a directory tree into the pack staging dir, pruning build
// residue (build/ .ezmk/ .git) and binary artifacts so they never leak into
// a source package.
static void copy_pack_source_dir(const fs::path& from, const fs::path& to,
                                 const std::string& build_dir_name,
                                 const std::vector<std::string>& extra_exclude) {
    std::error_code ec;
    fs::create_directories(to, ec);
    if (ec) {
        throw std::runtime_error("failed to create pack staging directory " +
                                 to.string() + " (" + ec.message() + ")");
    }
    std::set<std::string> prune_dirs = {"build", ".ezmk", ".git"};
    if (!build_dir_name.empty()) prune_dirs.insert(build_dir_name);
    static const std::set<std::string> prune_exts = {
        ".o", ".obj", ".a", ".lib", ".so", ".dylib", ".dll", ".exe",
        ".rsp", ".log",
        // 1.5.0: previous pack outputs (zip/tgz) and checksum sidecars must not
        // be swept into the next source package.
        ".zip", ".tgz", ".sha256"};
    auto excluded = [&](const std::string& filename,
                        const std::string& ext) {
        for (const auto& e : extra_exclude) {
            if (e == filename || (!ext.empty() && e == ext)) return true;
        }
        return false;
    };
    // 1.5.0-dev.12 (A-10): errors while walking the tree used to end the loop
    // silently, producing an incomplete package that still reported success.
    // Propagate every error, and never recurse into a directory symlink (it can
    // point outside the project, or form a loop).
    fs::directory_iterator it(from, ec);
    if (ec) {
        throw std::runtime_error("failed to read directory " + from.string() +
                                 " (" + ec.message() + ")");
    }
    for (; it != fs::directory_iterator(); it.increment(ec)) {
        if (ec) {
            throw std::runtime_error("failed to read directory " + from.string() +
                                     " (" + ec.message() + ")");
        }
        const fs::path& p = it->path();
        std::string name = p.filename().string();
        std::error_code sec;
        auto sym = it->symlink_status(sec);
        if (sec) {
            throw std::runtime_error("failed to stat " + p.string() + " (" +
                                     sec.message() + ")");
        }
        if (fs::is_symlink(sym) && it->is_directory(ec)) {
            ec.clear();
            continue;   // directory symlink: never followed, never packed
        }
        if (ec) {
            throw std::runtime_error("failed to stat " + p.string() + " (" +
                                     ec.message() + ")");
        }
        if (it->is_directory(ec)) {
            // 1.5.0-pre.1 (A-03): never recurse into a pack staging tree even
            // when src_dirs spans the project root / output dir.
            if (name.rfind(".ezmk-pack-", 0) == 0) continue;
            if (prune_dirs.count(name) || excluded(name, "")) continue;
            copy_pack_source_dir(p, to / name, build_dir_name, extra_exclude);
        } else if (it->is_regular_file(ec)) {
            if (name.size() > 7 &&
                name.compare(name.size() - 7, 7, ".tar.gz") == 0)
                continue;
            if (prune_exts.count(p.extension().string()) ||
                excluded(name, p.extension().string())) continue;
            fs::copy_file(p, to / name, fs::copy_options::overwrite_existing, ec);
            if (ec) {
                throw std::runtime_error("failed to copy " + p.string() +
                                         " (" + ec.message() + ")");
            }
        }
        if (ec) {
            throw std::runtime_error("failed to stat " + p.string() + " (" +
                                     ec.message() + ")");
        }
    }
}

std::string inject_precompiled_marker(const std::string& toml) {
    // 1.4.2 F-37: see build.hpp. The old splice inserted a bare "\n"-prefixed
    // fragment at the index of the next "\n[", which turned a CRLF project into
    // a mixed-EOL file and, when [project] was the last section, appended the
    // key without first ensuring a separating line ending.
    std::string out = toml;
    const std::string eol = toml.find("\r\n") != std::string::npos ? "\r\n" : "\n";
    const std::string marker =
        "precompiled = true  # added by ezmk project pack --precompiled — archive ships include/ + lib/ only";
    // 1.4.6 Q-07: locate the [project] header itself. The old splice inserted
    // before the first "\n[" after index 1, assuming [project] was the first
    // section — a leading comment or section put the marker at the document
    // root, where config parsing (project["precompiled"]) never sees it.
    size_t proj = std::string::npos;
    for (size_t pos = 0;;) {
        size_t p = toml.find("[project]", pos);
        if (p == std::string::npos) break;
        if (p == 0 || toml[p - 1] == '\n') { proj = p; break; }
        pos = p + 1;
    }
    if (proj == std::string::npos) {
        if (!out.empty() && out.back() != '\n') out += eol;
        out += marker + eol;
        return out;
    }
    // Insert at the END of the [project] block (before the next section header,
    // or at EOF when [project] is the last section) — the same placement the
    // original splice produced for a first-position [project].
    auto next_section = toml.find("\n[", proj + 1);
    if (next_section == std::string::npos) {
        if (!out.empty() && out.back() != '\n') out += eol;
        out += marker + eol;
    } else {
        out.insert(next_section + 1, marker + eol);
    }
    return out;
}

// 1.1.0-dev.2: pack_project — create a distributable .tar.gz from a project.
// 1.2.5: default output is a SOURCE package (src/ + include/ + ezmk.toml,
// platform-independent, compiled on the consumer side); --precompiled keeps
// the legacy prebuilt archive (include/ + lib/ + precompiled marker).
void pack_project(const config::EzConfig& cfg,
                  const ::ezmk::common::cli::ProjectPackOptions& opts,
                  const fs::path& proj_root) {
    std::string name = cfg.project.name;
    std::string version = cfg.project.version;
    const std::string out_name = config::project_output_name(cfg);
    const bool precompiled = opts.precompiled;  // 1.2.5

    // 1.2.5: the static-only restriction applies to --precompiled (a prebuilt
    // archive must ship a compiled static lib). The default source package is
    // platform-independent and accepts any project type — installed packages
    // are always compiled as static libs anyway (compile_package).
    if (precompiled && cfg.project.type != "static") {
        ::ezmk::common::fatal(ezmk::common::i18n::fmt(
            ezmk::common::i18n::I18nKey::pack_precompiled_requires_static,
            {{"type", cfg.project.type}}));
    }

    // 1.5.0-dev.5: resolve CLI > [pack] > [settings] defaults.
    const auto& settings = config::runtime_config().settings;
    std::string fmt = opts.format_explicit ? opts.format : std::string();
    if (fmt.empty()) fmt = cfg.pack.format;
    if (fmt.empty()) fmt = settings.pack_format;
    if (fmt.empty()) fmt = "tar.gz";
    if (fmt == "tgz") fmt = "tar.gz";
    if (fmt != "tar.gz" && fmt != "zip") {
        ::ezmk::common::fatal(ezmk::common::i18n::fmt(ezmk::common::i18n::I18nKey::pack_invalid_format,
                                    {{"format", fmt}}));
    }
    std::string output = opts.output_explicit ? opts.output_dir : std::string();
    if (output.empty()) output = cfg.pack.output_dir;
    if (output.empty()) output = settings.pack_output_dir;
    if (output.empty()) output = ".";
    fs::path output_dir = fs::absolute(output);

    std::string base = cfg.pack.name;
    if (base.empty()) base = settings.pack_name;
    if (base.empty()) base = name + "-" + version;
    if (base.empty() || base == "." || base == ".." ||
        fs::path(base).filename().string() != base) {
        ::ezmk::common::fatal(ezmk::common::i18n::fmt(ezmk::common::i18n::I18nKey::pack_invalid_name,
                                    {{"name", base}}));
    }
    // Step 1: Create staging directory. 1.5.0-dev.6 R-01: never remove a
    // user-visible path — stage under a unique temp root, then archive the
    // child named base (preserves the archive's top-level directory name).
    std::string archive_name = base + (fmt == "zip" ? ".zip" : ".tar.gz");
    std::string stage_name = base;
    const std::string nonce = std::to_string(
        std::chrono::steady_clock::now().time_since_epoch().count());
    fs::path stage_root = output_dir / (".ezmk-pack-" + nonce + "-" + base);
    fs::path stage_dir = stage_root / stage_name;
    PackStageGuard stage_guard{stage_root};

    ::ezmk::common::info(ezmk::common::i18n::fmt(ezmk::common::i18n::I18nKey::pack_collecting,
                                {{"name", name}, {"version", version}}));
    {
        // Unique temp root: safe to clear any residue from a crashed pack.
        std::error_code ec;
        fs::remove_all(stage_root, ec);
    }
    fs::create_directories(stage_dir);

    if (precompiled) {
        // ---- --precompiled: prebuilt archive (legacy default) ----
        // 1.2.0-dev.11: archive name comes from project_artifact_paths() — the
        // old "lib<name>.a then lib<name>.lib" probe missed MSVC static output
        // (<name>.lib, no "lib" prefix).
        bool is_msvc = (::ezmk::common::build::detect_toolchain().family ==
                        ::ezmk::common::build::CompilerFamily::Msvc);
        auto archive_path =
            project_artifact_paths(config::effective_build_dir(cfg, proj_root), out_name, cfg.project.type, is_msvc).primary;

        // 1.3.0-dev.5: always build first (incremental) so the precompiled
        // archive is packed from FRESH artifacts — the old existence-only gate
        // packed a stale lib<name>.a when sources changed. The post-build
        // artifact check stays: a build that fails to produce the archive must
        // not silently pack an outdated one.
        ::ezmk::common::info("building project before packing...");
        {
            ::ezmk::common::cli::BuildOptions build_opts;
            build_opts.jobs = 0; // auto-detect
            build_project(cfg, build_opts);
        }
        if (!::ezmk::common::file_exists(archive_path)) {
            ::ezmk::common::fatal("build did not produce " + archive_path.filename().string() +
                        " — cannot pack");
        }

        fs::create_directories(stage_dir / "lib");

        // include/
        auto include_src = proj_root / "include";
        if (::ezmk::common::file_exists(include_src)) {
            ::ezmk::common::copy_recursive(include_src, stage_dir / "include");
        }

        // lib/lib<name>.a
        auto lib_dst = stage_dir / "lib" / archive_path.filename();
        fs::copy_file(archive_path, lib_dst);

        // ezmk.toml — the packed artifact ships include/ + lib/ only (no src/),
        // so it IS a precompiled package. Mark it precompiled so install
        // validation accepts it (validate_pkg's "missing src/" check).
        //
        // 1.4.2 F-37: only inject the marker when the project does not already
        // declare it (a second `precompiled` key is a TOML duplicate-key error
        // on install). See inject_precompiled_marker() for the splice details.
        if (!cfg.project.precompiled) {
            std::string toml = inject_precompiled_marker(
                ::ezmk::common::file_read(proj_root / "ezmk.toml"));
            if (!::ezmk::common::file_write(stage_dir / "ezmk.toml", toml)) {
                ::ezmk::common::fatal("failed to write " +
                            (stage_dir / "ezmk.toml").string());
            }
        } else {
            std::error_code ec;
            fs::copy_file(proj_root / "ezmk.toml", stage_dir / "ezmk.toml",
                          fs::copy_options::overwrite_existing, ec);
            if (ec) {
                throw std::runtime_error("failed to copy ezmk.toml into package (" +
                                         ec.message() + ")");
            }
        }
    } else {
        // ---- 1.2.5: source package (default) — src_dirs + include/ + ezmk.toml ----
        // 1.5.0-dev.5: extra [pack].exclude / [settings].pack_exclude entries.
        std::vector<std::string> excludes = cfg.pack.exclude;
        for (const auto& e : settings.pack_exclude) excludes.push_back(e);
        for (auto& e : excludes) {
            while (!e.empty() && (e.back() == '/' || e.back() == '\\'))
                e.pop_back();
        }
        for (const auto& d : cfg.compile.src_dirs) {
            // 1.5.3: a glob entry contributes exactly its expanded source set
            // (preserving project-relative paths), not the whole subtree.
            if (::ezmk::common::has_glob_meta(d)) {
                auto hits = ::ezmk::common::expand_glob(proj_root, d);
                if (hits.empty()) {
                    ::ezmk::common::warn(std::string("source glob matched nothing, skipping: ") + d);
                    continue;
                }
                for (const auto& hit : hits) {
                    auto copy_one = [&](const fs::path& f) {
                        std::error_code rel_ec;
                        fs::path rel = fs::relative(f, proj_root, rel_ec);
                        if (rel_ec || rel.empty()) rel = f.filename();
                        fs::path dst = stage_dir / rel;
                        std::error_code ec;
                        fs::create_directories(dst.parent_path(), ec);
                        fs::copy_file(f, dst, fs::copy_options::overwrite_existing, ec);
                        if (ec) {
                            throw std::runtime_error(
                                "failed to copy glob source into package: " +
                                f.string() + " (" + ec.message() + ")");
                        }
                    };
                    if (hit.is_dir) {
                        for (const auto& f : ::ezmk::common::list_files(
                                 hit.path, {".c", ".cc", ".cpp", ".cxx"})) {
                            copy_one(f);
                        }
                    } else {
                        copy_one(hit.path);
                    }
                }
                continue;
            }
            fs::path src = d;
            if (src.is_relative()) src = proj_root / src;
            if (!::ezmk::common::file_exists(src)) {
                ::ezmk::common::warn(std::string("source directory not found, skipping: ") + d);
                continue;
            }
            // Keep the declared relative layout (e.g. src/ → stage/src/);
            // absolute src_dirs fall back to their basename.
            fs::path dest = d;
            if (!dest.is_relative()) dest = dest.filename();
            // 1.5.4 Q-07: a relative src_dirs entry such as "../../.ssh" kept its
            // ".." segments in the staging destination (stage_dir / dest), so
            // pack read files from outside the project and wrote them outside
            // stage_dir — the stage guard could not clean them up either. The
            // destination must stay inside stage_dir (absolute entries already
            // fall back to their basename above).
            if (!::ezmk::common::is_path_within(stage_dir / dest, stage_dir)) {
                ::ezmk::common::fatal("pack: [compile].src_dirs entry escapes the project: " + d);
            }
            // 1.5.0-pre.1 (A-03): src_dirs=["."] must copy the directory
            // CONTENTS into stage_dir; stage_dir/"." is always "already there"
            // and used to skip the whole source tree silently.
            const bool copy_contents = (dest == ".");
            if (!copy_contents && ::ezmk::common::file_exists(stage_dir / dest)) continue;
            copy_pack_source_dir(
                src, copy_contents ? stage_dir : stage_dir / dest,
                config::effective_build_dir(cfg, proj_root).filename().string(),
                excludes);
        }
        auto include_src = proj_root / "include";
        if (::ezmk::common::file_exists(include_src)) {
            copy_pack_source_dir(
                include_src, stage_dir / "include",
                config::effective_build_dir(cfg, proj_root).filename().string(),
                excludes);
        }

        // ezmk.toml as-is — no precompiled marker (the consumer compiles the
        // package for its own platform/toolchain).
        std::error_code ec;
        fs::copy_file(proj_root / "ezmk.toml", stage_dir / "ezmk.toml",
                      fs::copy_options::overwrite_existing, ec);
        if (ec) {
            throw std::runtime_error("failed to copy ezmk.toml into package (" +
                                     ec.message() + ")");
        }
    }

    // Step: Create archive
    fs::path output_archive = output_dir / archive_name;
    ::ezmk::common::info(ezmk::common::i18n::fmt(ezmk::common::i18n::I18nKey::pack_creating,
                                {{"file", archive_name}}));
    // 1.3.5: dispatch by format — same stage contents, different archiver.
    if (fmt == "zip") {
        ::ezmk::common::create_zip(stage_dir, output_archive);
    } else {
        ::ezmk::common::create_targz(stage_dir, output_archive);
    }

    // Step: SHA-256
    std::string sha = ::ezmk::common::sha256_file(output_archive);
    ::ezmk::common::info(ezmk::common::i18n::fmt(ezmk::common::i18n::I18nKey::pack_sha256,
                                {{"sha256", sha}}));

    // 1.3.5: .sha256 sidecar file ("<hash>  <filename>") — same format for
    // tar.gz and zip; pure add-on, does not affect existing consumers.
    ::ezmk::common::file_write(output_archive.string() + ".sha256",
                     sha + "  " + archive_name + "\n");

    // Step: Cleanup staging (best-effort — failure to remove a temp dir should
    // not fail the pack command)
    { std::error_code ec; fs::remove_all(stage_root, ec); }

    // Step: Verbose output — index.toml snippet
    if (opts.verbose) {
        ::ezmk::common::info_line("-- index.toml entry --");
        std::string entry = "[[packages]]\n"
                            "name = \"" + name + "\"\n"
                            "version = \"" + version + "\"\n"
                            "file = \"" + archive_name + "\"\n";
        if (precompiled) {  // platform-tagged artifact
            entry += "platform = \"" + ::ezmk::common::detect_platform_tag() + "\"\n";
        }
        entry += "sha256 = \"" + sha + "\"\n";
        ::ezmk::common::info_line(entry);
    }

    ::ezmk::common::info(ezmk::common::i18n::fmt(ezmk::common::i18n::I18nKey::pack_success,
                                {{"file", (output_dir / archive_name).string()}}));
}

// ===================================================================
// 1.1.0-dev.6: Test runner
// ===================================================================

namespace {

// Detect Catch2 availability. Returns the include path (empty if not found).
// Priority: 1) project-scope installed catch2 (from [depends])
//           2) include/vendor/catch2.hpp (single-header)
//           3) user/global-scope installed catch2
//           4) error (not found)
std::string detect_catch2(const fs::path& proj_root) {
    // 1. Check project-scope installed catch2 (from [depends] or manual install)
    fs::path proj_pkg = proj_root / ".ezmk/pkg/catch2";
    if (::ezmk::common::file_exists(proj_pkg)) {
        auto inc = proj_pkg / "include";
        if (::ezmk::common::file_exists(inc)) return inc.string();
    }

    // 2. Check for single-header in include/vendor/
    fs::path vendor_hpp = proj_root / "include/vendor/catch2.hpp";
    if (::ezmk::common::file_exists(vendor_hpp)) {
        return (proj_root / "include/vendor").string();
    }

    // 3. Check user/global scopes for installed catch2
    auto home = ::ezmk::common::get_home_dir();
#ifdef EZMK_WIN
    const char* appdata = std::getenv("LOCALAPPDATA");
    fs::path local_ezmk = appdata ? fs::path(appdata) / "ezmk" : home / "AppData/Local/ezmk";
    std::vector<fs::path> system_dirs = {
        home / ".ezmk/pkg/catch2",
        local_ezmk / "pkg/catch2",
    };
#else
    std::vector<fs::path> system_dirs = {
        home / ".ezmk/pkg/catch2",
        home / ".local/share/ezmk/pkg/catch2",
    };
#endif
    for (auto& scope : system_dirs) {
        if (::ezmk::common::file_exists(scope)) {
            auto inc = scope / "include";
            if (::ezmk::common::file_exists(inc)) return inc.string();
        }
    }

    // 4. Not found
    return {};
}

// Check if a test source file defines its own main() or CATCH_CONFIG_MAIN.
bool has_user_main(const fs::path& src_path) {
    auto content = ::ezmk::common::file_read(src_path);
    // Check for CATCH_CONFIG_MAIN
    if (content.find("CATCH_CONFIG_MAIN") != std::string::npos) return true;
    // Check for main() function definition (simple heuristic)
    if (content.find("int main(") != std::string::npos) return true;
    if (content.find("void main(") != std::string::npos) return true;
    return false;
}

// Collect test source files from test directories.
// 1.4.10: `recursive` is index-aligned with `test_dirs` (missing/short = flat);
// recursive entries dedup by project-root-relative path, flat entries keep the
// previous append-only behaviour.
std::vector<fs::path> collect_test_sources(
    const std::vector<std::string>& test_dirs,
    const std::vector<bool>& recursive,
    const fs::path& proj_root) {
    static const std::vector<std::string> kTestSourceExts = {".c", ".cc", ".cpp", ".cxx"};
    std::vector<fs::path> result;
    std::set<std::string> seen_paths;
    bool any_glob = false;
    // 1.4.11 Q4-14: dedup by project-root-relative path in BOTH modes so
    // duplicate/overlapping [test].dirs entries do not compile the same
    // test source twice (identical .o -> multiple definition).
    auto add_file = [&](const fs::path& f) {
        std::error_code ec;
        fs::path rel = fs::relative(f, proj_root, ec);
        std::string key = ec ? f.lexically_normal().string() : rel.generic_string();
        if (seen_paths.insert(key).second) result.push_back(f);
    };
    for (size_t i = 0; i < test_dirs.size(); ++i) {
        const std::string& d = test_dirs[i];
        const bool rec = i < recursive.size() && recursive[i];
        // 1.5.3/1.5.4 Q-04: glob entries reuse the src_dirs expander and prune
        // rules. Matched directories contribute their direct test sources
        // (the same semantics as a literal directory entry); matched source
        // files are taken as-is. Non-source file hits are ignored.
        if (::ezmk::common::has_glob_meta(d)) {
            any_glob = true;
            auto hits = ::ezmk::common::expand_glob(proj_root, d);
            if (hits.empty()) {
                ::ezmk::common::warn(std::string("test glob matched nothing, skipping: ") + d);
                continue;
            }
            for (const auto& hit : hits) {
                if (hit.is_dir) {
                    for (auto& f : ::ezmk::common::list_files(hit.path, kTestSourceExts)) {
                        add_file(f);
                    }
                    continue;
                }
                std::string ext = hit.path.extension().string();
                if (std::find(kTestSourceExts.begin(), kTestSourceExts.end(), ext) ==
                    kTestSourceExts.end()) {
                    continue;
                }
                add_file(hit.path);
            }
            continue;
        }
        fs::path dir = d;
        if (dir.is_relative()) dir = proj_root / dir;
        if (!::ezmk::common::file_exists(dir)) {
            ::ezmk::common::warn(std::string("test directory not found, skipping: ") + d);
            continue;
        }
        auto files = rec ? ::ezmk::common::list_files_recursive(dir, kTestSourceExts)
                         : ::ezmk::common::list_files(dir, kTestSourceExts);
        for (auto& f : files) add_file(f);
    }
    if (any_glob) std::sort(result.begin(), result.end());
    return result;
}

// 1.2.0-dev.11: removed dead code — Catch2TestResult / parse_catch2_xml
// (~130 lines) had no callers anywhere; the runner parses console output.

} // anonymous namespace

// ===================================================================
// 1.3.2: minimal JUnit XML emitter for the EZMK built-in test framework
// (declared in build.hpp for unit tests)
// ===================================================================

// <testsuites> → one <testsuite> per test file → one <testcase>; failures and
// timeouts get <failure>, compile/link failures get <error> (distinct JUnit
// semantics). stdout/stderr bodies are truncated (坑 5) and fully XML-escaped
// (坑 2). Written atomically (temp → rename, the cache/record.json convention).
void emit_ezmk_junit(const fs::path& out_path,
                     const std::vector<EzmkTestRecord>& records,
                     double total_time) {
    auto xml_escape = [](const std::string& s) {
        std::string r;
        r.reserve(s.size() + 8);
        for (char c : s) {
            switch (c) {
                case '&': r += "&amp;"; break;
                case '<': r += "&lt;"; break;
                case '>': r += "&gt;"; break;
                case '"': r += "&quot;"; break;
                case '\'': r += "&apos;"; break;
                default:  r += c;
            }
        }
        return r;
    };
    auto truncate = [](const std::string& s) {
        constexpr size_t kMax = 4096;
        if (s.size() <= kMax) return s;
        return s.substr(0, kMax) + "\n...[truncated]";
    };
    auto is_fail = [](EzmkTestRecord::Status st) {
        return st == EzmkTestRecord::Status::Fail ||
               st == EzmkTestRecord::Status::Timeout;
    };
    auto is_error = [](EzmkTestRecord::Status st) {
        return st == EzmkTestRecord::Status::CompileFail ||
               st == EzmkTestRecord::Status::LinkFail;
    };

    int n_fail = 0, n_error = 0;
    for (const auto& r : records) {
        if (is_fail(r.status)) n_fail++;
        if (is_error(r.status)) n_error++;
    }

    std::ostringstream xml;
    xml << "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n";
    xml << "<testsuites tests=\"" << records.size()
        << "\" failures=\"" << n_fail
        << "\" errors=\"" << n_error
        << "\" time=\"" << std::fixed << std::setprecision(3) << total_time << "\">\n";
    for (const auto& r : records) {
        std::string name = xml_escape(r.fname);
        xml << "  <testsuite name=\"" << name << "\" tests=\"1\""
            << " failures=\"" << (is_fail(r.status) ? 1 : 0)
            << "\" errors=\"" << (is_error(r.status) ? 1 : 0)
            << "\" time=\"" << std::fixed << std::setprecision(3) << r.elapsed << "\">\n";
        xml << "    <testcase name=\"" << name << "\" classname=\"ezmk.test\""
            << " time=\"" << std::fixed << std::setprecision(3) << r.elapsed << "\">\n";
        if (is_fail(r.status)) {
            std::string msg = r.status == EzmkTestRecord::Status::Timeout
                ? "test timed out (30s)" : "test failed";
            std::string body;
            if (!r.out.empty()) body += "stdout:\n" + truncate(r.out) + "\n";
            if (!r.err.empty()) body += "stderr:\n" + truncate(r.err) + "\n";
            if (body.empty()) body = msg;
            xml << "      <failure message=\"" << xml_escape(msg) << "\">"
                << xml_escape(body) << "</failure>\n";
        } else if (is_error(r.status)) {
            std::string msg = r.status == EzmkTestRecord::Status::CompileFail
                ? "compilation failed" : "linking failed";
            std::string body = truncate(r.err.empty() ? r.out : r.err);
            if (body.empty()) body = msg;
            xml << "      <error message=\"" << xml_escape(msg) << "\">"
                << xml_escape(body) << "</error>\n";
        }
        xml << "    </testcase>\n";
        xml << "  </testsuite>\n";
    }
    xml << "</testsuites>\n";

    // Atomic write: temp → rename.
    fs::path tmp = out_path;
    tmp += ".tmp";
    ::ezmk::common::file_write(tmp, xml.str());
    ::ezmk::common::atomic_rename(tmp, out_path);
    ::ezmk::common::info("  report written: " + out_path.string());
}

// ===================================================================
// 1.3.6: test-runner mechanical split — the former ~550-line run_tests
// monolith is decomposed into a thin dispatcher (prologue + framework
// dispatch) plus one runner per framework. PURE MOVES: no behavior,
// variable-name or message changes (verified via `git diff -w` + the full
// regression, incl. the report/filter/cache/failure-gate cases).
// ===================================================================

namespace {

// Shared state assembled by run_tests' prologue and consumed by both runners.
struct TestRunContext {
    fs::path proj_root;
    fs::path build_dir;
    fs::path cache_dir;
    ::ezmk::common::build::CompileInput cin;
    config::LinkSection test_link;
    std::vector<fs::path> project_objs;
    // 1.4.2 F-11: archives of the project's dependency packages — the test link
    // must include them exactly like a real build does.
    std::vector<fs::path> pkg_archives;
    std::vector<fs::path> test_sources;
    std::string test_filter;
    bool verbose = false;
    std::string report_fmt;
    fs::path report_path;
    bool is_msvc = false;
    // 1.4.7 M-03: MSVC child environment (empty for MinGW), reused by the
    // compile/link/run subprocesses.
    std::map<std::string, std::string> msvc_env;
    ::ezmk::defines::LanguageInfo lang_info;
    // 1.5.0-dev.12 (A-08): configured link driver (empty = detected compiler).
    fs::path linker;
    int test_timeout = 30;  // 1.5.0-dev.5: seconds (0 = no timeout)
    int catch2_timeout = 0; // 1.5.0-dev.6 R-03: 0 = legacy no-timeout
};

// ---- Catch2 framework runner (moved verbatim from run_tests) ----
static void run_catch2_tests(TestRunContext& ctx) {
    // ---- Catch2 Mode ----
    ::ezmk::common::info("Running tests (Catch2)...");

    // Detect Catch2
    std::string catch2_inc = detect_catch2(ctx.proj_root);
    if (catch2_inc.empty()) {
        ::ezmk::common::fatal(ezmk::common::i18n::I18nKey::test_catch2_missing);
    }
    ::ezmk::common::info(std::string("  Catch2 include: ") + catch2_inc);
    // 1.5.0: the detected include root must reach the compile command. It used
    // to be logged only, so single-header (include/vendor/catch2.hpp) and
    // user/global-scope Catch2 failed to compile unless a project package
    // happened to contribute the same -I.
    {
        fs::path inc(catch2_inc);
        if (std::find(ctx.cin.extra_includes.begin(),
                      ctx.cin.extra_includes.end(), inc) ==
            ctx.cin.extra_includes.end()) {
            ctx.cin.extra_includes.push_back(inc);
        }
    }

    // Check if any test file has user-defined main
    bool user_has_main = false;
    for (auto& ts : ctx.test_sources) {
        if (has_user_main(ts)) {
            user_has_main = true;
            break;
        }
    }

    // Generate test_main.cpp if needed
    fs::path test_main_cpp;
    if (!user_has_main) {
        test_main_cpp = ctx.cache_dir / "test_main.cpp";
        std::string main_content;
        // Use appropriate include depending on Catch2 version
        fs::path vendor_hpp = ctx.proj_root / "include/vendor/catch2.hpp";
        if (::ezmk::common::file_exists(vendor_hpp)) {
            // Single-header Catch2 (v2 style): CATCH_CONFIG_MAIN still generates main
            main_content += "#define CATCH_CONFIG_MAIN\n";
            main_content += "#include \"catch2.hpp\"\n";
        } else {
            // Multi-header Catch2 v3: CATCH_CONFIG_MAIN removed → explicit main + Session().run()
            main_content += "#include <catch2/catch_session.hpp>\n";
            main_content += "int main(int argc, char* argv[]) {\n";
            main_content += "    return Catch::Session().run(argc, argv);\n";
            main_content += "}\n";
        }
        // Only write if content changed (avoid unnecessary recompilation)
        bool write_needed = true;
        if (::ezmk::common::file_exists(test_main_cpp)) {
            auto existing = ::ezmk::common::file_read(test_main_cpp);
            if (existing == main_content) write_needed = false;
        }
        if (write_needed) {
            ::ezmk::common::file_write(test_main_cpp, main_content);
        }
    }

    // 1.2.0-dev.11: compile test sources + test_main.cpp through the shared
    // compile_sources — build_compile_args + join_shell_args (S4 escaping),
    // translate_compile_flags (MSVC), dependency-package includes, caching.
    ctx.cin.sources = ctx.test_sources;
    if (!user_has_main && !test_main_cpp.empty()) ctx.cin.sources.push_back(test_main_cpp);
    fs::path test_record_path = ctx.cache_dir / "obj_test" / ".test_cache.json";
    auto test_record = ::ezmk::common::build::load_record(test_record_path);
    validate_test_cache_signature(test_record, ctx.cin);
    auto comp_result = ::ezmk::common::build::compile_sources(ctx.cin, test_record);
    ::ezmk::common::build::save_record(test_record, test_record_path);
    if (comp_result.cache_hits > 0 || comp_result.cache_misses > 0) {
        ::ezmk::common::info("    " + std::to_string(comp_result.cache_hits) + " cached, " +
                   std::to_string(comp_result.cache_misses) + " compiled");
    }
    std::vector<fs::path> test_objs = comp_result.objects;

    // Link test_runner via the shared link helpers (escaping + MSVC
    // translation), with project objects + test objects + the Catch2 lib.
    fs::path runner = ctx.build_dir / "test_runner";
#ifdef EZMK_WIN
    runner += ".exe";
#endif
    std::vector<fs::path> objs = ctx.project_objs;
    objs.insert(objs.end(), test_objs.begin(), test_objs.end());

    // Link against Catch2 library (from project/user/global scope)
    std::vector<fs::path> archives;
    {
        fs::path catch2_lib;
        // Try to find libcatch2.a in known locations
        std::vector<fs::path> search_paths = {
            ctx.proj_root / ".ezmk/pkg/catch2/build",
        };
        auto home = ::ezmk::common::get_home_dir();
#ifdef EZMK_WIN
        const char* appdata = std::getenv("LOCALAPPDATA");
        fs::path local_ezmk = appdata ? fs::path(appdata) / "ezmk" : home / "AppData/Local/ezmk";
        search_paths.push_back(local_ezmk / "pkg/catch2/build");
#endif
        search_paths.push_back(home / ".ezmk/pkg/catch2/build");
        search_paths.push_back(home / ".local/share/ezmk/pkg/catch2/build");

        for (auto& dir : search_paths) {
            auto lib = dir / "libcatch2.a";
            if (::ezmk::common::file_exists(lib)) {
                catch2_lib = lib;
                break;
            }
        }
        if (!catch2_lib.empty()) {
            archives.push_back(catch2_lib);
        }
    }
    // 1.4.2 F-11: dependency package archives (same set the build link uses).
    archives.insert(archives.end(), ctx.pkg_archives.begin(), ctx.pkg_archives.end());

    // 1.3.0-dev.2: response-file fallback for the test-runner link too.
    auto jc = ctx.is_msvc
        ? make_msvc_exe_cmd(objs, archives, runner, ctx.test_link, ctx.cache_dir)
        : make_gcc_link_cmd(objs, archives, runner, ctx.test_link, ctx.lang_info,
                            ctx.cache_dir, false, ctx.linker);
    RspGuard rsp_guard{jc.rsp_file};
    std::string link_cmd = jc.cmd;
    if (ctx.verbose) ::ezmk::common::info("  " + link_cmd);
    ::ezmk::common::RunOptions link_opts;
    ::ezmk::common::merge_env(link_opts, ctx.msvc_env);
    auto link_res = ::ezmk::common::run_command(link_cmd, link_opts);
    if (link_res.exit_code != 0) {
        ::ezmk::common::error("test link failed");
        if (!link_res.err.empty()) ::ezmk::common::error(link_res.err);
        ::ezmk::common::fatal("build failed");
    }

    // Run test_runner. No `-s`: with it, every passing CHECK prints its own
    // "PASSED" line, which text parsing trivially confuses with a test case.
    // We rely on Catch2's exit code (non-zero on any failure) plus the
    // case-level summary line instead.
    // 1.4.11 Q4-03: platform-correct quoting (raw double quotes broke on
    // Windows CreateProcess and embedded quotes/metacharacters on POSIX).
    std::string test_cmd = ::ezmk::common::quote_cli_arg(runner.string());
    if (!ctx.test_filter.empty()) {
        // 1.2.0-dev.11: escape the filter — it is user input interpolated
        // into a shell command on POSIX (1.1.3 S4 class of injection).
        test_cmd += " \"" + ::ezmk::common::escape_shell_arg(ctx.test_filter) + "\"";
    }
    // 1.3.2: --report — transparently forward to Catch2's own reporter
    // machinery (`-r <fmt>::out=<file>`). The console reporter stays
    // default, so the summary-text parsing below is untouched (坑 1).
    if (!ctx.report_fmt.empty()) {
        // 1.4.6 Q-08: escape the reporter name like the path (it is user input
        // interpolated into a shell command on POSIX).
        test_cmd += " -r \"" + ::ezmk::common::escape_shell_arg(ctx.report_fmt) + "\"::out=\"" +
                    ::ezmk::common::escape_shell_arg(ctx.report_path.string()) + "\"";
    }
    ::ezmk::common::RunOptions test_opts;
    test_opts.timeout_sec = ctx.catch2_timeout;
    ::ezmk::common::merge_env(test_opts, ctx.msvc_env);
    auto test_res = ::ezmk::common::run_command(test_cmd, test_opts);

    // Parse the case-level summary from Catch2 console output. Two shapes:
    //   - failures present: "test cases: M | X passed | Y failed"
    //       (zero-count segments are omitted, e.g. "1 | 1 failed")
    //   - all passed:       "All tests passed (A assertions in M test cases)"
    // If neither parses (reporter format changed), fall back to the exit
    // code for the gate — the counts just become less precise.
    int total_cases = 0;
    int passed_cases = 0;
    int failed_cases = 0;
    bool summary_found = false;

    auto to_int = [](const std::string& s) -> int {
        auto start = s.find_first_of("0123456789");
        if (start == std::string::npos) return -1;
        auto end = s.find_first_not_of("0123456789", start);
        try { return std::stoi(s.substr(start, end - start)); }
        catch (...) { return -1; }
    };

    std::string combined_out = test_res.out + "\n" + test_res.err;
    std::istringstream output_stream(combined_out);
    std::string line;
    while (std::getline(output_stream, line)) {
        // "test cases: M | X passed | Y failed" — authoritative case counts.
        auto tc_pos = line.find("test cases:");
        if (tc_pos != std::string::npos) {
            std::string rest = line.substr(tc_pos + 11);
            std::vector<std::string> segs;
            std::string seg;
            std::istringstream seg_stream(rest);
            while (std::getline(seg_stream, seg, '|')) segs.push_back(seg);
            int m = segs.empty() ? -1 : to_int(segs[0]);
            if (m >= 0) {
                total_cases = m;
                passed_cases = 0;
                failed_cases = 0;
                for (size_t i = 1; i < segs.size(); ++i) {
                    if (segs[i].find("passed") != std::string::npos) {
                        int x = to_int(segs[i]);
                        if (x >= 0) passed_cases = x;
                    } else if (segs[i].find("failed") != std::string::npos) {
                        int y = to_int(segs[i]);
                        if (y >= 0) failed_cases = y;
                    }
                }
                summary_found = true;
            }
            break;
        }
    }

    if (!summary_found) {
        // "All tests passed (A assertions in M test cases)"
        auto at_pos = combined_out.find("All tests passed");
        if (at_pos != std::string::npos) {
            auto in_pos = combined_out.find(" in ", at_pos);
            if (in_pos != std::string::npos) {
                int m = to_int(combined_out.substr(in_pos + 4));
                if (m >= 0) {
                    total_cases = m;
                    passed_cases = m;
                    failed_cases = 0;
                    summary_found = true;
                }
            }
        }
    }

    if (!summary_found) {
        // Format changed — only the exit code is reliable.
        failed_cases = test_res.exit_code != 0 ? 1 : 0;
        passed_cases = 0;
        total_cases = passed_cases + failed_cases;
    }

    // Print results
    ::ezmk::common::info(std::string("  cases: ") + std::to_string(total_cases) +
               " | passed: " + std::to_string(passed_cases) +
               " | failed: " + std::to_string(failed_cases));

    // Print failure details from output
    if ((failed_cases > 0 || test_res.exit_code != 0) && !test_res.out.empty()) {
        std::istringstream full(test_res.out);
        while (std::getline(full, line)) {
            if (line.find("FAILED") != std::string::npos ||
                line.find("REQUIRE") != std::string::npos ||
                line.find("CHECK") != std::string::npos ||
                line.find("with expansion") != std::string::npos) {
                ::ezmk::common::error("    " + line);
            }
        }
    }

    ::ezmk::common::info(ezmk::common::i18n::fmt(ezmk::common::i18n::I18nKey::test_summary,
                {{"total", std::to_string(total_cases)},
                 {"passed", std::to_string(passed_cases)},
                 {"failed", std::to_string(failed_cases)}}));

    if (failed_cases > 0 || test_res.exit_code != 0) {
        ::ezmk::common::fatal(ezmk::common::i18n::I18nKey::test_failed);
    }
}

// ---- EZMK built-in framework runner (moved verbatim from run_tests) ----
static void run_ezmk_tests(TestRunContext& ctx) {
    // ---- ezmk Built-in Framework Mode ----
    ::ezmk::common::info("Running tests (ezmk)...");

    int passed = 0, failed = 0, timed_out = 0;
    double total_time = 0.0;
    // 1.2.0-dev.11: shared test compile cache (per-test entries accumulate)
    fs::path test_record_path = ctx.cache_dir / "obj_test" / ".test_cache.json";
    auto test_record = ::ezmk::common::build::load_record(test_record_path);
    validate_test_cache_signature(test_record, ctx.cin);
    // 1.3.2: per-file records for the JUnit report (emitted after the loop).
    std::vector<EzmkTestRecord> records;

    for (auto& ts : ctx.test_sources) {
        auto test_start = std::chrono::steady_clock::now();

        // Filter by filename if --filter specified
        if (!ctx.test_filter.empty()) {
            auto fname = ts.filename().string();
            // Simple glob: * matches any, ? matches single
            // For MVP, do substring match
            if (fname.find(ctx.test_filter) == std::string::npos) {
                if (ctx.verbose) {
                    ::ezmk::common::info(std::string("  [SKIP] ") + fname + " (filtered)");
                }
                continue;
            }
        }

        // 1.2.0-dev.11: compile to an object via the shared compile input
        // (build_compile_args + join_shell_args + MSVC translation + package
        // includes + caching). compile_sources throws on failure after
        // printing the error — keep the per-test isolation.
        fs::path test_obj;
        try {
            ctx.cin.sources = {ts};
            auto comp_result = ::ezmk::common::build::compile_sources(ctx.cin, test_record);
            test_obj = comp_result.objects.front();
        } catch (const ezmk::defines::fatal_error&) {
            ::ezmk::common::error(std::string("  compilation failed: ") + ts.filename().string());
            failed++;
            records.push_back({ts.filename().string(), 0.0,
                               EzmkTestRecord::Status::CompileFail, {}, {}});
            continue;
        }

        // Link the test executable via the shared link helpers (escaping +
        // MSVC translation), then run it.
        auto test_exe = ctx.build_dir / ("test_" + ts.stem().string());
#ifdef EZMK_WIN
        test_exe += ".exe";
#endif
        std::vector<fs::path> objs = ctx.project_objs;
        objs.push_back(test_obj);
        // 1.3.0-dev.2: response-file fallback for the per-test link.
        // 1.4.2 F-11: dependency package archives are linked here too.
        auto jc = ctx.is_msvc
            ? make_msvc_exe_cmd(objs, ctx.pkg_archives, test_exe, ctx.test_link,
                                ctx.cache_dir)
            : make_gcc_link_cmd(objs, ctx.pkg_archives, test_exe, ctx.test_link,
                            ctx.lang_info, ctx.cache_dir, false, ctx.linker);
        RspGuard rsp_guard{jc.rsp_file};
        std::string comp_cmd = jc.cmd;

        if (ctx.verbose) ::ezmk::common::info("  " + comp_cmd);
        ::ezmk::common::RunOptions link_opts;
        ::ezmk::common::merge_env(link_opts, ctx.msvc_env);
        auto comp_res = ::ezmk::common::run_command(comp_cmd, link_opts);
        if (comp_res.exit_code != 0) {
            ::ezmk::common::error(std::string("  link failed: ") + ts.filename().string());
            if (!comp_res.err.empty()) ::ezmk::common::error(comp_res.err);
            failed++;
            records.push_back({ts.filename().string(), 0.0,
                               EzmkTestRecord::Status::LinkFail, {}, comp_res.err});
            continue;
        }

        // Run test with a 30s timeout — a hung test must not block the
        // whole suite indefinitely.
        ::ezmk::common::RunOptions run_opts;
        run_opts.timeout_sec = ctx.test_timeout;
        ::ezmk::common::merge_env(run_opts, ctx.msvc_env);
        // 1.4.11 Q4-03: platform-correct quoting.
        auto run_res = ::ezmk::common::run_command(::ezmk::common::quote_cli_arg(test_exe.string()), run_opts);
        auto elapsed = std::chrono::duration<double>(
            std::chrono::steady_clock::now() - test_start).count();
        total_time += elapsed;

        auto fname = ts.filename().string();
        if (run_res.timed_out) {
            ::ezmk::common::error("  [TIMEOUT] " + fname + "  (exceeded " +
                        std::to_string(ctx.test_timeout) + "s)");
            timed_out++;
            records.push_back({fname, elapsed, EzmkTestRecord::Status::Timeout,
                               run_res.out, run_res.err});
        } else if (run_res.exit_code == 0) {
            ::ezmk::common::info("  [PASS] " + fname + "  (" +
                       std::to_string(static_cast<int>(elapsed * 1000)) + "ms)");
            if (ctx.verbose && !run_res.out.empty()) {
                ::ezmk::common::info("    stdout: " + run_res.out);
            }
            passed++;
            records.push_back({fname, elapsed, EzmkTestRecord::Status::Pass,
                               ctx.verbose ? run_res.out : "", ""});
        } else {
            ::ezmk::common::error("  [FAIL] " + fname + "  (" +
                      std::to_string(static_cast<int>(elapsed * 1000)) + "ms)");
            if (!run_res.out.empty()) {
                ::ezmk::common::info("    stdout: " + run_res.out);
            }
            if (!run_res.err.empty()) {
                ::ezmk::common::error("    stderr: " + run_res.err);
            }
            failed++;
            records.push_back({fname, elapsed, EzmkTestRecord::Status::Fail,
                               run_res.out, run_res.err});
        }
    }
    ::ezmk::common::build::save_record(test_record, test_record_path);

    // 1.3.2: machine-readable report — EZMK framework only emits junit
    // (其他格式显式提示用 Catch2 框架，坑 3)。Report is written BEFORE the
    // failure gate so CI sees the failures in the file.
    if (!ctx.report_fmt.empty()) {
        if (ctx.report_fmt != "junit") {
            ::ezmk::common::fatal(ezmk::common::i18n::fmt(
                ezmk::common::i18n::I18nKey::test_report_not_supported,
                {{"fmt", ctx.report_fmt}}));
        }
        emit_ezmk_junit(ctx.report_path, records, total_time);
    }

    int total = passed + failed + timed_out;
    // Fold timeouts into the failed bucket for the summary so the numbers
    // add up (each [TIMEOUT] line already flags the individual case).
    ::ezmk::common::info(ezmk::common::i18n::fmt(ezmk::common::i18n::I18nKey::test_summary,
                {{"total", std::to_string(total)},
                 {"passed", std::to_string(passed)},
                 {"failed", std::to_string(failed + timed_out)}}));

    if (failed > 0 || timed_out > 0) {
        ::ezmk::common::fatal(ezmk::common::i18n::I18nKey::test_failed);
    }
}

} // anonymous namespace

void run_tests(const config::EzConfig& cfg,
               const std::string& test_framework_override,
               const std::string& test_filter,
               bool verbose,
               const std::string& test_profile_override,
               const std::string& test_report) {
    // 1.2.0-dev.7: located project root (upward search); CWD fallback
    fs::path proj_root = ::ezmk::common::locate_project_root(fs::current_path()).value_or(fs::current_path());
    fs::path build_dir = config::effective_build_dir(cfg, proj_root);
    fs::path cache_dir = proj_root / ".ezmk/cache";

    // 1.3.2: --report <fmt>[:<path>] — split once here, used by both
    // frameworks. Default path: <proj_root>/.ezmk/test-results/<fmt>.xml
    // ("junit" → junit.xml per the design doc); a relative path resolves
    // against proj_root for predictable CI behavior.
    std::string report_fmt;
    fs::path report_path;
    if (!test_report.empty()) {
        auto colon = test_report.find(':');
        report_fmt = colon == std::string::npos ? test_report : test_report.substr(0, colon);
        std::string path_part = colon == std::string::npos ? "" : test_report.substr(colon + 1);
        if (path_part.empty()) {
            // 1.5.0-dev.5: [test].report_dir > [settings].test_report_dir.
            std::string dir_cfg = cfg.test.report_dir;
            if (dir_cfg.empty()) {
                dir_cfg = config::runtime_config().settings.test_report_dir;
            }
            fs::path report_dir = proj_root / ".ezmk" / "test-results";
            if (!dir_cfg.empty()) {
                fs::path d(dir_cfg);
                report_dir = d.is_relative() ? proj_root / d : d;
            }
            report_path = report_dir / (report_fmt + ".xml");
        } else {
            fs::path p(path_part);
            report_path = p.is_relative() ? proj_root / p : p;
        }
        fs::create_directories(report_path.parent_path());
    }

    // 1.2.0-dev.12: [test].flags is deprecated (removed in 2.0.0). Warn at the
    // point of use — not at parse time, since parse_config also runs for every
    // dependency package.
    if (!cfg.test.flags.empty()) {
        ::ezmk::common::warn(ezmk::common::i18n::I18nKey::test_flags_deprecated);
    }

    // 1.2.0-dev.12: resolve the active profile (CLI --profile > [test].default_profile)
    // through the shared apply_profile() helper — same semantics as a build.
    auto applied = apply_profile(cfg, test_profile_override, cfg.test.default_profile);

    // Determine framework (CLI override takes priority).
    // 1.4.2 F-06: normalize BOTH paths here (single entry point for dispatch) —
    // the config default used to reach this comparison un-normalized.
    std::string framework = test_framework_override.empty()
        ? config::normalize_lang(cfg.test.framework)
        : config::normalize_lang(test_framework_override);

    // 1.3.0-dev.5: always build first (incremental) so tests run against FRESH
    // artifacts. The old existence-only gate (check_built) silently ran tests
    // against stale .o files when sources changed but the old artifact
    // remained — the classic stale-artifact trap. Incremental caching keeps a
    // fresh build near zero-cost (one "building" line + a cache hit).
    // utils projects have no compiled artifact and building them is
    // meaningless — skipped, exactly like the old gate returned "built" for
    // them.
    if (cfg.project.type != "utils") {
        ::ezmk::common::info("building project before tests...");
        ::ezmk::common::cli::BuildOptions build_opts;
        build_opts.jobs = 0; // auto-detect
        try {
            build_project(cfg, build_opts);
        } catch (const std::exception& e) {
            ::ezmk::common::fatal(std::string("project build failed, cannot run tests: ") + e.what());
        }
    }

    // Collect test sources
    auto test_sources = collect_test_sources(cfg.test.dirs, cfg.test.dirs_recursive,
                                              proj_root);
    if (test_sources.empty()) {
        ::ezmk::common::fatal(ezmk::common::i18n::I18nKey::test_no_sources);
    }

    // 1.2.0-dev.11: derive project objects from the project's own sources —
    // matches compile_one_source's obj naming (obj_dir / rel(src, proj_root)
    // + .o/.obj), so nested src_dirs are included. The previous top-level scan
    // of .ezmk/temp missed "src/main.cpp" → the test runner linked with no
    // project objects at all.
    std::vector<fs::path> project_objs;
    auto lang_info = config::parse_language(cfg.project.language);
    auto tc = ::ezmk::common::build::detect_toolchain();
    bool is_msvc = (tc.family == ::ezmk::common::build::CompilerFamily::Msvc);
    if (!is_msvc) {
        // Respect $CXX/$CC overrides like the main build does.
        lang_info.detected_compiler = detect_compiler(
            lang_info.compiler == "g++" ? "C++" : "C");
    }
    if (cfg.project.type != "utils") {  // utils projects produce no objects
        try {
            auto proj_sources = collect_sources(cfg.compile.src_dirs, cfg.compile.src_dirs_recursive, proj_root,
                                                cfg.project.type);
            fs::path temp_dir = proj_root / ".ezmk/temp";
            for (auto& s : proj_sources) {
                // 1.5.0: reuse the build's object naming (a.c -> a.c.o); the
                // old replace_extension dropped every .c/.cc/.cxx object, so
                // tests of C projects linked without their own symbols.
                fs::path obj = ::ezmk::common::build::object_path_for(
                    temp_dir, proj_root, s, is_msvc ? ".obj" : ".o");
                // The test runner provides main(): skip any source whose stem
                // is "main" (covers main.cpp/main.c/main.cc).
                if (s.stem() == "main") continue;
                if (::ezmk::common::file_exists(obj)) project_objs.push_back(obj);
            }
        } catch (const std::exception& e) {
            // 1.5.0-dev.12 (A-18): a silent catch here dropped EVERY project
            // object from the test link, producing confusing undefined
            // references. Keep the degraded behavior but surface the reason.
            ::ezmk::common::warn(std::string("could not collect project objects for tests: ") +
                       e.what());
        } catch (...) {
            ::ezmk::common::warn("could not collect project objects for tests (unknown error)");
        }
    }

    // 1.2.0-dev.11: dependency package include dirs — same as the build path
    // (shared package_include_dirs helper with prepare_build_state).
    // 1.4.2 F-11: also collect the packages' link inputs (archives, link flags,
    // link dirs, system targets) so the test link matches a real build.
    std::vector<fs::path> pkg_includes;
    std::vector<fs::path> pkg_archives;
    std::vector<std::string> pkg_link_flags;
    std::vector<std::string> pkg_link_dirs;
    std::vector<std::string> pkg_system_targets;
    {
        fs::path pkg_dir = proj_root / ".ezmk/pkg";
        if (::ezmk::common::file_exists(pkg_dir)) {
            // 1.5.0: sort the package dirs like prepare_build_state does —
            // filesystem order made test include precedence and static-library
            // link order non-deterministic (and differ from a real build).
            std::vector<fs::path> pkg_entries;
            for (auto& entry : fs::directory_iterator(pkg_dir)) {
                if (entry.is_directory()) pkg_entries.push_back(entry.path());
            }
            std::sort(pkg_entries.begin(), pkg_entries.end());
            for (auto& pkg_path : pkg_entries) {
                auto pkg_toml = pkg_path / "ezmk.toml";
                if (::ezmk::common::file_exists(pkg_toml)) {
                    try {
                        auto pkg_cfg = config::parse_config(pkg_toml);
                        auto incs = package_include_dirs(pkg_path, pkg_cfg);
                        pkg_includes.insert(pkg_includes.end(), incs.begin(), incs.end());
                        for (auto& f : pkg_cfg.link.flags) pkg_link_flags.push_back(f);
                        for (auto& d : pkg_cfg.link.link_dirs) pkg_link_dirs.push_back(d);
                        for (auto& t : pkg_cfg.link.targets) pkg_system_targets.push_back(t);
                    } catch (...) { /* skip broken package configs */ }
                } else {
                    auto pkg_include = pkg_path / "include";
                    if (::ezmk::common::file_exists(pkg_include)) pkg_includes.push_back(pkg_include);
                }
                // Archives are config-independent (mirrors prepare_build_state).
                auto archives = collect_package_archives(pkg_path, is_msvc);
                pkg_archives.insert(pkg_archives.end(), archives.begin(), archives.end());
            }
        }
    }

    // 1.2.0-dev.11: test compilation goes through the same single source of
    // truth as the main build — ::ezmk::common::build::CompileInput → build_compile_args →
    // join_shell_args. This restores the 1.1.3 S4 shell-escaping on the test
    // path, applies ::ezmk::common::build::translate_compile_flags for MSVC, injects
    // dependency-package includes, and (via compile_sources) enables caching.
    ::ezmk::common::build::CompileInput cin;
    cin.proj_root = proj_root;
    cin.compile = applied.compile;
    {
        // Fold effective flags exactly like prepare_build_state: ezmk_macros →
        // flags → macros (build_compile_args consumes only `flags`).
        std::vector<std::string> eff;
        if (cin.compile.ezmk_macros) {
            auto em = generate_ezmk_macros(cfg);
            eff.insert(eff.end(), em.begin(), em.end());
        }
        eff.insert(eff.end(), cin.compile.flags.begin(), cin.compile.flags.end());
        auto macro_flags = macros_to_flags(cin.compile.macros);
        eff.insert(eff.end(), macro_flags.begin(), macro_flags.end());
        // DEPRECATED [test].flags (1.2.0-dev.12, still honored until 2.0.0)
        for (auto& f : cfg.test.flags) eff.push_back(f);
        cin.compile.flags = std::move(eff);
    }
    cin.lang = lang_info;
    cin.tc = tc;
    cin.stdlib = cfg.project.stdlib;
    cin.use_pic = false;
    cin.disable_cache = !config::runtime_config().settings.use_cache;
    cin.verbose = verbose;
    cin.obj_dir = cache_dir / "obj_test";
    cin.dep_dir = cache_dir / "obj_test";
    cin.cache_obj_dir = cin.obj_dir;
    cin.extra_includes = std::move(pkg_includes);
    // 1.2.0-dev.12 / 1.5.3: test-only include dirs (resolved against the
    // project root; glob entries expanded).
    {
        auto test_includes = ::ezmk::common::expand_include_dirs(proj_root,
                                                       cfg.test.include_dirs);
        cin.extra_includes.insert(cin.extra_includes.end(),
                                  test_includes.begin(), test_includes.end());
    }
    // Merged link config: profile-merged link + test-only link targets.
    config::LinkSection test_link = applied.link;
    for (auto& t : cfg.test.link_targets) test_link.targets.push_back(t);
    // 1.4.2 F-11: dependency package link inputs (same set the build merges in
    // link_phase) — without them a test referencing a package symbol failed to
    // link even though the project built fine.
    for (auto& f : pkg_link_flags) test_link.flags.push_back(f);
    for (auto& d : pkg_link_dirs) test_link.link_dirs.push_back(d);
    for (auto& t : pkg_system_targets) test_link.targets.push_back(t);
    // 1.4.2 F-12: resolve project-root-relative link paths when ezmk test is
    // invoked from a subdirectory (no-op at the project root).
    if (!::ezmk::common::cwd_is(proj_root)) {
        test_link.link_dirs = ::ezmk::common::resolve_relative_paths(test_link.link_dirs, proj_root);
        test_link.flags = ::ezmk::common::resolve_relative_path_flags(test_link.flags, proj_root);
    }

    // Ensure cache dirs exist
    fs::create_directories(cache_dir / "obj_test");
    fs::create_directories(build_dir);

    // 1.3.6: assemble the runner context and dispatch (mechanical split).
    // 1.4.2 F-10: plain member assignments (C++20 designated initializers are a
    // GCC extension under -std=c++17 and warned on every build).
    TestRunContext ctx;
    ctx.proj_root = proj_root;
    ctx.build_dir = build_dir;
    ctx.cache_dir = cache_dir;
    ctx.cin = std::move(cin);
    ctx.test_link = std::move(test_link);
    ctx.pkg_archives = std::move(pkg_archives);
    ctx.project_objs = std::move(project_objs);
    ctx.test_sources = std::move(test_sources);
    ctx.test_filter = test_filter;
    ctx.verbose = verbose;
    ctx.report_fmt = std::move(report_fmt);
    ctx.report_path = std::move(report_path);
    ctx.is_msvc = is_msvc;
    // 1.4.7 M-03: cached vcvars environment (empty unless the toolchain is MSVC).
    ctx.msvc_env = ::ezmk::common::build::msvc_env(::ezmk::common::build::detect_toolchain());
    ctx.lang_info = std::move(lang_info);
    // 1.5.0-dev.12 (A-08): the configured link driver (validated by
    // detect_toolchain); empty keeps the detected compiler.
    ctx.linker = config::runtime_config().settings.linker.empty()
                     ? fs::path{}
                     : ::ezmk::common::build::detect_toolchain().linker;
    // 1.5.0-dev.5: [test].timeout > [settings].test_timeout (0 = no timeout).
    // 1.5.0-dev.6 R-03: Catch2 had no timeout before dev.5, so keep it at 0
    // unless the user explicitly configured one (project or global).
    const auto& rt_settings = config::runtime_config().settings;
    const bool timeout_configured =
        cfg.test.timeout >= 0 || rt_settings.has_test_timeout;
    ctx.test_timeout = cfg.test.timeout >= 0
                           ? cfg.test.timeout
                           : (rt_settings.has_test_timeout
                                  ? rt_settings.test_timeout
                                  : 30);
    if (ctx.test_timeout < 0) ctx.test_timeout = 30;
    ctx.catch2_timeout = timeout_configured ? ctx.test_timeout : 0;


    if (framework == "CATCH2") {
        run_catch2_tests(ctx);
    } else if (framework == "EZMK") {
        run_ezmk_tests(ctx);
    } else {
        ::ezmk::common::fatal(std::string("unknown test framework: '") + framework +
                    "'. Supported: catch2, ezmk");
    }
}
} // namespace ezmk::common::build