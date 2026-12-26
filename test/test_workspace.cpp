// Unit tests for workspace.cpp (1.3.0-dev.1)
#define CATCH_AMALGAMATED_CUSTOM_MAIN
#include "catch2.hpp"
#include "ezmk/workspace/workspace.hpp"

#include "ezmk/common/util.hpp"
#include "test_helpers.hpp"
#include "toml.hpp"

#include <fstream>
#include <stdexcept>
#include <string>

namespace fs = std::filesystem;
using ezmk::workspace::Member;
using ezmk::workspace::Workspace;
using ezmk::workspace::load_from;
using ezmk::workspace::locate_workspace_root;
using ezmk::workspace::resolve_member_ref;

namespace {

// Write an ezmk-workspace.toml into `dir`.
void write_ws_toml(const fs::path& dir, const std::string& content) {
    ezmk::common::create_directories(dir);
    std::ofstream(dir / "ezmk-workspace.toml") << content;
}

// Write a minimal member project (dir/rel with a valid ezmk.toml).
// type: "executable" | "static" | "shared"; deps: optional [depends] workspace refs.
void write_member(const fs::path& root, const std::string& rel,
                  const std::string& type = "executable",
                  const std::vector<std::string>& ws_deps = {}) {
    auto dir = root / rel;
    ezmk::common::create_directories(dir);
    // 1.5.0: project.name is validated as a path-safe basename, so the
    // root-member fixture (".") must use a real name — the workspace member
    // identity comes from [workspace].members, not from this field.
    std::string proj_name = fs::path(rel).filename().string();
    if (proj_name.empty() || proj_name == "." || proj_name == "..") {
        proj_name = "workspace_root";
    }
    std::ofstream of(dir / "ezmk.toml");
    of << "[project]\nname = \"" << proj_name
       << "\"\ntype = \"" << type << "\"\nversion = \"0.1.0\"\nlanguage = \"C++17\"\n";
    if (!ws_deps.empty()) {
        of << "\n[depends]\nworkspace = [";
        for (size_t i = 0; i < ws_deps.size(); ++i) {
            if (i) of << ", ";
            of << "\"" << ws_deps[i] << "\"";
        }
        of << "]\n";
    }
}

// Find a member by relative path.
const Member* find_member(const Workspace& ws, const std::string& name) {
    for (const auto& m : ws.members) {
        if (m.name == name) return &m;
    }
    return nullptr;
}

} // anonymous namespace

// ===================================================================
// locate_workspace_root()
// ===================================================================

TEST_CASE("workspace locate: finds ezmk-workspace.toml at the start dir (level 0)", "[workspace][1.3.0-dev.1]") {
    TempDir tmp;
    write_ws_toml(tmp.path, "[workspace]\nmembers = [\"a\"]\n");

    auto found = locate_workspace_root(tmp.path);
    REQUIRE(found.has_value());
    REQUIRE(found.value() == tmp.path);
}

TEST_CASE("workspace locate: walks up to 5 parent levels, not beyond", "[workspace][1.3.0-dev.1]") {
    TempDir tmp;
    write_ws_toml(tmp.path, "[workspace]\nmembers = [\"a\"]\n");

    fs::path deep = tmp.path;
    for (int i = 0; i < 5; ++i) deep = deep / ("lvl" + std::to_string(i));
    ezmk::common::create_directories(deep);

    // deep is exactly 5 levels below the workspace root → still within the limit.
    REQUIRE(locate_workspace_root(deep).value_or(fs::path()) == tmp.path);
    // One level beyond → past max_up → not found.
    fs::path beyond = deep / "lvl5";
    ezmk::common::create_directories(beyond);
    REQUIRE_FALSE(locate_workspace_root(beyond).has_value());
}

TEST_CASE("workspace locate: no ezmk-workspace.toml anywhere returns nullopt", "[workspace][1.3.0-dev.1]") {
    TempDir tmp;
    ezmk::common::create_directories(tmp.path / "a" / "b");

    REQUIRE_FALSE(locate_workspace_root(tmp.path / "a" / "b").has_value());
}

TEST_CASE("workspace locate: independent from project root (ezmk.toml alone is not a workspace)", "[workspace][1.3.0-dev.1]") {
    TempDir tmp;
    // A project root without a workspace file is not a workspace root...
    write_member(tmp.path, "proj");
    REQUIRE_FALSE(locate_workspace_root(tmp.path).has_value());

    // ...and a workspace root may also be a project root (both files present).
    write_ws_toml(tmp.path, "[workspace]\nmembers = [\"proj\"]\n");
    REQUIRE(locate_workspace_root(tmp.path).value_or(fs::path()) == tmp.path);
}

// ===================================================================
// Parsing: [workspace] / [workspace.options]
// ===================================================================

