#include "ezmk/config/config.hpp"
#include "ezmk/common/i18n/i18n.hpp"
#include "ezmk/common/util.hpp"

#include <cctype>
#include <cstdlib>
#include <initializer_list>
#include <map>
#include <set>
#include <stdexcept>
#include <string>
#include <sstream>
#include <utility>
#ifndef EZMK_WIN
#include <sys/stat.h>
#endif

// toml++ header-only (exceptions enabled by default: parse_file returns table directly)
#include "toml.hpp"

// 1.1.3 Q1: .ezmk/links.json 改用 nlohmann/json（项目已依赖，见 cache.cpp）
#include "nlohmann_json.hpp"

namespace ezmk::config {

namespace {

// 1.5.0-pre.1 (R-17): defined near the schema helpers below; declared here so
// parse_project()/parse_test() can validate paths before that block.
void validate_no_nul(const fs::path& file, const char* field,
                     const std::string& value);

// 1.2.0-dev.11: array fields must contain only strings — a type mismatch (e.g.
// `flags = ["-Wall", 42]`) used to be silently dropped, hiding config mistakes.
// `field` names the config field for the error message.
// 1.4.0-dev.5: the WHOLE node being the wrong type (`flags = "-Wall"`, a
// string) was still silently accepted as "empty" — now also rejected (only an
// ABSENT key stays empty, so optional fields keep their defaults).
std::vector<std::string> extract_string_array(const toml::node* node,
                                              const char* field) {
    std::vector<std::string> result;
    if (!node) return result;
    if (!node->is_array()) {
        throw std::runtime_error(
            ezmk::common::i18n::fmt(ezmk::common::i18n::I18nKey::config_err_array_field_type,
                      {{"field", field ? field : ""}}));
    }
    auto& arr = *node->as_array();
    for (size_t i = 0; i < arr.size(); ++i) {
        if (auto val = arr[i].value<std::string>()) {
            result.push_back(*val);
        } else {
            throw std::runtime_error(
                ezmk::common::i18n::fmt(ezmk::common::i18n::I18nKey::config_err_array_type,
                          {{"field", field ? field : ""},
                           {"index", std::to_string(i)}}));
        }
    }
    return result;
}

// 1.4.10: opt-in recursive source directories. An entry ending in "/**" means
// "scan this directory subtree"; the marker is stripped and recorded in the
// parallel `recursive` vector. This is a directory-level switch, not a glob:
// any other shape ("src/**/", "src/**x", a Windows "src\**") is left verbatim
// and scanned flat, matching the "paths are literal" config semantics.
bool split_recursive_marker(const std::string& entry, std::string& path) {
    static const std::string kMarker = "/**";
    if (entry.size() > kMarker.size() &&
        entry.compare(entry.size() - kMarker.size(), kMarker.size(), kMarker) == 0) {
        path = entry.substr(0, entry.size() - kMarker.size());
        return true;
    }
    return false;
}

// 1.5.3: validate glob syntax at config parse time (results are expanded
// later, when the filesystem may differ). Literal absolute paths keep working;
// only entries that actually use glob metacharacters are constrained.
static void validate_glob_specs(const char* field,
                                const std::vector<std::string>& specs) {
    for (const auto& spec : specs) {
        if (!ezmk::common::has_glob_meta(spec)) continue;
        std::string err;
        if (!ezmk::common::validate_glob_pattern(spec, &err)) {
            throw std::runtime_error("config field '" + std::string(field) +
                                     "' has an invalid glob pattern '" + spec +
                                     "': " + err);
        }
    }
}

// Split every entry of `dirs` in place; `recursive` ends up index-aligned.
void split_source_dir_specs(std::vector<std::string>& dirs,
                            std::vector<bool>& recursive) {
    recursive.assign(dirs.size(), false);
    for (size_t i = 0; i < dirs.size(); ++i) {
        std::string path;
        if (split_recursive_marker(dirs[i], path)) {
            dirs[i] = path;
            recursive[i] = true;
        }
    }
}

// Validate that a macro name is a legal C identifier: [A-Za-z_][A-Za-z0-9_]*
static bool is_valid_macro_name(std::string_view name) {
    if (name.empty()) return false;
    if (!std::isalpha(static_cast<unsigned char>(name[0])) && name[0] != '_') return false;
    for (size_t i = 1; i < name.size(); ++i) {
        char c = name[i];
        if (!std::isalnum(static_cast<unsigned char>(c)) && c != '_') return false;
    }
    return true;
}

// Validate that a profile name contains only [a-zA-Z0-9_-].
static bool is_valid_profile_name(std::string_view name) {
    if (name.empty()) return false;
    for (char c : name) {
        if (!std::isalnum(static_cast<unsigned char>(c)) && c != '_' && c != '-')
            return false;
    }
    return true;
}

// 0.9.6+ — Parse a single dependency entry string into name + version constraint.
// Syntax: "pkg" (no constraint), "pkg@1.2.3" (exact), "pkg^1.0" (compatible),
//         "pkg~1.2" (approx), "pkg>=1.0" (gte), "pkg>1.0" (gt).
// 1.2.0-dev.11: the version part is validated (numeric dotted core) and a bare
// constraint (e.g. ">=1.0" with no package name) is rejected instead of being
// treated as a package named ">=1.0".
static bool is_valid_version_string(std::string_view v) {
    // Core: digits ( '.' digits )* — mirrors ezmk::common::compare_version's parse.
    size_t i = 0;
    bool saw_digit = false;
    while (i < v.size() && std::isdigit(static_cast<unsigned char>(v[i]))) {
        saw_digit = true;
        ++i;
    }
    if (!saw_digit) return false;
    while (i < v.size() && v[i] == '.') {
        ++i;
        bool seg = false;
        while (i < v.size() && std::isdigit(static_cast<unsigned char>(v[i]))) {
            seg = true;
            ++i;
        }
        if (!seg) return false;
    }
    // Optional -prerelease / +build suffix: compare_version strips everything
    // after the first '-' or '+', so any suffix is accepted here.
    if (i < v.size() && (v[i] == '-' || v[i] == '+')) return true;
    return i == v.size();
}

static DependsEntry parse_depends_entry(std::string_view raw) {
    DependsEntry entry;

    // Trim leading/trailing whitespace
    auto start = raw.find_first_not_of(" \t");
    auto end   = raw.find_last_not_of(" \t");
    if (start == std::string_view::npos) {
        throw std::runtime_error(
            ezmk::common::i18n::get(ezmk::common::i18n::I18nKey::config_err_empty_depends_entry));
    }
    raw = raw.substr(start, end - start + 1);

    // 1.4.11 Q4-19: accept the lockfile's own "name@^1.2" spelling — a '@'
    // directly before a relational/compat operator is just a separator.
    // NOTE: 'normalized' must outlive the assignment to 'raw' (a string_view).
    std::string normalized(raw);
    auto strip = [&](std::string_view from, std::string_view to) {
        size_t p;
        while ((p = normalized.find(from)) != std::string::npos)
            normalized.replace(p, from.size(), to);
    };
    strip("@>=", ">=");
    strip("@>", ">");
    strip("@^", "^");
    strip("@~", "~");
    raw = normalized;

    // Scan for constraint operators. Order: longest match first (>= before >).
    // 1.2.0-dev.11: pick the EARLIEST occurrence across all ops — the previous
    // ordered first-match scan mis-parsed compound constraints like "pkg@^1.0"
    // ("^" matched before "@" → name became "pkg@").
    struct { std::string_view op; ezmk::defines::VersionConstraint::Op kind; } const ops[] = {
        {">=", ezmk::defines::VersionConstraint::Gte},
        {">",  ezmk::defines::VersionConstraint::Gt},
        {"^",  ezmk::defines::VersionConstraint::Compatible},
        {"~",  ezmk::defines::VersionConstraint::Approx},
        {"@",  ezmk::defines::VersionConstraint::Exact},
    };

    size_t best_pos = std::string_view::npos;
    size_t best_idx = 0;
    for (size_t oi = 0; oi < sizeof(ops) / sizeof(ops[0]); ++oi) {
        auto pos = raw.find(ops[oi].op);
        if (pos != std::string_view::npos &&
            (best_pos == std::string_view::npos || pos < best_pos)) {
            best_pos = pos;
            best_idx = oi;
        }
    }

    if (best_pos != std::string_view::npos) {
        // 1.2.0-dev.11: a constraint at position 0 means the package name
        // is missing ("pkg>=1.0" is valid, ">=1.0" is not).
        if (best_pos == 0) {
            throw std::runtime_error(
                ezmk::common::i18n::get(ezmk::common::i18n::I18nKey::config_err_empty_depends_entry));
        }
        auto& o = ops[best_idx];
        std::string_view name_part = raw.substr(0, best_pos);
        std::string_view ver_part  = raw.substr(best_pos + o.op.size());

        // Trim trailing whitespace from name
        auto name_end = name_part.find_last_not_of(" \t");
        if (name_end != std::string_view::npos)
            name_part = name_part.substr(0, name_end + 1);

        // Trim leading whitespace from version
        auto ver_start = ver_part.find_first_not_of(" \t");
        if (ver_start == std::string_view::npos) {
            throw std::runtime_error(
                ezmk::common::i18n::fmt(ezmk::common::i18n::I18nKey::config_err_version_missing,
                          {{"entry", std::string(raw)}}));
        }
        ver_part = ver_part.substr(ver_start);

        if (name_part.empty()) {
            throw std::runtime_error(
                ezmk::common::i18n::get(ezmk::common::i18n::I18nKey::config_err_empty_depends_entry));
        }

        // 1.2.0-dev.11: reject malformed versions at parse time instead of
        // failing cryptically later at install/compare time.
        if (!is_valid_version_string(ver_part)) {
            throw std::runtime_error(
                ezmk::common::i18n::fmt(ezmk::common::i18n::I18nKey::config_err_invalid_version,
                          {{"entry", std::string(raw)}}));
        }

        entry.name = std::string(name_part);
        entry.constraint.op = o.kind;
        entry.constraint.version = std::string(ver_part);
        return entry;
    }

    // No operator found — plain package name, no constraint
    entry.name = std::string(raw);
    return entry;
}

// 0.9.6+ — Extract an array of DependsEntry from a TOML node.
// 1.4.0-dev.5: same strictness as extract_string_array — a whole-node type
// mismatch (`lib = "fmt"`) or a non-string entry (`lib = ["fmt", 42]`) used to
// be silently dropped; now rejected so a mistyped dependency is never silently
// half-parsed.
static std::vector<DependsEntry> extract_depends_array(const toml::node* node) {
    std::vector<DependsEntry> result;
    if (!node) return result;
    if (!node->is_array()) {
        throw std::runtime_error(
            ezmk::common::i18n::fmt(ezmk::common::i18n::I18nKey::config_err_array_field_type,
                      {{"field", "depends"}}));
    }
    auto& arr = *node->as_array();
    for (size_t i = 0; i < arr.size(); ++i) {
        if (auto val = arr[i].value<std::string>()) {
            result.push_back(parse_depends_entry(*val));
        } else {
            throw std::runtime_error(
                ezmk::common::i18n::fmt(ezmk::common::i18n::I18nKey::config_err_array_type,
                          {{"field", "depends"},
                           {"index", std::to_string(i)}}));
        }
    }
    return result;
}

} // anonymous namespace

// 1.4.9: shared "CLI > default" profile resolution (see config.hpp).
std::string resolve_profile_name(const std::string& cli_profile,
                                 const std::string& default_profile) {
    return cli_profile.empty() ? default_profile : cli_profile;
}

// 1.1.0-dev.4: Normalize a language/stdlib string (upper-case, trim).
// Used as a shared helper — language-specific C++/CXX → CPP is done in parse_language().
std::string normalize_lang(const std::string& input) {
    std::string result;

    // Step 1: to upper
    for (char c : input) {
        result += static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    }

    // Step 2: trim whitespace
    auto start = result.find_first_not_of(" \t\r\n");
    if (start == std::string::npos) return "";  // all whitespace → empty
    auto end = result.find_last_not_of(" \t\r\n");
    result = result.substr(start, end - start + 1);

    return result;
}

// 1.1.0-dev.4: Normalize a stdlib value to canonical form.
// Supports aliases: glibcxx/gnu → libstdc++, llvm → libc++.
// Returns "libstdc++" or "libc++"; throws on unrecognized input.
static std::string normalize_stdlib(const std::string& input) {
    std::string s = normalize_lang(input);
    if (s.empty()) {
        throw std::runtime_error(
            ezmk::common::i18n::fmt(ezmk::common::i18n::I18nKey::config_err_invalid_stdlib,
                            {{"stdlib", input}}));
    }
    // Map aliases to canonical forms
    if (s == "GLIBCXX" || s == "GNU") return "libstdc++";
    if (s == "LIBSTDC++" || s == "LIBSTDCPP") return "libstdc++";
    if (s == "LLVM") return "libc++";
    if (s == "LIBC++" || s == "LIBCPP") return "libc++";
    throw std::runtime_error(
        ezmk::common::i18n::fmt(ezmk::common::i18n::I18nKey::config_err_invalid_stdlib,
                        {{"stdlib", input}}));
}

ezmk::defines::LanguageInfo parse_language(std::string_view language) {
    // 1.1.0-dev.4: Normalize first, then parse.
    // 1.3.1: range constraints are stripped BEFORE C++/CXX→CPP replacement and
    // GNU prefix detection, so ">=GNUCPP11" works naturally.
    // Format after normalization: [>=]<Lang>[..<Lang>], each <Lang> = [GNU]CPP<Ver> / [GNU]C<Ver>
    // e.g. "C++17" → "CPP17" → std=c++17
    //      "GNUCPP17" → "GNUCPP17" → std=gnu++17
    //      ">=C++11" → min=11, max=0 → std=c++11
    //      "C++11..C++17" → min=11, max=17 → std=c++11 (effective flag = min)
    ezmk::defines::LanguageInfo info;

    std::string normalized = normalize_lang(std::string(language));
    if (normalized.empty()) {
        throw std::runtime_error(
            ezmk::common::i18n::fmt(ezmk::common::i18n::I18nKey::config_err_invalid_lang,
                            {{"lang", std::string(language)}}));
    }

    // ---- 1.3.1: strip range constraints (">=" single-sided, ".." double-sided) ----
    std::string min_part;
    std::string max_part;  // empty = no upper bound
    {
        if (normalized.rfind(">=", 0) == 0) {
            // ">=C++11" — single-sided lower bound, no upper bound allowed.
            min_part = normalized.substr(2);
            auto dd = min_part.find("..");
            if (dd != std::string::npos) {
                throw std::runtime_error(
                    ezmk::common::i18n::fmt(ezmk::common::i18n::I18nKey::config_err_invalid_lang_range,
                                    {{"lang", std::string(language)},
                                     {"min", min_part.substr(0, dd)},
                                     {"max", min_part.substr(dd + 2)}}));
            }
        } else if (normalized[0] == '>') {
            // ">C++11" — only ">=" is supported.
            throw std::runtime_error(
                ezmk::common::i18n::fmt(ezmk::common::i18n::I18nKey::config_err_invalid_lang,
                                {{"lang", std::string(language)}}));
        } else {
            auto dotdot = normalized.find("..");
            if (dotdot != std::string::npos) {
                min_part = normalized.substr(0, dotdot);
                max_part = normalized.substr(dotdot + 2);
                if (min_part.empty() || max_part.empty()) {
                    throw std::runtime_error(
                        ezmk::common::i18n::fmt(ezmk::common::i18n::I18nKey::config_err_invalid_lang_range,
                                        {{"lang", std::string(language)},
                                         {"min", min_part},
                                         {"max", max_part}}));
                }
            } else {
                min_part = normalized;
            }
        }
        if (min_part.empty()) {
            // bare ">=" — nothing to parse.
            throw std::runtime_error(
                ezmk::common::i18n::fmt(ezmk::common::i18n::I18nKey::config_err_invalid_lang,
                                {{"lang", std::string(language)}}));
        }
    }

    // Unify C++/CXX → CPP for language identification (both range ends).
    auto unify_cpp = [](std::string& s) {
        size_t pos = 0;
        while ((pos = s.find("C++", pos)) != std::string::npos) {
            s.replace(pos, 3, "CPP");
            pos += 3;
        }
        pos = 0;
        while ((pos = s.find("CXX", pos)) != std::string::npos) {
            s.replace(pos, 3, "CPP");
            pos += 3;
        }
    };
    unify_cpp(min_part);
    if (!max_part.empty()) unify_cpp(max_part);

    // Parse a single language part → family + GNU prefix + version string.
    struct LangPart {
        bool gnu = false;
        bool is_cxx = true;
        std::string ver;
    };
    auto parse_part = [&](const std::string& part) -> LangPart {
        LangPart out;
        std::string_view remainder(part);
        if (remainder.size() >= 3 && remainder.substr(0, 3) == "GNU") {
            out.gnu = true;
            remainder = remainder.substr(3);
        }
        if (remainder.size() >= 3 && remainder.substr(0, 3) == "CPP") {
            out.is_cxx = true;
            out.ver = std::string(remainder.substr(3));
        } else if (!remainder.empty() && remainder[0] == 'C') {
            out.is_cxx = false;
            out.ver = std::string(remainder.substr(1));
        } else if (out.gnu && !remainder.empty() &&
                   std::isdigit(static_cast<unsigned char>(remainder[0]))) {
            // GNU + version only (e.g., GNU11, GNU17) → C language with GNU extensions
            out.is_cxx = false;
            out.ver = std::string(remainder);
        } else {
            // Not recognized — provide a helpful error
            throw std::runtime_error(
                ezmk::common::i18n::fmt(ezmk::common::i18n::I18nKey::config_err_invalid_lang,
                                {{"lang", std::string(language)}}));
        }
        // 1.3.1: "+" suffix ("C++11+") is not supported — reject explicitly.
        if (out.ver.find('+') != std::string::npos) {
            throw std::runtime_error(
                ezmk::common::i18n::fmt(ezmk::common::i18n::I18nKey::config_err_invalid_lang,
                                {{"lang", std::string(language)}}));
        }
        return out;
    };

    LangPart lo = parse_part(min_part);
    LangPart hi;
    if (!max_part.empty()) hi = parse_part(max_part);

    // Default version when missing (C++17 or C11)
    if (lo.ver.empty()) lo.ver = lo.is_cxx ? "17" : "11";
    if (!max_part.empty() && hi.ver.empty()) hi.ver = hi.is_cxx ? "17" : "11";

    // 1.3.1: both ends of a range must be the same language family.
    if (!max_part.empty() && lo.is_cxx != hi.is_cxx) {
        throw std::runtime_error(
            ezmk::common::i18n::fmt(ezmk::common::i18n::I18nKey::config_err_invalid_lang,
                            {{"lang", std::string(language)}}));
    }

    // Map version string to -std= flag
    static const std::map<std::string, std::string> ver_map = {
        {"89", "89"}, {"98", "98"}, {"99", "99"},
        {"03", "03"}, {"11", "11"}, {"14", "14"},
        {"17", "17"}, {"20", "20"}, {"23", "23"}, {"26", "26"},
    };
    // 1.3.6: derive the supported list from ver_map itself — the old hardcoded
    // string drifted from the map (missing 98/03/26) and misled users.
    static const std::string kSupportedVers = [] {
        std::string s;
        for (auto& [k, v] : ver_map) {
            if (!s.empty()) s += ", ";
            s += k;
        }
        return s;
    }();

    auto it = ver_map.find(lo.ver);
    if (it == ver_map.end()) {
        throw std::runtime_error(
            std::string("unknown language version: '") + lo.ver +
            "'. Supported: " + kSupportedVers);
    }
    if (!max_part.empty()) {
        if (ver_map.find(hi.ver) == ver_map.end()) {
            throw std::runtime_error(
                std::string("unknown language version: '") + hi.ver +
                "'. Supported: " + kSupportedVers);
        }
    }

    // 1.3.1: numeric bounds — the effective -std= flag comes from MIN.
    // 1.4.11 Q4-27: validate on a chronological (year) scale — plain integer
    // comparison made "C++98..C++11" look reversed (11 < 98). The stored
    // min_ver/max_ver stay raw for capability-table comparisons.
    auto lang_ordinal = [](const std::string& v) -> int {
        if (v == "98") return 1998;
        if (v == "03") return 2003;
        // 1.5.0: C89/C99 were mapped to 2089/2099, so a legal range such as
        // "C89..C11" or "C99..C17" was rejected as reversed.
        if (v == "89") return 1989;
        if (v == "99") return 1999;
        return 2000 + std::stoi(v);
    };
    int min_ver = std::stoi(lo.ver);
    int max_ver = max_part.empty() ? 0 : std::stoi(hi.ver);
    if (!max_part.empty() && lang_ordinal(hi.ver) < lang_ordinal(lo.ver)) {
        throw std::runtime_error(
            ezmk::common::i18n::fmt(ezmk::common::i18n::I18nKey::config_err_invalid_lang_range,
                            {{"lang", std::string(language)},
                             {"min", lo.ver},
                             {"max", hi.ver}}));
    }

    if (lo.is_cxx) {
        info.compiler = "g++";
        info.std_flag = lo.gnu ? ("-std=gnu++" + it->second) : ("-std=c++" + it->second);
    } else {
        info.compiler = "gcc";
        info.std_flag = lo.gnu ? ("-std=gnu" + it->second) : ("-std=c" + it->second);
    }

    info.gnu_extensions = lo.gnu;
    // 1.3.1: normalized_lang = the MIN canonical form (min_part after unify),
    // so EZMK_LANG stays identical for "C++11" and ">=C++11" / "C++11..C++17".
    // 1.4.11 Q4-30: when the declaration omitted the version, append the
    // defaulted one (CPP -> CPP17) so EZMK_LANG agrees with the -std flag.
    info.normalized_lang = min_part;
    if (min_part.find_first_of("0123456789") == std::string::npos) {
        info.normalized_lang += lo.ver;
    }
    info.min_ver = min_ver;
    info.max_ver = max_ver;

    // Warn about non-ISO extensions
    if (lo.gnu) {
        std::string suggestion = lo.is_cxx ? "CPP" : "C";
        suggestion += lo.ver;
        ezmk::common::warn(ezmk::common::i18n::fmt(ezmk::common::i18n::I18nKey::config_warn_gnu_extensions,
                                   {{"lang", std::string(language)},
                                    {"suggestion", suggestion}}));
    }

    return info;
}

// ===================================================================
// 1.1.0-dev.5: .ezmk/links.json — link mechanism
// ===================================================================

std::map<std::string, std::string> load_links_json(const fs::path& project_root) {
    std::map<std::string, std::string> links;
    auto links_file = project_root / ".ezmk" / "links.json";
    if (!ezmk::common::file_exists(links_file)) {
        return links; // empty — no links defined
    }

    std::string content = ezmk::common::file_read(links_file);
    if (content.empty()) return links;

    // 1.1.3 Q1: 改用项目已依赖的 nlohmann/json。原手写解析器不支持 Unicode 与
    // 标准反斜杠转义（\uXXXX / \n 等）、无递归，且遇畸形输入易误判。
    // 格式：{ "name": "path", ... }；返回结构与调用点签名不变。
    nlohmann::json j;
    try {
        j = nlohmann::json::parse(content);
    } catch (const std::exception&) {
        throw std::runtime_error(".ezmk/links.json: invalid JSON");
    }
    if (!j.is_object()) {
        throw std::runtime_error(".ezmk/links.json: expected JSON object");
    }

    for (auto& [key, val] : j.items()) {
        if (!val.is_string()) {
            throw std::runtime_error(".ezmk/links.json: expected string value for key \"" + key + "\"");
        }
        std::string value = val.get<std::string>();

        // Validate key: [A-Za-z0-9_-]+
        if (key.empty()) {
            throw std::runtime_error(".ezmk/links.json: empty link name");
        }
        for (char ch : key) {
            if (!std::isalnum(static_cast<unsigned char>(ch)) && ch != '_' && ch != '-') {
                throw std::runtime_error(".ezmk/links.json: invalid link name '" + key + "'");
            }
        }

        // 1.5.0: validate with fs::path — the old first-character check let
        // "../x" and "C:\x" through although the comment promised traversal
        // rejection (an @link could then point outside the project).
        if (!value.empty()) {
            fs::path lv(value);
            // has_root_directory() catches POSIX-style absolute values
            // ("/etc/x") on Windows, where they are NOT is_absolute().
            bool unsafe = lv.is_absolute() || lv.has_root_name() ||
                          lv.has_root_directory();
            for (const auto& part : lv) {
                if (part == "..") { unsafe = true; break; }
            }
            if (unsafe) {
                throw std::runtime_error(
                    ".ezmk/links.json: unsafe path for link '" + key + "'");
            }
        }

        links[key] = value;
    }

    return links;
}

fs::path resolve_link_path(std::string_view name,
                            std::string_view sub_path,
                            const std::map<std::string, std::string>& links,
                            int max_depth) {
    // 1.4.11 Q4-28: follow chained "@link:name" references (A -> B -> real)
    // and detect cycles — the previous single-hop lookup returned the literal
    // "@link:..." text and the documented depth guard never fired.
    std::set<std::string> visited;
    std::string current(name);
    std::string current_sub(sub_path);
    for (int depth = max_depth; depth > 0; --depth) {
        if (!visited.insert(current).second) {
            throw std::runtime_error(
                ezmk::common::i18n::fmt(ezmk::common::i18n::I18nKey::config_err_link_cycle,
                                {{"name", current}}));
        }
        auto it = links.find(current);
        if (it == links.end()) {
            throw std::runtime_error(
                ezmk::common::i18n::fmt(ezmk::common::i18n::I18nKey::config_err_link_not_found,
                                {{"name", current}}));
        }
        auto ref = ezmk::common::parse_link_syntax(it->second);
        if (ref.name.empty()) {
            fs::path resolved = it->second;
            if (!current_sub.empty()) resolved = resolved / current_sub;
            return resolved;
        }
        // Chained: fold the pending sub-path into the next hop's sub-path.
        std::string combined = ref.sub_path;
        if (!current_sub.empty()) {
            combined = combined.empty() ? current_sub
                                        : combined + "/" + current_sub;
        }
        current = ref.name;
        current_sub = std::move(combined);
    }
    throw std::runtime_error(
        ezmk::common::i18n::fmt(ezmk::common::i18n::I18nKey::config_err_link_depth,
                        {{"name", std::string(name)}}));
}

// 1.1.3 Q2: parse_config 按 TOML 节拆分为私有 helper（纯提取，不改行为）。
// 每个 helper 只读 root 对应子表并写入 cfg；parse_config 只做编排。

// 1.4.11 Q4-29: a known boolean key with the wrong type used to be silently
// ignored (as_boolean() returns nullopt for a non-boolean node), so
// header_only = "true" / deterministic = 1 were dropped without a word.
static void read_optional_bool(const toml::node* node, const char* field,
                               bool& out) {
    if (!node) return;
    if (!node->is_boolean()) {
        throw std::runtime_error(
            ezmk::common::i18n::fmt(ezmk::common::i18n::I18nKey::config_err_bool_field_type,
                            {{"field", field}}));
    }
    out = node->as_boolean()->get();
}


// 1.5.0-dev.6 R-05/R-08: strict typed readers + basename validation.
static bool is_safe_basename(const std::string& s) {
    if (s.empty() || s == "." || s == "..") return false;
    if (s.find('/') != std::string::npos || s.find('\\') != std::string::npos)
        return false;
    if (s.size() >= 2 && s[1] == ':') return false;  // drive letter
    return true;
}

static void read_strict_string(const toml::table& t, const char* key,
                               const char* field, std::string& out) {
    auto* n = t.get(key);
    if (!n) return;
    auto v = n->value<std::string>();
    if (!v) {
        throw std::runtime_error(std::string(field) + " must be a string");
    }
    out = *v;
}

static void read_strict_int(const toml::table& t, const char* key,
                            const char* field, int& out, int min_v, int max_v) {
    auto* n = t.get(key);
    if (!n) return;
    auto v = n->value<int64_t>();
    if (!v) {
        throw std::runtime_error(std::string(field) + " must be an integer");
    }
    if (*v < min_v || *v > max_v) {
        throw std::runtime_error(std::string(field) + " is out of range");
    }
    out = static_cast<int>(*v);
}

static void parse_project(const toml::table& root, EzConfig& cfg) {
    // [project]
    if (auto proj = root["project"].as_table()) {
        if (auto name = (*proj)["name"].value<std::string>()) {
            cfg.project.name = *name;
            // 1.5.0: `name` becomes a path segment (build output basename,
            // install include dir). Unvalidated, name = "../../x" wrote the
            // executable above the project root and created install dirs
            // outside the prefix. output_name already had this check.
            if (!is_safe_basename(cfg.project.name)) {
                throw std::runtime_error(
                    "project.name must be a safe basename (no path "
                    "separators, '..', or drive letter)");
            }
        }
        if (auto type = (*proj)["type"].value<std::string>()) {
            // Validate type
            if (*type != "executable" && *type != "static" &&
                *type != "shared" && *type != "utils") {
                throw std::runtime_error(
                    ezmk::common::i18n::fmt(ezmk::common::i18n::I18nKey::config_err_invalid_type,
                                    {{"type", *type}}));
            }
            cfg.project.type = *type;
        }
        if (auto ver = (*proj)["version"].value<std::string>()) {
            cfg.project.version = *ver;
        }
        if (auto lang = (*proj)["language"].value<std::string>()) {
            cfg.project.language = *lang;
        }
        // 1.1.0-dev.4: stdlib (optional, default "libstdc++")
        if (auto sl = (*proj)["stdlib"].value<std::string>()) {
            cfg.project.stdlib = normalize_stdlib(*sl);
        }
        // 0.9.7+: header_only — skip compilation for header-only packages
        read_optional_bool(proj->get("header_only"), "project.header_only",
                           cfg.project.header_only);
        // 0.9.7+: precompiled — use lib/*.a directly, skip compilation
        read_optional_bool(proj->get("precompiled"), "project.precompiled",
                           cfg.project.precompiled);
        // 1.2.0-dev.10: precompiled_strict — refuse ABI-unsafe toolchain fallback
        read_optional_bool(proj->get("precompiled_strict"),
                           "project.precompiled_strict",
                           cfg.project.precompiled_strict);
        // 1.5.0-dev.2: per-project build directory (empty = global default).
        // 1.5.0-pre.1 (B-03/R-17): strict type + NUL validation. Keep the
        // bracket form so scripts/check_man_sync.py still sees the key.
        if (auto* bd = (*proj)["build_dir"].node()) {
            auto v = bd->value<std::string>();
            if (!v) {
                throw std::runtime_error("project.build_dir must be a string");
            }
            cfg.project.build_dir = *v;
            if (cfg.project.build_dir.find('\0') != std::string::npos) {
                throw std::runtime_error("project.build_dir contains a NUL byte");
            }
        }
        // 1.5.0-dev.5: artifact basename (empty = project name).
        read_strict_string(*proj, "output_name", "project.output_name",
                           cfg.project.output_name);
        if (!cfg.project.output_name.empty() &&
            !is_safe_basename(cfg.project.output_name)) {
            throw std::runtime_error(
                "project.output_name must be a safe basename");
        }
    }
}

static void parse_compile(const toml::table& root, EzConfig& cfg) {
    // [compile]
    if (auto comp = root["compile"].as_table()) {
        cfg.compile.flags = extract_string_array(comp->get("flags"), "compile.flags");
        cfg.compile.msvc_flags = extract_string_array(comp->get("msvc_flags"), "compile.msvc_flags");

        // Try new field name "include_dirs" first, fall back to old "include_dir"
        // 1.4.0-dev.5: a non-array include_dirs (`include_dirs = "inc"`) must
        // not silently fall through to the legacy field — reject it (the old
        // `is_array()` gate treated the typo as "field absent").
        auto inc_dirs = comp->get("include_dirs");
        if (inc_dirs) {
            if (!inc_dirs->is_array()) {
                throw std::runtime_error(
                    ezmk::common::i18n::fmt(ezmk::common::i18n::I18nKey::config_err_array_field_type,
                              {{"field", "compile.include_dirs"}}));
            }
            cfg.compile.include_dirs = extract_string_array(inc_dirs, "compile.include_dirs");
        } else {
            cfg.compile.include_dirs = extract_string_array(comp->get("include_dir"), "compile.include_dir");
        }
        validate_glob_specs("compile.include_dirs", cfg.compile.include_dirs);

        // 0.2.2+: src_dirs — multiple source directories
        cfg.compile.src_dirs = extract_string_array(comp->get("src_dirs"), "compile.src_dirs");
        validate_glob_specs("compile.src_dirs", cfg.compile.src_dirs);

        // 0.2.2+: ezmk_macros — inject EZMK_* standard macros (default true)
        if (auto ezm = comp->get("ezmk_macros")) {
            if (ezm->is_boolean()) {
                cfg.compile.ezmk_macros = ezm->as_boolean()->get();
            } else {
                throw std::runtime_error(
                    ezmk::common::i18n::get(ezmk::common::i18n::I18nKey::config_err_ezmk_macros_type));
            }
        }

        // 1.1.0: deterministic — reproducible builds
        read_optional_bool(comp->get("deterministic"), "compile.deterministic",
                           cfg.compile.deterministic);

        // 1.1.0: source_date_epoch — SOURCE_DATE_EPOCH override
        // 1.2.0-dev.11: negative values were silently ignored — reject them.
        if (auto sde = (*comp)["source_date_epoch"].value<int64_t>()) {
            if (*sde < 0) {
                throw std::runtime_error(
                    ezmk::common::i18n::get(ezmk::common::i18n::I18nKey::config_err_invalid_source_date_epoch));
            }
            cfg.compile.source_date_epoch = static_cast<uint64_t>(*sde);
        }

        // 1.1.1: compile_commands — auto-generate compile_commands.json after build
        read_optional_bool(comp->get("compile_commands"),
                           "compile.compile_commands",
                           cfg.compile.compile_commands);

        // 1.2.0-dev.3: default_profile — default profile when no --profile given
        if (auto dp = (*comp)["default_profile"].value<std::string>()) {
            cfg.compile.default_profile = *dp;
        }

        // 1.5.0-dev.5: [compile].jobs — 0 = auto, -1 (absent) = use global.
        read_strict_int(*comp, "jobs", "compile.jobs", cfg.compile.jobs,
                        0, 1024);
    }

    // Apply default for include_dirs if empty
    if (cfg.compile.include_dirs.empty()) {
        cfg.compile.include_dirs = {"include"};
    }

    // Apply default for src_dirs if empty (0.2.2+)
    if (cfg.compile.src_dirs.empty()) {
        cfg.compile.src_dirs = {"src"};
    }
    // 1.4.10: strip the opt-in "/**" recursive marker — before the @link:
    // resolution below, so "@link:shared/src/**" resolves the stripped path.
    split_source_dir_specs(cfg.compile.src_dirs, cfg.compile.src_dirs_recursive);

    // 0.2.2+: validate src_dirs is not explicitly set to empty
    // (check the raw TOML to distinguish "not set" from "set to []")
    if (auto comp = root["compile"].as_table()) {
        auto raw_src_dirs = comp->get("src_dirs");
        if (raw_src_dirs && raw_src_dirs->is_array() &&
            raw_src_dirs->as_array()->size() == 0) {
            throw std::runtime_error(
                ezmk::common::i18n::get(ezmk::common::i18n::I18nKey::config_err_empty_src_dirs));
        }
    }

    // 0.2.2+: [compile.macros] — semantic macro definitions.
    // 1.5.0-dev.12 (A-13): a non-table value must fail, not be ignored.
    const auto macros_view = root["compile"]["macros"];
    if (macros_view) {
        const toml::table* macros_node = macros_view.as_table();
        if (!macros_node) {
            throw std::runtime_error("compile.macros must be a table");
        }
        for (auto& [key, val] : *macros_node) {
            std::string macro_key(key.str());
            if (!is_valid_macro_name(macro_key)) {
                throw std::runtime_error(
                    ezmk::common::i18n::fmt(ezmk::common::i18n::I18nKey::config_err_invalid_macro,
                                    {{"name", macro_key}}));
            }
            std::string macro_val;
            if (val.is_string()) {
                macro_val = val.as_string()->get();
            } else if (val.is_integer()) {
                macro_val = std::to_string(val.as_integer()->get());
            } else if (val.is_boolean()) {
                if (!val.as_boolean()->get()) continue; // false → skip
                macro_val = "1";
            } else {
                throw std::runtime_error(
                    ezmk::common::i18n::fmt(ezmk::common::i18n::I18nKey::config_err_macros_val_type,
                                    {{"key", macro_key}}));
            }
            cfg.compile.macros[macro_key] = macro_val;
        }
    }
}

static void parse_link(const toml::table& root, EzConfig& cfg) {
    // [link]
    if (auto link = root["link"].as_table()) {
        cfg.link.flags = extract_string_array(link->get("flags"), "link.flags");
        cfg.link.msvc_flags = extract_string_array(link->get("msvc_flags"), "link.msvc_flags");
        cfg.link.link_dirs = extract_string_array(link->get("link_dirs"), "link.link_dirs");
        // 1.5.1: [link].targets is the canonical key; [link].system_target is
        // deprecated but still read (removed in 2.0.0). If both are present,
        // the new key wins and the old one is ignored.
        const auto* targets_node = link->get("targets");
        const auto* legacy_node = link->get("system_target");
        if (targets_node) {
            cfg.link.targets = extract_string_array(targets_node, "link.targets");
            if (legacy_node) {
                ezmk::common::warn(ezmk::common::i18n::I18nKey::link_system_target_deprecated);
            }
        } else if (legacy_node) {
            cfg.link.targets = extract_string_array(legacy_node, "link.system_target");
            ezmk::common::warn(ezmk::common::i18n::I18nKey::link_system_target_deprecated);
        }
    }
}

static void parse_depends(const toml::table& root, EzConfig& cfg) {
    // [depends]
    if (auto deps = root["depends"].as_table()) {
        cfg.depends.libs = extract_depends_array(deps->get("lib"));
        // 0.2.2+: optional dependencies
        cfg.depends.want = extract_depends_array(deps->get("want"));
        // 1.3.0-dev.1: workspace sibling dependencies — plain member refs
        // (basename or relative path), validated by workspace::validate_ws_deps.
        cfg.depends.workspace =
            extract_string_array(deps->get("workspace"), "depends.workspace");
    }
}

// 1.4.9: accepted object-archive paths — the suffix selects the archiver.
static bool is_obj_archive_path(const std::string& path) {
    auto ends_with_ci = [&](const std::string& suffix) {
        if (path.size() < suffix.size()) return false;
        size_t off = path.size() - suffix.size();
        for (size_t i = 0; i < suffix.size(); ++i) {
            if (std::tolower(static_cast<unsigned char>(path[off + i])) !=
                std::tolower(static_cast<unsigned char>(suffix[i])))
                return false;
        }
        return true;
    };
    return ends_with_ci(".zip") || ends_with_ci(".tar.gz") || ends_with_ci(".tgz");
}

static void parse_profiles(const toml::table& root, EzConfig& cfg) {
    // 0.2.3+: [compile.profile.<name>] — build configuration profiles
    if (auto comp = root["compile"].as_table()) {
        // 1.5.0-dev.12 (A-13): [compile.profile] must be a table.
        if (const auto pv = (*comp)["profile"]; pv && !pv.is_table()) {
            throw std::runtime_error("compile.profile must be a table");
        }
        if (auto profiles = (*comp)["profile"].as_table()) {
            for (auto& [key, val] : *profiles) {
                std::string profile_name(key.str());
                if (!is_valid_profile_name(profile_name)) {
                    throw std::runtime_error(
                        profile_name.empty()
                            ? ezmk::common::i18n::get(ezmk::common::i18n::I18nKey::config_err_empty_profile)
                            : ezmk::common::i18n::fmt(ezmk::common::i18n::I18nKey::config_err_invalid_profile,
                                              {{"name", profile_name}}));
                }

                ProfileConfig pc;
                // 1.5.0-dev.12 (A-13): a profile must be a table.
                const toml::table* prof_table = val.as_table();
                if (!prof_table) {
                    throw std::runtime_error(
                        "compile.profile." + profile_name + " must be a table");
                }
                {
                    pc.flags = extract_string_array(prof_table->get("flags"), "profile.flags");
                    pc.msvc_flags = extract_string_array(prof_table->get("msvc_flags"), "profile.msvc_flags");

                    // Parse macros sub-table within profile
                    if (const auto pmv = (*prof_table)["macros"]; pmv && !pmv.is_table()) {
                        throw std::runtime_error(
                            "compile.profile." + profile_name + ".macros must be a table");
                    }
                    if (auto macros_node = (*prof_table)["macros"].as_table()) {
                        for (auto& [mk, mv] : *macros_node) {
                            std::string macro_key(mk.str());
                            if (!is_valid_macro_name(macro_key)) {
                                throw std::runtime_error(
                                    ezmk::common::i18n::fmt(ezmk::common::i18n::I18nKey::config_err_invalid_macro,
                                                    {{"name", macro_key}}));
                            }
                            std::string macro_val;
                            if (mv.is_string()) {
                                macro_val = mv.as_string()->get();
                            } else if (mv.is_integer()) {
                                macro_val = std::to_string(mv.as_integer()->get());
                            } else if (mv.is_boolean()) {
                                if (!mv.as_boolean()->get()) continue;
                                macro_val = "1";
                            } else {
                                throw std::runtime_error(
                                    ezmk::common::i18n::fmt(ezmk::common::i18n::I18nKey::config_err_macros_val_type,
                                                    {{"key", macro_key}}));
                            }
                            pc.macros[macro_key] = macro_val;
                        }
                    }

                    // 1.4.9: export_objs — boolean (default archive) or archive path.
                    if (auto en = (*prof_table)["export_objs"]) {
                        if (en.is_boolean()) {
                            pc.export_objs = en.as_boolean()->get();
                        } else if (en.is_string()) {
                            std::string v = en.as_string()->get();
                            if (!v.empty()) {
                                if (!is_obj_archive_path(v)) {
                                    throw std::runtime_error(
                                        ezmk::common::i18n::fmt(ezmk::common::i18n::I18nKey::config_err_profile_export_objs_ext,
                                                        {{"name", profile_name}, {"value", v}}));
                                }
                                pc.export_objs = true;
                                pc.export_objs_path = v;
                            }
                        } else {
                            throw std::runtime_error(
                                ezmk::common::i18n::fmt(ezmk::common::i18n::I18nKey::config_err_profile_export_objs_type,
                                                {{"name", profile_name}}));
                        }
                    }
                }
                cfg.compile_profiles[profile_name] = std::move(pc);
            }
        }
    }

    // 0.2.3+: [link.profile.<name>] — link configuration profiles
    if (auto link = root["link"].as_table()) {
        // 1.5.0-dev.12 (A-13): [link.profile] must be a table.
        if (const auto pv = (*link)["profile"]; pv && !pv.is_table()) {
            throw std::runtime_error("link.profile must be a table");
        }
        if (auto profiles = (*link)["profile"].as_table()) {
            for (auto& [key, val] : *profiles) {
                std::string profile_name(key.str());
                if (!is_valid_profile_name(profile_name)) {
                    throw std::runtime_error(
                        profile_name.empty()
                            ? ezmk::common::i18n::get(ezmk::common::i18n::I18nKey::config_err_empty_profile)
                            : ezmk::common::i18n::fmt(ezmk::common::i18n::I18nKey::config_err_invalid_profile,
                                              {{"name", profile_name}}));
                }

                ProfileLinkConfig plc;
                // 1.5.0-dev.12 (A-13): a link profile must be a table.
                const toml::table* prof_table = val.as_table();
                if (!prof_table) {
                    throw std::runtime_error(
                        "link.profile." + profile_name + " must be a table");
                }
                plc.flags = extract_string_array(prof_table->get("flags"), "profile.flags");
                plc.msvc_flags = extract_string_array(prof_table->get("msvc_flags"), "profile.msvc_flags");
                cfg.link_profiles[profile_name] = std::move(plc);
            }
        }
    }
}

static void parse_hooks(const toml::table& root, EzConfig& cfg) {
    // 0.2.3+: [hooks] — pre/post-build Lua hook scripts
    if (auto hooks = root["hooks"].as_table()) {
        if (auto pre = (*hooks)["pre_build"].value<std::string>()) {
            cfg.hooks.pre_build = *pre;
        }
        if (auto post = (*hooks)["post_build"].value<std::string>()) {
            cfg.hooks.post_build = *post;
        }
        if (auto fail = (*hooks)["on_failure"].value<std::string>()) {
            cfg.hooks.on_failure = *fail;
        }
    }
}

static void parse_install(const toml::table& root, EzConfig& cfg) {
    // 1.1.0: [install] — project install configuration
    if (auto inst = root["install"].as_table()) {
        if (auto v = (*inst)["prefix"].value<std::string>())
            cfg.install.prefix = *v;
        if (auto v = (*inst)["bindir"].value<std::string>())
            cfg.install.bindir = *v;
        if (auto v = (*inst)["libdir"].value<std::string>())
            cfg.install.libdir = *v;
        if (auto v = (*inst)["includedir"].value<std::string>())
            cfg.install.includedir = *v;
        if (auto v = (*inst)["sharedir"].value<std::string>())
            cfg.install.sharedir = *v;
    }
    // Apply defaults for install section
    if (cfg.install.bindir.empty()) cfg.install.bindir = "bin";
    if (cfg.install.libdir.empty()) cfg.install.libdir = "lib";
    if (cfg.install.includedir.empty()) cfg.install.includedir = "include";
    if (cfg.install.sharedir.empty()) cfg.install.sharedir = "share";
    if (cfg.install.prefix.empty()) {
        // 1.5.0-dev.10: user/global default before the platform default.
        cfg.install.prefix = runtime_config().settings.install_prefix;
    }
    if (cfg.install.prefix.empty()) {
#ifdef EZMK_WIN
        const char* appdata = std::getenv("LOCALAPPDATA");
        if (appdata) cfg.install.prefix = std::string(appdata) + "\\ezmk";
        else cfg.install.prefix = (ezmk::common::get_home_dir() / "AppData/Local/ezmk").string();
#else
        cfg.install.prefix = (ezmk::common::get_home_dir() / ".local").string();
#endif
    }
    // 1.1.3 C2: 仅 `~/`（或 `~\`）与单独 `~` 展开；`"~abc"` 这类非 `~/` 前缀
    // 不再被误截断（原逻辑把 `"~abc"` 截成 `"c"`）。
    const std::string& prefix = cfg.install.prefix;
    if (prefix.size() > 1 && prefix[0] == '~' && (prefix[1] == '/' || prefix[1] == '\\')) {
        cfg.install.prefix = (ezmk::common::get_home_dir() / prefix.substr(2)).string();
    } else if (prefix == "~") {
        cfg.install.prefix = ezmk::common::get_home_dir().string();
    }
}

static void parse_test(const toml::table& root, EzConfig& cfg,
                       const fs::path& file) {
    // 1.1.0-dev.6: [test] — test configuration
    if (auto test = root["test"].as_table()) {
        cfg.test.dirs = extract_string_array(test->get("dirs"), "test.dirs");
        validate_glob_specs("test.dirs", cfg.test.dirs);
        if (auto fw = (*test)["framework"].value<std::string>()) {
            // Normalize framework name (case-insensitive, reuse normalize_lang)
            cfg.test.framework = normalize_lang(*fw);
        }
        cfg.test.flags = extract_string_array(test->get("flags"), "test.flags");
        // 1.2.0-dev.12: default_profile — default profile when no --profile given
        if (auto dp = (*test)["default_profile"].value<std::string>()) {
            cfg.test.default_profile = *dp;
        }
        // 1.2.0-dev.12: test-only include dirs (-I, resolved relative to project root)
        cfg.test.include_dirs = extract_string_array(test->get("include_dirs"), "test.include_dirs");
        validate_glob_specs("test.include_dirs", cfg.test.include_dirs);
        // 1.2.0-dev.12: test-only link targets (-l system libraries)
        cfg.test.link_targets = extract_string_array(test->get("link_targets"), "test.link_targets");
        // 1.5.0-dev.5: per-test timeout (0 = no timeout) / default report dir.
        read_strict_int(*test, "timeout", "test.timeout", cfg.test.timeout,
                        0, 86400);
        read_strict_string(*test, "report_dir", "test.report_dir",
                           cfg.test.report_dir);
        validate_no_nul(file, "test.report_dir", cfg.test.report_dir);
    }
    // Apply defaults for test section
    if (cfg.test.dirs.empty()) cfg.test.dirs = {"test"};
    // 1.4.10: same "/**" opt-in for test source directories.
    split_source_dir_specs(cfg.test.dirs, cfg.test.dirs_recursive);
    // 1.4.2 F-06: normalize the framework even when the key is absent. The
    // built-in default is lowercase "catch2" while dispatch compares uppercase
    // names, so omitting [test].framework made `ezmk test` fatal with
    // "unknown test framework" — the documented default never worked.
    cfg.test.framework = normalize_lang(cfg.test.framework);
}

static void parse_utils(const toml::table& root, EzConfig& cfg) {
    // [utils] (only relevant for type = "utils")
    if (auto utils = root["utils"].as_table()) {
        cfg.utils.tools = extract_string_array(utils->get("tools"), "utils.tools");

        // 0.2.5+: [utils.permissions] — fine-grained read/write/run control.
        // Presence of the sub-table switches on the deny/allow/ask model;
        // absence keeps the legacy unrestricted behavior.
        // 1.5.0-dev.12 (A-13): permissions must be a table and network a bool —
        // a typo used to silently keep the legacy unrestricted model.
        if (const auto pv = (*utils)["permissions"]) {
            const toml::table* perms = pv.as_table();
            if (!perms) {
                throw std::runtime_error("utils.permissions must be a table");
            }
            UtilsPermissions up;
            up.read       = extract_string_array(perms->get("read"), "permissions.read");
            up.read_deny  = extract_string_array(perms->get("read_deny"), "permissions.read_deny");
            up.write      = extract_string_array(perms->get("write"), "permissions.write");
            up.write_deny = extract_string_array(perms->get("write_deny"), "permissions.write_deny");
            up.run        = extract_string_array(perms->get("run"), "permissions.run");
            up.run_deny   = extract_string_array(perms->get("run_deny"), "permissions.run_deny");
            if (auto net = perms->get("network")) {
                if (!net->is_boolean()) {
                    throw std::runtime_error(
                        "utils.permissions.network must be a boolean");
                }
                up.network = net->as_boolean()->get();
            }
            cfg.utils.permissions = std::move(up);
        }
    }
}

// 1.4.0-dev.2: [pkg] — package-management configuration.
static void parse_pkg(const toml::table& root, EzConfig& cfg) {
    if (auto pkg = root["pkg"].as_table()) {
        read_optional_bool(pkg->get("strict_std_check"), "pkg.strict_std_check",
                           cfg.pkg.strict_std_check);
        // 1.5.0-dev.5: [pkg].auto_install (absent = use global default).
        if (auto ai = pkg->get("auto_install")) {
            if (!ai->is_boolean()) {
                throw std::runtime_error(
                    "pkg.auto_install must be a boolean");
            }
            cfg.pkg.has_auto_install = true;
            cfg.pkg.auto_install = ai->as_boolean()->get();
        }
    }
}

// 1.5.0-dev.5: [watch] — debounce / extra ignore prefixes.
static void parse_watch(const toml::table& root, EzConfig& cfg) {
    if (auto watch = root["watch"].as_table()) {
        int debounce = cfg.watch.debounce_ms;
        read_strict_int(*watch, "debounce_ms", "watch.debounce_ms",
                        debounce, 0, 5000);
        if (debounce != 0 && debounce < 50) {
            throw std::runtime_error(
                "watch.debounce_ms must be 0 or 50..5000");
        }
        cfg.watch.debounce_ms = debounce;
        cfg.watch.ignore = extract_string_array(watch->get("ignore"),
                                                 "watch.ignore");
    }
}

// 1.5.0-dev.5: [pack] — format / output dir / name / extra excludes.
static void parse_pack(const toml::table& root, EzConfig& cfg,
                       const fs::path& file) {
    if (auto pack = root["pack"].as_table()) {
        std::string fmt = cfg.pack.format;
        read_strict_string(*pack, "format", "pack.format", fmt);
        if (!fmt.empty()) {
            for (auto& c : fmt) {
                c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            }
            if (fmt == "tgz") fmt = "tar.gz";
            if (fmt != "tar.gz" && fmt != "zip") {
                throw std::runtime_error(
                    "pack.format must be 'tar.gz', 'tgz' or 'zip'");
            }
            cfg.pack.format = fmt;
        }
        read_strict_string(*pack, "output_dir", "pack.output_dir",
                           cfg.pack.output_dir);
        validate_no_nul(file, "pack.output_dir", cfg.pack.output_dir);
        read_strict_string(*pack, "name", "pack.name", cfg.pack.name);
        validate_no_nul(file, "pack.name", cfg.pack.name);
        if (!cfg.pack.name.empty() && !is_safe_basename(cfg.pack.name)) {
            throw std::runtime_error("pack.name must be a safe basename");
        }
        cfg.pack.exclude = extract_string_array(pack->get("exclude"),
                                                 "pack.exclude");
    }
}

EzConfig parse_config(const fs::path& toml_path) {
    EzConfig cfg;

    if (!ezmk::common::file_exists(toml_path)) {
        throw std::runtime_error("config file not found: " + toml_path.string());
    }

    // toml++ with exceptions: throws on parse error, returns table on success
    toml::table root;
    try {
        root = toml::parse_file(toml_path.string());
    } catch (const toml::parse_error& e) {
        // e.what() includes file path, line, and column info
        throw std::runtime_error(
            std::string("failed to parse ") + toml_path.string() + ":\n  " + e.what());
    }

    // 1.5.0-dev.12 (A-13): a section written with the wrong TOML type (e.g.
    // `test = "x"` or `[compile] macros = [...]`) used to be silently treated
    // as absent, so the user's configuration was ignored. Reject it up front.
    static const char* const kTableSections[] = {
        "project", "compile", "link", "depends", "hooks",
        "install", "test", "utils", "pkg", "watch", "pack"};
    for (const char* section : kTableSections) {
        const auto* node = root.get(section);
        if (node && !node->is_table()) {
            throw std::runtime_error(
                "config section [" + std::string(section) +
                "] must be a table in " + toml_path.string());
        }
    }

    // [project] + required version
    parse_project(root, cfg);
    if (cfg.project.version.empty()) {
        throw std::runtime_error(
            ezmk::common::i18n::get(ezmk::common::i18n::I18nKey::config_err_missing_ver));
    }
    // 1.5.0-dev.12 (A-24): a missing name used to surface only during the build
    // (as an empty artifact basename); fail at parse time with the file name.
    if (cfg.project.name.empty()) {
        throw std::runtime_error(
            "project.name is required in " + toml_path.string());
    }

    // [compile] / [link] / [depends]
    parse_compile(root, cfg);
    parse_link(root, cfg);
    parse_depends(root, cfg);

    // [compile.profile.*] / [link.profile.*]
    parse_profiles(root, cfg);

    // [hooks]
    parse_hooks(root, cfg);

    // [install]
    parse_install(root, cfg);

    // [test]
    parse_test(root, cfg, toml_path);

    // [utils]
    parse_utils(root, cfg);

    // [pkg] (1.4.0-dev.2)
    parse_pkg(root, cfg);
    // [watch] / [pack] (1.5.0-dev.5)
    parse_watch(root, cfg);
    parse_pack(root, cfg, toml_path);

    // 1.1.0-dev.5: Resolve @link: references in path arrays
    {
        auto project_root = toml_path.parent_path();
        auto links = load_links_json(project_root);
        if (!links.empty()) {
            // Helper to resolve a single path entry
            auto resolve = [&](std::string& entry) {
                auto ref = ezmk::common::parse_link_syntax(entry);
                if (ref.name.empty()) return; // not a @link: reference

                fs::path resolved = resolve_link_path(ref.name, ref.sub_path, links);
                entry = resolved.string();
            };

            // Resolve @link: in src_dirs
            for (auto& d : cfg.compile.src_dirs) {
                resolve(d);
            }
            // Resolve @link: in include_dirs
            for (auto& d : cfg.compile.include_dirs) {
                resolve(d);
            }
            // Resolve @link: in link_dirs
            for (auto& d : cfg.link.link_dirs) {
                resolve(d);
            }
        }
    }

    // 1.2.0-dev.11: validate default_profile references at parse time — a typo
    // like "relese" used to surface only deep in build/test with a confusing
    // error. A profile is valid if it exists in compile OR link profiles (the
    // shared apply_profile accepts both).
    {
        auto check_default = [&](const std::string& profile, const char* field) {
            if (profile.empty()) return;
            if (cfg.compile_profiles.find(profile) == cfg.compile_profiles.end() &&
                cfg.link_profiles.find(profile) == cfg.link_profiles.end()) {
                throw std::runtime_error(
                    ezmk::common::i18n::fmt(ezmk::common::i18n::I18nKey::config_err_unknown_profile,
                              {{"field", field}, {"profile", profile}}));
            }
        };
        check_default(cfg.compile.default_profile, "compile.default_profile");
        check_default(cfg.test.default_profile, "test.default_profile");
    }

    return cfg;
}

void write_default_config(const fs::path& toml_path, std::string_view project_name,
                          std::string_view project_type) {
    std::string content;
    // 1.1.2 C5: project name/type are user-controlled — escape for TOML so a
    // name containing `"` or a newline cannot produce invalid/injected config.
    content += "[project]\n";
    content += "name = ";
    content += ezmk::common::toml_quote(project_name);
    content += "\n";
    content += "type = ";
    content += ezmk::common::toml_quote(project_type);
    content += "\n";
    // 1.5.0-dev.3: project-new defaults come from [settings].
    const auto& settings = runtime_config().settings;
    const std::string version =
        settings.default_project_version.empty()
            ? std::string("0.1.0")
            : settings.default_project_version;
    const std::string language =
        settings.default_language.empty() ? std::string("C++17")
                                          : settings.default_language;
    content += "version = ";
    content += ezmk::common::toml_quote(version);
    content += "\n";
    content += "language = ";
    content += ezmk::common::toml_quote(language);
    content += "\n";
    content += "\n";
    content += "[compile]\n";
    content += "flags = [";
    for (size_t i = 0; i < settings.default_compile_flags.size(); ++i) {
        if (i) content += ", ";
        content += ezmk::common::toml_quote(settings.default_compile_flags[i]);
    }
    content += "]\n";
    content += "default_profile = \"debug\"\n";
    content += "include_dirs = [\"include\"]\n";
    content += "\n";
    content += "[compile.profile.debug]\n";
    content += "flags = [\"-g\", \"-O0\"]\n";
    content += "msvc_flags = [\"/Zi\", \"/Od\"]\n";
    content += "\n";
    content += "[compile.profile.release]\n";
    content += "flags = [\"-O2\", \"-DNDEBUG\"]\n";
    content += "msvc_flags = [\"/O2\", \"/DNDEBUG\"]\n";
    content += "export_objs = true              # 1.4.9+: release builds also emit build/obj_files.zip\n";
    content += "\n";
    content += "[link]\n";
    content += "flags = []\n";
    content += "link_dirs = []\n";
    content += "targets = []\n";
    content += "\n";
    content += "[depends]\n";
    content += "lib = []\n";

    if (project_type == "utils") {
        content += "\n";
        content += "[utils]\n";
        content += "tools = []\n";
    }

    // 1.2.1: commented-out [test] example — uncomment to enable `ezmk test`.
    // Pure TOML comments (zero parse impact); fields match TestConfig exactly,
    // including the 1.2.0-dev.12 additions (default_profile / include_dirs /
    // link_targets). Deliberately omits the deprecated [test].flags (removed
    // in 2.0.0) — the example only teaches the modern usage.
    content += "\n";
    content += "# [test]                     # enable project tests, then run `ezmk test`\n";
    content += "# framework = \"catch2\"       # \"catch2\" | \"ezmk\" (built-in framework)\n";
    content += "# dirs = [\"test\"]\n";
    content += "# default_profile = \"debug\"  # 1.2.0-dev.12+: default profile for tests\n";
    content += "# include_dirs = [\"test/helpers\"]   # test-only -I (1.2.0-dev.12+)\n";
    content += "# link_targets = [\"pthread\"]        # test-only -l (1.2.0-dev.12+)\n";

    if (!ezmk::common::file_write(toml_path, content)) {
        throw std::runtime_error("failed to write config file: " + toml_path.string());
    }
}

// ===================================================================
// 1.5.0-dev.1: two-level runtime configuration (system + user config.toml)
// ===================================================================
namespace {

constexpr const char* kGlobalConfigEnv = "EZMK_GLOBAL_CONFIG_DIR";
constexpr const char* kUserConfigEnv   = "EZMK_USER_CONFIG_DIR";

RuntimeConfig g_runtime_config;
bool g_runtime_loaded = false;

std::string env_value(const char* name) {
    const char* v = std::getenv(name);
    return (v && *v) ? std::string(v) : std::string();
}


[[noreturn]] void config_type_error(const fs::path& file, const char* field,
                                    const char* expected) {
    throw std::runtime_error("config field '" + std::string(field) + "' in " +
                             file.string() + " must be " + expected);
}

// 1.5.0-pre.1 (R-17): a NUL in a path/tool value truncates it at the Windows
// API boundary, so reject it uniformly at the config reader.
void validate_no_nul(const fs::path& file, const char* field,
                     const std::string& value) {
    if (value.find('\0') != std::string::npos) {
        throw std::runtime_error("config field '" + std::string(field) + "' in " +
                                 file.string() + " contains a NUL byte");
    }
}

void validate_enum(const fs::path& file, const char* field,
                   const std::string& value,
                   std::initializer_list<const char*> allowed) {
    for (const char* a : allowed) {
        if (value == a) return;
    }
    std::string list;
    for (const char* a : allowed) {
        if (!list.empty()) list += ", ";
        list += a;
    }
    throw std::runtime_error("invalid value '" + value + "' for config field '" +
                             field + "' in " + file.string() +
                             " (expected one of: " + list + ")");
}

bool is_known_base_dir_key(const std::string& k) {
    static const std::set<std::string> keys = {
        "installed_packages", "repo_cache", "examples", "logs"};
    return keys.count(k) != 0;
}

bool is_known_settings_key(const std::string& k) {
    static const std::set<std::string> keys = {
        "natural_language", "color_mode", "color_theme", "log_level",
        "ci_mode", "compiler_output", "linker_output",
        "cxx", "cc", "linker", "use_cache", "network_timeout", "retries",
        "proxy", "install_prefix",
        "initial_commit", "auto_init_git", "gen_gitignore", "gen_readme",
        "gen_agent_md", "gen_agent_skills", "default_project_type", "default_language",
        "default_project_version", "default_compile_flags", "build_dir",
        "default_jobs", "test_timeout", "test_report_dir",
        "watch_debounce_ms", "watch_ignore", "pack_format",
        "pack_output_dir", "pack_name", "pack_exclude", "default_pkg_scope",
        "auto_install_deps", "scan_skip_dirs", "git_path", "editor",
        "auto_pack"};
    return keys.count(k) != 0;
}

void read_string(const toml::table& t, const char* key, const char* field,
                 const fs::path& file, std::string& out) {
    auto* n = t.get(key);
    if (!n) return;
    auto v = n->value<std::string>();
    if (!v) config_type_error(file, field, "a string");
    out = *v;
}

void read_bool(const toml::table& t, const char* key, const char* field,
               const fs::path& file, bool& out) {
    auto* n = t.get(key);
    if (!n) return;
    auto v = n->value<bool>();
    if (!v) config_type_error(file, field, "a boolean");
    out = *v;
}

void read_int(const toml::table& t, const char* key, const char* field,
              const fs::path& file, int& out, int min_value, int max_value) {
    auto* n = t.get(key);
    if (!n) return;
    auto v = n->value<int64_t>();
    if (!v) config_type_error(file, field, "an integer");
    if (*v < min_value || *v > max_value) {
        throw std::runtime_error("config field '" + std::string(field) +
                                 "' in " + file.string() + " is out of range");
    }
    out = static_cast<int>(*v);
}

void read_initial_commit(const toml::table& t, const fs::path& file,
                         SettingsConfig& s) {
    auto* n = t.get("initial_commit");
    if (!n) return;
    if (auto b = n->value<bool>()) {
        s.initial_commit_enabled = *b;
        s.initial_commit_message.clear();
        return;
    }
    if (auto str = n->value<std::string>()) {
        s.initial_commit_enabled = true;
        s.initial_commit_message = *str;
        return;
    }
    config_type_error(file, "settings.initial_commit",
                      "a boolean or a string");
}

void parse_base_dir_table(const toml::table& t, BaseDirConfig& out,
                          const fs::path& file) {
    for (auto&& [k, v] : t) {
        (void)v;
        std::string key(k.str());
        if (!is_known_base_dir_key(key)) {
            throw std::runtime_error("unknown key '" + key +
                                     "' in [base_dir] of " + file.string());
        }
    }
    auto read_path = [&](const char* key, const char* field,
                         std::optional<fs::path>& dst) {
        auto* n = t.get(key);
        if (!n) return;
        auto v = n->value<std::string>();
        if (!v) config_type_error(file, field, "a string path");
        validate_no_nul(file, field, *v);
        // 1.5.0-pre.1 (R-13): an empty string is "not configured", not an
        // engaged empty path (which later broke log-dir creation).
        if (v->empty()) return;
        dst = fs::path(*v);
    };
    read_path("installed_packages", "base_dir.installed_packages",
              out.installed_packages);
    read_path("repo_cache", "base_dir.repo_cache", out.repo_cache);
    read_path("examples", "base_dir.examples", out.examples);
    read_path("logs", "base_dir.logs", out.logs);

    // 1.5.0-dev.2: resolve relative paths against the config file's directory
    // and expand "~" / "~/" / "~" (same rules as [install].prefix).
    auto resolve = [&](std::optional<fs::path>& p) {
        if (!p || p->empty()) return;
        fs::path v = *p;
        std::string s = v.string();
        if (s == "~") {
            v = ezmk::common::get_home_dir();
        } else if (s.size() > 1 && s[0] == '~' &&
                   (s[1] == '/' || s[1] == '\\')) {
            v = ezmk::common::get_home_dir() / s.substr(2);
        }
        if (v.is_relative()) {
            v = fs::absolute(file).parent_path() / v;
        }
        *p = v.lexically_normal();
    };
    resolve(out.installed_packages);
    resolve(out.repo_cache);
    resolve(out.examples);
    resolve(out.logs);
}

// 1.5.0-dev.8: normalize the bool|string skill-profile selector into a
// canonical comma list. Unknown tokens fail at load time so a typo never
// silently disables scaffolding.
std::string normalize_agent_skills(const std::string& raw,
                                   const fs::path& file) {
    bool claude = false, copilot = false, agents = false;
    std::string token;
    auto flush = [&]() {
        if (token.empty()) return;
        for (char& c : token) {
            c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        }
        if (token == "claude" || token == "claude-code") {
            claude = true;
        } else if (token == "copilot" || token == "github") {
            copilot = true;
        } else if (token == "agents" || token == "agent" ||
                   token == "codex" || token == "gemini") {
            agents = true;
        } else if (token == "all") {
            claude = copilot = agents = true;
        } else {
            throw std::runtime_error(
                "invalid value '" + token +
                "' for config field 'settings.gen_agent_skills' in " +
                file.string() +
                " (expected bool or a comma list of: claude, copilot, agents, all)");
        }
        token.clear();
    };
    for (char c : raw) {
        if (c == ',' || std::isspace(static_cast<unsigned char>(c))) {
            flush();
        } else {
            token += c;
        }
    }
    flush();
    std::string out;
    auto add = [&](const char* name) {
        if (!out.empty()) out += ",";
        out += name;
    };
    if (claude) add("claude");
    if (copilot) add("copilot");
    if (agents) add("agents");
    return out;
}

void read_gen_agent_skills(const toml::table& t, const fs::path& file,
                           SettingsConfig& s) {
    auto* n = t.get("gen_agent_skills");
    if (!n) return;
    if (n->is_boolean()) {
        s.gen_agent_skills = n->value<bool>().value()
                                 ? "claude,copilot,agents"
                                 : "";
        return;
    }
    if (n->is_string()) {
        s.gen_agent_skills = normalize_agent_skills(*n->value<std::string>(), file);
        return;
    }
    config_type_error(file, "settings.gen_agent_skills",
                      "a boolean or a string");
}

void parse_settings_table(const toml::table& t, SettingsConfig& s,
                          const fs::path& file) {
    for (auto&& [k, v] : t) {
        (void)v;
        std::string key(k.str());
        if (!is_known_settings_key(key)) {
            throw std::runtime_error("unknown key '" + key +
                                     "' in [settings] of " + file.string());
        }
    }
    read_string(t, "natural_language", "settings.natural_language", file,
                s.natural_language);
    read_string(t, "color_mode", "settings.color_mode", file, s.color_mode);
    validate_enum(file, "settings.color_mode", s.color_mode,
                  {"auto", "off", "16colors", "256colors", "truecolor"});
    read_string(t, "color_theme", "settings.color_theme", file, s.color_theme);
    // 1.5.0-dev.3: only the default theme exists for now.
    validate_enum(file, "settings.color_theme", s.color_theme, {"default"});
    read_string(t, "log_level", "settings.log_level", file, s.log_level);
    validate_enum(file, "settings.log_level", s.log_level,
                  {"off", "error", "warn", "info", "debug"});
    // 1.5.1: ci_mode is case-insensitive; parse_ci_mode throws on bad values.
    // 1.5.4 Q-08: only assign when THIS file contains the key. The user file
    // is parsed on top of the global SettingsConfig; an absent ci_mode used to
    // default to "off" and silently reset a global CI mode.
    if (t.get("ci_mode")) {
        std::string ci_mode_text;
        read_string(t, "ci_mode", "settings.ci_mode", file, ci_mode_text);
        try {
            s.ci_mode = parse_ci_mode(ci_mode_text);
        } catch (const std::exception& e) {
            throw std::runtime_error("config field 'settings.ci_mode' in " +
                                     file.string() + ": " + e.what());
        }
    }
    read_string(t, "compiler_output", "settings.compiler_output", file,
                s.compiler_output);
    validate_enum(file, "settings.compiler_output", s.compiler_output,
                  {"always", "warning", "error"});
    read_string(t, "linker_output", "settings.linker_output", file,
                s.linker_output);
    validate_enum(file, "settings.linker_output", s.linker_output,
                  {"always", "warning", "error"});

    read_string(t, "cxx", "settings.cxx", file, s.cxx);
    read_string(t, "cc", "settings.cc", file, s.cc);
    read_string(t, "linker", "settings.linker", file, s.linker);
    validate_no_nul(file, "settings.cxx", s.cxx);
    validate_no_nul(file, "settings.cc", s.cc);
    validate_no_nul(file, "settings.linker", s.linker);
    read_bool(t, "use_cache", "settings.use_cache", file, s.use_cache);
    read_int(t, "network_timeout", "settings.network_timeout", file,
             s.network_timeout, 0, 3600);
    read_int(t, "retries", "settings.retries", file, s.retries, 0, 10);
    read_string(t, "proxy", "settings.proxy", file, s.proxy);
    validate_no_nul(file, "settings.proxy", s.proxy);
    if (!s.proxy.empty() && s.proxy.rfind("http://", 0) != 0 &&
        s.proxy.rfind("https://", 0) != 0) {
        throw std::runtime_error("config field 'settings.proxy' in " +
                                 file.string() +
                                 " must start with http:// or https://");
    }
    read_string(t, "install_prefix", "settings.install_prefix", file,
                s.install_prefix);
    validate_no_nul(file, "settings.install_prefix", s.install_prefix);

    read_bool(t, "auto_init_git", "settings.auto_init_git", file,
              s.auto_init_git);
    read_bool(t, "gen_gitignore", "settings.gen_gitignore", file,
              s.gen_gitignore);
    read_bool(t, "gen_readme", "settings.gen_readme", file, s.gen_readme);
    read_bool(t, "gen_agent_md", "settings.gen_agent_md", file,
              s.gen_agent_md);
    read_gen_agent_skills(t, file, s);
    read_initial_commit(t, file, s);

    read_string(t, "default_project_type", "settings.default_project_type",
                file, s.default_project_type);
    validate_enum(file, "settings.default_project_type", s.default_project_type,
                  {"executable", "static", "shared", "utils"});
    read_string(t, "default_language", "settings.default_language", file,
                s.default_language);
    if (!s.default_language.empty()) {
        (void)parse_language(s.default_language);  // 1.5.0-dev.3: fail-fast
    }
    read_string(t, "default_project_version",
                "settings.default_project_version", file,
                s.default_project_version);
    if (s.default_project_version.empty()) {
        throw std::runtime_error(
            "config field 'settings.default_project_version' in " +
            file.string() + " must not be empty");
    }
    if (t.get("default_compile_flags")) {
        s.default_compile_flags = extract_string_array(
            t.get("default_compile_flags"), "settings.default_compile_flags");
    }

    read_string(t, "build_dir", "settings.build_dir", file, s.build_dir);
    validate_no_nul(file, "settings.build_dir", s.build_dir);
    if (!s.build_dir.empty()) {
        fs::path p(s.build_dir);
        // 1.5.0-pre.1 (R-09): a shared absolute build dir would make every
        // project write objects into the same directory. Require a project-
        // relative path; [project].build_dir may still be absolute.
        if (p.is_absolute() || p.has_root_name() || p.has_root_directory()) {
            throw std::runtime_error(
                "config field 'settings.build_dir' in " + file.string() +
                " must be a relative path (e.g. \"build\"); an absolute "
                "directory would be shared by every project");
        }
    }
    read_int(t, "default_jobs", "settings.default_jobs", file, s.default_jobs,
             0, 1024);
    read_int(t, "test_timeout", "settings.test_timeout", file, s.test_timeout,
             0, 86400);
    if (t.get("test_timeout")) s.has_test_timeout = true;
    read_string(t, "test_report_dir", "settings.test_report_dir", file,
                s.test_report_dir);
    validate_no_nul(file, "settings.test_report_dir", s.test_report_dir);
    read_int(t, "watch_debounce_ms", "settings.watch_debounce_ms", file,
             s.watch_debounce_ms, 0, 5000);
    if (s.watch_debounce_ms != 0 && s.watch_debounce_ms < 50) {
        throw std::runtime_error(
            "config field 'settings.watch_debounce_ms' in " + file.string() +
            " must be 0 or 50..5000");
    }
    if (t.get("watch_ignore")) {
        s.watch_ignore = extract_string_array(t.get("watch_ignore"),
                                              "settings.watch_ignore");
    }

    read_string(t, "pack_format", "settings.pack_format", file, s.pack_format);
    // 1.5.0-pre.1 (R-12): normalize exactly like [pack].format / --format.
    for (auto& c : s.pack_format) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    if (s.pack_format == "tgz") s.pack_format = "tar.gz";
    validate_enum(file, "settings.pack_format", s.pack_format,
                  {"tar.gz", "zip"});
    read_string(t, "pack_output_dir", "settings.pack_output_dir", file,
                s.pack_output_dir);
    validate_no_nul(file, "settings.pack_output_dir", s.pack_output_dir);
    read_string(t, "pack_name", "settings.pack_name", file, s.pack_name);
    validate_no_nul(file, "settings.pack_name", s.pack_name);
    if (t.get("pack_exclude")) {
        s.pack_exclude = extract_string_array(t.get("pack_exclude"),
                                              "settings.pack_exclude");
    }

    read_string(t, "default_pkg_scope", "settings.default_pkg_scope", file,
                s.default_pkg_scope);
    validate_enum(file, "settings.default_pkg_scope", s.default_pkg_scope,
                  {"project", "user", "global"});
    read_bool(t, "auto_install_deps", "settings.auto_install_deps", file,
              s.auto_install_deps);
    if (t.get("scan_skip_dirs")) {
        s.scan_skip_dirs = extract_string_array(t.get("scan_skip_dirs"),
                                                "settings.scan_skip_dirs");
    }

    read_string(t, "git_path", "settings.git_path", file, s.git_path);
    validate_no_nul(file, "settings.git_path", s.git_path);
    read_string(t, "editor", "settings.editor", file, s.editor);
    validate_no_nul(file, "settings.editor", s.editor);
    read_bool(t, "auto_pack", "settings.auto_pack", file, s.auto_pack);
}

void parse_runtime_file(const fs::path& file, BaseDirConfig& dirs,
                        SettingsConfig& settings) {
    toml::table tbl;
    try {
        tbl = toml::parse_file(file.string());
    } catch (const toml::parse_error& e) {
        // 1.5.0-pre.1 (B-09): keep toml++'s line/column information.
        throw std::runtime_error("failed to parse " + file.string() + ": " +
                                 std::string(e.what()));
    }
    for (auto&& [k, v] : tbl) {
        (void)v;
        std::string key(k.str());
        if (key != "base_dir" && key != "settings") {
            throw std::runtime_error("unknown top-level key '" + key +
                                     "' in " + file.string());
        }
    }
    if (auto* n = tbl.get("base_dir")) {
        auto* sub = n->as_table();
        if (!sub) config_type_error(file, "base_dir", "a table");
        parse_base_dir_table(*sub, dirs, file);
    }
    if (auto* n = tbl.get("settings")) {
        auto* sub = n->as_table();
        if (!sub) config_type_error(file, "settings", "a table");
        parse_settings_table(*sub, settings, file);
    }
}

// 1.5.1: EZMK_CI_MODE overrides [settings].ci_mode. std::getenv(nullptr) and
// an empty value both mean "not set"; invalid values fail fast.
static void apply_ci_mode_env(SettingsConfig& s) {
    const char* env = std::getenv("EZMK_CI_MODE");
    if (!env || env[0] == '\0') return;
    try {
        s.ci_mode = parse_ci_mode(env);
    } catch (const std::exception& e) {
        throw std::runtime_error("EZMK_CI_MODE: " + std::string(e.what()));
    }
}

void load_runtime_config_impl(int argc, const char* const* argv) {
    bool no_config = false;
    std::optional<fs::path> explicit_config;
    std::optional<std::string> explicit_language;
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i] ? argv[i] : "";
        if (a == "--") break;
        if (a == "--no-config") {
            no_config = true;
            continue;
        }
        if (a == "--config") {
            if (i + 1 >= argc) {
                throw std::runtime_error("option '--config' requires a value");
            }
            explicit_config = fs::path(argv[++i]);
            continue;
        }
        if (a.rfind("--config=", 0) == 0) {
            std::string value = a.substr(9);
            if (value.empty()) {
                throw std::runtime_error("option '--config' requires a value");
            }
            explicit_config = fs::path(value);
            continue;
        }
        if (a == "--lang") {
            if (i + 1 >= argc) {
                throw std::runtime_error("option '--lang' requires a value");
            }
            explicit_language = std::string(argv[++i]);
            continue;
        }
        if (a.rfind("--lang=", 0) == 0) {
            std::string value = a.substr(7);
            if (value.empty()) {
                throw std::runtime_error("option '--lang' requires a value");
            }
            explicit_language = value;
        }
    }
    if (no_config && explicit_config) {
        throw std::runtime_error(
            "options '--config' and '--no-config' are mutually exclusive");
    }

