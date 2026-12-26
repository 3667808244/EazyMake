#include "ezmk/common/build/compile_db.hpp"
#include "ezmk/common/build/build.hpp"
#include "ezmk/common/build/cache.hpp"
#include "ezmk/config/config.hpp"
#include "ezmk/common/build/toolchain.hpp"
#include "ezmk/common/util.hpp"
#include "ezmk/common/i18n/i18n.hpp"
#include "nlohmann_json.hpp"

#include <algorithm>

namespace ezmk::common::build {
namespace fs = std::filesystem;

namespace {

// clangd doesn't need build-only flags: GCC dependency (.d) output, MSVC
// /showIncludes listing, and the deterministic random-seed. Path-bearing args
// are relativized against the project root so the index is portable.
std::vector<std::string> normalize_for_index(std::vector<std::string> args,
                                             const fs::path& proj_root,
                                             const fs::path& rel_src) {
    std::vector<std::string> out;
    out.reserve(args.size());
    auto abs_src = proj_root / rel_src;
    for (size_t i = 0; i < args.size(); ++i) {
        const auto& a = args[i];
        if (a == "-MMD") continue;                        // gcc: dep output flag
        if (a == "/showIncludes") continue;               // msvc: include listing
        if (a == "-MF") { ++i; continue; }                // gcc: dep output path
        if (a.rfind("-frandom-seed=", 0) == 0) continue;  // determinism
        // Relativize the source path so it matches the `file` field — clangd
        // substitutes `file` into `arguments`. (The `-c` flag stays where the
        // real command puts it, followed by flags — NOT the source file.)
        if (a == abs_src.string() || a == abs_src.generic_string()) {
            out.push_back(rel_src.generic_string());
            continue;
        }
        if (a == "-o" && i + 1 < args.size()) {           // object (relativized)
            out.push_back(a);
            fs::path o(args[++i]);
            if (o.is_absolute()) {
                auto r = fs::relative(o, proj_root);
                if (!r.empty() && r.string().find("..") == std::string::npos) {
                    out.push_back(r.generic_string());
                } else {
                    out.push_back(o.generic_string());
                }
            } else {
                out.push_back(o.generic_string());
            }
            continue;
        }
        if (a.rfind("/Fo", 0) == 0 && a.size() > 3) {     // msvc: /Fo<path>
            fs::path o(a.substr(3));
            if (o.is_absolute()) {
                auto r = fs::relative(o, proj_root);
                if (!r.empty() && r.string().find("..") == std::string::npos) {
                    out.push_back("/Fo" + r.generic_string());
                } else {
                    out.push_back("/Fo" + o.generic_string());
                }
            } else {
                out.push_back(a);
            }
            continue;
        }
        out.push_back(a);
    }
    return out;
}

} // namespace

void generate_compile_db(const config::EzConfig& cfg,
                         const ::ezmk::common::cli::BuildOptions& opts,
                         const fs::path& project_root,
                         const fs::path& output_path) {
    auto cin = ::ezmk::common::build::prepare_compile_input(cfg, opts);
    generate_compile_db(cin, project_root, output_path);
}

void generate_compile_db(const ::ezmk::common::build::CompileInput& cin,
                         const fs::path& project_root,
                         const fs::path& output_path) {
    fs::path root = project_root.empty() ? cin.proj_root : project_root;
    fs::path out = output_path.empty() ? root / "compile_commands.json" : output_path;

    if (cin.sources.empty()) {
        ::ezmk::common::warn(ezmk::common::i18n::I18nKey::compile_db_no_sources);
        return;
    }

    // One entry per source, sorted by relative path for stable output.
    struct Entry {
        std::string file;
        std::string directory;
        std::vector<std::string> arguments;
    };
    std::vector<Entry> entries;
    entries.reserve(cin.sources.size());

    bool is_msvc = (cin.tc.family == ::ezmk::common::build::CompilerFamily::Msvc);
    // 1.5.0-dev.2: honor [project].build_dir / the global build_dir default.
    const fs::path build_dir = config::effective_build_dir_for(root);
    for (auto& src : cin.sources) {
        std::error_code rel_ec;
        auto rel = fs::relative(src, root, rel_ec);
        // 1.5.0: a source on another Windows drive has no relative form;
        // fs::relative used to throw/return empty, yielding "file": "" and an
        // -o pointing at the build directory. Fall back to the absolute path.
        if (rel_ec || rel.empty()) rel = src.lexically_normal();
        // Logical object path (build/<rel>.<ext>) — the index is read-only, so
        // a stable relative -o keeps the JSON clean without touching the build.
        fs::path obj = build_dir / rel;
        obj.replace_extension(is_msvc ? ".obj" : ".o");
        auto args = normalize_for_index(::ezmk::common::build::build_compile_args(cin, src, obj),
                                        root, rel);
        entries.push_back({rel.generic_string(), root.string(), std::move(args)});
    }

    std::sort(entries.begin(), entries.end(),
              [](const Entry& a, const Entry& b) { return a.file < b.file; });

    nlohmann::json arr = nlohmann::json::array();
    for (auto& e : entries) {
        arr.push_back({
            {"directory", e.directory},
            {"arguments", e.arguments},
            {"file", e.file},
        });
    }
    std::string json = arr.dump(2) + "\n";

    // 1.4.11 Q4-08: shared crash-safe writer (temp → atomic rename) that also
    // removes the temp on failure — this used to leave compile_commands.json.tmp
    // behind whenever the destination already existed.
    if (!::ezmk::common::atomic_write_text(out, json))
        ::ezmk::common::fatal(::ezmk::common::i18n::I18nKey::compile_db_write_failed,
                    {{"path", out.string()}});
}

} // namespace ezmk::common::build

namespace ezmk::common::build {

// 1.2.0: shared compile_commands generation entry — used by both the
// `ezmk project cc` command and the (deprecated) `ezmk utils cc` redirect,
// so the two entry points always produce identical output.
void generate_compile_db_entry(const std::string& output_path,
                               const std::string& profile) {
    auto proj_root = ezmk::common::locate_project_root(std::filesystem::current_path());
    if (!proj_root.has_value()) {
        ezmk::common::fatal(ezmk::common::i18n::get(ezmk::common::i18n::I18nKey::config_not_found_upward));
    }
    auto cfg = ezmk::config::parse_config((*proj_root / "ezmk.toml").string());
    ezmk::common::cli::BuildOptions opts;
    opts.profile = profile;
    // 1.2.0-dev.3: no --profile → fall back to [compile].default_profile (if set)
    if (opts.profile.empty()) opts.profile = cfg.compile.default_profile;

    std::filesystem::path out;
    if (!output_path.empty()) {
        out = output_path;
        if (out.is_relative()) out = *proj_root / out;
    }

    generate_compile_db(cfg, opts, *proj_root, out);
}

} // namespace ezmk::common::build