TEST_CASE("workspace parse: members + options + name", "[workspace][1.3.0-dev.1]") {
    TempDir tmp;
    write_ws_toml(tmp.path,
                  "[workspace]\n"
                  "name = \"my-ws\"\n"
                  "members = [\"apps/tool-a\", \"libs/strutil\"]\n"
                  "\n"
                  "[workspace.options]\n"
                  "default_jobs = 4\n"
                  "stop_on_error = true\n");
    write_member(tmp.path, "apps/tool-a");
    write_member(tmp.path, "libs/strutil", "static");

    auto ws = load_from(tmp.path);
    REQUIRE(ws.has_value());
    REQUIRE(ws->name == "my-ws");
    REQUIRE(ws->root == fs::weakly_canonical(tmp.path));
    REQUIRE(ws->options.default_jobs == 4);
    REQUIRE(ws->options.stop_on_error);
    REQUIRE(ws->members.size() == 2);
    REQUIRE(ws->members[0].name == "apps/tool-a");
    REQUIRE(ws->members[0].basename == "tool-a");
    REQUIRE(ws->members[1].name == "libs/strutil");
    REQUIRE(ws->members[1].basename == "strutil");
    REQUIRE(ws->members[0].valid);
    REQUIRE(ws->members[1].valid);
}

TEST_CASE("workspace parse: defaults when name/options are omitted", "[workspace][1.3.0-dev.1]") {
    TempDir tmp;
    write_ws_toml(tmp.path, "[workspace]\nmembers = [\"a\"]\n");
    write_member(tmp.path, "a");

    auto ws = load_from(tmp.path);
    REQUIRE(ws.has_value());
    REQUIRE(ws->name.empty());
    REQUIRE(ws->options.default_jobs == 0);
    REQUIRE_FALSE(ws->options.stop_on_error);
}

TEST_CASE("workspace parse: members is required", "[workspace][1.3.0-dev.1]") {
    TempDir tmp;

    SECTION("no members key") {
        write_ws_toml(tmp.path, "[workspace]\nname = \"x\"\n");
        REQUIRE_THROWS_AS(load_from(tmp.path), std::runtime_error);
    }
    SECTION("empty members array") {
        write_ws_toml(tmp.path, "[workspace]\nmembers = []\n");
        REQUIRE_THROWS_AS(load_from(tmp.path), std::runtime_error);
    }
    SECTION("members not an array") {
        write_ws_toml(tmp.path, "[workspace]\nmembers = \"a\"\n");
        REQUIRE_THROWS_AS(load_from(tmp.path), std::runtime_error);
    }
}

TEST_CASE("workspace parse: non-string member entry throws", "[workspace][1.3.0-dev.1]") {
    TempDir tmp;
    write_ws_toml(tmp.path, "[workspace]\nmembers = [\"a\", 42]\n");
    REQUIRE_THROWS_AS(load_from(tmp.path), std::runtime_error);
}

TEST_CASE("workspace parse: [workspace] section missing throws", "[workspace][1.3.0-dev.1]") {
    TempDir tmp;
    write_ws_toml(tmp.path, "members = [\"a\"]\n");
    REQUIRE_THROWS_AS(load_from(tmp.path), std::runtime_error);
}

TEST_CASE("workspace parse: unknown sections and keys throw", "[workspace][1.3.0-dev.1]") {
    TempDir tmp;

    SECTION("unknown top-level section") {
        write_ws_toml(tmp.path, "[workspace]\nmembers = [\"a\"]\n[other]\nx = 1\n");
        REQUIRE_THROWS_AS(load_from(tmp.path), std::runtime_error);
    }
    SECTION("unknown key in [workspace]") {
        write_ws_toml(tmp.path, "[workspace]\nmembers = [\"a\"]\nfrobnicate = true\n");
        REQUIRE_THROWS_AS(load_from(tmp.path), std::runtime_error);
    }
    SECTION("unknown key in [workspace.options]") {
        write_ws_toml(tmp.path,
                      "[workspace]\nmembers = [\"a\"]\n"
                      "[workspace.options]\nparallel = true\n");
        REQUIRE_THROWS_AS(load_from(tmp.path), std::runtime_error);
    }
}

TEST_CASE("workspace parse: invalid options types throw", "[workspace][1.3.0-dev.1]") {
    TempDir tmp;

    SECTION("negative default_jobs") {
        write_ws_toml(tmp.path,
                      "[workspace]\nmembers = [\"a\"]\n"
                      "[workspace.options]\ndefault_jobs = -1\n");
        REQUIRE_THROWS_AS(load_from(tmp.path), std::runtime_error);
    }
    SECTION("default_jobs too large (1.4.6 Q-28)") {
        write_ws_toml(tmp.path,
                      "[workspace]\nmembers = [\"a\"]\n"
                      "[workspace.options]\ndefault_jobs = 4294967296\n");
        REQUIRE_THROWS_AS(load_from(tmp.path), std::runtime_error);
    }
    SECTION("default_jobs not an integer") {
        write_ws_toml(tmp.path,
                      "[workspace]\nmembers = [\"a\"]\n"
                      "[workspace.options]\ndefault_jobs = \"auto\"\n");
        REQUIRE_THROWS_AS(load_from(tmp.path), std::runtime_error);
    }
    SECTION("stop_on_error not a boolean") {
        write_ws_toml(tmp.path,
                      "[workspace]\nmembers = [\"a\"]\n"
                      "[workspace.options]\nstop_on_error = \"yes\"\n");
        REQUIRE_THROWS_AS(load_from(tmp.path), std::runtime_error);
    }
}