    RuntimeConfig rc;  // built-in defaults
    if (explicit_language) rc.language_override = *explicit_language;
    rc.config_disabled = no_config;
    rc.explicit_config = explicit_config.has_value();
    if (no_config) {
        apply_ci_mode_env(rc.settings);
        rc.loaded = true;
        g_runtime_config = std::move(rc);
        g_runtime_loaded = true;
        return;
    }

    fs::path global_file = default_global_config_dir() / "config.toml";
    if (ezmk::common::file_exists(global_file)) {
        parse_runtime_file(global_file, rc.global_dirs, rc.settings);
        rc.global_config_file = global_file;
    }

    fs::path user_file = explicit_config ? *explicit_config
                                         : (default_user_config_dir() / "config.toml");
    // 1.5.0-dev.6 R-02: an explicitly requested --config must exist.
    if (explicit_config && !ezmk::common::file_exists(user_file)) {
        throw std::runtime_error("config file not found: " +
                                 user_file.string());
    }
    if (ezmk::common::file_exists(user_file)) {
        // User [settings] overlay the system-level values; [base_dir] is kept
        // per scope (user entries never override the global scope).
        parse_runtime_file(user_file, rc.user_dirs, rc.settings);
        rc.user_config_file = user_file;
    }

    apply_ci_mode_env(rc.settings);
    rc.loaded = true;
    g_runtime_config = std::move(rc);
    g_runtime_loaded = true;
    // 1.5.0-dev.6 R-06: log after publishing the merged config, otherwise the
    // debug level/logs path still come from the previous (default) config.
    if (!g_runtime_config.global_config_file.empty()) {
        ezmk::common::debug("loaded config: " +
                    g_runtime_config.global_config_file.string());
    }
    if (!g_runtime_config.user_config_file.empty()) {
        ezmk::common::debug("loaded config: " +
                    g_runtime_config.user_config_file.string());
    }
}

