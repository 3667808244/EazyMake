// Unit tests for lockfile.cpp — 1.1.2 C3 (direct_deps + depends_changed)
#define CATCH_AMALGAMATED_CUSTOM_MAIN
#include "catch2.hpp"
#include "ezmk/common/build/lockfile.hpp"
#include "ezmk/config/config.hpp"
#include "ezmk/common/util.hpp"
#include "ezmk/common/crypto.hpp"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;
using namespace ezmk::config;

namespace {

struct TempDir {
    fs::path path;
    TempDir() {
        path = fs::temp_directory_path() / ("ezmk_lockfile_test_" +
            std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
        fs::create_directories(path);
    }
    ~TempDir() { std::error_code ec; fs::remove_all(path, ec); }
};

DependsEntry dep_plain(const std::string& name) {
    DependsEntry d;
    d.name = name;
    return d;
}

DependsEntry dep_compat(const std::string& name, const std::string& ver) {
    DependsEntry d;
    d.name = name;
    d.constraint.op = ezmk::defines::VersionConstraint::Compatible;
    d.constraint.version = ver;
    return d;
}

} // namespace

TEST_CASE("direct_dep_specs: formats name / name@spec, sorted, lib+want", "[lockfile][1.1.2]") {
    EzConfig cfg;
    cfg.depends.libs = { dep_plain("mylib"), dep_compat("fmt", "1.2.3") };
    cfg.depends.want = { dep_plain("sdl2") };

    auto specs = ezmk::common::build::direct_dep_specs(cfg);
    REQUIRE(specs == std::vector<std::string>({"fmt@^1.2.3", "mylib", "sdl2"}));
}

TEST_CASE("lockfile save/load: round-trips direct_deps", "[lockfile][1.1.2]") {
    TempDir tmp;
    Lockfile lf;
    lf.version = 1;
    lf.generated_by = "test";
    lf.direct_deps = { "a@^1.0", "b" };

    LockedPackage p;
    p.name = "a";
    p.version = "1.0";
    lf.packages = { p };

    ezmk::common::build::save(tmp.path, lf);
    auto loaded = ezmk::common::build::load(tmp.path);
    REQUIRE(loaded.has_value());
    REQUIRE(loaded->direct_deps == lf.direct_deps);
    REQUIRE(loaded->packages.size() == 1);
    REQUIRE(loaded->packages[0].name == "a");
}

TEST_CASE("lockfile save/load: escapes and round-trips special characters", "[lockfile][1.1.2]") {
    TempDir tmp;
    Lockfile lf;
    lf.version = 1;
    lf.direct_deps = { "my\"lib@^1.0" };
    LockedPackage p;
    p.name = "a\"b";
    p.version = "1.0\nx";   // must not corrupt the lockfile
    lf.packages = { p };

    ezmk::common::build::save(tmp.path, lf);
    auto loaded = ezmk::common::build::load(tmp.path);
    REQUIRE(loaded.has_value());
    REQUIRE(loaded->direct_deps == lf.direct_deps);
    REQUIRE(loaded->packages.size() == 1);
    REQUIRE(loaded->packages[0].name == "a\"b");
    REQUIRE(loaded->packages[0].version == "1.0\nx");
}

// 1.4.1: git-source commit field — optional; written only when non-empty so
// old lockfile output stays byte-stable; parsed back on load.
TEST_CASE("lockfile save/load: optional git commit field round-trips (1.4.1)", "[lockfile][1.4.1]") {
    TempDir tmp;
    Lockfile lf;
    lf.version = 1;
    LockedPackage p;
    p.name = "greet";
    p.version = "1.0.0";
    p.source = "git";
    p.source_url = "https://github.com/user/repo.git";
    p.commit = "0123456789abcdef0123456789abcdef01234567";
    lf.packages = { p };

    ezmk::common::build::save(tmp.path, lf);
    auto text = ezmk::common::file_read(tmp.path / "ezmk.lock.json");
    REQUIRE(text.find("\"commit\": \"0123456789abcdef0123456789abcdef01234567\"") != std::string::npos);

    auto loaded = ezmk::common::build::load(tmp.path);
    REQUIRE(loaded.has_value());
    REQUIRE(loaded->packages.size() == 1);
    REQUIRE(loaded->packages[0].source == "git");
    REQUIRE(loaded->packages[0].commit == "0123456789abcdef0123456789abcdef01234567");
}

// 1.4.1: a pre-1.4.1 lockfile has no commit field → load leaves it empty
// (no crash, no drift — backward compatible).
TEST_CASE("lockfile load: old lockfile without commit field parses (1.4.1)", "[lockfile][1.4.1]") {
    TempDir tmp;
    // Hand-written old-format ezmk.lock (source/source_url absent).
    ezmk::common::file_write(tmp.path / "ezmk.lock",
        "# ezmk.lock\n"
        "[metadata]\n"
        "version = 1\n"
        "generated_by = \"ezmk 1.4.0\"\n"
        "direct_deps = []\n"
        "\n"
        "[[packages]]\n"
        "name = \"greet\"\n"
        "version = \"1.0.0\"\n"
        "sha256 = \"\"\n"
        "type = \"static\"\n"
        "scope = \"project\"\n"
        "platform = \"windows_x86_64_gcc\"\n"
        "dependencies = []\n");

    auto loaded = ezmk::common::build::load(tmp.path);
    REQUIRE(loaded.has_value());
    REQUIRE(loaded->packages.size() == 1);
    REQUIRE(loaded->packages[0].name == "greet");
    REQUIRE(loaded->packages[0].commit.empty());
}

TEST_CASE("depends_changed: transitive deps in packages do NOT trip a change", "[lockfile][1.1.2]") {
    // The bug this guards: cfg direct deps were compared against ALL lockfile
    // packages (incl. transitive/auto-installed), so --locked always fataled.
    EzConfig cfg;
    cfg.depends.libs = { dep_plain("mylib") };

    Lockfile lf;
    lf.direct_deps = { "mylib" };            // matches cfg
    LockedPackage p1; p1.name = "mylib";
    LockedPackage p2; p2.name = "fmt";   // transitive, NOT a direct dep
    lf.packages = { p1, p2 };

    REQUIRE_FALSE(ezmk::common::build::depends_changed(cfg, lf));
}

TEST_CASE("depends_changed: direct dep constraint change trips a change", "[lockfile][1.1.2]") {
    Lockfile lf;
    lf.direct_deps = { "fmt@^1.0" };

    EzConfig cfg;
    cfg.depends.libs = { dep_compat("fmt", "2.0") };

    REQUIRE(ezmk::common::build::depends_changed(cfg, lf));
}

TEST_CASE("depends_changed: added [depends.want] trips a change", "[lockfile][1.1.2]") {
    Lockfile lf;
    lf.direct_deps = { "mylib" };

    EzConfig cfg;
    cfg.depends.libs = { dep_plain("mylib") };
    cfg.depends.want = { dep_plain("sdl2") };

    REQUIRE(ezmk::common::build::depends_changed(cfg, lf));
}

TEST_CASE("depends_changed: legacy lockfile without direct_deps is treated as changed", "[lockfile][1.1.2]") {
    // Pre-1.1.2 lockfile: has packages but no direct_deps field.
    Lockfile lf;
    LockedPackage p; p.name = "mylib";
    lf.packages = { p };

    EzConfig cfg;
    cfg.depends.libs = { dep_plain("mylib") };

    REQUIRE(ezmk::common::build::depends_changed(cfg, lf));
}

TEST_CASE("depends_changed: no deps anywhere → not changed", "[lockfile][1.1.2]") {
    EzConfig cfg;
    Lockfile lf;  // empty direct_deps AND empty packages
    REQUIRE_FALSE(ezmk::common::build::depends_changed(cfg, lf));
}

// ===================================================================
// 1.4.2 F-04: archive hash vs artifact hash are different values
// ===================================================================

TEST_CASE("lockfile save/load: archive + lib hashes round-trip (1.4.2 F-04)", "[lockfile][1.4.2]") {
    TempDir tmp;
    Lockfile lf;
    lf.version = 1;
    LockedPackage p;
    p.name = "greet";
    p.version = "1.0.0";
    p.source = "repo1";
    p.source_url = "https://example.com/greet-1.0.0.tar.gz";
    p.archive_sha256 = std::string(64, 'a');
    p.lib_sha256 = std::string(64, 'b');
    p.sha256 = p.lib_sha256;  // legacy alias keeps pre-1.4.2 readers working
    lf.packages = { p };

    ezmk::common::build::save(tmp.path, lf);
    auto text = ezmk::common::file_read(tmp.path / "ezmk.lock.json");
    REQUIRE(text.find("\"archive_sha256\": \"" + p.archive_sha256 + "\"") != std::string::npos);
    REQUIRE(text.find("\"lib_sha256\": \"" + p.lib_sha256 + "\"") != std::string::npos);
    REQUIRE(text.find("\"sha256\": \"" + p.lib_sha256 + "\"") != std::string::npos);

    auto loaded = ezmk::common::build::load(tmp.path);
    REQUIRE(loaded.has_value());
    REQUIRE(loaded->packages.size() == 1);
    REQUIRE(loaded->packages[0].archive_sha256 == p.archive_sha256);
    REQUIRE(loaded->packages[0].lib_sha256 == p.lib_sha256);
    REQUIRE(ezmk::common::build::archive_hash(loaded->packages[0]) == p.archive_sha256);
    REQUIRE(ezmk::common::build::artifact_hash(loaded->packages[0]) == p.lib_sha256);
}

TEST_CASE("lockfile load: legacy sha256 is the artifact hash, archive hash empty (1.4.2 F-04)", "[lockfile][1.4.2]") {
    TempDir tmp;
    ezmk::common::file_write(tmp.path / "ezmk.lock",
        "# ezmk.lock\n"
        "[metadata]\n"
        "version = 1\n"
        "generated_by = \"ezmk 1.4.1\"\n"
        "direct_deps = []\n"
        "\n"
        "[[packages]]\n"
        "name = \"greet\"\n"
        "version = \"1.0.0\"\n"
        "source = \"repo1\"\n"
        "source_url = \"\"\n"
        "sha256 = \"deadbeef\"\n"
        "type = \"static\"\n"
        "scope = \"project\"\n"
        "platform = \"windows_x86_64_gcc\"\n"
        "dependencies = []\n");

    auto loaded = ezmk::common::build::load(tmp.path);
    REQUIRE(loaded.has_value());
    REQUIRE(loaded->packages.size() == 1);
    const auto& p = loaded->packages[0];
    // Pre-1.4.2 files only carry the artifact hash — it must be used for the
    // verify-side check, and there is no archive hash to re-verify.
    REQUIRE(ezmk::common::build::artifact_hash(p) == "deadbeef");
    REQUIRE(ezmk::common::build::archive_hash(p).empty());
}

TEST_CASE("lockfile verify uses the artifact hash, never the archive hash (1.4.2 F-04)", "[lockfile][1.4.2]") {
    TempDir tmp;
    fs::create_directories(tmp.path / ".ezmk/pkg/greet/build");
    ezmk::common::file_write(tmp.path / ".ezmk/pkg/greet/build/libgreet.a", "artifact-bytes");

    Lockfile lf;
    LockedPackage p;
    p.name = "greet";
    p.scope = "project";
    p.type = "static";
    p.lib_sha256 = ezmk::common::sha256_file(tmp.path / ".ezmk/pkg/greet/build/libgreet.a");
    p.archive_sha256 = std::string(64, 'c');  // must NOT be compared to the artifact
    lf.packages = { p };
    REQUIRE(ezmk::common::build::verify(tmp.path, lf).empty());

    // A wrong artifact hash is still detected — the (correct) archive hash must
    // not mask a tampered library.
    Lockfile lf2 = lf;
    lf2.packages[0].lib_sha256 = std::string(64, 'd');
    REQUIRE(ezmk::common::build::verify(tmp.path, lf2) ==
            std::vector<std::string>{"greet"});
}

// ===================================================================
// 1.4.2 F-28: verify the previously blind spots
// ===================================================================

TEST_CASE("lockfile verify: header-only payload is content-checked (F-28)", "[lockfile][1.4.2]") {
    TempDir tmp;
    fs::create_directories(tmp.path / ".ezmk/pkg/hdr/include");
    ezmk::common::file_write(tmp.path / ".ezmk/pkg/hdr/include/hdr.hpp",
                           "#pragma once\nint hdr();\n");
    ezmk::common::file_write(tmp.path / ".ezmk/pkg/hdr/include/extra.hpp",
                           "#pragma once\nint extra();\n");

    const std::string manifest =
        ezmk::common::build::payload_manifest_hash(tmp.path / ".ezmk/pkg/hdr");
    REQUIRE_FALSE(manifest.empty());

    Lockfile lf;
    LockedPackage p;
    p.name = "hdr";
    p.scope = "project";
    p.type = "header-only";
    p.lib_sha256 = manifest;
    p.sha256 = manifest;
    lf.packages = { p };
    REQUIRE(ezmk::common::build::verify(tmp.path, lf).empty());

    // Tampering with a header breaks the manifest hash.
    ezmk::common::file_write(tmp.path / ".ezmk/pkg/hdr/include/hdr.hpp",
                           "#pragma once\nint hdr(); // tampered\n");
    REQUIRE(ezmk::common::build::verify(tmp.path, lf) == std::vector<std::string>{"hdr"});

    // Adding a file also breaks it — the manifest covers the whole payload.
    ezmk::common::file_write(tmp.path / ".ezmk/pkg/hdr/include/hdr.hpp",
                           "#pragma once\nint hdr();\n");
    ezmk::common::file_write(tmp.path / ".ezmk/pkg/hdr/include/injected.hpp",
                           "#pragma once\n");
    REQUIRE(ezmk::common::build::verify(tmp.path, lf) == std::vector<std::string>{"hdr"});
}

TEST_CASE("lockfile verify: legacy header-only entry without hash still passes (F-28)", "[lockfile][1.4.2]") {
    TempDir tmp;
    fs::create_directories(tmp.path / ".ezmk/pkg/hdr/include");
    ezmk::common::file_write(tmp.path / ".ezmk/pkg/hdr/include/hdr.hpp", "#pragma once\n");

    Lockfile lf;
    LockedPackage p;
    p.name = "hdr";
    p.scope = "project";
    p.type = "header-only";   // no lib_sha256 / sha256 recorded (pre-1.4.2 lockfile)
    lf.packages = { p };
    REQUIRE(ezmk::common::build::verify(tmp.path, lf).empty());
}

TEST_CASE("lockfile verify: git source checks the commit marker (F-28)", "[lockfile][1.4.2]") {
    TempDir tmp;
    fs::create_directories(tmp.path / ".ezmk/pkg/gitpkg");
    const std::string commit = "0123456789abcdef0123456789abcdef01234567";
    ezmk::common::file_write(tmp.path / ".ezmk/pkg/gitpkg/.ezmk-git-source",
                           "https://example.com/x.git\n" + commit + "\n");

    Lockfile lf;
    LockedPackage p;
    p.name = "gitpkg";
    p.scope = "project";
    p.type = "static";
    p.source = "git";
    p.source_url = "https://example.com/x.git";
    p.commit = commit;
    lf.packages = { p };
    REQUIRE(ezmk::common::build::verify(tmp.path, lf).empty());

    // Deleted marker → mismatch.
    fs::remove(tmp.path / ".ezmk/pkg/gitpkg/.ezmk-git-source");
    REQUIRE(ezmk::common::build::verify(tmp.path, lf) == std::vector<std::string>{"gitpkg"});

    // Marker pointing at a DIFFERENT commit → mismatch (source drifted).
    ezmk::common::file_write(tmp.path / ".ezmk/pkg/gitpkg/.ezmk-git-source",
                           "https://example.com/x.git\n" + std::string(40, 'f') + "\n");
    REQUIRE(ezmk::common::build::verify(tmp.path, lf) == std::vector<std::string>{"gitpkg"});
}

// 1.4.6 Q-12: a non-empty recorded hash with a missing built artifact must be a
// mismatch (previously it silently passed).
TEST_CASE("lockfile verify: missing built artifact is a mismatch (1.4.6 Q-12)", "[lockfile][1.4.6]") {
    TempDir tmp;
    fs::create_directories(tmp.path / ".ezmk/pkg/greet");   // no build/lib*.a
    Lockfile lf;
    LockedPackage p;
    p.name = "greet";
    p.scope = "project";
    p.type = "static";
    p.lib_sha256 = std::string(64, 'a');
    lf.packages = { p };
    REQUIRE(ezmk::common::build::verify(tmp.path, lf) == std::vector<std::string>{"greet"});
}

// 1.4.6 Q-12: a header-only package installed from git must still verify its
// commit provenance (the header-only branch used to short-circuit it).
TEST_CASE("lockfile verify: header-only git source checks the marker (1.4.6 Q-12)", "[lockfile][1.4.6]") {
    TempDir tmp;
    fs::create_directories(tmp.path / ".ezmk/pkg/hgit");
    Lockfile lf;
    LockedPackage p;
    p.name = "hgit";
    p.scope = "project";
    p.type = "header-only";
    p.source = "git";
    p.commit = "0123456789abcdef0123456789abcdef01234567";
    lf.packages = { p };
    REQUIRE(ezmk::common::build::verify(tmp.path, lf) == std::vector<std::string>{"hgit"});
}

// ===================================================================
// 1.4.5: ezmk.lock → ezmk.lock.json (JSON writer, dual read, migration)
// ===================================================================

TEST_CASE("lockfile paths: json is the written name, legacy is read-only (1.4.5)", "[lockfile][1.4.5]") {
    fs::path root = fs::temp_directory_path() / "ezmk_lockfile_path_probe_1_4_5";
    std::error_code ec;
    fs::remove_all(root, ec);

    REQUIRE(ezmk::common::build::lockfile_path(root).filename() == "ezmk.lock.json");
    REQUIRE(ezmk::common::build::legacy_lockfile_path(root).filename() == "ezmk.lock");
    // Nothing on disk yet → the active path is the write target (the JSON name).
    REQUIRE(ezmk::common::build::active_path(root) == ezmk::common::build::lockfile_path(root));
}

TEST_CASE("lockfile active path: legacy alone, then json wins (1.4.5)", "[lockfile][1.4.5]") {
    TempDir tmp;
    ezmk::common::file_write(ezmk::common::build::legacy_lockfile_path(tmp.path), "x");
    REQUIRE(ezmk::common::build::active_path(tmp.path) ==
            ezmk::common::build::legacy_lockfile_path(tmp.path));

    ezmk::common::file_write(ezmk::common::build::lockfile_path(tmp.path), "{}");
    REQUIRE(ezmk::common::build::active_path(tmp.path) ==
            ezmk::common::build::lockfile_path(tmp.path));
}

TEST_CASE("lockfile save: writes json and migrates the legacy file away (1.4.5)", "[lockfile][1.4.5]") {
    TempDir tmp;
    // A pre-1.4.5 lockfile left behind by an older ezmk.
    ezmk::common::file_write(ezmk::common::build::legacy_lockfile_path(tmp.path),
        "[metadata]\nversion = 1\ngenerated_by = \"ezmk 1.4.4\"\ndirect_deps = []\n");

    Lockfile lf;
    lf.direct_deps = { "fmt@^1.0" };
    LockedPackage p; p.name = "fmt"; p.version = "10.2.1";
    lf.packages = { p };

    ezmk::common::build::save(tmp.path, lf);

    REQUIRE(ezmk::common::file_exists(ezmk::common::build::lockfile_path(tmp.path)));
    REQUIRE_FALSE(ezmk::common::file_exists(ezmk::common::build::legacy_lockfile_path(tmp.path)));

    auto loaded = ezmk::common::build::load(tmp.path);
    REQUIRE(loaded.has_value());
    REQUIRE(loaded->direct_deps == lf.direct_deps);
    REQUIRE(loaded->packages.size() == 1);
    REQUIRE(loaded->packages[0].name == "fmt");
}

// The pre-1.4.5 TOML reader is the migration path: every field the JSON reader
// understands must come back identical from an old file.
TEST_CASE("lockfile load: a legacy TOML file still loads field by field (1.4.5)", "[lockfile][1.4.5]") {
    TempDir tmp;
    ezmk::common::file_write(ezmk::common::build::legacy_lockfile_path(tmp.path),
        "[metadata]\n"
        "version = 1\n"
        "generated_by = \"ezmk 1.4.4\"\n"
        "generated_at = \"2026-09-26T00:00:00Z\"\n"
        "toolchain = \"gcc\"\n"
        "toolchain_version = \"g++ (GCC) 14.2.0\"\n"
        "direct_deps = [\"fmt\"]\n"
        "\n"
        "[[packages]]\n"
        "name = \"fmt\"\n"
        "version = \"10.2.1\"\n"
        "source = \"repo\"\n"
        "source_url = \"ezmk-official\"\n"
        "sha256 = \"aa\"\n"
        "lib_sha256 = \"bb\"\n"
        "type = \"static\"\n"
        "scope = \"project\"\n"
        "platform = \"linux_x86_64_gcc\"\n"
        "dependencies = [\"zlib\"]\n");

    auto loaded = ezmk::common::build::load(tmp.path);
    REQUIRE(loaded.has_value());
    REQUIRE(loaded->version == 1);
    REQUIRE(loaded->generated_by == "ezmk 1.4.4");
    REQUIRE(loaded->generated_at == "2026-09-26T00:00:00Z");
    REQUIRE(loaded->toolchain == "gcc");
    REQUIRE(loaded->toolchain_version == "g++ (GCC) 14.2.0");
    REQUIRE(loaded->direct_deps == std::vector<std::string>{"fmt"});
    REQUIRE(loaded->packages.size() == 1);

    const auto& p = loaded->packages[0];
    REQUIRE(p.name == "fmt");
    REQUIRE(p.version == "10.2.1");
    REQUIRE(p.source == "repo");
    REQUIRE(p.source_url == "ezmk-official");
    REQUIRE(p.sha256 == "aa");
    REQUIRE(p.lib_sha256 == "bb");
    REQUIRE(p.archive_sha256.empty());
    REQUIRE(p.commit.empty());
    REQUIRE(p.type == "static");
    REQUIRE(p.scope == "project");
    REQUIRE(p.platform == "linux_x86_64_gcc");
    REQUIRE(p.dependencies == std::vector<std::string>{"zlib"});
}

TEST_CASE("lockfile save: empty optional fields are omitted from the json (1.4.5)", "[lockfile][1.4.5]") {
    TempDir tmp;
    Lockfile lf;
    lf.version = 1;
    LockedPackage p; p.name = "greet"; p.version = "1.0.0";  // no hashes, no commit
    lf.packages = { p };

    ezmk::common::build::save(tmp.path, lf);
    auto text = ezmk::common::file_read(ezmk::common::build::lockfile_path(tmp.path));

    REQUIRE(text.find("lib_sha256") == std::string::npos);
    REQUIRE(text.find("archive_sha256") == std::string::npos);
    REQUIRE(text.find("commit") == std::string::npos);
    REQUIRE(text.find("\"dependencies\": []") != std::string::npos);
    REQUIRE(text.find("\"direct_deps\": []") != std::string::npos);

    // "absent" and "unknown" stay the same thing on the way back in.
    auto loaded = ezmk::common::build::load(tmp.path);
    REQUIRE(loaded.has_value());
    REQUIRE(loaded->packages[0].lib_sha256.empty());
    REQUIRE(loaded->packages[0].archive_sha256.empty());
    REQUIRE(loaded->packages[0].commit.empty());
}

TEST_CASE("lockfile load: json wins over a stale legacy file (1.4.5)", "[lockfile][1.4.5]") {
    TempDir tmp;
    Lockfile lf;
    lf.direct_deps = { "fresh" };
    LockedPackage p; p.name = "fresh"; p.version = "2.0.0";
    lf.packages = { p };
    ezmk::common::build::save(tmp.path, lf);

    // A legacy file reappears (older ezmk, or a restored checkout).
    ezmk::common::file_write(ezmk::common::build::legacy_lockfile_path(tmp.path),
        "[metadata]\nversion = 1\ngenerated_by = \"old\"\ndirect_deps = [\"stale\"]\n"
        "\n[[packages]]\nname = \"stale\"\nversion = \"0.0.1\"\n");

    auto loaded = ezmk::common::build::load(tmp.path);
    REQUIRE(loaded.has_value());
    REQUIRE(loaded->direct_deps == std::vector<std::string>{"fresh"});
    REQUIRE(loaded->packages.size() == 1);
    REQUIRE(loaded->packages[0].name == "fresh");
}

TEST_CASE("lockfile load: corrupt json is a warning, not a crash (1.4.5)", "[lockfile][1.4.5]") {
    TempDir tmp;
    ezmk::common::file_write(ezmk::common::build::lockfile_path(tmp.path), "{ not json");
    REQUIRE_FALSE(ezmk::common::build::load(tmp.path).has_value());
}

// The single detector for a reader that drifts: one TOML text and one JSON text
// carrying IDENTICAL values, loaded through the two paths, compared field by
// field. Every field of config::Lockfile / config::LockedPackage is covered, so
// a new field that only one reader learns about fails here instead of showing up
// as "migration changed my lockfile".
TEST_CASE("lockfile readers: TOML and JSON agree field by field (1.4.5)", "[lockfile][1.4.5]") {
    TempDir legacy_dir;
    TempDir json_dir;

    // A representative lockfile written by ezmk 1.4.4: two packages (a repo
    // static lib with both hashes + a git-style commit field, and a local
    // header-only entry with no hashes at all).
    ezmk::common::file_write(ezmk::common::build::legacy_lockfile_path(legacy_dir.path), R"TOML(
[metadata]
version = 1
generated_by = "ezmk 1.4.4"
generated_at = "2026-09-26T12:00:00Z"
toolchain = "clang"
toolchain_version = "clang 18.1.0"
direct_deps = ["fmt@^10.0", "zlib"]

[[packages]]
name = "fmt"
version = "10.2.1"
source = "repo"
source_url = "ezmk-official"
sha256 = "art-hash"
lib_sha256 = "art-hash"
archive_sha256 = "arc-hash"
commit = "0123456789abcdef0123456789abcdef01234567"
type = "static"
scope = "project"
platform = "linux_x86_64_clang"
dependencies = ["zlib"]

[[packages]]
name = "hdr"
version = "2.0.0"
source = "local"
source_url = "/pkgs/with space"
sha256 = ""
type = "header-only"
scope = "project"
platform = ""
dependencies = []
)TOML");

    // The same values in the 1.4.5 JSON shape (optional fields absent == empty;
    // `sha256` keeps its legacy-alias role).
    ezmk::common::file_write(ezmk::common::build::lockfile_path(json_dir.path), R"JSON(
{
  "metadata": {
    "version": 1,
    "generated_by": "ezmk 1.4.4",
    "generated_at": "2026-09-26T12:00:00Z",
    "toolchain": "clang",
    "toolchain_version": "clang 18.1.0",
    "direct_deps": ["fmt@^10.0", "zlib"]
  },
  "packages": [
    {
      "name": "fmt",
      "version": "10.2.1",
      "source": "repo",
      "source_url": "ezmk-official",
      "sha256": "art-hash",
      "lib_sha256": "art-hash",
      "archive_sha256": "arc-hash",
      "commit": "0123456789abcdef0123456789abcdef01234567",
      "type": "static",
      "scope": "project",
      "platform": "linux_x86_64_clang",
      "dependencies": ["zlib"]
    },
    {
      "name": "hdr",
      "version": "2.0.0",
      "source": "local",
      "source_url": "/pkgs/with space",
      "sha256": "",
      "type": "header-only",
      "scope": "project",
      "platform": "",
      "dependencies": []
    }
  ]
}
)JSON");

    auto from_toml = ezmk::common::build::load(legacy_dir.path);
    auto from_json = ezmk::common::build::load(json_dir.path);
    REQUIRE(from_toml.has_value());
    REQUIRE(from_json.has_value());

    // metadata
    REQUIRE(from_toml->version == from_json->version);
    REQUIRE(from_toml->generated_by == from_json->generated_by);
    REQUIRE(from_toml->generated_at == from_json->generated_at);
    REQUIRE(from_toml->toolchain == from_json->toolchain);
    REQUIRE(from_toml->toolchain_version == from_json->toolchain_version);
    REQUIRE(from_toml->direct_deps == from_json->direct_deps);

    // packages
    REQUIRE(from_toml->packages.size() == from_json->packages.size());
    REQUIRE(from_toml->packages.size() == 2);
    for (size_t i = 0; i < from_toml->packages.size(); ++i) {
        const auto& a = from_toml->packages[i];
        const auto& b = from_json->packages[i];
        REQUIRE(a.name == b.name);
        REQUIRE(a.version == b.version);
        REQUIRE(a.source == b.source);
        REQUIRE(a.source_url == b.source_url);
        REQUIRE(a.sha256 == b.sha256);
        REQUIRE(a.lib_sha256 == b.lib_sha256);
        REQUIRE(a.archive_sha256 == b.archive_sha256);
        REQUIRE(a.commit == b.commit);
        REQUIRE(a.type == b.type);
        REQUIRE(a.scope == b.scope);
        REQUIRE(a.platform == b.platform);
        REQUIRE(a.dependencies == b.dependencies);
    }

    // The consumers only see the struct, so equal structs mean equal behaviour —
    // assert that once on the real API surface.
    EzConfig cfg;
    cfg.depends.libs = { dep_compat("fmt", "10.0"), dep_plain("zlib") };
    REQUIRE(ezmk::common::build::depends_changed(cfg, *from_toml) ==
            ezmk::common::build::depends_changed(cfg, *from_json));
}