TEST_CASE("workspace parse: malformed TOML throws", "[workspace][1.3.0-dev.1]") {
    TempDir tmp;
    write_ws_toml(tmp.path, "[workspace\nmembers = [\"a\"]\n");
    REQUIRE_THROWS_AS(load_from(tmp.path), std::runtime_error);
}

// ===================================================================
// Member validation
// ===================================================================

TEST_CASE("workspace member: missing directory marks member invalid (no throw)", "[workspace][1.3.0-dev.1]") {
    TempDir tmp;
    write_ws_toml(tmp.path, "[workspace]\nmembers = [\"ghost\"]\n");

    auto ws = load_from(tmp.path);
    REQUIRE(ws.has_value());
    const auto* m = find_member(*ws, "ghost");
    REQUIRE(m != nullptr);
    REQUIRE_FALSE(m->valid);
    REQUIRE_FALSE(m->error.empty());
}

TEST_CASE("workspace member: missing ezmk.toml marks member invalid", "[workspace][1.3.0-dev.1]") {
    TempDir tmp;
    write_ws_toml(tmp.path, "[workspace]\nmembers = [\"no-config\"]\n");
    ezmk::common::create_directories(tmp.path / "no-config");

    auto ws = load_from(tmp.path);
    REQUIRE(ws.has_value());
    const auto* m = find_member(*ws, "no-config");
    REQUIRE(m != nullptr);
    REQUIRE_FALSE(m->valid);
    REQUIRE_FALSE(m->error.empty());
}

TEST_CASE("workspace member: nested ezmk-workspace.toml marks member invalid", "[workspace][1.3.0-dev.1]") {
    TempDir tmp;
    write_ws_toml(tmp.path, "[workspace]\nmembers = [\"inner\"]\n");
    write_member(tmp.path, "inner");
    write_ws_toml(tmp.path / "inner", "[workspace]\nmembers = [\"x\"]\n");

    auto ws = load_from(tmp.path);
    REQUIRE(ws.has_value());
    const auto* m = find_member(*ws, "inner");
    REQUIRE(m != nullptr);
    REQUIRE_FALSE(m->valid);
    REQUIRE_FALSE(m->error.empty());
}

TEST_CASE("workspace member: path escape throws at config time", "[workspace][1.3.0-dev.1]") {
    TempDir tmp;

    SECTION("parent traversal (../)") {
        write_ws_toml(tmp.path, "[workspace]\nmembers = [\"../evil\"]\n");
        REQUIRE_THROWS_AS(load_from(tmp.path), std::runtime_error);
    }
    SECTION("absolute path") {
        auto abs = fs::absolute(tmp.path / "evil");
        write_ws_toml(tmp.path,
                      "[workspace]\nmembers = [\"" + abs.string() + "\"]\n");
        REQUIRE_THROWS_AS(load_from(tmp.path), std::runtime_error);
    }
#ifdef _WIN32
    SECTION("drive letter") {
        write_ws_toml(tmp.path, "[workspace]\nmembers = [\"C:\\\\evil\"]\n");
        REQUIRE_THROWS_AS(load_from(tmp.path), std::runtime_error);
    }
#endif
}

TEST_CASE("workspace member: symlink escaping the root throws", "[workspace][1.3.0-dev.1]") {
    TempDir tmp;
    // Create the symlink target outside the workspace root.
    TempDir outside;
    ezmk::common::create_directories(outside.path / "target");
    std::error_code ec;
    fs::create_directory_symlink(outside.path / "target", tmp.path / "link", ec);
    if (ec) {
        // Symlink creation unsupported on this platform (e.g. Windows without
        // developer mode) — the canonical-escape check cannot be exercised.
        WARN("directory symlink creation unsupported, skipping");
        return;
    }

    write_ws_toml(tmp.path, "[workspace]\nmembers = [\"link\"]\n");
    REQUIRE_THROWS_AS(load_from(tmp.path), std::runtime_error);
}

TEST_CASE("workspace member: dot (root itself) is allowed when explicitly listed", "[workspace][1.3.0-dev.1]") {
    TempDir tmp;
    write_ws_toml(tmp.path, "[workspace]\nmembers = [\".\"]\n");
    // The root itself is a project: ezmk.toml at the workspace root.
    write_member(tmp.path, ".");

    auto ws = load_from(tmp.path);
    REQUIRE(ws.has_value());
    REQUIRE(ws->members.size() == 1);
    REQUIRE(ws->members[0].valid);
}