static const char* kDefaultUserConfigTemplate = R"EZMK(# EazyMake user configuration
# Auto-generated on first run. Uncomment a key to override a built-in default.
# Docs: https://github.com/3667808244/EazyMake/blob/main/docs/online/en/user-config.md

[settings]
# natural_language = "auto"
# color_mode = "auto"
# log_level = "info"
# ci_mode = "off"
# compiler_output = "error"
# linker_output = "error"
# cxx = ""
# cc = ""
# linker = ""
# use_cache = true
# network_timeout = 0
# retries = 0
# proxy = ""
# install_prefix = ""
# default_jobs = 0
# test_timeout = 30
# watch_debounce_ms = 300
# pack_format = "tar.gz"
# auto_install_deps = true
# auto_pack = false

[base_dir]
# installed_packages = "~/.local/ezmk/pkg"
# repo_cache = "~/.local/ezmk/repo"
# examples = "~/.local/ezmk/examples"
# logs = "~/.local/ezmk/logs"
)EZMK";

} // anonymous namespace

// 1.5.1: public parser (also used by tests); defined outside the anonymous
// namespace so it has external linkage as declared in config.hpp.
// 1.5.1: case-insensitive ci_mode parser (settings + EZMK_CI_MODE).
CiMode parse_ci_mode(std::string_view text) {
    std::string v(text);
    for (char& c : v) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    if (v == "off") return CiMode::Off;
    if (v == "normal") return CiMode::Normal;
    if (v == "jsonl") return CiMode::Jsonl;
    throw std::runtime_error("invalid ci_mode value '" + std::string(text) +
                             "' (expected off|normal|jsonl)");
}

