#include "ezmk/repo/repo.hpp"
#include "ezmk/config/config.hpp"
#include "ezmk/common/i18n/i18n.hpp"
#include "ezmk/common/build/toolchain.hpp"
#include "ezmk/common/util.hpp"

#include "toml.hpp"
#include "nlohmann_json.hpp"

#include <algorithm>
#include <cctype>
#include <ctime>
#include <deque>
#include <iomanip>
#include <iostream>
#include <map>
#include <set>
#include <sstream>
#include <stdexcept>

namespace ezmk::repo {

// ===================================================================
// Path resolution
// ===================================================================

namespace {

// Directory holding the per-scope registry file and the cloned repos
// (1.4.5: extracted so the JSON / legacy path helpers and cache_dir cannot drift).
fs::path repo_dir(ezmk::common::cli::Scope scope) {
    switch (scope) {
    case ezmk::common::cli::Scope::Project: {
        // 1.2.0-dev.7: project scope lives under the located project root
        // (upward search); falls back to CWD when no ezmk.toml is found.
        auto root = ezmk::common::locate_project_root(fs::current_path());
        return root.value_or(fs::current_path()) / ".ezmk/repo";
    }
    case ezmk::common::cli::Scope::User: {
        if (config::runtime_config().user_dirs.repo_cache) {
            return *config::runtime_config().user_dirs.repo_cache;
        }
#ifdef EZMK_WIN
        const char* appdata = std::getenv("LOCALAPPDATA");
        if (appdata) return fs::path(appdata) / "ezmk/repo";
        return ezmk::common::get_home_dir() / "AppData/Local/ezmk/repo";
#else
        return ezmk::common::get_home_dir() / ".local/ezmk/repo";
#endif
    }
    case ezmk::common::cli::Scope::Global:
        if (config::runtime_config().global_dirs.repo_cache) {
            return *config::runtime_config().global_dirs.repo_cache;
        }
        return ezmk::common::get_exe_dir() / "repo";
    }
    return {};
}

} // namespace

fs::path repo_list_path(ezmk::common::cli::Scope scope) {
    return repo_dir(scope) / "list.json";
}

fs::path legacy_repo_list_path(ezmk::common::cli::Scope scope) {
    return repo_dir(scope) / "list.toml";   // pre-1.4.5 TOML — read-only
}

// Historical name: always the LEGACY path (its literal contract). Callers that
// want the active registry use repo_list_path(). Removed in 2.0.0 (R-04).
fs::path list_toml_path(ezmk::common::cli::Scope scope) {
    return legacy_repo_list_path(scope);
}

fs::path cache_dir(ezmk::common::cli::Scope scope, std::string_view repo_name) {
    return repo_dir(scope) / ".cache" / repo_name;
}

// ===================================================================
// list.json read/write (1.4.5: JSON is the written format; TOML is read-only
// legacy — removed in 2.0.0, see docs/plans/2.0.x/removals.md R-03)
// ===================================================================

namespace {

// Entry admission, shared by BOTH readers so the fallback path cannot be a
// weaker door than the current one.
// 1.4.2 F-24: a hand-edited registry must not smuggle a name that escapes the
// cache tree (repo remove does remove_all(cache/name)).
bool admit_entry(RepoEntry& e) {
    if (e.type.empty()) e.type = "git";
    if (e.branch.empty()) e.branch = "main";

    if (!e.name.empty()) {
        try {
            ezmk::common::validate_pkg_name(e.name);
        } catch (const std::exception& ex) {
            ezmk::common::warn(std::string("ignoring repo list entry with unsafe name '") +
                       e.name + "': " + ex.what());
            return false;
        }
    }
    return !e.name.empty() && !e.url.empty();
}

std::vector<RepoEntry> parse_repo_list_toml(const fs::path& path) {
    std::vector<RepoEntry> entries;
    try {
        auto root = toml::parse_file(path.string());
        auto arr = root["repos"].as_array();
        if (!arr) return entries;

        for (size_t i = 0; i < arr->size(); ++i) {
            auto tbl = (*arr)[i].as_table();
            if (!tbl) continue;

            RepoEntry e;
            if (auto v = (*tbl)["name"].value<std::string>())  e.name = *v;
            if (auto v = (*tbl)["url"].value<std::string>())   e.url = *v;
            if (auto v = (*tbl)["type"].value<std::string>())  e.type = *v;
            if (auto v = (*tbl)["branch"].value<std::string>()) e.branch = *v;
            if (auto v = (*tbl)["last_update"].value<std::string>()) e.last_update = *v;
            if (auto v = (*tbl)["trust_level"].value<std::string>()) {
                // Legacy TOML is a tolerant read: an unknown value must not
                // discard the whole registry, so warn and fall back to normal.
                try {
                    e.trust_level = parse_trust_level(*v);
                } catch (const std::exception& ex) {
                    ezmk::common::warn(std::string("repo '") + e.name +
                               "': ignoring " + ex.what() + " — using normal");
                }
            }

            if (admit_entry(e)) entries.push_back(std::move(e));
        }
    } catch (const std::exception& e) {
        ezmk::common::warn(std::string("failed to parse repo list: ") + e.what());
    }
    return entries;
}

std::vector<RepoEntry> parse_repo_list_json(const fs::path& path) {
    std::vector<RepoEntry> entries;
    try {
        auto j = nlohmann::json::parse(ezmk::common::file_read(path));
        if (!j.is_object()) {
            ezmk::common::warn(std::string("failed to parse repo list: expected a JSON object"));
            return entries;
        }
        auto it = j.find("repos");
        if (it == j.end() || !it->is_array()) return entries;

        for (auto& r : *it) {
            if (!r.is_object()) continue;

            RepoEntry e;
            e.name = r.value("name", "");
            e.url = r.value("url", "");
            e.type = r.value("type", "");
            // `branch` is written only for git repos (same rule as the TOML
            // writer); a local repo comes back with branch == "main".
            e.branch = r.value("branch", "");
            e.last_update = r.value("last_update", "");
            // 1.5.2: optional; missing means normal. An unknown value is a
            // registry error (fail loud, like other malformed list.json data).
            e.trust_level = parse_trust_level(r.value("trust_level", "normal"));

            if (admit_entry(e)) entries.push_back(std::move(e));
        }
    } catch (const std::exception& e) {
        // 1.4.6 Q-17: a corrupt registry must not be treated as an empty one —
        // the next add would silently overwrite it and lose every entry. Fail
        // loudly instead; the legacy TOML fallback keeps its tolerant read.
        throw std::runtime_error(std::string("failed to parse repo registry ") +
                                 path.string() + ": " + e.what());
    }
    return entries;
}

} // namespace

TrustLevel parse_trust_level(std::string_view text) {
    std::string v(text);
    for (char& c : v) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    if (v == "no") return TrustLevel::No;
    if (v == "normal") return TrustLevel::Normal;
    if (v == "full") return TrustLevel::Full;
    throw std::runtime_error("invalid trust_level value '" + std::string(text) +
                             "' (expected no|normal|full)");
}

std::string_view trust_level_name(TrustLevel level) {
    switch (level) {
    case TrustLevel::No: return "no";
    case TrustLevel::Normal: return "normal";
    case TrustLevel::Full: return "full";
    }
    return "normal";
}

std::vector<RepoEntry> load_repo_list(ezmk::common::cli::Scope scope) {
    auto json_path = repo_list_path(scope);
    auto legacy = legacy_repo_list_path(scope);

    std::vector<RepoEntry> entries;
    if (ezmk::common::file_exists(json_path)) {
        // Both files present: the JSON one wins, the TOML one is stale. Never
        // merge, never pick silently.
        if (ezmk::common::file_exists(legacy)) {
            ezmk::common::warn(ezmk::common::i18n::I18nKey::repo_list_legacy_stale);
        }
        entries = parse_repo_list_json(json_path);
    } else if (ezmk::common::file_exists(legacy)) {
        ezmk::common::info(ezmk::common::i18n::I18nKey::repo_list_legacy_detected);
        entries = parse_repo_list_toml(legacy);
    }

    // 1.5.0-pre.1 (C-04): old/relative local repo paths are relative to the
    // registry file, not to whatever CWD a later command happens to use.
    const fs::path base = json_path.parent_path();
    for (auto& e : entries) {
        if (e.type != "local") continue;
        fs::path p(e.url);
        if (p.is_relative()) e.url = (base / p).lexically_normal().string();
    }
    return entries;
}

void save_repo_list(ezmk::common::cli::Scope scope, const std::vector<RepoEntry>& entries) {
    auto path = repo_list_path(scope);

    // ordered_json: keep the documented field order (name / url / type / branch /
    // last_update) instead of nlohmann::json's alphabetical sort.
    nlohmann::ordered_json j;
    j["version"] = 1;
    auto& repos = j["repos"] = nlohmann::ordered_json::array();
    for (auto& e : entries) {
        nlohmann::ordered_json r = nlohmann::ordered_json::object();
        r["name"] = e.name;
        r["url"] = e.url;
        r["type"] = e.type;
        if (e.type == "git") {
            r["branch"] = e.branch;
        }
        r["trust_level"] = trust_level_name(e.trust_level);
        r["last_update"] = e.last_update;
        repos.push_back(std::move(r));
    }

    // 1.4.6 Q-16: a failed registry write must not look like success.
    if (!ezmk::common::atomic_write_text(path, j.dump(2) + "\n")) {
        ezmk::common::fatal("failed to write the repository registry: " + path.string());
    }

    // Migration: the legacy registry was read only to keep existing setups
    // working — once list.json is on disk the old file must not linger.
    auto legacy = legacy_repo_list_path(scope);
    if (ezmk::common::file_exists(legacy)) {
        std::error_code ec;
        fs::remove(legacy, ec);
        if (ec) {
            ezmk::common::warn(std::string("could not remove the legacy repo registry: ") +
                       legacy.filename().string() + " (" + ec.message() + ")");
        } else {
            ezmk::common::info(ezmk::common::i18n::I18nKey::repo_list_migrated);
        }
    }
}

// ===================================================================
// Helpers
// ===================================================================

// Extract a repo name from a git URL (e.g. "git@github.com:user/repo.git" → "repo").
// 1.4.0-dev.5: also splits on '\' so Windows local paths ("C:\pkgs\my-repo")
// yield "my-repo" — without this the repo-name safety check (validate_pkg_name,
// added 1.4.0-dev.5) rejected every Windows local repo: the whole path was
// taken as the name and failed the backslash/colon checks.
static std::string name_from_url(std::string_view url) {
    auto s = std::string(url);
    // Strip trailing .git
    if (s.size() > 4 && s.substr(s.size() - 4) == ".git") {
        s = s.substr(0, s.size() - 4);
    }
    // Take last component (after last '/', ':', or '\').
    // NOTE: track "found" separately — comparing against std::string::npos as
    // a seed is wrong (npos is size_t max, so `x > npos` is never true).
    auto pos_slash = s.rfind('/');
    auto pos_colon = s.rfind(':');
    auto pos_bslash = s.rfind('\\');
    bool found = false;
    size_t pos = 0;
    if (pos_slash != std::string::npos) { pos = pos_slash; found = true; }
    if (pos_colon != std::string::npos && (!found || pos_colon > pos)) { pos = pos_colon; found = true; }
    if (pos_bslash != std::string::npos && (!found || pos_bslash > pos)) { pos = pos_bslash; found = true; }
    if (found && pos + 1 < s.size()) {
        return s.substr(pos + 1);
    }
    return s;
}

// 1.4.1: is_git_url() moved to common/util.cpp (shared with pkg install source
// detection) — repo keeps the loose heuristic semantics (git@ / any :// /
// bare host/user/repo); see ezmk::common::is_git_url in include/ezmk/common/util.hpp.

// Verify that a local directory is a valid EazyMake repo.
// Enhanced in 0.2.5: validates each package's file existence and sha256 format.
static void validate_local_repo(const fs::path& dir) {
    if (!ezmk::common::file_exists(dir)) {
        throw std::runtime_error("directory not found: " + dir.string());
    }
    auto index_path = dir / "index.toml";
    if (!ezmk::common::file_exists(index_path)) {
        throw std::runtime_error("not a valid EazyMake repo (missing index.toml): " + dir.string());
    }
    // Try to parse it
    try {
        auto root = toml::parse_file(index_path.string());
        if (!root["repo"].as_table()) {
            throw std::runtime_error("index.toml missing [repo] section");
        }
        // 0.2.5+: validate each package entry
        auto pkgs = root["packages"].as_array();
        if (pkgs) {
            for (size_t i = 0; i < pkgs->size(); ++i) {
                auto tbl = (*pkgs)[i].as_table();
                if (!tbl) continue;
                // 1.4.2 F-23: the `file` entry must stay INSIDE the repo dir —
                // a malicious/broken index could otherwise point at any local
                // path (combined with type="dir" + install hooks that is an
                // arbitrary-code-execution vector). Rejects .., absolute paths,
                // drive letters and UNC prefixes.
                auto file = (*tbl)["file"].value<std::string>();
                if (file && !file->empty()) {
                    if (!ezmk::common::is_path_within(*file, dir)) {
                        throw std::runtime_error(
                            "index.toml package file escapes the repo directory: " + *file);
                    }
                    auto full_path = dir / *file;
                    if (!ezmk::common::file_exists(full_path)) {
                        throw std::runtime_error(
                            ezmk::common::i18n::fmt(ezmk::common::i18n::I18nKey::repo_validate_missing_file,
                                            {{"file", full_path.string()}}));
                    }
                }
                // Validate sha256 format (non-empty must be 64-char hex)
                auto sha = (*tbl)["sha256"].value<std::string>();
                if (sha && !sha->empty()) {
                    if (sha->size() != 64) {
                        auto name = (*tbl)["name"].value<std::string>();
                        throw std::runtime_error(
                            ezmk::common::i18n::fmt(ezmk::common::i18n::I18nKey::repo_validate_bad_sha256,
                                            {{"name", name ? *name : "?"},
                                             {"hash", *sha}}));
                    }
                    for (char c : *sha) {
                        if (!std::isxdigit(static_cast<unsigned char>(c))) {
                            auto name = (*tbl)["name"].value<std::string>();
                            throw std::runtime_error(
                                ezmk::common::i18n::fmt(ezmk::common::i18n::I18nKey::repo_validate_bad_sha256,
                                                {{"name", name ? *name : "?"},
                                                 {"hash", *sha}}));
                        }
                    }
                }
            }
        }
    // 1.1.0: lockfile verification — a `[platform]` prefix comes from the index
    // itself, so it must be constrained too (1.4.2 F-23): it is resolved against
    // the repo dir below, and a prefix like "../../etc" would escape it.
    {
        auto platform_tbl = root["platform"].as_table();
        if (platform_tbl) {
            for (auto&& [key, value] : *platform_tbl) {
                auto prefix = value.value<std::string>();
                if (!prefix || prefix->empty()) continue;
                if (!ezmk::common::is_path_within(*prefix, dir)) {
                    throw std::runtime_error(
                        "index.toml [platform] prefix escapes the repo directory: " +
                        std::string(key.str()) + " = " + *prefix);
                }
            }
        }
    }

    } catch (const toml::parse_error& e) {
        throw std::runtime_error(std::string("invalid index.toml: ") + e.what());
    }
}

// 1.1.0: Build a platform key string from the current system and toolchain.
// Format: "{os}_{arch}_{toolchain}" (triple) or "{os}_{arch}" (double, fallback).
// 1.4.2 F-26: the key construction moved to ezmk::common::build::platform_key() so the
// lockfile `platform` field and repo resolution cannot drift apart.
static std::string build_platform_key(const ezmk::common::build::Toolchain& tc, bool triple) {
    return ezmk::common::build::platform_key(tc, triple);
}

// 1.1.0: Resolve a platform-specific path prefix from index.toml's [platform] section.
// Tries triple key first, then double key (fallback to GCC), then empty string.
static std::string resolve_platform_prefix(const toml::table& root) {
    auto tc = ezmk::common::build::detect_toolchain();

    auto platform_tbl = root["platform"].as_table();
    if (!platform_tbl) return "";

    // 1. Try triple key: e.g. "windows_x86_64_msvc"
    std::string triple = build_platform_key(tc, true);
    if (auto val = (*platform_tbl)[triple].value<std::string>()) {
        return *val;
    }

    // 2. Fallback to double key: e.g. "windows_x86_64" (maps to GCC)
    std::string double_key = build_platform_key(tc, false);
    if (auto val = (*platform_tbl)[double_key].value<std::string>()) {
        return *val;
    }

    return "";
}

// Read a package's file path and sha256 from a repo's index.toml.
// 1.1.0-dev.2: filters [[packages]] entries by optional `platform` field
// (os-arch format, e.g. "win-x64"). Entries without `platform` are kept
// for backward compatibility (treated as "all platforms").
// Returns {file_path, sha256} where sha256 may be empty if not provided.
static PkgSearchResult read_pkg_from_index(const fs::path& repo_dir,
                                            std::string_view pkg_name) {
    auto index_path = repo_dir / "index.toml";
    if (!ezmk::common::file_exists(index_path)) return {};

    try {
        auto root = toml::parse_file(index_path.string());
        auto pkgs = root["packages"].as_array();
        if (!pkgs) return {};

        // 1.1.0: resolve platform prefix from [platform] section
        std::string platform_prefix = resolve_platform_prefix(root);
        // 1.1.0-dev.2: current platform tag for [[packages]].platform filtering
        std::string current_platform = ezmk::common::detect_platform_tag();

        std::string best_file;
        std::string best_version;
        std::string best_sha256;

        for (size_t i = 0; i < pkgs->size(); ++i) {
            auto tbl = (*pkgs)[i].as_table();
            if (!tbl) continue;

            auto name = (*tbl)["name"].value<std::string>();
            if (!name || *name != pkg_name) continue;

            // 1.1.0-dev.2: platform filtering — skip entries targeting a
            // different platform. Entries without a `platform` field are
            // treated as "all platforms" (backward compatible).
            auto entry_platform = (*tbl)["platform"].value<std::string>();
            if (entry_platform && *entry_platform != current_platform) continue;

            auto ver = (*tbl)["version"].value<std::string>();
            auto file = (*tbl)["file"].value<std::string>();
            if (!file) continue;

            // 1.2.4: optional `type` — "dir" marks a directory package (repo
            // file points at a directory; no archive → sha256 omitted/skipped).
            // Absent = archive package (backward compatible).
            auto type = (*tbl)["type"].value<std::string>();
            bool is_dir_pkg = (type && *type == "dir");

            std::string ver_str = ver ? *ver : "0.0.0";
            // 1.4.2 F-27: deterministic tie-break — a release must win over a
            // pre-release with the same core version regardless of index order.
            if (best_file.empty() ||
                ezmk::common::compare_version_precedence(ver_str, best_version) > 0) {
                best_version = ver_str;
                best_file = *file;
                if (is_dir_pkg) {
                    best_sha256 = "";  // 1.2.4: dir packages have no archive hash
                } else {
                    auto sha = (*tbl)["sha256"].value<std::string>();
                    best_sha256 = sha ? *sha : "";
                }
            }
        }

        if (best_file.empty()) return {};
        PkgSearchResult result;
        // 1.1.0: prepend platform prefix to file path
        // 1.4.2 F-23: the resolved path (file AND the index-provided platform
        // prefix) must stay inside the repo — a trusted-looking index could
        // otherwise hand the installer any local path.
        fs::path resolved = platform_prefix.empty()
            ? repo_dir / best_file
            : repo_dir / platform_prefix / best_file;
        if (!ezmk::common::is_path_within(resolved, repo_dir)) {
            ezmk::common::warn(std::string("repo '") + repo_dir.filename().string() +
                       "': index.toml entry for '" + std::string(pkg_name) +
                       "' escapes the repo directory — ignoring");
            return {};
        }
        result.archive_path = resolved;
        result.sha256 = best_sha256;
        result.version = best_version;
        result.repo_name = repo_dir.filename().string();
        return result;
    } catch (const std::exception& e) {
        ezmk::common::warn(std::string("failed to parse index.toml for repo '") +
                   repo_dir.filename().string() + "': " + e.what());
        return {};
    } catch (...) {
        ezmk::common::warn(std::string("failed to parse index.toml for repo '") +
                   repo_dir.filename().string() + "' — unknown error");
        return {};
    }
}

// Current time as ISO 8601 string (simple version).
// 1.4.2 F-37: thread-safe via ezmk::common::iso_time_now (localtime_r/localtime_s).
static std::string now_iso() {
    return ezmk::common::iso_time_now();
}

// ===================================================================
// add
// ===================================================================

void add(const ezmk::common::cli::RepoOptions& opts) {
    auto scope = opts.scopes[0]; // add only supports single scope

    // Determine repo name
    std::string repo_name = opts.name;
    if (repo_name.empty()) {
        repo_name = name_from_url(opts.url);
    }
    if (repo_name.empty()) {
        throw std::runtime_error("could not determine repo name; use --name");
    }
    // 1.1.3 S2 同口径安全校验: repo_name 会拼进 cache_dir 并被 remove() 递归删除——
    // `.`/`..`/路径分隔符/盘符/绝对路径 一律拒绝（恶意/巧合的 URL 末段可能得到 ".."）。
    ezmk::common::validate_pkg_name(repo_name);

    // Load existing list
    auto entries = load_repo_list(scope);
    for (auto& e : entries) {
        if (e.name == repo_name) {
            throw std::runtime_error(
                "repo '" + repo_name + "' already registered. "
                "Use 'ezmk repo remove " + repo_name + "' first.");
        }
    }

    RepoEntry entry;
    entry.name = repo_name;
    entry.trust_level = parse_trust_level(opts.trust_level);

    if (ezmk::common::is_git_url(opts.url)) {
        entry.type = "git";
        entry.url = opts.url;
        entry.branch = opts.branch;

        // Check git availability
        if (!ezmk::common::git_available()) {
            throw std::runtime_error(
                "git is not available. Install git and ensure it is in PATH.");
        }

        // Clone
        auto dest = cache_dir(scope, repo_name);
        ezmk::common::info(ezmk::common::i18n::I18nKey::cloning, {{"url", opts.url}});
        if (!ezmk::common::git_clone(opts.url, dest, opts.branch)) {
            { std::error_code ec; fs::remove_all(dest, ec); }  // best-effort
            throw std::runtime_error("failed to clone repository");
        }

        // Verify index.toml in cloned repo
        try {
            validate_local_repo(dest);
        } catch (...) {
            { std::error_code ec; fs::remove_all(dest, ec); }  // best-effort
            throw;
        }

        entry.last_update = ezmk::common::git_last_commit_time(dest);
        ezmk::common::info(ezmk::common::i18n::I18nKey::repo_added, {{"name", repo_name}});
    } else {
        // Local directory — store an absolute path so later commands are
        // independent of CWD (1.5.0-pre.1 C-04).
        entry.type = "local";
        entry.url = fs::absolute(fs::path(opts.url)).lexically_normal().string();

        validate_local_repo(fs::path(entry.url));
        entry.last_update = now_iso();
        ezmk::common::info(ezmk::common::i18n::I18nKey::repo_added, {{"name", repo_name}});
    }

    entries.push_back(std::move(entry));
    save_repo_list(scope, entries);
}

// ===================================================================
// remove
// ===================================================================

void remove(std::string_view name, const std::vector<ezmk::common::cli::Scope>& scopes) {
    // 1.4.2 F-24: a hand-edited/foreign registry name could escape the cache
    // tree (cache_dir / name is removed recursively) — validate before use.
    ezmk::common::validate_pkg_name(std::string(name));
    for (auto scope : scopes) {
        auto entries = load_repo_list(scope);
        for (auto it = entries.begin(); it != entries.end(); ++it) {
            if (it->name == name) {
                // 1.4.11 Q4-10: persist the registry BEFORE deleting the cache.
                // save_repo_list() calls ezmk::common::fatal on failure; deleting first
                // left the registry pointing at a cache that no longer existed.
                const bool is_git = (it->type == "git");
                entries.erase(it);
                save_repo_list(scope, entries);

                // Delete cache directory for git repos (best-effort, after the
                // registry no longer references it).
                if (is_git) {
                    auto cd = cache_dir(scope, name);
                    if (ezmk::common::file_exists(cd)) {
                        ezmk::common::info(ezmk::common::i18n::I18nKey::removing_cache,
                                   {{"path", cd.string()}});
                        { std::error_code ec; fs::remove_all(cd, ec); }
                    }
                }
                ezmk::common::info(ezmk::common::i18n::I18nKey::repo_removed, {{"name", std::string(name)}});
                return;
            }
        }
    }
    ezmk::common::fatal(ezmk::common::i18n::I18nKey::repo_not_found, {{"name", std::string(name)}});
}

// ===================================================================
// update
// ===================================================================

void update(const std::string& name, const std::vector<ezmk::common::cli::Scope>& scopes) {
    bool updated_any = false;
    // 1.4.2 F-24: validate an explicitly named repo before touching its cache.
    if (!name.empty()) ezmk::common::validate_pkg_name(name);

    for (auto scope : scopes) {
        auto entries = load_repo_list(scope);

        for (auto& e : entries) {
            if (!name.empty() && e.name != name) continue;
            updated_any = true;

            if (e.type == "git") {
                auto cd = cache_dir(scope, e.name);
                if (!ezmk::common::file_exists(cd)) {
                    // Cache missing — re-clone
                    ezmk::common::info(ezmk::common::i18n::I18nKey::re_cloning, {{"url", e.url}});
                    if (!ezmk::common::git_clone(e.url, cd, e.branch)) {
                        ezmk::common::warn("failed to re-clone '" + e.name + "', skipping");
                        continue;
                    }
                } else {
                    ezmk::common::info(ezmk::common::i18n::I18nKey::pulling, {{"name", e.name}});
                    if (!ezmk::common::git_pull(cd, e.branch)) {
                        ezmk::common::warn("failed to update '" + e.name + "', using cached version");
                        continue;
                    }
                }
                // 1.4.2 F-23: the freshly pulled index may have changed — re-run
                // the repo validation so a pull cannot introduce an index that
                // points outside the repo directory.
                try {
                    validate_local_repo(cd);
                } catch (const std::exception& ex) {
                    ezmk::common::warn(std::string("repo '") + e.name +
                               "' failed validation after update: " + ex.what());
                    continue;
                }
                e.last_update = ezmk::common::git_last_commit_time(cd);
            } else {
                // Local: re-validate
                ezmk::common::info(ezmk::common::i18n::I18nKey::re_reading, {{"url", e.url}});
                try {
                    validate_local_repo(fs::path(e.url));
                } catch (const std::exception& ex) {
                    ezmk::common::warn(std::string("local repo '") + e.name + "': " + ex.what());
                    continue;
                }
                e.last_update = now_iso();
            }
        }

        save_repo_list(scope, entries);
    }

    if (!updated_any) {
        if (!name.empty()) {
            ezmk::common::fatal(ezmk::common::i18n::I18nKey::repo_not_found, {{"name", name}});
        } else {
            ezmk::common::info(ezmk::common::i18n::I18nKey::no_repos);
        }
    }
}

// ===================================================================
// list
// ===================================================================

namespace {

const char* scope_label(ezmk::common::cli::Scope s) {
    switch (s) {
    case ezmk::common::cli::Scope::Project: return "project scope";
    case ezmk::common::cli::Scope::User:    return "user scope";
    case ezmk::common::cli::Scope::Global:  return "global scope";
    }
    return "unknown";
}

} // anonymous namespace

void list(const std::vector<ezmk::common::cli::Scope>& scopes) {
    bool found_any = false;

    for (auto scope : scopes) {
        auto entries = load_repo_list(scope);
        ezmk::common::info_line(ezmk::common::i18n::fmt(ezmk::common::i18n::I18nKey::repo_list_title,
                                        {{"scope", scope_label(scope)}}));

        if (entries.empty()) {
            ezmk::common::info_line(ezmk::common::i18n::get(ezmk::common::i18n::I18nKey::repo_list_none));
        } else {
            for (auto& e : entries) {
                std::ostringstream line;
                line << "  " << std::left << std::setw(16) << e.name
                     << " " << std::setw(48) << e.url;
                if (e.type == "git") {
                    line << " (" << e.branch << ")";
                } else {
                    line << " (local)";
                }
                line << " [" << trust_level_name(e.trust_level) << "]";
                if (!e.last_update.empty()) {
                    line << "  " << e.last_update;
                }
                ezmk::common::info_line(line.str());
            }
            found_any = true;
        }
    }

    if (!found_any) {
        ezmk::common::info(ezmk::common::i18n::I18nKey::no_repos);
    }
}

// ===================================================================
// info — show detailed info for a single registered repo (0.2.5+)
// ===================================================================

void info(std::string_view name, const std::vector<ezmk::common::cli::Scope>& scopes) {
    // 1.4.2 F-24: same name validation as remove/update.
    ezmk::common::validate_pkg_name(std::string(name));
    for (auto scope : scopes) {
        auto entries = load_repo_list(scope);
        for (auto& e : entries) {
            if (e.name != name) continue;

            fs::path index_path;
            fs::path cache_path;
            if (e.type == "git") {
                cache_path = cache_dir(scope, e.name);
                index_path = cache_path / "index.toml";
            } else {
                cache_path = fs::path(e.url);
                index_path = cache_path / "index.toml";
            }

            // Print repo header
            ezmk::common::info_line(ezmk::common::i18n::get(ezmk::common::i18n::I18nKey::repo_info_name)
                            + ": " + std::string(name));
            ezmk::common::info_line(ezmk::common::i18n::get(ezmk::common::i18n::I18nKey::repo_info_scope)
                            + ": " + scope_label(scope));
            ezmk::common::info_line(ezmk::common::i18n::get(ezmk::common::i18n::I18nKey::repo_info_url)
                            + ": " + e.url);
            ezmk::common::info_line(ezmk::common::i18n::get(ezmk::common::i18n::I18nKey::repo_info_type)
                            + ": " + e.type);
            ezmk::common::info_line(ezmk::common::i18n::get(ezmk::common::i18n::I18nKey::repo_info_trust)
                            + ": " + std::string(trust_level_name(e.trust_level)));
            if (e.type == "git") {
                ezmk::common::info_line(ezmk::common::i18n::get(ezmk::common::i18n::I18nKey::repo_info_branch)
                                + ": " + e.branch);
            }
            if (!e.last_update.empty()) {
                ezmk::common::info_line(ezmk::common::i18n::get(ezmk::common::i18n::I18nKey::repo_info_updated)
                                + ": " + e.last_update);
            }
            if (e.type == "git") {
                ezmk::common::info_line(ezmk::common::i18n::get(ezmk::common::i18n::I18nKey::repo_info_cache)
                                + ": " + cache_path.string());
            }

            // Parse index.toml for package stats
            if (ezmk::common::file_exists(index_path)) {
                try {
                    auto root = toml::parse_file(index_path.string());
                    auto pkgs = root["packages"].as_array();
                    if (pkgs) {
                        std::map<std::string, std::vector<std::string>> pkg_versions;
                        for (size_t i = 0; i < pkgs->size(); ++i) {
                            auto tbl = (*pkgs)[i].as_table();
                            if (!tbl) continue;
                            auto pkg_name = (*tbl)["name"].value<std::string>();
                            auto ver = (*tbl)["version"].value<std::string>();
                            if (pkg_name) {
                                pkg_versions[*pkg_name].push_back(ver ? *ver : "0.0.0");
                            }
                        }
                        ezmk::common::info_line(ezmk::common::i18n::get(ezmk::common::i18n::I18nKey::repo_info_packages)
                                        + ": " + std::to_string(pkg_versions.size()));
                        for (auto& [pkg, vers] : pkg_versions) {
                            // Sort versions descending
                            std::sort(vers.begin(), vers.end(),
                                      [](const std::string& a, const std::string& b) {
                                          return ezmk::common::compare_version(a, b) > 0;
                                      });
                            std::string version_list;
                            for (size_t i = 0; i < vers.size(); ++i) {
                                if (i > 0) version_list += ", ";
                                version_list += vers[i];
                            }
                            ezmk::common::info_line(ezmk::common::i18n::fmt(ezmk::common::i18n::I18nKey::repo_info_version_list,
                                                            {{"name", pkg},
                                                             {"versions", version_list}}));
                        }
                    } else {
                        ezmk::common::info_line(ezmk::common::i18n::get(ezmk::common::i18n::I18nKey::repo_info_packages) + ": 0");
                    }
                } catch (const std::exception& parse_ex) {
                    ezmk::common::info_line(std::string("  (parse error: ") + parse_ex.what() + ")");
                }
            } else {
                ezmk::common::info_line(ezmk::common::i18n::get(ezmk::common::i18n::I18nKey::repo_info_packages)
                                + ": (index.toml not found)");
            }
            return;
        }
    }
    // Not found
    ezmk::common::fatal(ezmk::common::i18n::I18nKey::repo_not_found, {{"name", std::string(name)}});
}

// ===================================================================
// pkg integration: search for a package in registered repos
// 0.2.5+: cross-repo highest-version selection
// ===================================================================

PkgSearchResult search_package(std::string_view pkg_name,
                               const std::vector<ezmk::common::cli::Scope>& scopes) {
    // 0.2.5+: collect all matches across all repos, pick highest version.
    struct Match {
        std::string version;
        fs::path archive_path;
        std::string sha256;
        std::string repo_name;
        int scope_index; // 0=project, 1=user, 2=global
        TrustLevel trust_level;
    };
    std::vector<Match> matches;
    int repos_searched = 0;

    for (size_t si = 0; si < scopes.size(); ++si) {
        auto scope = scopes[si];
        auto entries = load_repo_list(scope);
        for (auto& e : entries) {
            fs::path repo_dir;
            if (e.type == "git") {
                repo_dir = cache_dir(scope, e.name);
            } else {
                repo_dir = fs::path(e.url);
            }

            if (!ezmk::common::file_exists(repo_dir)) continue;
            repos_searched++;

            auto result = read_pkg_from_index(repo_dir, pkg_name);
            if (!result.archive_path.empty() &&
                ezmk::common::file_exists(result.archive_path)) {
                matches.push_back({result.version, result.archive_path,
                                   result.sha256, result.repo_name,
                                   static_cast<int>(si), e.trust_level});
            }
        }
    }

    if (matches.empty()) return {};

    // Find the highest version; tie-break by scope priority
    const Match* best = &matches[0];
    for (size_t i = 1; i < matches.size(); ++i) {
        // 1.4.11 Q4-16: preserve pre-release precedence (F-27) across repos —
        // plain compare_version strips the -rc suffix and can pick a pre-release.
        int cmp = ezmk::common::compare_version_precedence(matches[i].version, best->version);
        if (cmp > 0 || (cmp == 0 && matches[i].scope_index < best->scope_index)) {
            best = &matches[i];
        }
    }

    if (matches.size() > 1 || repos_searched > 1) {
        ezmk::common::info(ezmk::common::i18n::fmt(ezmk::common::i18n::I18nKey::repo_search_resolved,
                   {{"pkg", std::string(pkg_name)},
                    {"version", best->version},
                    {"repo", best->repo_name},
                    {"count", std::to_string(repos_searched)}}));
    }

    return {best->archive_path, best->sha256, best->version, best->repo_name,
            best->trust_level};
}

// 0.9.6+ — Version-constrained variant.
PkgSearchResult search_package(std::string_view pkg_name,
                               const std::vector<ezmk::common::cli::Scope>& scopes,
                               const ezmk::defines::VersionConstraint& constraint) {
    // Unconstrained? Delegate to the base overload.
    if (constraint.op == ezmk::defines::VersionConstraint::None) {
        return search_package(pkg_name, scopes);
    }

    struct Match {
        std::string version;
        fs::path archive_path;
        std::string sha256;
        std::string repo_name;
        int scope_index;
        TrustLevel trust_level;
    };
    std::vector<Match> matches;
    int repos_searched = 0;

    for (size_t si = 0; si < scopes.size(); ++si) {
        auto scope = scopes[si];
        auto entries = load_repo_list(scope);
        for (auto& e : entries) {
            fs::path repo_dir;
            if (e.type == "git") {
                repo_dir = cache_dir(scope, e.name);
            } else {
                repo_dir = fs::path(e.url);
            }

            if (!ezmk::common::file_exists(repo_dir)) continue;
            repos_searched++;

            auto result = read_pkg_from_index(repo_dir, pkg_name);
            if (!result.archive_path.empty() &&
                ezmk::common::file_exists(result.archive_path)) {
                matches.push_back({result.version, result.archive_path,
                                   result.sha256, result.repo_name,
                                   static_cast<int>(si), e.trust_level});
            }
        }
    }

    // Filter by version constraint
    std::vector<Match> filtered;
    for (auto& m : matches) {
        // Reuse the same logic as pkg.cpp's satisfies_constraint
        int cmp = ezmk::common::compare_version(m.version, constraint.version);
        bool ok = false;
        switch (constraint.op) {
        case ezmk::defines::VersionConstraint::Exact:
            ok = (cmp == 0); break;
        case ezmk::defines::VersionConstraint::Gte:
            ok = (cmp >= 0); break;
        case ezmk::defines::VersionConstraint::Gt:
            ok = (cmp > 0); break;
        case ezmk::defines::VersionConstraint::Compatible: {
            if (cmp >= 0) {
                auto dot = constraint.version.find('.');
                unsigned long major = dot == std::string::npos
                    ? ezmk::common::parse_version_component(constraint.version)
                    : ezmk::common::parse_version_component(constraint.version.substr(0, dot));
                ok = ezmk::common::compare_version(m.version,
                       std::to_string(major + 1) + ".0.0") < 0;
            }
            break;
        }
        case ezmk::defines::VersionConstraint::Approx: {
            if (cmp >= 0) {
                auto dot1 = constraint.version.find('.');
                if (dot1 == std::string::npos) { ok = true; break; }
                auto dot2 = constraint.version.find('.', dot1 + 1);
                unsigned long major = ezmk::common::parse_version_component(
                    constraint.version.substr(0, dot1));
                unsigned long minor = ezmk::common::parse_version_component(
                    constraint.version.substr(dot1 + 1, dot2 - dot1 - 1));
                ok = ezmk::common::compare_version(m.version,
                       std::to_string(major) + "." + std::to_string(minor + 1) + ".0") < 0;
            }
            break;
        }
        default: ok = true; break;
        }
        if (ok) filtered.push_back(m);
    }

    if (filtered.empty()) {
        // Build list of available versions for error message
        std::string available;
        for (auto& m : matches) {
            if (!available.empty()) available += ", ";
            available += m.version;
        }
        ezmk::common::error(ezmk::common::i18n::fmt(ezmk::common::i18n::I18nKey::pkg_constraint_unsatisfied,
                    {{"pkg", std::string(pkg_name)},
                     {"constraint", std::string(constraint.version)},
                     {"available", available}}));
        return {};
    }

    // Find the highest version among filtered; tie-break by scope priority
    const Match* best = &filtered[0];
    for (size_t i = 1; i < filtered.size(); ++i) {
        int cmp = ezmk::common::compare_version_precedence(filtered[i].version, best->version);
        if (cmp > 0 || (cmp == 0 && filtered[i].scope_index < best->scope_index)) {
            best = &filtered[i];
        }
    }

    if (filtered.size() > 1 || repos_searched > 1) {
        ezmk::common::info(ezmk::common::i18n::fmt(ezmk::common::i18n::I18nKey::repo_search_resolved,
                   {{"pkg", std::string(pkg_name)},
                    {"version", best->version},
                    {"repo", best->repo_name},
                    {"count", std::to_string(repos_searched)}}));
    }

    return {best->archive_path, best->sha256, best->version, best->repo_name,
            best->trust_level};
}

} // namespace ezmk::repo