// ===================================================================
// Member dependencies
// ===================================================================

TEST_CASE("workspace deps: valid static dependency by basename", "[workspace][1.3.0-dev.1]") {
    TempDir tmp;
    write_ws_toml(tmp.path, "[workspace]\nmembers = [\"apps/tool-a\", \"libs/strutil\"]\n");
    write_member(tmp.path, "libs/strutil", "static");
    write_member(tmp.path, "apps/tool-a", "executable", {"strutil"});

    auto ws = load_from(tmp.path);
    REQUIRE(ws.has_value());
    const auto* tool = find_member(*ws, "apps/tool-a");
    const auto* lib = find_member(*ws, "libs/strutil");
    REQUIRE(tool != nullptr);
    REQUIRE(lib != nullptr);
    REQUIRE(tool->valid);
    REQUIRE(lib->valid);
    REQUIRE(tool->ws_deps.size() == 1);
    REQUIRE(tool->ws_deps[0] == "strutil");
    REQUIRE(tool->type == "executable");
    REQUIRE(lib->type == "static");
}

TEST_CASE("workspace deps: valid dependency by full relative path", "[workspace][1.3.0-dev.1]") {
    TempDir tmp;
    write_ws_toml(tmp.path, "[workspace]\nmembers = [\"apps/tool-a\", \"libs/strutil\"]\n");
    write_member(tmp.path, "libs/strutil", "static");
    write_member(tmp.path, "apps/tool-a", "executable", {"libs/strutil"});

    auto ws = load_from(tmp.path);
    REQUIRE(ws.has_value());
    const auto* tool = find_member(*ws, "apps/tool-a");
    REQUIRE(tool != nullptr);
    REQUIRE(tool->valid);
}

TEST_CASE("workspace deps: unknown reference throws", "[workspace][1.3.0-dev.1]") {
    TempDir tmp;
    write_ws_toml(tmp.path, "[workspace]\nmembers = [\"apps/tool-a\"]\n");
    write_member(tmp.path, "apps/tool-a", "executable", {"nope"});

    REQUIRE_THROWS_AS(load_from(tmp.path), std::runtime_error);
}

TEST_CASE("workspace deps: self-loop throws", "[workspace][1.3.0-dev.1]") {
    TempDir tmp;
    write_ws_toml(tmp.path, "[workspace]\nmembers = [\"tool-a\"]\n");
    write_member(tmp.path, "tool-a", "executable", {"tool-a"});

    REQUIRE_THROWS_AS(load_from(tmp.path), std::runtime_error);
}

TEST_CASE("workspace deps: A -> B -> A cycle throws", "[workspace][1.3.0-dev.1]") {
    TempDir tmp;
    write_ws_toml(tmp.path, "[workspace]\nmembers = [\"a\", \"b\"]\n");
    write_member(tmp.path, "a", "static", {"b"});
    write_member(tmp.path, "b", "static", {"a"});

    REQUIRE_THROWS_AS(load_from(tmp.path), std::runtime_error);
}

TEST_CASE("workspace deps: non-static dependency throws", "[workspace][1.3.0-dev.1]") {
    TempDir tmp;

    SECTION("dependency is executable") {
        write_ws_toml(tmp.path, "[workspace]\nmembers = [\"app\", \"helper\"]\n");
        write_member(tmp.path, "helper", "executable");
        write_member(tmp.path, "app", "executable", {"helper"});
        REQUIRE_THROWS_AS(load_from(tmp.path), std::runtime_error);
    }
    SECTION("dependency is shared") {
        write_ws_toml(tmp.path, "[workspace]\nmembers = [\"app\", \"helper\"]\n");
        write_member(tmp.path, "helper", "shared");
        write_member(tmp.path, "app", "executable", {"helper"});
        REQUIRE_THROWS_AS(load_from(tmp.path), std::runtime_error);
    }
}

TEST_CASE("workspace deps: referencing an invalid member marks the referencer invalid", "[workspace][1.3.0-dev.1]") {
    TempDir tmp;
    write_ws_toml(tmp.path, "[workspace]\nmembers = [\"app\", \"ghost\"]\n");
    write_member(tmp.path, "app", "executable", {"ghost"});
    // ghost has no directory at all.

    auto ws = load_from(tmp.path);
    REQUIRE(ws.has_value());
    const auto* app = find_member(*ws, "app");
    const auto* ghost = find_member(*ws, "ghost");
    REQUIRE(app != nullptr);
    REQUIRE(ghost != nullptr);
    REQUIRE_FALSE(ghost->valid);
    REQUIRE_FALSE(app->valid);
    REQUIRE_FALSE(app->error.empty());
}