// 1.5.5: public standard config locations (formerly file-local helpers).
fs::path default_global_config_dir() {
    std::string env = env_value(kGlobalConfigEnv);
    if (!env.empty()) return fs::path(env);
#ifdef EZMK_WIN
    return fs::path("C:/.ezmk/config");
#else
    return fs::path("/etc/ezmk");
#endif
}

fs::path default_user_config_dir() {
    std::string env = env_value(kUserConfigEnv);
    if (!env.empty()) return fs::path(env);
#ifdef EZMK_WIN
    return ezmk::common::get_home_dir() / ".ezmk" / "config";
#else
    std::string xdg = env_value("XDG_CONFIG_HOME");
    if (!xdg.empty()) return fs::path(xdg) / "ezmk";
    return ezmk::common::get_home_dir() / ".config" / "ezmk";
#endif
}

fs::path default_user_config_file() {
    return default_user_config_dir() / "config.toml";
}

fs::path default_global_config_file() {
    return default_global_config_dir() / "config.toml";
}

bool write_default_config_template(const fs::path& file, std::string* error) {
    const fs::path dir = file.parent_path();
    if (ezmk::common::file_exists(file)) return false;

    std::error_code ec;
    fs::create_directories(dir, ec);
    if (ec) {
        if (error) *error = "cannot create " + dir.string() + ": " + ec.message();
        return false;
    }
    fs::path tmp = file;
    tmp += ".tmp";
    if (!ezmk::common::file_write(tmp, kDefaultUserConfigTemplate)) {
        if (error) *error = "cannot write " + tmp.string();
        return false;
    }
#ifndef EZMK_WIN
    ::chmod(tmp.c_str(), 0600);
#endif
    fs::rename(tmp, file, ec);
    if (ec) {
        ec.clear();
        fs::remove(tmp, ec);
        if (error) *error = "cannot rename " + file.string();
        return false;
    }
    return true;
}

