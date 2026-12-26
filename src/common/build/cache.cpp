#include "ezmk/common/build/cache.hpp"
#include "ezmk/common/crypto.hpp"
#include "ezmk/common/build/lockfile.hpp"
#include "ezmk/common/util.hpp"
#include "ezmk/common/build/toolchain.hpp"
#include "nlohmann_json.hpp"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <ctime>
#include <set>
#include <sstream>
#include <stdexcept>

namespace ezmk::common::build {

// 1.1.3 C5: 对象文件后缀常量（消除散落魔法串）
constexpr const char* kObjExt        = ".o";      // GCC/Clang
constexpr const char* kObjExtMsvc    = ".obj";    // MSVC
constexpr const char* kTempObjSuffix     = ".tmp.o";   // GCC/Clang 中间对象
constexpr const char* kTempObjSuffixMsvc = ".tmp.obj"; // MSVC 中间对象

// 1.4.2 F-37: highest record.json schema version this build understands
// (v2 = 1.1.0 added compiler_version + deterministic). Newer records are
// rejected wholesale in load_record() instead of being partially trusted.
constexpr int kCacheRecordVersion = 2;

// ===================================================================
// Helpers
// ===================================================================

bool has_diagnostic_warning(const std::string& output) {
    std::string lower;
    lower.reserve(output.size());
    for (char c : output) {
        lower += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return lower.find("warning:") != std::string::npos ||
           lower.find("warning c") != std::string::npos ||
           lower.find("warning lnk") != std::string::npos;
}

bool same_dependency_paths(const std::vector<DepEntry>& old_deps,
                            const std::vector<DepEntry>& new_deps) {
    if (old_deps.size() != new_deps.size()) return false;
    std::set<std::string> old_paths, new_paths;
    for (auto& d : old_deps) old_paths.insert(d.path);
    for (auto& d : new_deps) new_paths.insert(d.path);
    return old_paths == new_paths;
}

std::string iso_time() {
    // 1.4.2 F-37: thread-safe (was std::localtime + std::strftime on the shared
    // static std::tm; -jN cache writes could race on it).
    return ::ezmk::common::iso_time_now();
}

// 1.4.0-pre.1: fs::relative 在跨盘符（Windows，如绝对 src_dir 在 D:\、项目根在
// C:\）时返回空路径，空串缓存键会让不同源文件在 record.files 上碰撞（对象覆盖、
// 增量构建结果错误）——空则回退为绝对路径（绝对路径天然唯一）。error_code 重载
// 同时消除抛异常风险（-jN 下在 worker 线程调用，抛异常会崩线程）。只用于生成
// 缓存键 / 记录相对路径的场合。
static fs::path safe_relative(const fs::path& p, const fs::path& root) {
    std::error_code ec;
    auto r = fs::relative(p, root, ec);
    if (ec || r.empty()) return p;
    return r;
}

static std::string record_to_json(const CacheRecord& rec) {
    nlohmann::json j;
    j["version"] = rec.version;
    j["compiler"] = rec.compiler;
    j["compiler_version"] = rec.compiler_version;              // 1.1.0
    j["compile_options_signature"] = rec.compile_options_signature;
    j["deterministic"] = rec.deterministic;                    // 1.1.0

    auto& files = j["files"] = nlohmann::json::object();
    for (auto& [key, fe] : rec.files) {
        auto& f = files[key] = nlohmann::json::object();
        f["source_hash"] = fe.source_hash;
        f["object_file"] = fe.object_file;
        f["compiler"] = fe.compiler;
        f["compile_opts"] = fe.compile_opts;
        auto& deps = f["dependencies"] = nlohmann::json::array();
        for (auto& d : fe.dependencies) {
            deps.push_back({{"path", d.path}, {"hash", d.hash}});
        }
        f["last_build_time"] = fe.last_build_time;
    }

    return j.dump(2); // pretty-print with 2-space indent
}

static CacheRecord json_to_record(std::string_view json) {
    auto j = nlohmann::json::parse(json);
    CacheRecord rec;
    rec.version = j.value("version", 1);
    rec.compiler = j.value("compiler", "");
    rec.compiler_version = j.value("compiler_version", "");    // 1.1.0
    rec.compile_options_signature = j.value("compile_options_signature", "");
    rec.deterministic = j.value("deterministic", false);       // 1.1.0

    if (j.contains("files")) {
        for (auto& [fname, fj] : j["files"].items()) {
            FileEntry fe;
            fe.source_hash = fj.value("source_hash", "");
            fe.object_file = fj.value("object_file", "");
            fe.compiler = fj.value("compiler", "");
            for (auto& opt : fj["compile_opts"]) {
                fe.compile_opts.push_back(opt.get<std::string>());
            }
            for (auto& dep : fj["dependencies"]) {
                fe.dependencies.push_back({
                    dep.value("path", ""),
                    dep.value("hash", "")
                });
            }
            fe.last_build_time = fj.value("last_build_time", "");
            rec.files[std::string(fname)] = std::move(fe);
        }
    }
    return rec;
}

// ===================================================================
// Cache operations
// ===================================================================

static fs::path cache_dir() {
    // 1.2.0-dev.7: cache lives under the located project root (upward search);
    // falls back to CWD when no ezmk.toml is found (unchanged behavior).
    auto root = ::ezmk::common::locate_project_root(fs::current_path());
    return (root.value_or(fs::current_path())) / ".ezmk/cache";
}

static fs::path record_path() {
    return cache_dir() / "record.json";
}

std::vector<DepEntry> parse_depfile_and_hash(const fs::path& depfile) {
    std::vector<DepEntry> deps;

    if (!::ezmk::common::file_exists(depfile)) return deps;

    std::string content = ::ezmk::common::file_read(depfile);
    if (content.empty()) return deps;

    // Normalize CRLF → LF: only skip \r when followed by \n
    // This preserves bare \r characters that are not line endings.
    {
        std::string normalized;
        normalized.reserve(content.size());
        for (size_t i = 0; i < content.size(); ++i) {
            if (content[i] == '\r' && i + 1 < content.size() && content[i + 1] == '\n') {
                normalized += '\n';
                ++i; // skip the \n
            } else {
                normalized += content[i];
            }
        }
        content = std::move(normalized);
    }

    // Join continuation lines: remove "\\\n"
    std::string joined;
    joined.reserve(content.size());
    for (size_t i = 0; i < content.size(); ++i) {
        if (content[i] == '\\' && i + 1 < content.size() && content[i + 1] == '\n') {
            ++i; // skip backslash+newline
            continue;
        }
        joined += content[i];
    }

    // 1.2.0-dev.11: split on whitespace honoring GCC's depfile escaping — a
    // path with spaces is written "C:\My\ Project\..." where "\ " is an escaped
    // space. The previous plain split cut the token at the escaped space, so
    // the header's real path was never hashed and changes went undetected.
    std::vector<std::string> tokens;
    std::string curr;
    for (size_t i = 0; i < joined.size(); ++i) {
        char c = joined[i];
        if (c == '\\' && i + 1 < joined.size()) {
            char next = joined[i + 1];
            if (next == ' ' || next == '\t' || next == '\n') {
                // Backslash-escaped whitespace → decode to the literal char.
                curr += next;
                ++i;
                continue;
            }
            // Windows path separator (or any other backslash) stays literal.
            curr += c;
            continue;
        }
        if (c == ' ' || c == '\t' || c == '\n') {
            if (!curr.empty()) {
                tokens.push_back(curr);
                curr.clear();
            }
        } else {
            curr += c;
        }
    }
    if (!curr.empty()) tokens.push_back(curr);

    // First token is the target (ends with ':'), rest are dependency paths
    for (size_t i = 0; i < tokens.size(); ++i) {
        auto& tok = tokens[i];
        // Target: ends with ':' (could be the first token or have colon at end)
        if (!tok.empty() && tok.back() == ':') continue;
        // Skip empty or lone backslash artifacts
        if (tok.empty() || tok == "\\") continue;

        DepEntry dep;
        dep.path = tok;
        dep.hash = ::ezmk::common::sha256_file(fs::path(tok));
        deps.push_back(std::move(dep));
    }

    return deps;
}

std::string compile_options_signature(const config::CompileSection& compile) {
    return compile_options_signature(compile, {}, "", "", false, {});
}

std::string compile_options_signature(const config::CompileSection& compile,
                                      const std::vector<fs::path>& extra_includes,
                                      std::string_view std_flag,
                                      std::string_view stdlib,
                                      bool use_pic,
                                      const fs::path& project_root) {
    std::string combined;
    // Language standard flag (e.g. "-std=c++17")
    if (!std_flag.empty()) {
        combined += std_flag;
        combined += ' ';
    }
    // Compile flags (merged macros, -D flags, etc.)
    for (auto& f : compile.flags) {
        combined += f;
        combined += ' ';
    }
    // Include dirs. 1.5.3: glob entries fold in their expanded directories so a
    // changed match set invalidates the cache; literal entries keep the raw
    // string (the historical signature).
    for (auto& d : compile.include_dirs) {
        if (!project_root.empty() && ::ezmk::common::has_glob_meta(d)) {
            for (const auto& hit : ::ezmk::common::expand_glob(project_root, d)) {
                if (!hit.is_dir) continue;
                combined += "-I";
                combined += hit.path.lexically_normal().generic_string();
                combined += ' ';
            }
            continue;
        }
        combined += "-I";
        combined += d;
        combined += ' ';
    }
    // Extra includes (dependency packages)
    for (auto& inc : extra_includes) {
        combined += "-I";
        combined += inc.string();
        combined += ' ';
    }
    // MSVC-specific flags (0.2.1+) — changing these should invalidate cache
    for (auto& f : compile.msvc_flags) {
        combined += f;
        combined += ' ';
    }
    // 1.1.0: deterministic flag — toggling triggers full rebuild
    if (compile.deterministic) {
        combined += "deterministic=1 ";
    }
    // 1.2.0-dev.11: the RESOLVED SOURCE_DATE_EPOCH is injected into the child
    // environment and embedded in the object's timestamps/build-id — a change
    // (config, env, git HEAD time) must invalidate cached objects even though
    // the command line itself does not change.
    if (compile.source_date_epoch > 0) {
        combined += "sde=";
        combined += std::to_string(compile.source_date_epoch);
        combined += ' ';
    }
    // 1.1.2 C2: stdlib and use_pic both change the emitted command
    // (build_compile_args injects -stdlib=... and -fPIC) — without them here,
    // switching [project].stdlib or type static↔shared reused stale objects.
    if (!stdlib.empty()) {
        combined += "stdlib=";
        combined += stdlib;
        combined += ' ';
    }
    if (use_pic) {
        combined += "pic=1 ";
    }
    // 1.5.0-pre.1 (A-02): object naming changed for non-.cpp sources; fold a
    // salt into the signature so a pre-fix record rebuilds once.
    combined += "objnaming=2 ";
    return ::ezmk::common::sha256(combined);
}

std::optional<fs::path> check_cache(const fs::path& src_file,
                                    const config::CompileSection& compile,
                                    const CacheRecord& record) {
    return check_cache(src_file, compile, record, fs::current_path(), {}, "", "", false);
}

std::optional<fs::path> check_cache(const fs::path& src_file,
                                    const config::CompileSection& compile,
                                    const CacheRecord& record,
                                    const fs::path& proj_root) {
    return check_cache(src_file, compile, record, proj_root, {}, "", "", false);
}

std::optional<fs::path> check_cache(const fs::path& src_file,
                                    const config::CompileSection& compile,
                                    const CacheRecord& record,
                                    const fs::path& proj_root,
                                    const std::vector<fs::path>& extra_includes,
                                    std::string_view std_flag,
                                    std::string_view stdlib,
                                    bool use_pic) {
    // 1.4.0-pre.1: rel_src 是 record.files 的缓存键——跨盘符空路径会让不同源
    // 文件键碰撞；safe_relative 空则回退绝对路径（唯一）。
    auto rel_src = safe_relative(src_file, proj_root).generic_string();

    auto it = record.files.find(rel_src);
    if (it == record.files.end()) return std::nullopt;

    auto& entry = it->second;

    // 1. Source hash
    std::string cur_hash = ::ezmk::common::sha256_file(src_file);
    if (cur_hash != entry.source_hash) return std::nullopt;

    // 2. Compile options signature (extra_includes + std_flag + stdlib + use_pic)
    auto cur_sig = compile_options_signature(compile, extra_includes, std_flag,
                                             stdlib, use_pic, proj_root);
    // 1.1.0: deterministic build — lockfile hash is part of the signature.
    // Must mirror build.cpp's save side exactly, or every build is a cache
    // miss (the saved signature carries the lock hash, the check doesn't).
    if (record.deterministic) {
        // 1.4.5: same resolution as the save side (build.cpp) — the cache
        // signature must hash the lockfile that is actually in effect, not a
        // hard-coded name, or the two sides can never match after migration.
        auto lock_path = ::ezmk::common::build::active_path(proj_root);
        if (::ezmk::common::file_exists(lock_path)) {
            cur_sig += ":" + ::ezmk::common::sha256_file(lock_path);
        }
    }
    if (cur_sig != record.compile_options_signature) return std::nullopt;

    // 3. Headers: re-hash each stored header path with current content
    for (auto& dep : entry.dependencies) {
        fs::path dep_path(dep.path);
        if (dep_path.is_relative()) dep_path = proj_root / dep_path;
        std::string cur_hdr_hash = ::ezmk::common::sha256_file(dep_path);
        if (cur_hdr_hash != dep.hash) return std::nullopt;
    }

    // All checks passed — cache hit
    return proj_root / entry.object_file;
}

CacheRecord load_record() {
    return load_record(record_path());
}

CacheRecord load_record(const fs::path& json_path) {
    if (!::ezmk::common::file_exists(json_path)) return CacheRecord{};

    std::string json = ::ezmk::common::file_read(json_path);
    if (json.empty()) return CacheRecord{};

    try {
        // 1.4.2 F-37: record version gate. A record written by a NEWER ezmk can
        // carry fields this build does not know how to invalidate on (e.g. a new
        // dependency class), so reading it partially could skip a rebuild.
        // Downgrades are exactly when that happens, and silently trusting the
        // old fields is worse than one full rebuild.
        {
            auto j = nlohmann::json::parse(json);
            if (j.is_object()) {
                int ver = j.value("version", 1);
                if (ver > kCacheRecordVersion) {
                    ::ezmk::common::warn(ezmk::common::i18n::fmt(ezmk::common::i18n::I18nKey::cache_record_newer,
                                               {{"version", std::to_string(ver)},
                                                {"supported", std::to_string(kCacheRecordVersion)}}));
                    return CacheRecord{};
                }
            }
        }
        return json_to_record(json);
    } catch (const std::exception& e) {
        ::ezmk::common::warn(std::string("cache corrupted, rebuilding: ") + e.what());
        return CacheRecord{};
    }
}

void save_record(const CacheRecord& record) {
    fs::create_directories(cache_dir());
    save_record(record, record_path());
}

void save_record(const CacheRecord& record, const fs::path& json_path) {
    fs::create_directories(json_path.parent_path());

    std::string json = record_to_json(record);

    auto tmp = json_path;
    tmp += ".tmp";
    if (!::ezmk::common::file_write(tmp, json)) {
        // 1.4.0-dev.5: a failed cache write must be surfaced — silently
        // dropping it made the next build recompile everything AND left
        // record.json stale (build still reported success).
        ::ezmk::common::warn("failed to write cache record to " + tmp.string() +
                   " — incremental cache will not persist");
        return;
    }
    std::error_code ec;
    fs::rename(tmp, json_path, ec);
    if (ec) {
        if (!::ezmk::common::file_write(json_path, json)) {
            ::ezmk::common::warn("failed to write cache record to " + json_path.string() +
                       " — incremental cache will not persist");
        }
        // 1.4.11 Q4-08: the rename fallback must not leave the temp file behind.
        std::error_code rm_ec;
        fs::remove(tmp, rm_ec);
    }
}

void clear_cache() {
    ::ezmk::common::remove_all(cache_dir());
}

// ===================================================================
// 1.1.1: Single-source compile command construction (single source of truth)
//
// build_compile_args() returns the UNESCAPED compile args for one source
// file. The build path (compile_one_source) joins them via join_shell_args()
// and runs the compiler; compile_db reuses the same args for
// compile_commands.json — so the index can never drift from the real build.
// ===================================================================

// 1.1.3 C1: 解析 SOURCE_DATE_EPOCH。优先级：config 值 > 环境变量（非数字警告并按 0
// 处理，不抛异常）。在 -jN 下于 worker 线程调用，旧的裸 stoull 遇非数字 SDE 抛异常
// 直接崩线程。
uint64_t resolve_source_date_epoch(const config::CompileSection& compile) {
    if (compile.deterministic && compile.source_date_epoch > 0) {
        return compile.source_date_epoch;
    }
    if (!compile.deterministic) return 0;
    const char* env_sde = std::getenv("SOURCE_DATE_EPOCH");
    if (env_sde && env_sde[0]) {
        try {
            return std::stoull(env_sde);
        } catch (...) {
            ::ezmk::common::warn("invalid SOURCE_DATE_EPOCH: " + std::string(env_sde));
            return 0;
        }
    }
    return 0;
}

// 1.2.0-dev.9: 自编译 -I 构造 — [def_inc (proj_root/include)] + [compile].include_dirs
// 解析结果的保序去重（首次出现顺序保留，lexically_normal 判重）。当 include_dirs 含
// 默认 "include" 时与 def_inc 重复，去重后 compile_commands.json 输出更干净，
// 编译器语义不变。extra_includes（依赖包注入）不参与去重。
static std::vector<fs::path> resolve_compile_include_paths(const CompileInput& in) {
    std::vector<fs::path> result;
    std::set<std::string> seen;
    auto add = [&](const fs::path& p) {
        std::string key = p.lexically_normal().string();
        if (seen.insert(key).second) result.push_back(p);
    };
    auto def_inc = in.proj_root / "include";
    if (::ezmk::common::file_exists(def_inc)) add(def_inc);
    // 1.5.3: expand glob include_dirs; literal entries keep their old
    // resolution and order. Missing/glob-file hits warn + skip.
    for (auto& resolved : ::ezmk::common::expand_include_dirs(in.proj_root,
                                                    in.compile.include_dirs)) {
        add(resolved);
    }
    return result;
}

std::vector<std::string> build_compile_args(const CompileInput& in,
                                            const fs::path& src,
                                            const fs::path& obj) {
    std::vector<std::string> args;
    bool is_msvc = (in.tc.family == ::ezmk::common::build::CompilerFamily::Msvc);
    // 1.4.2 F-12: relative path-carrying flags (-I/-isystem/-include, MSVC
    // /I) are resolved against the project root when the build is invoked from
    // a subdirectory. At the project root the flags are left byte-identical, so
    // existing command lines (and cache signatures) do not change.
    const bool resolve_flags = !::ezmk::common::cwd_is(in.proj_root);
    const std::vector<std::string> effective_flags =
        resolve_flags ? ::ezmk::common::resolve_relative_path_flags(in.compile.flags, in.proj_root)
                      : in.compile.flags;
    const std::vector<std::string> effective_msvc_flags =
        resolve_flags ? ::ezmk::common::resolve_relative_path_flags(in.compile.msvc_flags, in.proj_root)
                      : in.compile.msvc_flags;
    // 1.4.0-pre.1: rel 用于 dep 文件路径（in.dep_dir / rel）——跨盘符空路径会让
    // 所有跨盘符源文件写到同一 .d 文件（依赖数据串扰）；safe_relative 回退绝对路径。
    auto rel = safe_relative(src, in.proj_root);

    if (is_msvc) {
        // 1.4.7 M-03: absolute cl.exe (CreateProcess does not search the child
        // vcvars PATH); falls back to the bare name if resolution failed.
        args.push_back(in.tc.cxx_compiler.empty() ? std::string("cl.exe")
                                                  : in.tc.cxx_compiler.string());
        args.push_back("/c");
        // 1.1.0: deterministic build flags
        if (in.compile.deterministic) {
            args.push_back("/Brepro");
        }
        auto translated = ::ezmk::common::build::translate_compile_flags(
            std::vector<std::string>{in.lang.std_flag}, ::ezmk::common::build::CompilerFamily::Msvc);
        if (!translated.translated.empty()) {
            args.push_back(translated.translated[0]);
        }
        auto flag_trans = ::ezmk::common::build::translate_compile_flags(
            effective_flags, ::ezmk::common::build::CompilerFamily::Msvc);
        for (auto& f : flag_trans.translated) args.push_back(f);
        for (auto& f : flag_trans.unrecognized) {
            if (in.verbose) {
                ::ezmk::common::warn(std::string("unrecognized GCC flag in MSVC mode: ") + f);
            }
        }
        // 1.4.2 F-21: downgraded-but-translated flags (e.g. GNU dialects).
        for (auto& f : flag_trans.warnings) {
            ::ezmk::common::warn(std::string("MSVC has no GNU dialect — using the closest "
                                   "standard switch for: ") + f);
        }
        for (auto& f : effective_msvc_flags) args.push_back(f);
        // 1.5.0-dev.12 (MSVC verification): /Zi writes a program database. With
        // parallel compilation every cl.exe defaulted to the SAME .pdb, so a
        // project with many sources died with C1041 ("cannot open program
        // database") / C1090. Give each object its own /Fd path.
        {
            auto wants_pdb = [](const std::string& f) {
                if (f.size() < 3 || f[0] != '/') return false;
                std::string low = f.substr(0, 3);
                for (char& c : low) {
                    c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
                }
                return low == "/zi";
            };
            bool needs_pdb = false;
            for (const auto& f : flag_trans.translated) {
                if (wants_pdb(f)) { needs_pdb = true; break; }
            }
            if (!needs_pdb) {
                for (const auto& f : effective_msvc_flags) {
                    if (wants_pdb(f)) { needs_pdb = true; break; }
                }
            }
            if (needs_pdb) {
                args.push_back("/Fd" + obj.string() + ".pdb");
            }
        }
        args.push_back("/utf-8");
        args.push_back("/MD");
        // 1.2.0-dev.9: def_inc + include_dirs 保序去重
        for (auto& inc : resolve_compile_include_paths(in)) args.push_back("/I" + inc.string());
        for (auto& inc : in.extra_includes) args.push_back("/I" + inc.string());
        args.push_back("/Fo" + obj.string());
        args.push_back("/showIncludes");
        args.push_back(src.string());
    } else {
        std::string compiler = in.lang.detected_compiler.empty()
            ? in.lang.compiler : in.lang.detected_compiler;
        args.push_back(compiler);
        args.push_back(in.lang.std_flag);
        // 1.1.0-dev.4: inject stdlib flags (e.g., -stdlib=libc++)
        if (!in.stdlib.empty()) {
            auto stdlib_flags = ::ezmk::common::build::get_stdlib_flags(in.stdlib, in.tc.family);
            for (auto& sf : stdlib_flags) args.push_back(sf);
        }
        args.push_back("-c");
        // 1.1.0: deterministic build flags
        if (in.compile.deterministic) {
            args.push_back("-ffile-prefix-map=" + in.proj_root.string() + "=.");
            args.push_back("-frandom-seed=" + src.filename().string());
        }
        for (auto& f : effective_flags) args.push_back(f);
        if (in.use_pic) args.push_back("-fPIC");
        // 1.2.0-dev.9: def_inc + include_dirs 保序去重
        for (auto& inc : resolve_compile_include_paths(in)) args.push_back("-I" + inc.string());
        for (auto& inc : in.extra_includes) args.push_back("-I" + inc.string());
        fs::path dep = in.dep_dir / rel;
        // 1.5.0-pre.1 (A-02): mirror object naming so .d files cannot collide.
        if (const std::string sd = src.extension().string();
            !sd.empty() && sd != ".cpp") {
            dep += sd;
        }
        dep.replace_extension(".d");
        args.push_back("-MMD");
        args.push_back("-MF");
        args.push_back(dep.string());
        args.push_back(src.string());
        args.push_back("-o");
        args.push_back(obj.string());
    }

    return args;
}

std::string join_shell_args(const std::vector<std::string>& args) {
    std::string r;
#ifdef EZMK_WIN
    // 1.5.0-pre.1 (A-04): run_command goes straight to CreateProcessW on
    // Windows — POSIX shell escaping would inject literal backslashes into
    // paths containing $, backticks, UNC or \\?\\.
    for (size_t i = 0; i < args.size(); ++i) {
        if (i > 0) r += ' ';
        r += ::ezmk::common::quote_cli_arg(args[i]);
    }
    return r;
#endif
    for (size_t i = 0; i < args.size(); ++i) {
        if (i > 0) r += ' ';
        const auto& a = args[i];
        // Double-quote args containing whitespace or a shell metacharacter so
        // paths with spaces survive run_command() intact (escape_shell_arg does
        // not escape spaces). Args without special chars are emitted bare —
        // behaviorally equivalent to the historical always-quoted form.
        // 1.1.3 S4: 黑名单补全为 POSIX `/bin/sh` 解析涉及的全部字符（含 `;|&#()<>`、
        // glob 通配 `*?[]{}`、波浪号展开 `~`、历史展开 `!`、换行等）。漏掉任何一个，
        // 恶意 flags（如 `-lfoo; echo pwned`）都会在 `sh -c` 下被执行。
        bool need_quote = false;
        for (char c : a) {
            if (c==' '||c=='\t'||c=='"'||c=='\''||c=='\\'||c=='`'||c=='$'||
                c==';'||c=='|'||c=='&'||c=='#'||c=='('||c==')'||c=='<'||c=='>'||
                c=='~'||c=='*'||c=='?'||c=='['||c==']'||c=='{'||c=='}'||c=='!'||
                c=='\n'||c=='\r') { need_quote = true; break; }
        }
        if (need_quote) {
            r += '"';
            r += ::ezmk::common::escape_shell_arg(a);
            r += '"';
        } else {
            r += ::ezmk::common::escape_shell_arg(a);
        }
    }
    return r;
}

// 1.4.6 Q-03: GCC/Clang @file parsing splits on whitespace and honours both
// quotes and backslash escapes. Writing arguments verbatim split args that
// contain spaces and stripped embedded quotes — silently changing macro values
// or failing the compile. Quote every argument and escape backslash + double
// quote; escaping the backslash first keeps a trailing backslash from escaping
// the closing quote.
static std::string escape_response_file_arg(const std::string& a) {
    std::string out;
    out.reserve(a.size() + 2);
    out += '"';
    for (char c : a) {
        if (c == '\\' || c == '"') out += '\\';
        out += c;
    }
    out += '"';
    return out;
}

JoinedCommand join_args_with_response_file(const std::vector<std::string>& args,
                                           const fs::path& rsp_dir) {
    std::string joined = join_shell_args(args);
    if (joined.size() <= kResponseFileThreshold) return {std::move(joined), {}};
    if (args.size() < 2) return {std::move(joined), {}};  // nothing to offload

    // GCC/Clang response file: one literal argument per line (no shell
    // quoting/escaping — a line IS an arg, so paths with spaces are safe).
    // args[0] (the compiler executable) stays on the command line: `g++ @file`.
    static std::atomic<unsigned> counter{0};
    fs::path rsp = rsp_dir / ("ezmk-rsp-" + std::to_string(counter.fetch_add(1)) +
                              ".rsp.tmp");
    std::error_code ec;
    fs::create_directories(rsp_dir, ec);
    std::string content;
    for (size_t i = 1; i < args.size(); ++i) {
        content += escape_response_file_arg(args[i]);
        content += '\n';
    }
    if (!::ezmk::common::file_write(rsp, content)) {
        // Response file could not be written — fall back to the plain command
        // (it may still work; otherwise the compiler's own error is clearer).
        return {std::move(joined), {}};
    }
    std::vector<std::string> cmd_args = {args[0], "@" + rsp.string()};
    return {join_shell_args(cmd_args), rsp};
}

fs::path object_path_for(const fs::path& obj_dir, const fs::path& proj_root,
                         const fs::path& src, const std::string& suffix) {
    fs::path p = obj_dir / safe_relative(src, proj_root);
    const std::string ext = src.extension().string();
    if (!ext.empty() && ext != ".cpp") p += ext;
    p.replace_extension(suffix);
    return p;
}

// ===================================================================
// 0.2.3+: Single-source compile (thread-safe — read-only on record)
//
// INVARIANT: This function only reads from `record` (const ref).
// In parallel compilation, multiple threads call this concurrently
// with the same record. The caller (build.cpp) is responsible for
// updating record.files after all threads complete.
// ===================================================================

// 1.1.3 Q2: 填充缓存记录条目（source hash / 编译选项）。
static void fill_record_entry(FileEntry& entry, const CompileInput& in,
                              const fs::path& src, const fs::path& cache_obj,
                              bool is_msvc) {
    entry.source_hash = ::ezmk::common::sha256_file(src);
    // 1.4.0-pre.1: object_file 是记录字段——跨盘符空路径会让命中时解析到
    // proj_root 本身（对象错乱）；safe_relative 回退绝对路径。
    entry.object_file = safe_relative(cache_obj, in.proj_root).generic_string();
    entry.compiler = is_msvc ? "cl.exe" : in.lang.compiler;
    if (is_msvc) {
        auto flag_trans = ::ezmk::common::build::translate_compile_flags(
            in.compile.flags, ::ezmk::common::build::CompilerFamily::Msvc);
        entry.compile_opts = flag_trans.translated;
        for (auto& f : in.compile.msvc_flags) entry.compile_opts.push_back(f);
    } else {
        entry.compile_opts = in.compile.flags;
    }
}

// 1.1.3 Q2: 解析编译依赖（MSVC /showIncludes 或 GCC .d 文件）并归一化相对路径。
static std::vector<DepEntry> parse_compile_dependencies(
        const CompileInput& in, const fs::path& rel,
        const ::ezmk::common::ProcResult& res, bool is_msvc) {
    std::vector<DepEntry> deps;
    if (is_msvc) {
        // 1.4.2 F-03: MSVC writes /showIncludes notes to STDOUT (clang-cl and
        // non-English UI builds included), not stderr. Parsing res.err made
        // every MSVC dependency set empty — header edits never invalidated the
        // cache. The parser itself is localization-independent (toolchain.cpp).
        auto includes = ::ezmk::common::build::parse_show_includes(res.out);
        for (auto& inc_path : includes) {
            DepEntry dep;
            dep.path = inc_path.string();
            if (::ezmk::common::file_exists(inc_path)) {
                dep.hash = ::ezmk::common::sha256_file(inc_path);
            }
            deps.push_back(std::move(dep));
        }
    } else {
        fs::path dep = in.dep_dir / rel;
        if (const std::string sd = rel.extension().string();
            !sd.empty() && sd != ".cpp") {
            dep += sd;
        }
        dep.replace_extension(".d");
        deps = parse_depfile_and_hash(dep);
    }
    // Normalize dep paths: absolute under proj_root become relative
    for (auto& d : deps) {
        fs::path dp(d.path);
        if (dp.is_absolute()) {
            // 1.4.0-pre.1: safe_relative——跨盘符返回空路径时回退绝对路径
            // （保持原样存储），同时消除无 ec 重载的抛异常风险。
            auto r = safe_relative(dp, in.proj_root);
            if (!r.empty() && r.string().find("..") == std::string::npos) {
                d.path = r.generic_string();
            }
        }
    }
    return deps;
}

SingleCompileResult compile_one_source(const fs::path& src,
                                       const CompileInput& in,
                                       const CacheRecord& record) {
    SingleCompileResult result;
    result.source = src;
    result.success = false;

    bool is_msvc = (in.tc.family == ::ezmk::common::build::CompilerFamily::Msvc);
    const char* obj_suffix = is_msvc ? kObjExtMsvc : kObjExt;
    const char* tmp_suffix = is_msvc ? kTempObjSuffixMsvc : kTempObjSuffix;

    // 1.4.0-pre.1: rel_src 是 record.files 的缓存键（compile_sources 用它写入/
    // 查找条目）——跨盘符空路径会键碰撞（不同源文件互相覆盖记录）；safe_relative
    // 空则回退绝对路径（唯一）。obj/cache_obj 路径随之回退到源文件所在目录，
    // 虽不在 obj_dir 内但每源唯一，不会互相覆盖。
    auto rel = safe_relative(src, in.proj_root);
    result.rel_src = rel.generic_string();

    // 1.5.0-pre.1 (A-02): a.c and a.cpp used to collapse to the same a.o in a
    // parallel build. Keep the common .cpp object name, but append the source
    // extension for every other language so same-stem files cannot collide.
    // 1.5.0: shared with the test runner (object_path_for).
    fs::path obj = object_path_for(in.obj_dir, in.proj_root, src, obj_suffix);
    fs::path obj_tmp = object_path_for(in.obj_dir, in.proj_root, src, tmp_suffix);
    fs::path cache_obj = object_path_for(in.cache_obj_dir, in.proj_root, src,
                                         obj_suffix);

    fs::create_directories(obj.parent_path());
    fs::create_directories(cache_obj.parent_path());

    // Check cache (unless disabled)
    if (!in.disable_cache) {
        auto cached = check_cache(src, in.compile, record, in.proj_root,
                                  in.extra_includes, in.lang.std_flag,
                                  in.stdlib, in.use_pic);
        if (cached) {
            auto cache_src = *cached;
            bool same_dir = (fs::absolute(in.cache_obj_dir) == fs::absolute(in.obj_dir));
            if (same_dir && ::ezmk::common::file_exists(cache_src)) {
                result.object = cache_src;
                result.cache_hit = true;
                result.success = true;
                if (in.verbose) {
                    auto it = record.files.find(result.rel_src);
                    if (it != record.files.end()) {
                        ::ezmk::common::info(::ezmk::common::color_msg(::ezmk::common::color::cyan,
                            ezmk::common::i18n::fmt(ezmk::common::i18n::I18nKey::cache_hit,
                                {{"file", result.rel_src},
                                 {"count", std::to_string(it->second.dependencies.size())}})));
                    }
                }
                return result;
            } else if (!same_dir && ::ezmk::common::file_exists(cache_src)) {
                std::error_code ec;
                fs::copy_file(cache_src, obj_tmp, fs::copy_options::overwrite_existing, ec);
                if (!ec) {
                    fs::rename(obj_tmp, obj, ec);
                    if (!ec) {
                        result.object = obj;
                        result.cache_hit = true;
                        result.success = true;
                        if (in.verbose) {
                            auto it = record.files.find(result.rel_src);
                            if (it != record.files.end()) {
                                ::ezmk::common::info(::ezmk::common::color_msg(::ezmk::common::color::cyan,
                                    ezmk::common::i18n::fmt(ezmk::common::i18n::I18nKey::cache_hit,
                                        {{"file", result.rel_src},
                                         {"count", std::to_string(it->second.dependencies.size())}})));
                            }
                        }
                        return result;
                    }
                }
                fs::remove(obj_tmp, ec);
            }
        }
        // Verbose: explain cache miss
        if (in.verbose) {
            auto it = record.files.find(result.rel_src);
            if (it == record.files.end()) {
                ::ezmk::common::info(ezmk::common::i18n::I18nKey::cache_miss_record,
                           {{"file", result.rel_src}});
            } else {
                std::string cur_hash = ::ezmk::common::sha256_file(src);
                if (cur_hash != it->second.source_hash) {
                    ::ezmk::common::info(ezmk::common::i18n::I18nKey::cache_miss_source,
                               {{"file", result.rel_src}});
                } else {
                    auto cur_sig = compile_options_signature(in.compile, in.extra_includes,
                                                            in.lang.std_flag,
                                                            in.stdlib, in.use_pic,
                                                            in.proj_root);
                    if (cur_sig != record.compile_options_signature) {
                        ::ezmk::common::info(ezmk::common::i18n::I18nKey::cache_miss_options);
                    } else {
                        for (auto& dep : it->second.dependencies) {
                            fs::path dp(dep.path);
                            if (dp.is_relative()) dp = in.proj_root / dp;
                            std::string hdr_hash = ::ezmk::common::sha256_file(dp);
                            if (hdr_hash != dep.hash) {
                                ::ezmk::common::info(ezmk::common::i18n::I18nKey::cache_miss_header,
                                           {{"header", dep.path}});
                                break;
                            }
                        }
                    }
                }
            }
        }
    }

    // Cache miss: compile to temp file
    if (in.verbose) {
        ::ezmk::common::info(ezmk::common::i18n::I18nKey::compiling,
                   {{"file", result.rel_src}});
    }

    // 1.1.0: deterministic build — resolve SOURCE_DATE_EPOCH and inject flags
    // 1.1.3 C1: 解析逻辑集中在 resolve_source_date_epoch()（可单测、worker 线程安全）
    uint64_t sde = resolve_source_date_epoch(in.compile);
    std::string sde_str = sde > 0 ? std::to_string(sde) : "";

    // 1.1.1: single-source command construction — shared with compile_db
    auto args = build_compile_args(in, src, obj_tmp);
    // 1.3.0-dev.2: command-line length fallback — >16K joined command becomes
    // `compiler @<rsp>` (GCC/Clang only; MSVC has its own rsp syntax and the
    // threshold simply never triggers there — see dev.2 §3.5).
    JoinedCommand jc = is_msvc ? JoinedCommand{join_shell_args(args), {}}
                               : join_args_with_response_file(args, in.obj_dir);
    std::string cmd = jc.cmd;

    if (in.verbose) {
        ::ezmk::common::info(::ezmk::common::color_msg(::ezmk::common::color::dim, "    cmd: " + cmd));
    }

    // 1.1.0/1.1.2 C7: SOURCE_DATE_EPOCH is injected via the child's environment,
    // not the process-global one. The old _putenv_s/setenv + restore mutated the
    // global environment from worker threads — a data race that made deterministic
    // -jN builds non-deterministic (thread A's value could leak into thread B's
    // compiler, or A could unset it while B's compiler was still reading it).
    // RunOptions.env reaches only the child (POSIX: setenv after fork).
    ::ezmk::common::RunOptions opts;
    if (!sde_str.empty()) opts.env["SOURCE_DATE_EPOCH"] = sde_str;
    // 1.4.7 M-03: give MSVC its vcvars environment (PATH/INCLUDE/LIB).
    ::ezmk::common::merge_env(opts, ::ezmk::common::build::msvc_env(in.tc));
    auto res = ::ezmk::common::run_command(cmd, opts);

    // 1.3.0-dev.2: the response file is transient — remove it right after the
    // run (a crashed run leaks a .rsp.tmp that the next build's stale-temp
    // cleanup reaps).
    if (!jc.rsp_file.empty()) {
        std::error_code ec;
        fs::remove(jc.rsp_file, ec);
    }

    result.compiler_output = res.err;
    if (!res.out.empty()) {
        if (!result.compiler_output.empty() &&
            result.compiler_output.back() != '\n') {
            result.compiler_output += '\n';
        }
        result.compiler_output += res.out;
    }

    if (res.exit_code != 0) {
        std::ostringstream err;
        err << ezmk::common::i18n::fmt(ezmk::common::i18n::I18nKey::compilation_failed,
                                {{"file", src.string()},
                                 {"code", std::to_string(res.exit_code)}}) << "\n";
        if (!result.compiler_output.empty()) err << result.compiler_output << "\n";
        err << "  cmd: " << cmd;
        result.error_msg = err.str();
        std::error_code ec;
        fs::remove(obj_tmp, ec);
        return result;
    }

    // 1.4.11 Q4-07: use the shared atomic helper. The previous hand-rolled
    // fallback ran fs::remove(obj_tmp) even when copy_file failed, destroying
    // the only valid object and still reporting success.
    ::ezmk::common::atomic_rename(obj_tmp, obj);
    result.object = obj;

    // Copy compiled object to cache (atomic)
    // 1.4.2 F-09: --disable-cache means "do not touch the incremental state":
    // the object is produced, but nothing is written to the cache directory.
    if (!in.disable_cache) {
        std::error_code ec;
        fs::path cache_tmp = cache_obj;
        cache_tmp += ".tmp";
        fs::copy_file(obj, cache_tmp, fs::copy_options::overwrite_existing, ec);
        if (!ec) {
            fs::rename(cache_tmp, cache_obj, ec);
            if (ec) {
                fs::copy_file(obj, cache_obj, fs::copy_options::overwrite_existing, ec);
            }
        }
    }

    // Build record entry（1.1.3 Q2: 提取到 fill_record_entry）
    auto& entry = result.record_entry;
    fill_record_entry(entry, in, src, cache_obj, is_msvc);

    // Parse dependencies（1.1.3 Q2: 提取到 parse_compile_dependencies）
    result.new_deps = parse_compile_dependencies(in, rel, res, is_msvc);

    entry.dependencies = result.new_deps;
    entry.last_build_time = iso_time();
    result.success = true;
    return result;
}

// ===================================================================
// Unified compile loop (0.1.5 DRY refactoring)
// ===================================================================

CompileResult compile_sources(const CompileInput& in, CacheRecord& record) {
    CompileResult result;

    for (auto& src : in.sources) {
        auto sr = compile_one_source(src, in, record);

        if (sr.cache_hit) {
            result.objects.push_back(sr.object);
            ++result.cache_hits;
        } else if (sr.success) {
            result.objects.push_back(sr.object);
            ++result.cache_misses;
            // Check if dependency path set changed (include structure change)
            auto old_it = record.files.find(sr.rel_src);
            if (old_it != record.files.end() &&
                !same_dependency_paths(old_it->second.dependencies, sr.new_deps)) {
                ::ezmk::common::info(ezmk::common::i18n::I18nKey::include_structure_changed,
                           {{"file", sr.rel_src}});
            }
            if (!sr.compiler_output.empty()) {
                result.compiler_outputs.push_back(sr.compiler_output);
            }
            // Update cache record with new entry
            // 1.4.2 F-09: --disable-cache must not merge entries into the
            // record either (the caller saves an empty record).
            if (!in.disable_cache) {
                record.files[sr.rel_src] = std::move(sr.record_entry);
            }
        } else {
            // Compilation failed
            ::ezmk::common::error(sr.error_msg);
            throw ezmk::defines::fatal_error(ezmk::common::i18n::fmt(ezmk::common::i18n::I18nKey::build_failed));
        }
    }

    return result;
}

} // namespace ezmk::common::build