TEST_CASE("workspace deps: ambiguous basename throws, full path disambiguates", "[workspace][1.3.0-dev.1]") {
    TempDir tmp;
    write_ws_toml(tmp.path,
                  "[workspace]\nmembers = [\"app\", \"libs/strutil\", \"ext/strutil\"]\n");
    write_member(tmp.path, "libs/strutil", "static");
    write_member(tmp.path, "ext/strutil", "static");

    SECTION("ambiguous basename") {
        write_member(tmp.path, "app", "executable", {"strutil"});
        REQUIRE_THROWS_AS(load_from(tmp.path), std::runtime_error);
    }
    SECTION("full path disambiguates") {
        write_member(tmp.path, "app", "executable", {"libs/strutil"});
        auto ws = load_from(tmp.path);
        REQUIRE(ws.has_value());
        const auto* app = find_member(*ws, "app");
        REQUIRE(app != nullptr);
        REQUIRE(app->valid);
    }
}

TEST_CASE("workspace deps: dependency chain of three members validates", "[workspace][1.3.0-dev.1]") {
    TempDir tmp;
    write_ws_toml(tmp.path,
                  "[workspace]\nmembers = [\"app\", \"mid\", \"base\"]\n");
    write_member(tmp.path, "base", "static");
    write_member(tmp.path, "mid", "static", {"base"});
    write_member(tmp.path, "app", "executable", {"mid"});

    auto ws = load_from(tmp.path);
    REQUIRE(ws.has_value());
    for (const auto& m : ws->members) REQUIRE(m.valid);
}

TEST_CASE("workspace deps: diamond dependency validates", "[workspace][1.3.0-dev.1]") {
    TempDir tmp;
    write_ws_toml(tmp.path,
                  "[workspace]\nmembers = [\"app\", \"l1\", \"l2\", \"base\"]\n");
    write_member(tmp.path, "base", "static");
    write_member(tmp.path, "l1", "static", {"base"});
    write_member(tmp.path, "l2", "static", {"base"});
    write_member(tmp.path, "app", "executable", {"l1", "l2"});

    auto ws = load_from(tmp.path);
    REQUIRE(ws.has_value());
    for (const auto& m : ws->members) REQUIRE(m.valid);
}

// 1.3.0-dev.3: resolve_member_ref — shared by --member selection and the
// sibling-injection path (dev.2 §3.4 / §3.1).
TEST_CASE("workspace resolve_member_ref: exact path / basename / unknown / ambiguous", "[workspace][1.3.0-dev.3]") {
    TempDir tmp;
    write_ws_toml(tmp.path,
                  "[workspace]\nmembers = [\"app\", \"libs/strutil\", \"ext/strutil\"]\n");
    write_member(tmp.path, "libs/strutil", "static");
    write_member(tmp.path, "ext/strutil", "static");
    write_member(tmp.path, "app", "executable", {"libs/strutil"});

    auto ws = load_from(tmp.path);
    REQUIRE(ws.has_value());

    // Exact full-relative-path match wins even when the basename is ambiguous.
    REQUIRE(resolve_member_ref(*ws, "libs/strutil").value_or(999) == 1);
    REQUIRE(resolve_member_ref(*ws, "ext/strutil").value_or(999) == 2);
    // Unique basename resolves to the only member with that basename.
    REQUIRE(resolve_member_ref(*ws, "app").value_or(999) == 0);
    // Ambiguous basename (two strutil members) → nullopt (caller must use the
    // full path).
    REQUIRE_FALSE(resolve_member_ref(*ws, "strutil").has_value());
    // Unknown ref → nullopt.
    REQUIRE_FALSE(resolve_member_ref(*ws, "nope").has_value());
    // Empty ref → nullopt (no crash).
    REQUIRE_FALSE(resolve_member_ref(*ws, "").has_value());
}

// ===================================================================
// 1.4.0-dev.7: workspace scan — adopt an existing directory tree
// ===================================================================

TEST_CASE("workspace scan: finds projects at any depth, sorted", "[workspace][1.4.0-dev.7]") {
    TempDir tmp;
    write_member(tmp.path, "a");
    write_member(tmp.path, "b/c");
    write_member(tmp.path, "d/e/f");
    // non-project dirs are ignored
    ezmk::common::create_directories(tmp.path / "plain");
    ezmk::common::create_directories(tmp.path / "x/y");

    auto res = ezmk::workspace::scan_projects(tmp.path);
    REQUIRE(res.members == std::vector<std::string>({"a", "b/c", "d/e/f"}));
    REQUIRE(res.skipped.empty());
}