bool generate_default_user_config(std::string* error) {
    return write_default_config_template(default_user_config_file(), error);
}

// 1.5.5: serialize the effective runtime configuration. This deliberately
// does not consult runtime_config(): that snapshot may include EZMK_CI_MODE
// or --config/--lang/--no-config, none of which belong to the on-disk
// global+user layer shown by `ezmk config show`.
std::string render_effective_config_toml(bool global_only) {
    SettingsConfig settings;
    BaseDirConfig global_dirs;
    BaseDirConfig user_dirs;
    const fs::path global_file = default_global_config_file();
    if (ezmk::common::file_exists(global_file)) {
        parse_runtime_file(global_file, global_dirs, settings);
    }
    if (!global_only) {
        const fs::path user_file = default_user_config_file();
        if (ezmk::common::file_exists(user_file)) {
            parse_runtime_file(user_file, user_dirs, settings);
        }
    }

    // 1.5.5: toml::table is a sorted map, so a single root table would emit
    // [base_dir] before [settings] and alphabetize both sections. Format one
    // field at a time instead: toml++ still handles all string escaping and
    // array formatting, while this code controls the documented field order.
    std::ostringstream out;
    auto field = [&out](const std::string& key, auto&& value) {
        toml::table one;
        one.insert(key, std::forward<decltype(value)>(value));
        out << toml::toml_formatter{one, toml::format_flags::none};
        out << '\n';
    };
    auto string_array = [](const std::vector<std::string>& values) {
        toml::array a;
        for (const auto& v : values) a.push_back(v);
        return a;
    };

    out << "[settings]\n";
    field("natural_language", settings.natural_language);
    field("color_mode", settings.color_mode);
    field("color_theme", settings.color_theme);
    field("log_level", settings.log_level);
    const char* ci_mode = settings.ci_mode == CiMode::Normal ? "normal"
                         : settings.ci_mode == CiMode::Jsonl ? "jsonl"
                                                             : "off";
    field("ci_mode", ci_mode);
    field("compiler_output", settings.compiler_output);
    field("linker_output", settings.linker_output);
    field("cxx", settings.cxx);
    field("cc", settings.cc);
    field("linker", settings.linker);
    field("use_cache", settings.use_cache);
    field("network_timeout", static_cast<int64_t>(settings.network_timeout));
    field("retries", static_cast<int64_t>(settings.retries));
    field("proxy", settings.proxy);
    field("install_prefix", settings.install_prefix);
    if (!settings.initial_commit_enabled) {
        field("initial_commit", false);
    } else if (settings.initial_commit_message.empty()) {
        field("initial_commit", true);
    } else {
        field("initial_commit", settings.initial_commit_message);
    }
    field("auto_init_git", settings.auto_init_git);
    field("gen_gitignore", settings.gen_gitignore);
    field("gen_readme", settings.gen_readme);
    field("gen_agent_md", settings.gen_agent_md);
    field("gen_agent_skills", settings.gen_agent_skills);
    field("default_project_type", settings.default_project_type);
    field("default_language", settings.default_language);
    field("default_project_version", settings.default_project_version);
    field("default_compile_flags", string_array(settings.default_compile_flags));
    field("build_dir", settings.build_dir);
    field("default_jobs", static_cast<int64_t>(settings.default_jobs));
    field("test_timeout", static_cast<int64_t>(settings.test_timeout));
    field("test_report_dir", settings.test_report_dir);
    field("watch_debounce_ms", static_cast<int64_t>(settings.watch_debounce_ms));
    field("watch_ignore", string_array(settings.watch_ignore));
    field("pack_format", settings.pack_format);
    field("pack_output_dir", settings.pack_output_dir);
    field("pack_name", settings.pack_name);
    field("pack_exclude", string_array(settings.pack_exclude));
    field("default_pkg_scope", settings.default_pkg_scope);
    field("auto_install_deps", settings.auto_install_deps);
    field("scan_skip_dirs", string_array(settings.scan_skip_dirs));
    field("git_path", settings.git_path);
    field("editor", settings.editor);
    field("auto_pack", settings.auto_pack);

    out << "\n[base_dir]\n";
    // Display-level merge: a user value overrides the global value key by
    // key. An unset base_dir key is written as "" (= use the built-in default
    // for the operation's own scope).
    auto put_path = [&](const std::string& key, const std::optional<fs::path>& user,
                        const std::optional<fs::path>& global) {
        if (user) field(key, user->string());
        else if (global) field(key, global->string());
        else field(key, std::string());
    };
    put_path("installed_packages", user_dirs.installed_packages,
             global_dirs.installed_packages);
    put_path("repo_cache", user_dirs.repo_cache, global_dirs.repo_cache);
    put_path("examples", user_dirs.examples, global_dirs.examples);
    put_path("logs", user_dirs.logs, global_dirs.logs);
    return out.str();
}

const RuntimeConfig& runtime_config() { return g_runtime_config; }

void reset_runtime_config_for_test() {
    g_runtime_config = RuntimeConfig{};
    g_runtime_loaded = false;
}

void load_runtime_config(int argc, const char* const* argv) {
    if (g_runtime_loaded) return;
    load_runtime_config_impl(argc, argv);
}

std::string project_output_name(const EzConfig& cfg) {
    return cfg.project.output_name.empty() ? cfg.project.name
                                           : cfg.project.output_name;
}

fs::path effective_build_dir(const EzConfig& cfg, const fs::path& proj_root) {
    std::string value = cfg.project.build_dir;
    if (value.empty()) value = runtime_config().settings.build_dir;
    if (value.empty()) value = "build";
    fs::path p(value);
    if (p.is_relative()) p = proj_root / p;
    return p.lexically_normal();
}

fs::path effective_build_dir_for(const fs::path& proj_root) {
    try {
        auto toml = proj_root / "ezmk.toml";
        if (ezmk::common::file_exists(toml)) {
            return effective_build_dir(parse_config(toml), proj_root);
        }
    } catch (...) {
        // Broken package config: fall through to the global default.
    }
    std::string value = runtime_config().settings.build_dir;
    if (value.empty()) value = "build";
    fs::path p(value);
    if (p.is_relative()) p = proj_root / p;
    return p.lexically_normal();
}

std::optional<fs::path> effective_examples() {
    const auto& rc = runtime_config();
    if (rc.user_dirs.examples) return rc.user_dirs.examples;
    if (rc.global_dirs.examples) return rc.global_dirs.examples;
    return std::nullopt;
}

std::optional<fs::path> effective_logs() {
    const auto& rc = runtime_config();
    if (rc.user_dirs.logs) return rc.user_dirs.logs;
    if (rc.global_dirs.logs) return rc.global_dirs.logs;
    return std::nullopt;
}


} // namespace ezmk::config