TEST_CASE("workspace scan: skips hidden directories entirely", "[workspace][1.4.0-dev.7]") {
    TempDir tmp;
    write_member(tmp.path, "visible");
    write_member(tmp.path, ".hidden");  // hidden project — not a member
    ezmk::common::create_directories(tmp.path / ".git");
    std::ofstream(tmp.path / ".git" / "ezmk.toml") << "[project]\n";

    auto res = ezmk::workspace::scan_projects(tmp.path);
    REQUIRE(res.members == std::vector<std::string>({"visible"}));
    REQUIRE(res.skipped.empty());
}

TEST_CASE("workspace scan: skips nested workspace roots (whole subtree)", "[workspace][1.4.0-dev.7]") {
    TempDir tmp;
    write_member(tmp.path, "outer");
    // nested workspace root containing a project of its own
    write_ws_toml(tmp.path / "sub-ws", "[workspace]\nmembers = [\"inner\"]\n");
    write_member(tmp.path, "sub-ws/inner");

    auto res = ezmk::workspace::scan_projects(tmp.path);
    REQUIRE(res.members == std::vector<std::string>({"outer"}));
    REQUIRE(res.skipped.size() == 1);
    REQUIRE(res.skipped[0].first == "sub-ws");
}

TEST_CASE("workspace scan: root itself with ezmk.toml is not a member", "[workspace][1.4.0-dev.7]") {
    TempDir tmp;
    write_member(tmp.path, ".");   // writes ezmk.toml INTO the root
    write_member(tmp.path, "member");

    auto res = ezmk::workspace::scan_projects(tmp.path);
    REQUIRE(res.members == std::vector<std::string>({"member"}));
}

TEST_CASE("workspace scan: empty directory finds nothing", "[workspace][1.4.0-dev.7]") {
    TempDir tmp;
    auto res = ezmk::workspace::scan_projects(tmp.path);
    REQUIRE(res.members.empty());
    REQUIRE(res.skipped.empty());
}

TEST_CASE("workspace scan: member paths are '/'-separated on all platforms", "[workspace][1.4.0-dev.7]") {
    TempDir tmp;
    write_member(tmp.path, "apps/tool-a");
    auto res = ezmk::workspace::scan_projects(tmp.path);
    REQUIRE(res.members.size() == 1);
    REQUIRE(res.members[0] == "apps/tool-a");  // never "apps\\tool-a"
}

#ifndef EZMK_WIN
TEST_CASE("workspace scan: symlink escaping the root is skipped", "[workspace][1.4.0-dev.7]") {
    TempDir tmp;       // scan root
    TempDir outside;   // target lives outside the scan root
    write_member(outside.path, "escaped-proj");  // has ezmk.toml
    std::error_code ec;
    fs::create_directory_symlink(outside.path / "escaped-proj",
                                 tmp.path / "escaped-link", ec);
    REQUIRE_FALSE(ec);  // symlinks must work in this environment
    write_member(tmp.path, "real");

    auto res = ezmk::workspace::scan_projects(tmp.path);
    REQUIRE(res.members == std::vector<std::string>({"real"}));
    REQUIRE(res.skipped.size() == 1);
    REQUIRE(res.skipped[0].first == "escaped-link");
}
#endif

TEST_CASE("workspace merge: dedupe + preserve existing order + append sorted", "[workspace][1.4.0-dev.7]") {
    std::vector<std::string> existing = {"libs/b", "apps/a"};
    std::vector<std::string> discovered = {"apps/a", "apps/c", "libs/b"};
    auto merged = ezmk::workspace::merge_members(existing, discovered);
    REQUIRE(merged == std::vector<std::string>({"libs/b", "apps/a", "apps/c"}));
}

TEST_CASE("workspace merge: backslash and trailing-slash normalization", "[workspace][1.4.0-dev.7]") {
    // existing spelling is preserved verbatim; only the comparison normalizes.
    std::vector<std::string> existing = {"libs\\a", "libs/b/"};
    std::vector<std::string> discovered = {"libs/a", "libs/b"};
    auto merged = ezmk::workspace::merge_members(existing, discovered);
    REQUIRE(merged.size() == 2);
    REQUIRE(merged[0] == "libs\\a");
    REQUIRE(merged[1] == "libs/b/");
}

TEST_CASE("workspace merge: duplicate existing entries collapse", "[workspace][1.4.0-dev.7]") {
    std::vector<std::string> existing = {"a", "a", "b"};
    std::vector<std::string> discovered = {"c"};
    auto merged = ezmk::workspace::merge_members(existing, discovered);
    REQUIRE(merged == std::vector<std::string>({"a", "b", "c"}));
}

TEST_CASE("workspace scan: write fresh file loads back as a valid workspace", "[workspace][1.4.0-dev.7]") {
    TempDir tmp;
    write_member(tmp.path, "apps/tool-a");
    write_member(tmp.path, "libs/strutil", "static");

    ezmk::workspace::write_workspace_file(
        tmp.path, {"apps/tool-a", "libs/strutil"});

    auto ws = load_from(tmp.path);
    REQUIRE(ws.has_value());
    REQUIRE(ws->members.size() == 2);
    REQUIRE(ws->members[0].name == "apps/tool-a");
    REQUIRE(ws->members[1].name == "libs/strutil");
    for (const auto& m : ws->members) REQUIRE(m.valid);
}

TEST_CASE("workspace scan: update preserves name/options/comments, merges members", "[workspace][1.4.0-dev.7]") {
    TempDir tmp;
    write_member(tmp.path, "apps/tool-a");
    write_member(tmp.path, "libs/strutil", "static");
    // hand-written file with a comment, name and options
    {
        std::ofstream of(tmp.path / "ezmk-workspace.toml");
        of << "# my workspace\n"
           << "[workspace]\n"
           << "name = \"my-ws\"\n"
           << "members = [\"apps/tool-a\"]\n\n"
           << "[workspace.options]\n"
           << "default_jobs = 4\n";
    }

    ezmk::workspace::update_workspace_file(
        tmp.path, {"apps/tool-a", "libs/strutil"});

    // Round-trip: name / options / comment preserved, members merged.
    auto table = toml::parse_file((tmp.path / "ezmk-workspace.toml").string());
    REQUIRE(table["workspace"]["name"].value<std::string>().value() == "my-ws");
    REQUIRE(table["workspace"]["options"]["default_jobs"].value<int64_t>().value() == 4);
    auto members = table["workspace"]["members"].as_array();
    REQUIRE(members->size() == 2);
    REQUIRE(members->get(0)->value<std::string>().value() == "apps/tool-a");
    REQUIRE(members->get(1)->value<std::string>().value() == "libs/strutil");
    std::string text;
    {
        std::ifstream ifs(tmp.path / "ezmk-workspace.toml");
        text.assign(std::istreambuf_iterator<char>(ifs),
                    std::istreambuf_iterator<char>());
    }
    REQUIRE(text.find("# my workspace") != std::string::npos);  // comment kept
}

// ===================================================================
// 1.4.2 F-33 / F-34 / F-35: workspace file layer
// ===================================================================

// F-33: the members array end must be found with a quote/comment-aware scan —
// a comment containing ']' used to truncate the array and corrupt the file.
TEST_CASE("workspace update: multi-line members with ']' inside comments (1.4.2 F-33)", "[workspace][1.4.2]") {
    TempDir tmp;
    write_member(tmp.path, "a");
    write_member(tmp.path, "b");
    {
        std::ofstream of(tmp.path / "ezmk-workspace.toml");
        of << "# header comment\n"
           << "[workspace]\n"
           << "name = \"ws\"\n"
           << "members = [\n"
           << "  \"a\",   # keep [a] for now\n"
           << "  \"b\",   # the real close ] comes later\n"
           << "]\n\n"
           << "[workspace.options]\n"
           << "default_jobs = 2\n";
    }

    ezmk::workspace::update_workspace_file(tmp.path, {"a", "b"});

    // The file must still be valid TOML with both members and the options kept.
    auto table = toml::parse_file((tmp.path / "ezmk-workspace.toml").string());
    REQUIRE(table["workspace"]["name"].value<std::string>().value() == "ws");
    auto members = table["workspace"]["members"].as_array();
    REQUIRE(members->size() == 2);
    REQUIRE(members->get(0)->value<std::string>().value() == "a");
    REQUIRE(members->get(1)->value<std::string>().value() == "b");
    REQUIRE(table["workspace"]["options"]["default_jobs"].value<int64_t>().value() == 2);
}

// F-33: a member STRING containing ']' must not be mistaken for the array end.
TEST_CASE("workspace update: member string containing ']' (1.4.2 F-33)", "[workspace][1.4.2]") {
    TempDir tmp;
    write_member(tmp.path, "a]b");
    write_member(tmp.path, "c");
    {
        std::ofstream of(tmp.path / "ezmk-workspace.toml");
        of << "[workspace]\n"
           << "members = [\n"
           << "  \"a]b\",\n"
           << "  \"c\",\n"
           << "]\n";
    }

    ezmk::workspace::update_workspace_file(tmp.path, {"a]b", "c"});

    auto table = toml::parse_file((tmp.path / "ezmk-workspace.toml").string());
    auto members = table["workspace"]["members"].as_array();
    REQUIRE(members->size() == 2);
    REQUIRE(members->get(0)->value<std::string>().value() == "a]b");
    REQUIRE(members->get(1)->value<std::string>().value() == "c");
}

// F-33: a trailing comment after the array is preserved by the splice.
TEST_CASE("workspace update: trailing comment after the array is kept (1.4.2 F-33)", "[workspace][1.4.2]") {
    TempDir tmp;
    write_member(tmp.path, "a");
    write_member(tmp.path, "b");
    {
        std::ofstream of(tmp.path / "ezmk-workspace.toml");
        of << "[workspace]\n"
           << "members = [\"a\"]  # keep this note\n";
    }

    ezmk::workspace::update_workspace_file(tmp.path, {"a", "b"});

    std::string text;
    {
        std::ifstream ifs(tmp.path / "ezmk-workspace.toml");
        text.assign(std::istreambuf_iterator<char>(ifs), std::istreambuf_iterator<char>());
    }
    REQUIRE(text.find("# keep this note") != std::string::npos);
    auto table = toml::parse_file((tmp.path / "ezmk-workspace.toml").string());
    REQUIRE(table["workspace"]["members"].as_array()->size() == 2);
}

// F-34: a symlink pointing back at an ancestor is "within the root", so the
// escape check alone recursed forever — the visited set must terminate it.
TEST_CASE("workspace scan: symlink loop terminates (1.4.2 F-34)", "[workspace][1.4.2]") {
    TempDir tmp;
    write_member(tmp.path, "a");
    std::error_code ec;
    fs::create_directory_symlink(tmp.path, tmp.path / "a" / "loop", ec);
    if (ec) {
        SKIP("directory symlinks unsupported in this environment");
    }

    auto res = ezmk::workspace::scan_projects(tmp.path);
    REQUIRE(res.members == std::vector<std::string>({"a"}));
    bool saw_loop = false;
    for (const auto& s : res.skipped) {
        if (s.first.find("loop") != std::string::npos) saw_loop = true;
    }
    REQUIRE(saw_loop);
}

// F-35: invalid-member propagation is TRANSITIVE — the result must not depend
// on the order of [workspace].members (A → B → invalid C).
TEST_CASE("workspace deps: invalidity propagation is order-independent (1.4.2 F-35)", "[workspace][1.4.2]") {
    const std::vector<std::vector<std::string>> orders = {
        {"A", "B", "C"},
        {"C", "B", "A"},
        {"B", "A", "C"},
    };
    for (const auto& order : orders) {
        TempDir tmp;
        write_member(tmp.path, "A", "executable", {"B"});
        write_member(tmp.path, "B", "executable", {"C"});
        // C has no ezmk.toml → invalid member.
        ezmk::common::create_directories(tmp.path / "C");
        ezmk::workspace::write_workspace_file(tmp.path, order);

        auto ws = load_from(tmp.path);
        REQUIRE(ws.has_value());

        // Every order must produce the SAME verdict: A and B invalid because
        // they (transitively) depend on the invalid C.
        const Member* a = find_member(*ws, "A");
        const Member* b = find_member(*ws, "B");
        REQUIRE(a != nullptr);
        REQUIRE(b != nullptr);
        INFO("order: " << order[0] << "," << order[1] << "," << order[2]
                       << " — A.error: " << a->error << " B.error: " << b->error);
        REQUIRE_FALSE(a->valid);
        REQUIRE_FALSE(b->valid);
        // The message names the broken dependency, never an "internal error".
        REQUIRE(a->error.find("internal error") == std::string::npos);
        REQUIRE(b->error.find("internal error") == std::string::npos);

        // topo_layers only layers valid members and must not throw.
        auto layers = ezmk::workspace::topo_layers(*ws);
        size_t layered = 0;
        for (const auto& l : layers) layered += l.size();
        REQUIRE(layered == 0);   // only C remains, and it is invalid
    }
}

TEST_CASE("workspace scan: scan_skip excludes directories",
          "[workspace][1.5.0-dev.5]") {
    auto root = fs::temp_directory_path() / "ezmk_ws_skip_test";
    ezmk::common::remove_all(root);
    ezmk::common::create_directories(root / "keep");
    ezmk::common::create_directories(root / "skipme");
    std::ofstream(root / "keep" / "ezmk.toml") << "";
    std::ofstream(root / "skipme" / "ezmk.toml") << "";

    auto result = ezmk::workspace::scan_projects(root, {"skipme"});
    bool has_keep = false;
    bool has_skip = false;
    for (const auto& m : result.members) {
        if (m == "keep") has_keep = true;
        if (m == "skipme") has_skip = true;
    }
    REQUIRE(has_keep);
    REQUIRE_FALSE(has_skip);

    ezmk::common::remove_all(root);
}

// 1.5.0: the allowlist check counted only 2 of the 3 known option keys, so any
// workspace file using scan_skip failed to load with "unknown key".
TEST_CASE("workspace config: [workspace.options].scan_skip is accepted (1.5.0)",
          "[workspace][1.5.0]") {
    TempDir tmp;
    write_member(tmp.path, "a");
    write_ws_toml(tmp.path,
                  "[workspace]\nmembers = [\"a\"]\n\n"
                  "[workspace.options]\nscan_skip = [\"third_party\"]\n");
    auto ws = load_from(tmp.path);
    REQUIRE(ws.has_value());
    REQUIRE(ws->options.scan_skip == std::vector<std::string>{"third_party"});
}

