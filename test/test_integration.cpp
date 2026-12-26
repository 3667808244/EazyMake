// End-to-end integration tests for EazyMake.
//
// These tests call the compiled `ezmk` binary as a subprocess and verify
// complete workflows: project creation → dependency install → build → run.
//
// All tests are tagged [integration] so they can be run (or skipped) selectively:
//   ./build/test_ezmk "[integration]"          # run all integration tests
//   ./build/test_ezmk "~[integration]"         # skip integration tests (unit only)
//
// Prerequisites:
//   1. The ezmk binary must be compiled first (run `bash build.sh`).
//   2. Set EZMK_TEST_BIN to override the binary path (default: build/ezmk[.exe]).
//   3. Some tests need network access (pkg install); they SKIP if offline.
//
// Platforms: Windows/MSYS2, Linux, macOS.

#define CATCH_AMALGAMATED_CUSTOM_MAIN
#include "catch2.hpp"
#include "test_helpers.hpp"
#include "ezmk/common/util.hpp"
#include "ezmk/common/crypto.hpp"
#include "ezmk/common/build/toolchain.hpp"
#include "ezmk/config/config.hpp"
#include "nlohmann_json.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

namespace fs = std::filesystem;

#include "test_integration_helpers.hpp"
using namespace ezi;
// Scenario 1: From zero to running project (single linear flow)
//   project new → verify structure → build → verify binary → run → verify output
// ==============================================================
TEST_CASE("integration: create project, build, and run (end-to-end)", "[integration]") {
    if (!ezmk_available()) {
        SKIP("ezmk binary not found — build it first with: bash build.sh");
    }

    TempDir tmp;
    std::string proj_name = "test_app";

    // Step 1: Create the project
    {
        ProcResult r = run_ezmk(
            "project new " + proj_name + " --disable-git-init --disable-gitignore",
            tmp.path);

        INFO("stderr: " << r.err);
        INFO("stdout: " << r.out);
        REQUIRE(r.exit_code == 0);

        fs::path proj_dir = tmp.path / proj_name;
        REQUIRE(fs::exists(proj_dir / "ezmk.toml"));
        REQUIRE(fs::exists(proj_dir / "src" / "main.cpp"));
    }

    fs::path proj_dir = tmp.path / proj_name;

    // Step 2: Build
    {
        ProcResult r = run_ezmk("project build", proj_dir);

        INFO("stderr: " << r.err);
        INFO("stdout: " << r.out);
        REQUIRE(r.exit_code == 0);

        // Verify the executable was produced
        fs::path exe = proj_dir / "build" / ("test_app" EZMK_EXE_SUFFIX);
        REQUIRE(fs::exists(exe));
    }

    // Step 3: Run
    {
        ProcResult r = run_ezmk("project run", proj_dir);

        INFO("stderr: " << r.err);
        INFO("stdout: " << r.out);
        REQUIRE(r.exit_code == 0);
        REQUIRE(r.out.find("Hello") != std::string::npos);
    }
}

// 1.5.1: EZMK_CI_MODE=jsonl emits one JSON object per ezmk log line; an
// invalid value fails fast instead of silently falling back.
TEST_CASE("integration: EZMK_CI_MODE jsonl + invalid value (1.5.1)",
          "[integration][1.5.1]") {
    if (!ezmk_available()) {
        SKIP("ezmk binary not found — build it first with: bash build.sh");
    }

    TempDir tmp;
    {
        ProcResult r = run_ezmk(
            "project new ci_app --disable-git-init --disable-gitignore",
            tmp.path);
        REQUIRE(r.exit_code == 0);
    }
    fs::path proj = tmp.path / "ci_app";

    RunOptions opts;
    opts.timeout_sec = 300;
    opts.env["EZMK_CI_MODE"] = "JsonL";
    std::string cmd = build_ezmk_cmd("build", proj);
#ifdef EZMK_WIN
    cmd = "cmd /c " + cmd;
#endif
    ProcResult r = run_command(cmd, opts);
    INFO("stderr: " << r.err);
    REQUIRE(r.exit_code == 0);
    REQUIRE(r.err.find("\x1b[") == std::string::npos);

    size_t parsed = 0;
    size_t start = 0;
    while (start < r.err.size()) {
        size_t end = r.err.find('\n', start);
        std::string line = r.err.substr(start, end == std::string::npos
                                                   ? std::string::npos
                                                   : end - start);
        start = (end == std::string::npos) ? r.err.size() : end + 1;
        if (line.empty() || line[0] != '{') continue;
        auto j = nlohmann::json::parse(line);
        REQUIRE(j.contains("level"));
        REQUIRE(j.contains("message"));
        REQUIRE(j["message"].is_string());
        parsed++;
    }
    REQUIRE(parsed > 0);

    RunOptions bad;
    bad.timeout_sec = 60;
    bad.env["EZMK_CI_MODE"] = "json";
    std::string bad_cmd = build_ezmk_cmd("version", proj);
#ifdef EZMK_WIN
    bad_cmd = "cmd /c " + bad_cmd;
#endif
    ProcResult br = run_command(bad_cmd, bad);
    INFO("stderr: " << br.err);
    REQUIRE(br.exit_code != 0);
    REQUIRE(br.err.find("invalid ci_mode value") != std::string::npos);
}

// 1.5.3: src_dirs/include_dirs globs must produce a real build, including
// nested source files and directory expansion for -I.
TEST_CASE("integration: src_dirs/include_dirs glob build (1.5.3)",
          "[integration][1.5.3]") {
    if (!ezmk_available()) {
        SKIP("ezmk binary not found — build it first with: bash build.sh");
    }
    TempDir tmp;
    {
        ProcResult r = run_ezmk(
            "project new globapp --disable-git-init --disable-gitignore",
            tmp.path);
        REQUIRE(r.exit_code == 0);
    }
    fs::path proj = tmp.path / "globapp";
    fs::create_directories(proj / "src" / "sub");
    fs::create_directories(proj / "include" / "mod");
    file_write(proj / "include" / "mod" / "extra.h",
               "#pragma once\nint extra_value();\n");
    file_write(proj / "src" / "sub" / "extra.cpp",
               "#include \"extra.h\"\nint extra_value() { return 7; }\n");
    file_write(proj / "src" / "main.cpp",
               "#include <cstdio>\n#include \"extra.h\"\n"
               "int main() { std::printf(\"glob=%d\\n\", extra_value()); return 0; }\n");
    file_write(proj / "ezmk.toml",
        "[project]\nname = \"globapp\"\ntype = \"executable\"\n"
        "version = \"0.1.0\"\nlanguage = \"C++17\"\n\n"
        "[compile]\nsrc_dirs = [\"src/**/*.cpp\"]\n"
        "include_dirs = [\"include/*\"]\n\n"
        "[link]\ntargets = []\n");

    ProcResult b = run_ezmk("build", proj);
    INFO("build stderr: " << b.err);
    INFO("build stdout: " << b.out);
    REQUIRE(b.exit_code == 0);
    ProcResult r = run_ezmk("run", proj);
    INFO("run stdout: " << r.out);
    REQUIRE(r.exit_code == 0);
    REQUIRE(r.out.find("glob=7") != std::string::npos);
}

// 1.5.4 Q-04: [test].dirs glob entries were validated by config but never
// expanded — collect_test_sources treated the pattern as a literal directory.
// Both a directory hit and a direct file hit must reach the test runner.
TEST_CASE("integration: [test].dirs glob finds nested test sources (1.5.4)",
          "[integration][1.5.4]") {
    if (!ezmk_available()) {
        SKIP("ezmk binary not found — build it first with: bash build.sh");
    }
    EnvGuard lang_guard("EZMK_LANG", "en");
    TempDir tmp;
    fs::path proj = tmp.path / "globtest";
    fs::create_directories(proj / "test" / "unit");
    file_write(proj / "ezmk.toml",
        "[project]\nname = \"globtest\"\ntype = \"executable\"\n"
        "version = \"0.1.0\"\nlanguage = \"C++17\"\n\n"
        "[test]\nframework = \"ezmk\"\n"
        "dirs = [\"test/un*\", \"test/unit/test_g*.cpp\"]\n");
    file_write(proj / "src" / "main.cpp", "int main() { return 0; }\n");
    file_write(proj / "test" / "unit" / "test_glob.cpp", "int main() { return 0; }\n");

    ProcResult t = run_ezmk("test", proj);
    INFO("test stdout: " << t.out);
    INFO("test stderr: " << t.err);
    REQUIRE(t.exit_code == 0);
    REQUIRE((t.out + t.err).find("[PASS]") != std::string::npos);
}

// 1.5.0-pre.1 (A-02): a.c and a.cpp in the same directory must produce
// distinct objects; before the fix both collapsed to a.o.
TEST_CASE("integration: same-stem .c and .cpp objects do not collide",
          "[integration][1.5.0-pre.1]") {
    if (!ezmk_available()) {
        SKIP("ezmk binary not found — build it first with: bash build.sh");
    }
    TempDir tmp;
    fs::create_directories(tmp.path / "src");
    std::ofstream(tmp.path / "ezmk.toml") <<
        "[project]\nname = \"mixed_stem\"\ntype = \"executable\"\nversion = \"0.1.0\"\n"
        "language = \"C++17\"\n\n[compile]\nsrc_dirs = [\"src\"]\n";
    std::ofstream(tmp.path / "src" / "main.cpp") <<
        "int main() { return 0; }\n";
    std::ofstream(tmp.path / "src" / "a.c") << "int c_func(void) { return 1; }\n";
    std::ofstream(tmp.path / "src" / "a.cpp") << "int cpp_func(void) { return 2; }\n";

    ProcResult r = run_ezmk("project build", tmp.path);
    INFO("stderr: " << r.err);
    INFO("stdout: " << r.out);
    REQUIRE(r.exit_code == 0);

    const fs::path obj_dir = tmp.path / ".ezmk/temp/src";
    auto has_object = [&](const std::string& stem) {
        return fs::exists(obj_dir / (stem + EZMK_OBJ_SUFFIX)) ||
               fs::exists(obj_dir / (stem + ".obj"));
    };
    REQUIRE(has_object("a.c"));  // non-.cpp source keeps its extension
    REQUIRE(has_object("a"));    // .cpp uses the common a.o name
}

// 1.5.0-pre.1 (A-03): src_dirs=["."] must pack the source tree, not just
// include/ + ezmk.toml (stage_dir/"." used to look already-copied).
TEST_CASE("integration: pack with src_dirs=dot includes root sources",
          "[integration][1.5.0-pre.1]") {
    if (!ezmk_available()) {
        SKIP("ezmk binary not found — build it first with: bash build.sh");
    }
    TempDir tmp;
    fs::path proj = tmp.path / "proj";
    fs::create_directories(proj);
    fs::create_directories(tmp.path / "out");
    std::ofstream(proj / "ezmk.toml") <<
        "[project]\nname = \"packdot\"\ntype = \"executable\"\nversion = \"0.1.0\"\n"
        "language = \"C++17\"\n\n[compile]\nsrc_dirs = [\".\"]\n";
    std::ofstream(proj / "main.cpp") << "int main() { return 0; }\n";

    ProcResult r = run_ezmk(
        "project pack --output \"" + (tmp.path / "out").string() + "\"", proj);
    INFO("stderr: " << r.err);
    INFO("stdout: " << r.out);
    REQUIRE(r.exit_code == 0);
    fs::path arch = tmp.path / "out" / "packdot-0.1.0.tar.gz";
    REQUIRE(fs::exists(arch));

    fs::path extract = tmp.path / "extract";
    ezmk::common::extract_targz(arch, extract);
    REQUIRE(fs::exists(extract / "main.cpp"));
}

// 1.4.10: a "src/**" entry compiles files in subdirectories, and
// compile_commands.json lists the nested translation unit.
TEST_CASE("integration: recursive src_dirs compiles nested sources (1.4.10)", "[integration][1.4.10]") {
    if (!ezmk_available()) {
        SKIP("ezmk binary not found — build it first with: bash build.sh");
    }

    TempDir tmp;
    fs::create_directories(tmp.path / "src" / "core");
    std::ofstream(tmp.path / "ezmk.toml") <<
        "[project]\nname = \"nested_app\"\ntype = \"executable\"\nversion = \"0.1.0\"\nlanguage = \"C++17\"\n\n"
        "[compile]\nsrc_dirs = [\"src/**\"]\ncompile_commands = true\n";
    std::ofstream(tmp.path / "src" / "main.cpp") <<
        "int deep();\nint main() { return deep() == 2 ? 0 : 1; }\n";
    std::ofstream(tmp.path / "src" / "core" / "deep.cpp") << "int deep() { return 2; }\n";

    ProcResult r = run_ezmk("project build", tmp.path);
    INFO("stderr: " << r.err);
    INFO("stdout: " << r.out);
    REQUIRE(r.exit_code == 0);
    REQUIRE(fs::exists(tmp.path / "build" / ("nested_app" EZMK_EXE_SUFFIX)));

    REQUIRE(fs::exists(tmp.path / "compile_commands.json"));
    auto cc = ezmk::common::file_read(tmp.path / "compile_commands.json");
    REQUIRE(cc.find("core") != std::string::npos);
}

// Scenario 2: Incremental build — cache hit on second build
// ==============================================================
TEST_CASE("integration: incremental build cache hit", "[integration]") {
    if (!ezmk_available()) {
        SKIP("ezmk binary not found — build it first with: bash build.sh");
    }

    TempDir tmp;
    std::string proj_name = "cache_test";

    // Create project and do first build
    ProcResult new_r = run_ezmk(
        "project new " + proj_name + " --disable-git-init --disable-gitignore",
        tmp.path);
    REQUIRE(new_r.exit_code == 0);

    fs::path proj_dir = tmp.path / proj_name;

    // First build — full compilation
    ProcResult first = run_ezmk("project build", proj_dir);
    INFO("first build stderr: " << first.err);
    INFO("first build stdout: " << first.out);
    REQUIRE(first.exit_code == 0);

    // Small delay to ensure timestamps differ
    std::this_thread::sleep_for(std::chrono::milliseconds(500));

    // Second build — should hit cache
    ProcResult second = run_ezmk("project build", proj_dir);
    INFO("second build stderr: " << second.err);
    INFO("second build stdout: " << second.out);
    REQUIRE(second.exit_code == 0);

    // Look for cache hit indicators in output.
    // The combined output (stdout + stderr) should contain indicators that
    // nothing was recompiled.
    std::string combined = second.out + second.err;
    bool cache_hit = (combined.find("cached") != std::string::npos ||
                      combined.find("up to date") != std::string::npos ||
                      (combined.find("Compiling") == std::string::npos &&
                       combined.find("compiling") == std::string::npos &&
                       combined.find("g++") == std::string::npos));
    REQUIRE(cache_hit);
}

// Scenario 3: Watch mode — file change triggers rebuild
// NOTE: This test polls the watch log (ezmk logs to unbuffered stderr) until
// the rebuild is detected, with generous timeouts, so it is robust to machine
// speed instead of relying on fixed sleeps.
// ==============================================================
TEST_CASE("integration: watch mode detects file changes", "[integration]") {
    if (!ezmk_available()) {
        SKIP("ezmk binary not found — build it first with: bash build.sh");
    }

    // Force English output so the log-based detection below is independent of
    // the machine's locale (the ezmk messages themselves are localized).
    EnvGuard lang_guard("EZMK_LANG", "en");

    TempDir tmp;
    std::string proj_name = "watch_test";

    ProcResult new_r = run_ezmk(
        "project new " + proj_name + " --disable-git-init --disable-gitignore",
        tmp.path);
    REQUIRE(new_r.exit_code == 0);

    fs::path proj_dir = tmp.path / proj_name;

    // Build first so watch starts with a clean state.
    ProcResult build_r = run_ezmk("project build", proj_dir);
    REQUIRE(build_r.exit_code == 0);

    // Start watch mode in background, redirecting output to a log file.
    fs::path log_file = tmp.path / "watch_output.txt";
    std::string ezmk_bin = find_ezmk_binary().string();

#ifdef EZMK_WIN
    // Windows: use start /B to run in background. `start` inherits the parent
    // CWD unless /D is given — without it watch can't find ezmk.toml.
    std::string watch_cmd =
        "cmd /c start \"\" /D \"" + proj_dir.string() + "\" /B " +
        escape_shell_arg(ezmk_bin) +
        " project watch --no-build-on-start > \"" +
        escape_shell_arg(log_file.string()) + "\" 2>&1";
#else
    // POSIX: run in background with &
    std::string watch_cmd =
        "cd \"" + escape_shell_arg(proj_dir.string()) + "\" && \"" +
        escape_shell_arg(ezmk_bin) +
        "\" project watch --no-build-on-start > \"" +
        escape_shell_arg(log_file.string()) + "\" 2>&1 &";
#endif

    run_command(watch_cmd);

    // Poll the log file until it contains `needle` or `timeout` elapses.
    // ezmk logs to stderr (unbuffered), so messages appear promptly even when
    // redirected to a file — polling is reliable.
    auto wait_for_log = [&](const fs::path& file, const std::string& needle,
                            std::chrono::seconds timeout) -> bool {
        auto deadline = std::chrono::steady_clock::now() + timeout;
        while (std::chrono::steady_clock::now() < deadline) {
            if (fs::exists(file)) {
                std::string content = file_read(file);
                if (content.find(needle) != std::string::npos) return true;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(500));
        }
        return false;
    };

    // Wait for watch to actually start monitoring before touching the source.
    // A fixed sleep here is flaky on slow machines: touching before the watcher
    // is ready means the change is missed entirely.
    bool watch_ready = wait_for_log(log_file, "Watching for changes",
                                    std::chrono::seconds(10));
    INFO("watch started: " << (watch_ready ? "yes" : "no"));

    // Touch the main source file to trigger rebuild
    {
        fs::path main_cpp = proj_dir / "src" / "main.cpp";
        std::ofstream f(main_cpp, std::ios::app);
        f << "// touch for watch test\n";
        f.close();
    }

    // Poll for a rebuild indicator instead of a fixed sleep, so the test is
    // robust to machine speed. Break as soon as the rebuild is detected.
    auto is_rebuild_log = [](const std::string& content) -> bool {
        return content.find("changed") != std::string::npos ||
               content.find("detected") != std::string::npos ||
               content.find("rebuild") != std::string::npos ||
               content.find("compil") != std::string::npos ||
               content.find("build succeeded") != std::string::npos ||
               content.find("Build succeeded") != std::string::npos;
    };

    bool detected_change = false;
    auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(30);
    while (std::chrono::steady_clock::now() < deadline) {
        std::string content =
            fs::exists(log_file) ? file_read(log_file) : std::string();
        detected_change = is_rebuild_log(content);
        if (detected_change) break;
        std::this_thread::sleep_for(std::chrono::milliseconds(500));
    }

    // Kill any running ezmk watch processes
#ifdef EZMK_WIN
    run_command("cmd /c taskkill /F /IM ezmk.exe 2>nul");
#else
    run_command("pkill -f \"ezmk project watch\" 2>/dev/null || true");
#endif

    std::string log_content =
        fs::exists(log_file) ? file_read(log_file) : std::string();
    INFO("watch log:\n" << log_content);

    CHECK(detected_change);
}

// Scenario 4: compile_commands.json generation (ezmk utils cc)
// NOTE: ezmk-cc is a built-in Lua tool. The development fallback in
// find_utils_script() looks for ./pkg/ezmk-cc/ relative to CWD, so we
// run this test from the repo root.
// ==============================================================
TEST_CASE("integration: utils cc generates compile_commands.json", "[integration]") {
    if (!ezmk_available()) {
        SKIP("ezmk binary not found — build it first with: bash build.sh");
    }
    // 1.2.0-dev.11: pin the locale so the "tool not found" SKIP detection below
    // matches the actual error output regardless of the host language.
    EnvGuard lang_guard("EZMK_LANG", "en");

    TempDir tmp;
    std::string proj_name = "cc_test";

    ProcResult new_r = run_ezmk(
        "project new " + proj_name + " --disable-git-init --disable-gitignore",
        tmp.path);
    REQUIRE(new_r.exit_code == 0);

    fs::path proj_dir = tmp.path / proj_name;

    // ezmk-cc is a built-in tool that find_utils_script() discovers via the
    // development fallback: ./pkg/<name>/utils/<name>.lua relative to CWD.
    // Since the test runs from a temp directory, copy the repo's res/pkg/ezmk-cc/
    // into the project scope to simulate an installed tool package.
    {
        fs::path repo_root = find_repo_root();
        fs::path src_cc = repo_root / "res" / "pkg" / "ezmk-cc";
        if (fs::exists(src_cc)) {
            fs::path dst_cc = proj_dir / ".ezmk" / "pkg" / "ezmk-cc";
            fs::create_directories(dst_cc);
            copy_recursive(src_cc, dst_cc);
        }
    }

    ProcResult r = run_ezmk("utils cc", proj_dir);

    INFO("stderr: " << r.err);
    INFO("stdout: " << r.out);

    // If the built-in ezmk-cc tool isn't found, skip gracefully
    if (r.exit_code != 0 &&
        (r.err.find("unknown") != std::string::npos ||
         r.err.find("not found") != std::string::npos ||
         r.err.find("未知") != std::string::npos)) {
        SKIP("ezmk-cc built-in tool not found — skipping (dev env)");
    }

    REQUIRE(r.exit_code == 0);

    // Verify compile_commands.json exists
    fs::path cc_file = proj_dir / "compile_commands.json";
    REQUIRE(fs::exists(cc_file));

    std::string content = file_read(cc_file);
    REQUIRE_FALSE(content.empty());
    REQUIRE(content.find("main.cpp") != std::string::npos);

    // Basic JSON structure check
    bool looks_like_json = (content.find('[') != std::string::npos &&
                            content.find(']') != std::string::npos &&
                            content.find('{') != std::string::npos);
    REQUIRE(looks_like_json);
}

// 1.1.1: [compile].compile_commands — build auto-generates compile_commands.json.
TEST_CASE("integration: compile_commands auto-generation", "[integration]") {
    if (!ezmk_available()) {
        SKIP("ezmk binary not found — build it first with: bash build.sh");
    }

    SECTION("via --compile-commands flag") {
        TempDir tmp;
        std::string proj_name = "auto_cc_flag";

        ProcResult new_r = run_ezmk(
            "project new " + proj_name + " --disable-git-init --disable-gitignore",
            tmp.path);
        REQUIRE(new_r.exit_code == 0);

        ProcResult r = run_ezmk("build --compile-commands",
                                tmp.path / proj_name);
        REQUIRE(r.exit_code == 0);

        fs::path cc_file = tmp.path / proj_name / "compile_commands.json";
        REQUIRE(fs::exists(cc_file));
    }

    SECTION("via [compile].compile_commands = true") {
        TempDir tmp;
        std::string proj_name = "auto_cc_cfg";

        ProcResult new_r = run_ezmk(
            "project new " + proj_name + " --disable-git-init --disable-gitignore",
            tmp.path);
        REQUIRE(new_r.exit_code == 0);

        fs::path proj_dir = tmp.path / proj_name;
        {
            std::ofstream of(proj_dir / "ezmk.toml");
            of << "[project]\nname = \"" << proj_name << "\"\ntype = \"executable\"\n"
                  "version = \"0.1.0\"\nlanguage = \"C++17\"\n\n"
                  "[compile]\nflags = [\"-Wall\"]\ncompile_commands = true\n\n"
                  "[link]\nflags = []\nlink_dirs = []\ntargets = []\n\n"
                  "[depends]\nlib = []\n";
        }

        ProcResult r = run_ezmk("build", proj_dir);
        REQUIRE(r.exit_code == 0);

        fs::path cc_file = proj_dir / "compile_commands.json";
        REQUIRE(fs::exists(cc_file));

        // The generated index reflects the build's flags.
        auto j = nlohmann::json::parse(file_read(cc_file));
        REQUIRE(j.is_array());
        REQUIRE(j.size() >= 1);
        std::vector<std::string> args = j[0]["arguments"].get<std::vector<std::string>>();
        REQUIRE(std::find(args.begin(), args.end(), "-Wall") != args.end());
    }
}

// Scenario 5: project new creates expected directory layout
// ==============================================================
TEST_CASE("integration: project new creates expected directory layout", "[integration]") {
    if (!ezmk_available()) {
        SKIP("ezmk binary not found — build it first with: bash build.sh");
    }

    TempDir tmp;

    // Use default behavior (git init enabled) to verify the full layout
    ProcResult r = run_ezmk(
        "project new layout_test --disable-git-init --disable-gitignore",
        tmp.path);

    INFO("stderr: " << r.err);
    INFO("stdout: " << r.out);
    REQUIRE(r.exit_code == 0);

    fs::path proj_dir = tmp.path / "layout_test";

    // Verify expected files and directories exist.
    // .gitignore is not created because --disable-gitignore was passed.
    std::vector<std::string> expected = {
        "ezmk.toml",
        "src/main.cpp",
        "README.md",
        "include",
        "src",
        "build",
        ".ezmk/pkg",
        ".ezmk/temp",
        ".ezmk/cache"
    };

    for (const auto& item : expected) {
        INFO("Checking: " << (proj_dir / item).string());
        REQUIRE(fs::exists(proj_dir / item));
    }

    // Verify ezmk.toml has correct content
    std::string toml = file_read(proj_dir / "ezmk.toml");
    REQUIRE(toml.find("layout_test") != std::string::npos);
    REQUIRE(toml.find("executable") != std::string::npos);
}

// 1.2.1: project new templates differ by type — static/shared get a library
// skeleton (include/<name>.hpp + src/<name>.cpp, no main.cpp), executable keeps
// Hello world main.cpp, utils gets no C++ code at all.
TEST_CASE("integration: project new templates differ by type (1.2.1)", "[integration][1.2.1]") {
    if (!ezmk_available()) {
        SKIP("ezmk binary not found — build it first with: bash build.sh");
    }

    TempDir tmp;

    // executable: main.cpp present, no header
    {
        ProcResult r = run_ezmk(
            "project new exe_121 --type executable --disable-git-init --disable-gitignore",
            tmp.path);
        REQUIRE(r.exit_code == 0);
        fs::path p = tmp.path / "exe_121";
        REQUIRE(fs::exists(p / "src" / "main.cpp"));
        REQUIRE_FALSE(fs::exists(p / "include" / "exe_121.hpp"));
        REQUIRE_FALSE(fs::exists(p / "src" / "exe_121.cpp"));
    }

    // static: hpp + cpp library skeleton, no main.cpp
    {
        ProcResult r = run_ezmk(
            "project new st_121 --type static --disable-git-init --disable-gitignore",
            tmp.path);
        REQUIRE(r.exit_code == 0);
        fs::path p = tmp.path / "st_121";
        REQUIRE(fs::exists(p / "include" / "st_121.hpp"));
        REQUIRE(fs::exists(p / "src" / "st_121.cpp"));
        REQUIRE_FALSE(fs::exists(p / "src" / "main.cpp"));
        std::string hpp = file_read(p / "include" / "st_121.hpp");
        REQUIRE(hpp.find("#pragma once") != std::string::npos);
        REQUIRE(hpp.find("namespace st_121 {") != std::string::npos);
    }

    // shared: same library skeleton, no main.cpp
    {
        ProcResult r = run_ezmk(
            "project new sh_121 --type shared --disable-git-init --disable-gitignore",
            tmp.path);
        REQUIRE(r.exit_code == 0);
        fs::path p = tmp.path / "sh_121";
        REQUIRE(fs::exists(p / "include" / "sh_121.hpp"));
        REQUIRE(fs::exists(p / "src" / "sh_121.cpp"));
        REQUIRE_FALSE(fs::exists(p / "src" / "main.cpp"));
    }

    // utils: no C++ code, utils/ directory only
    {
        ProcResult r = run_ezmk(
            "project new ut_121 --type utils --disable-git-init --disable-gitignore",
            tmp.path);
        REQUIRE(r.exit_code == 0);
        fs::path p = tmp.path / "ut_121";
        REQUIRE(fs::is_directory(p / "utils"));
        REQUIRE_FALSE(fs::exists(p / "src" / "main.cpp"));
        REQUIRE(fs::is_empty(p / "src"));
    }

    // dashed name: file names keep the dash, namespace is sanitized
    {
        ProcResult r = run_ezmk(
            "project new my-lib --type static --disable-git-init --disable-gitignore",
            tmp.path);
        REQUIRE(r.exit_code == 0);
        fs::path p = tmp.path / "my-lib";
        REQUIRE(fs::exists(p / "include" / "my-lib.hpp"));
        REQUIRE(fs::exists(p / "src" / "my-lib.cpp"));
        std::string cpp = file_read(p / "src" / "my-lib.cpp");
        REQUIRE(cpp.find("namespace my_lib {") != std::string::npos);
    }
}

// 1.2.1: a newly created static/shared library skeleton compiles out of the
// box (library compile + archive/link), no manual edits needed.
TEST_CASE("integration: library skeleton builds (1.2.1)", "[integration][1.2.1]") {
    if (!ezmk_available()) {
        SKIP("ezmk binary not found — build it first with: bash build.sh");
    }

    TempDir tmp;

    // static → archive (lib<name>.a / <name>.lib)
    {
        ProcResult new_r = run_ezmk(
            "project new libst_121 --type static --disable-git-init --disable-gitignore",
            tmp.path);
        REQUIRE(new_r.exit_code == 0);
        fs::path p = tmp.path / "libst_121";

        ProcResult b = run_ezmk("project build", p);
        INFO("static build stderr: " << b.err);
        INFO("static build stdout: " << b.out);
        REQUIRE(b.exit_code == 0);
    }

    // shared → lib<name>.dll / lib<name>.so
    {
        ProcResult new_r = run_ezmk(
            "project new libsh_121 --type shared --disable-git-init --disable-gitignore",
            tmp.path);
        REQUIRE(new_r.exit_code == 0);
        fs::path p = tmp.path / "libsh_121";

        ProcResult b = run_ezmk("project build", p);
        INFO("shared build stderr: " << b.err);
        INFO("shared build stdout: " << b.out);
        REQUIRE(b.exit_code == 0);
    }
}

// 1.2.0-dev.11: pkg install from a locally packed archive — real assertions
// (exit code 0 + installed artifacts + pkg list), no network required. The old
// test SKIP'd whenever the network install failed, silently swallowing every
// assertion (vacuous) on machines without GitHub access.
TEST_CASE("integration: pkg install from a local packed archive (dev.11)", "[integration][1.2.0-dev.11]") {
    if (!ezmk_available()) {
        SKIP("ezmk binary not found — build it first with: bash build.sh");
    }
    EnvGuard lang_guard("EZMK_LANG", "en");
    TempDir tmp;

    // 1) A static package project (include/ + src/ + ezmk.toml) to pack.
    fs::path pkg_dir = tmp.path / "arc_pkg";
    fs::create_directories(pkg_dir / "include" / "arc");
    fs::create_directories(pkg_dir / "src");
    file_write(pkg_dir / "ezmk.toml",
        "[project]\nname = \"arc\"\ntype = \"static\"\nversion = \"1.0.0\"\n");
    file_write(pkg_dir / "include" / "arc" / "arc.hpp",
        "#pragma once\nint arc_answer();\n");
    file_write(pkg_dir / "src" / "arc.cpp",
        "#include \"arc/arc.hpp\"\nint arc_answer() { return 11; }\n");

    // 2) Pack it into a .tar.gz in a clean output dir.
    fs::path out_dir = tmp.path / "arc_out";
    fs::create_directories(out_dir);
    ProcResult pack_r = run_ezmk(
        "project pack --output \"" + out_dir.string() + "\"", pkg_dir);
    INFO("pack stderr: " << pack_r.err);
    INFO("pack stdout: " << pack_r.out);
    REQUIRE(pack_r.exit_code == 0);
    fs::path archive = out_dir / "arc-1.0.0.tar.gz";
    REQUIRE(fs::exists(archive));

    // 3) A consumer project installs the archive (project scope, -y).
    std::string proj_name = "arc_app";
    ProcResult new_r = run_ezmk(
        "project new " + proj_name + " --disable-git-init --disable-gitignore",
        tmp.path);
    REQUIRE(new_r.exit_code == 0);
    fs::path proj_dir = tmp.path / proj_name;

    ProcResult r = run_ezmk(
        "pkg install \"" + archive.string() + "\" -p -y", proj_dir);
    INFO("install stderr: " << r.err);
    INFO("install stdout: " << r.out);
    REQUIRE(r.exit_code == 0);

    // 4) Artifacts installed + visible to pkg list.
    REQUIRE(fs::exists(proj_dir / ".ezmk" / "pkg" / "arc" / "ezmk.toml"));
    REQUIRE(fs::exists(proj_dir / ".ezmk" / "pkg" / "arc" / "include" / "arc" / "arc.hpp"));
    ProcResult l = run_ezmk("pkg list -p", proj_dir);
    INFO("list stderr: " << l.err);
    REQUIRE(l.exit_code == 0);
    REQUIRE((l.out + l.err).find("arc") != std::string::npos);
}

// 1.2.5: project pack default = source package (src/ + include/ + ezmk.toml,
// no precompiled marker — compiled on the consumer side); --precompiled keeps
// the legacy prebuilt archive (include/ + lib/ + precompiled marker).
TEST_CASE("integration: project pack source default + --precompiled (1.2.5)", "[integration][1.2.5]") {
    if (!ezmk_available()) {
        SKIP("ezmk binary not found — build it first with: bash build.sh");
    }
    EnvGuard lang_guard("EZMK_LANG", "en");
    TempDir tmp;

    // A static library project (include/ + src/ + ezmk.toml) to pack.
    fs::path pkg_dir = tmp.path / "pkg125";
    fs::create_directories(pkg_dir / "include" / "pkg125");
    fs::create_directories(pkg_dir / "src");
    file_write(pkg_dir / "ezmk.toml",
        "[project]\nname = \"pkg125\"\ntype = \"static\"\nversion = \"1.0.0\"\n");
    file_write(pkg_dir / "include" / "pkg125" / "pkg125.hpp",
        "#pragma once\nint pkg125_answer();\n");
    file_write(pkg_dir / "src" / "pkg125.cpp",
        "#include \"pkg125/pkg125.hpp\"\nint pkg125_answer() { return 125; }\n");

    fs::path out_dir = tmp.path / "out";
    fs::create_directories(out_dir);

    // 1) Default pack → source package; installing it compiles on the consumer
    //    side (no precompiled marker shipped).
    ProcResult pack_r = run_ezmk("project pack --output \"" + out_dir.string() + "\"", pkg_dir);
    INFO("pack stderr: " << pack_r.err);
    REQUIRE(pack_r.exit_code == 0);
    fs::path archive = out_dir / "pkg125-1.0.0.tar.gz";
    REQUIRE(fs::exists(archive));

    std::string proj_name = "app125";
    ProcResult new_r = run_ezmk(
        "project new " + proj_name + " --disable-git-init --disable-gitignore", tmp.path);
    REQUIRE(new_r.exit_code == 0);
    fs::path proj_dir = tmp.path / proj_name;

    ProcResult inst_r = run_ezmk("pkg install \"" + archive.string() + "\" -p -y", proj_dir);
    INFO("source install stderr: " << inst_r.err);
    REQUIRE(inst_r.exit_code == 0);
    std::string installed_toml = file_read(proj_dir / ".ezmk" / "pkg" / "pkg125" / "ezmk.toml");
    REQUIRE(installed_toml.find("precompiled") == std::string::npos);
    REQUIRE(fs::exists(proj_dir / ".ezmk" / "pkg" / "pkg125" / "include" / "pkg125" / "pkg125.hpp"));
    REQUIRE(fs::exists(proj_dir / ".ezmk" / "pkg" / "pkg125" / "build" / "libpkg125.a"));

    // 2) --precompiled → legacy prebuilt archive (marker + lib/ artifacts).
    fs::path out2 = tmp.path / "out2";
    fs::create_directories(out2);
    ProcResult pc_r = run_ezmk(
        "project pack --precompiled --output \"" + out2.string() + "\"", pkg_dir);
    INFO("--precompiled stderr: " << pc_r.err);
    REQUIRE(pc_r.exit_code == 0);
    fs::path archive2 = out2 / "pkg125-1.0.0.tar.gz";
    REQUIRE(fs::exists(archive2));

    std::string proj2 = "app125b";
    ProcResult new2 = run_ezmk(
        "project new " + proj2 + " --disable-git-init --disable-gitignore", tmp.path);
    REQUIRE(new2.exit_code == 0);
    fs::path proj2_dir = tmp.path / proj2;
    ProcResult inst2 = run_ezmk("pkg install \"" + archive2.string() + "\" -p -y", proj2_dir);
    INFO("--precompiled install stderr: " << inst2.err);
    REQUIRE(inst2.exit_code == 0);
    std::string installed2_toml = file_read(proj2_dir / ".ezmk" / "pkg" / "pkg125" / "ezmk.toml");
    REQUIRE(installed2_toml.find("precompiled") != std::string::npos);
    REQUIRE(fs::exists(proj2_dir / ".ezmk" / "pkg" / "pkg125" / "lib" / "libpkg125.a"));

    // 3) --precompiled on a non-static project → fatal.
    fs::path exe_dir = tmp.path / "exe125";
    fs::create_directories(exe_dir / "src");
    file_write(exe_dir / "ezmk.toml",
        "[project]\nname = \"exe125\"\ntype = \"executable\"\nversion = \"1.0.0\"\n");
    file_write(exe_dir / "src" / "main.cpp", "int main() { return 0; }\n");
    ProcResult bad_r = run_ezmk(
        "project pack --precompiled --output \"" + out2.string() + "\"", exe_dir);
    REQUIRE(bad_r.exit_code != 0);

    // 4) Source pack of an executable project is allowed (type relaxed) and
    //    never triggers a build-first step.
    ProcResult exe_pack = run_ezmk(
        "project pack --output \"" + out2.string() + "\"", exe_dir);
    INFO("exe source pack stderr: " << exe_pack.err);
    REQUIRE(exe_pack.exit_code == 0);
    REQUIRE(fs::exists(out2 / "exe125-1.0.0.tar.gz"));
}

// Scenario 7: version and help commands work
// ==============================================================
TEST_CASE("integration: basic CLI commands", "[integration]") {
    if (!ezmk_available()) {
        SKIP("ezmk binary not found — build it first with: bash build.sh");
    }

    // --version
    {
        ProcResult r = run_ezmk("--version");
        INFO("stderr: " << r.err);
        INFO("stdout: " << r.out);
        REQUIRE(r.exit_code == 0);
        REQUIRE_FALSE(r.out.empty());
    }

    // --help
    {
        ProcResult r = run_ezmk("--help");
        INFO("stderr: " << r.err);
        INFO("stdout: " << r.out);
        REQUIRE(r.exit_code == 0);
        REQUIRE(r.out.find("ezmk") != std::string::npos);
    }

    // help command via shorthand
    {
        ProcResult r = run_ezmk("h");
        INFO("stderr: " << r.err);
        INFO("stdout: " << r.out);
        REQUIRE(r.exit_code == 0);
        REQUIRE(r.out.find("ezmk") != std::string::npos);
    }
}

// Scenario 8: Dependency version constraint validation (0.9.6+)
//   create mock pkg → set constraint → verify build accepts/rejects correctly
// ==============================================================
TEST_CASE("integration: version constraint validation in build", "[integration][0.9.6]") {
    if (!ezmk_available()) {
        SKIP("ezmk binary not found — build it first with: bash build.sh");
    }

    TempDir tmp;
    std::string proj_name = "vconstraint_test";

    // Step 1: Create the project
    {
        ProcResult r = run_ezmk(
            "project new " + proj_name + " --disable-git-init --disable-gitignore",
            tmp.path);
        REQUIRE(r.exit_code == 0);
    }

    fs::path proj_dir = tmp.path / proj_name;

    // Step 2: Create a mock installed package "mylib" v2.0.0 with include/ and src/
    {
        fs::path pkg_root = proj_dir / ".ezmk" / "pkg" / "mylib";
        fs::create_directories(pkg_root / "include");
        fs::create_directories(pkg_root / "src");
        std::string pkg_toml =
            "[project]\n"
            "name = \"mylib\"\n"
            "type = \"static\"\n"
            "version = \"2.0.0\"\n"
            "language = \"C++17\"\n";
        file_write(pkg_root / "ezmk.toml", pkg_toml);
        file_write(pkg_root / "include" / "mylib.hpp", "// mylib header\n");
        file_write(pkg_root / "src" / "mylib.cpp", "// mylib source\n");
    }

    // Step 3a: Exact constraint satisfied — @2.0.0 matches installed 2.0.0
    {
        std::string toml =
            "[project]\n"
            "name = \"" + proj_name + "\"\n"
            "type = \"executable\"\n"
            "version = \"0.1.0\"\n"
            "language = \"C++17\"\n"
            "\n"
            "[compile]\n"
            "flags = [\"-Wall\"]\n"
            "include_dirs = [\"include\"]\n"
            "\n"
            "[link]\n"
            "flags = []\n"
            "link_dirs = []\n"
            "targets = []\n"
            "\n"
            "[depends]\n"
            "lib = [\"mylib@2.0.0\"]\n";
        file_write(proj_dir / "ezmk.toml", toml);

        ProcResult r = run_ezmk("project build", proj_dir);
        INFO("stdout: " << r.out);
        INFO("stderr: " << r.err);
        REQUIRE(r.exit_code == 0);
    }

    // Step 3b: Exact constraint violated — @1.0.0 does NOT match installed 2.0.0
    {
        std::string toml =
            "[project]\n"
            "name = \"" + proj_name + "\"\n"
            "type = \"executable\"\n"
            "version = \"0.1.0\"\n"
            "language = \"C++17\"\n"
            "\n"
            "[compile]\n"
            "flags = [\"-Wall\"]\n"
            "include_dirs = [\"include\"]\n"
            "\n"
            "[link]\n"
            "flags = []\n"
            "link_dirs = []\n"
            "targets = []\n"
            "\n"
            "[depends]\n"
            "lib = [\"mylib@1.0.0\"]\n";
        file_write(proj_dir / "ezmk.toml", toml);

        {
            std::error_code ec;
            fs::remove_all(proj_dir / ".ezmk" / "cache", ec);
        }

        ProcResult r = run_ezmk("project build", proj_dir);
        INFO("stdout: " << r.out);
        INFO("stderr: " << r.err);
        REQUIRE(r.exit_code != 0);
        std::string combined = r.out + r.err;
        REQUIRE(combined.find("mylib") != std::string::npos);
    }

    // Step 3c: Compatible constraint satisfied — ^2.0.0 matches installed 2.0.0
    {
        std::string toml =
            "[project]\n"
            "name = \"" + proj_name + "\"\n"
            "type = \"executable\"\n"
            "version = \"0.1.0\"\n"
            "language = \"C++17\"\n"
            "\n"
            "[compile]\n"
            "flags = [\"-Wall\"]\n"
            "include_dirs = [\"include\"]\n"
            "\n"
            "[link]\n"
            "flags = []\n"
            "link_dirs = []\n"
            "targets = []\n"
            "\n"
            "[depends]\n"
            "lib = [\"mylib^2.0.0\"]\n";
        file_write(proj_dir / "ezmk.toml", toml);

        {
            std::error_code ec;
            fs::remove_all(proj_dir / ".ezmk" / "cache", ec);
        }

        ProcResult r = run_ezmk("project build", proj_dir);
        INFO("stdout: " << r.out);
        INFO("stderr: " << r.err);
        REQUIRE(r.exit_code == 0);
    }

    // Step 3d: Compatible constraint violated — ^3.0.0 does NOT match 2.0.0
    {
        std::string toml =
            "[project]\n"
            "name = \"" + proj_name + "\"\n"
            "type = \"executable\"\n"
            "version = \"0.1.0\"\n"
            "language = \"C++17\"\n"
            "\n"
            "[compile]\n"
            "flags = [\"-Wall\"]\n"
            "include_dirs = [\"include\"]\n"
            "\n"
            "[link]\n"
            "flags = []\n"
            "link_dirs = []\n"
            "targets = []\n"
            "\n"
            "[depends]\n"
            "lib = [\"mylib^3.0.0\"]\n";
        file_write(proj_dir / "ezmk.toml", toml);

        {
            std::error_code ec;
            fs::remove_all(proj_dir / ".ezmk" / "cache", ec);
        }

        ProcResult r = run_ezmk("project build", proj_dir);
        INFO("stdout: " << r.out);
        INFO("stderr: " << r.err);
        REQUIRE(r.exit_code != 0);
    }

    // Step 3e: No constraint — backward compatible, any version works
    {
        std::string toml =
            "[project]\n"
            "name = \"" + proj_name + "\"\n"
            "type = \"executable\"\n"
            "version = \"0.1.0\"\n"
            "language = \"C++17\"\n"
            "\n"
            "[compile]\n"
            "flags = [\"-Wall\"]\n"
            "include_dirs = [\"include\"]\n"
            "\n"
            "[link]\n"
            "flags = []\n"
            "link_dirs = []\n"
            "targets = []\n"
            "\n"
            "[depends]\n"
            "lib = [\"mylib\"]\n";
        file_write(proj_dir / "ezmk.toml", toml);

        {
            std::error_code ec;
            fs::remove_all(proj_dir / ".ezmk" / "cache", ec);
        }

        ProcResult r = run_ezmk("project build", proj_dir);
        INFO("stdout: " << r.out);
        INFO("stderr: " << r.err);
        REQUIRE(r.exit_code == 0);
    }
}

// 1.1.2 C7: SOURCE_DATE_EPOCH is injected via child env (not process-global
// setenv), so deterministic builds must reproduce identical objects under
// parallel jobs. Two clean -j4 builds → identical .o hashes.
TEST_CASE("integration: deterministic build is reproducible with parallel jobs", "[integration][1.1.2]") {
    if (!ezmk_available()) {
        SKIP("ezmk binary not found — build it first with: bash build.sh");
    }

    TempDir tmp;
    fs::path proj_dir = tmp.path / "det_proj";
    fs::create_directories(proj_dir / "src");

    file_write(proj_dir / "ezmk.toml",
        "[project]\n"
        "name = \"det_proj\"\n"
        "type = \"executable\"\n"
        "version = \"0.1.0\"\n"
        "\n"
        "[compile]\n"
        "deterministic = true\n"
        "source_date_epoch = 1700000000\n");

    // deterministic builds require an existing ezmk.lock (strict mode);
    // a project with no deps needs only a minimal metadata section.
    file_write(proj_dir / "ezmk.lock",
        "[metadata]\n"
        "version = 1\n");

    // 3 sources so -j4 actually runs workers in parallel
    for (int i = 0; i < 3; ++i) {
        file_write(proj_dir / "src" / ("a" + std::to_string(i) + ".cpp"),
                   "int f" + std::to_string(i) + "() { return " + std::to_string(i) + "; }\n");
    }
    file_write(proj_dir / "src" / "main.cpp",
               "int f0(); int f1(); int f2(); int main() { return f0() + f1() + f2(); }\n");

    // project .o files land in .ezmk/temp/src/ (recursive)
    auto hash_objs = [&]() -> std::vector<std::string> {
        std::vector<std::string> hashes;
        std::error_code ec;
        for (auto& e : fs::recursive_directory_iterator(proj_dir / ".ezmk" / "temp", ec)) {
            if (e.path().extension() == ".o") {
                hashes.push_back(ezmk::common::sha256_file(e.path()));
            }
        }
        std::sort(hashes.begin(), hashes.end());
        return hashes;
    };

    {   // Build #1
        ProcResult r = run_ezmk("project build -j4", proj_dir);
        INFO("stdout: " << r.out);
        INFO("stderr: " << r.err);
        REQUIRE(r.exit_code == 0);
    }
    auto first = hash_objs();
    REQUIRE(first.size() == 4);  // a0..a2 + main

    {   // Force a full recompile, then build #2
        std::error_code ec;
        fs::remove_all(proj_dir / ".ezmk" / "cache", ec);
        fs::remove_all(proj_dir / ".ezmk" / "temp", ec);
        fs::remove_all(proj_dir / "build", ec);
        ProcResult r = run_ezmk("project build -j4", proj_dir);
        INFO("stdout: " << r.out);
        INFO("stderr: " << r.err);
        REQUIRE(r.exit_code == 0);
    }
    auto second = hash_objs();

    REQUIRE(first == second);  // reproducible under -j
}

// 1.2.0: ezmk project cc — formal compile_commands generation command.
TEST_CASE("integration: project cc generates compile_commands.json", "[integration][1.2.0]") {
    if (!ezmk_available()) {
        SKIP("ezmk binary not found — build it first with: bash build.sh");
    }
    EnvGuard lang_guard("EZMK_LANG", "en");

    TempDir tmp;
    std::string proj_name = "projcc_test";
    ProcResult new_r = run_ezmk(
        "project new " + proj_name + " --disable-git-init --disable-gitignore",
        tmp.path);
    REQUIRE(new_r.exit_code == 0);
    fs::path proj_dir = tmp.path / proj_name;

    SECTION("default output path") {
        ProcResult r = run_ezmk("project cc", proj_dir);
        INFO("stderr: " << r.err);
        INFO("stdout: " << r.out);
        REQUIRE(r.exit_code == 0);

        fs::path cc_file = proj_dir / "compile_commands.json";
        REQUIRE(fs::exists(cc_file));
        auto j = nlohmann::json::parse(file_read(cc_file));
        REQUIRE(j.is_array());
        REQUIRE(j.size() >= 1);
        REQUIRE(j[0]["file"] == "src/main.cpp");
    }

    SECTION("-o custom path") {
        ProcResult r = run_ezmk("project cc -o custom.json", proj_dir);
        INFO("stderr: " << r.err);
        REQUIRE(r.exit_code == 0);
        REQUIRE(fs::exists(proj_dir / "custom.json"));
        REQUIRE(!fs::exists(proj_dir / "compile_commands.json"));
    }

    SECTION("--profile applies profile flags") {
        // 1.2.0-dev.3: the default template now ships [compile.profile.debug],
        // so a custom profile must use a distinct name to avoid redefinition.
        {
            std::ofstream of(proj_dir / "ezmk.toml", std::ios::app);
            of << "\n[compile.profile.custom]\nflags = [\"-g\", \"-DDEBUG=1\"]\n";
        }
        ProcResult r = run_ezmk("project cc --profile custom", proj_dir);
        INFO("stderr: " << r.err);
        REQUIRE(r.exit_code == 0);

        auto j = nlohmann::json::parse(file_read(proj_dir / "compile_commands.json"));
        std::vector<std::string> args = j[0]["arguments"].get<std::vector<std::string>>();
        REQUIRE(std::find(args.begin(), args.end(), "-g") != args.end());
        REQUIRE(std::find(args.begin(), args.end(), "-DDEBUG=1") != args.end());
    }

    SECTION("--profile=value form") {
        {
            std::ofstream of(proj_dir / "ezmk.toml", std::ios::app);
            of << "\n[compile.profile.rel]\nflags = [\"-O3\"]\n";
        }
        ProcResult r = run_ezmk("project cc --profile=rel", proj_dir);
        INFO("stderr: " << r.err);
        REQUIRE(r.exit_code == 0);

        auto j = nlohmann::json::parse(file_read(proj_dir / "compile_commands.json"));
        std::vector<std::string> args = j[0]["arguments"].get<std::vector<std::string>>();
        REQUIRE(std::find(args.begin(), args.end(), "-O3") != args.end());
    }
}

// 1.2.0: ezmk utils cc is deprecated — emits a warning, still redirects.
TEST_CASE("integration: utils cc prints deprecation warning", "[integration][1.2.0]") {
    if (!ezmk_available()) {
        SKIP("ezmk binary not found — build it first with: bash build.sh");
    }
    EnvGuard lang_guard("EZMK_LANG", "en");

    TempDir tmp;
    std::string proj_name = "cc_deprec";
    ProcResult new_r = run_ezmk(
        "project new " + proj_name + " --disable-git-init --disable-gitignore",
        tmp.path);
    REQUIRE(new_r.exit_code == 0);
    fs::path proj_dir = tmp.path / proj_name;

    ProcResult r = run_ezmk("utils cc", proj_dir);
    INFO("stderr: " << r.err);
    INFO("stdout: " << r.out);

    // Deprecation notice + still functional.
    std::string combined = r.out + r.err;
    REQUIRE(combined.find("deprecated") != std::string::npos);
    REQUIRE(combined.find("ezmk project cc") != std::string::npos);
    REQUIRE(r.exit_code == 0);
    REQUIRE(fs::exists(proj_dir / "compile_commands.json"));
}

// 1.2.0: ezmk project export cmake — generate CMakeLists.txt from ezmk.toml.
TEST_CASE("integration: project export cmake generates CMakeLists.txt", "[integration][1.2.0]") {
    if (!ezmk_available()) {
        SKIP("ezmk binary not found — build it first with: bash build.sh");
    }
    EnvGuard lang_guard("EZMK_LANG", "en");

    TempDir tmp;
    std::string proj_name = "exp_cmake";
    ProcResult new_r = run_ezmk(
        "project new " + proj_name + " --disable-git-init --disable-gitignore",
        tmp.path);
    REQUIRE(new_r.exit_code == 0);
    fs::path proj_dir = tmp.path / proj_name;

    SECTION("default export") {
        ProcResult r = run_ezmk("project export cmake", proj_dir);
        INFO("stderr: " << r.err);
        INFO("stdout: " << r.out);
        REQUIRE(r.exit_code == 0);

        fs::path out = proj_dir / "CMakeLists.txt";
        REQUIRE(fs::exists(out));
        std::string content = file_read(out);
        REQUIRE(content.find("project(" + proj_name) != std::string::npos);
        REQUIRE(content.find("add_executable") != std::string::npos);
        // 1.4.10: the template's src_dirs is flat, so the export uses GLOB.
        REQUIRE(content.find("file(GLOB exp_cmake_SOURCES") != std::string::npos);
    }

    SECTION("refuses overwrite without --overwrite") {
        ProcResult first = run_ezmk("project export cmake", proj_dir);
        REQUIRE(first.exit_code == 0);

        ProcResult second = run_ezmk("project export cmake", proj_dir);
        INFO("stderr: " << second.err);
        REQUIRE(second.exit_code != 0);
        std::string combined = second.out + second.err;
        REQUIRE(combined.find("overwrite") != std::string::npos);

        ProcResult third = run_ezmk("project export cmake --overwrite", proj_dir);
        REQUIRE(third.exit_code == 0);
    }

    SECTION("-o custom output path") {
        ProcResult r = run_ezmk("project export cmake -o build/CMakeLists.txt", proj_dir);
        INFO("stderr: " << r.err);
        REQUIRE(r.exit_code == 0);
        REQUIRE(fs::exists(proj_dir / "build" / "CMakeLists.txt"));
        REQUIRE(!fs::exists(proj_dir / "CMakeLists.txt"));
    }
}

// 1.4.0-dev.1: ezmk project export vscode — .vscode/ debug config trio.
TEST_CASE("integration: project export vscode writes a valid .vscode trio", "[integration][1.4.0-dev.1]") {
    if (!ezmk_available()) {
        SKIP("ezmk binary not found — build it first with: bash build.sh");
    }
    EnvGuard lang_guard("EZMK_LANG", "en");

    TempDir tmp;
    std::string proj_name = "exp_vscode";
    ProcResult new_r = run_ezmk(
        "project new " + proj_name + " --disable-git-init --disable-gitignore",
        tmp.path);
    REQUIRE(new_r.exit_code == 0);
    fs::path proj_dir = tmp.path / proj_name;

    ProcResult r = run_ezmk("project export vscode", proj_dir);
    INFO("stderr: " << r.err);
    INFO("stdout: " << r.out);
    REQUIRE(r.exit_code == 0);

    // All three files exist and are valid JSON with the key fields.
    REQUIRE(fs::exists(proj_dir / ".vscode" / "launch.json"));
    REQUIRE(fs::exists(proj_dir / ".vscode" / "tasks.json"));
    REQUIRE(fs::exists(proj_dir / ".vscode" / "settings.json"));

    auto launch = nlohmann::json::parse(
        file_read(proj_dir / ".vscode" / "launch.json"));
    REQUIRE(launch["version"] == "0.2.0");
    REQUIRE(launch["configurations"][0]["preLaunchTask"] == "ezmk-build");
    REQUIRE(launch["configurations"][0]["request"] == "launch");

    auto tasks = nlohmann::json::parse(
        file_read(proj_dir / ".vscode" / "tasks.json"));
    REQUIRE(tasks["version"] == "2.0.0");
    REQUIRE(tasks["tasks"][0]["label"] == "ezmk-build");
    REQUIRE(tasks["tasks"][0]["command"] == "ezmk build");
    REQUIRE(tasks["tasks"][0]["group"]["isDefault"] == true);

    auto settings = nlohmann::json::parse(
        file_read(proj_dir / ".vscode" / "settings.json"));
    // A fresh project has no compile_commands.json → C_Cpp fallback.
    REQUIRE(settings.contains("C_Cpp.default.includePath"));
    REQUIRE(settings.contains("C_Cpp.default.defines"));

    // Re-export refuses without --overwrite, succeeds with it.
    ProcResult second = run_ezmk("project export vscode", proj_dir);
    REQUIRE(second.exit_code != 0);
    ProcResult third = run_ezmk("project export vscode --overwrite", proj_dir);
    REQUIRE(third.exit_code == 0);
}

// 1.2.0: ezmk project import — convert a CMake project into ezmk.toml.
TEST_CASE("integration: project import converts CMake to ezmk.toml", "[integration][1.2.0]") {
    if (!ezmk_available()) {
        SKIP("ezmk binary not found — build it first with: bash build.sh");
    }
    EnvGuard lang_guard("EZMK_LANG", "en");
    TempDir tmp;

    fs::create_directories(tmp.path / "src");
    file_write(tmp.path / "CMakeLists.txt",
        "cmake_minimum_required(VERSION 3.16)\n"
        "project(imp_app VERSION 0.5.0 LANGUAGES CXX)\n"
        "set(SRCS src/main.cpp)\n"
        "add_executable(imp_app ${SRCS})\n"
        "target_compile_definitions(imp_app PRIVATE FOO=1)\n");
    file_write(tmp.path / "src" / "main.cpp",
        "#include <cstdio>\nint main() { std::printf(\"%d\", FOO); return 0; }\n");

    SECTION("basic import produces ezmk.toml") {
        ProcResult r = run_ezmk("project import --from cmake", tmp.path);
        INFO("stderr: " << r.err);
        REQUIRE(r.exit_code == 0);
        fs::path out = tmp.path / "ezmk.toml";
        REQUIRE(fs::exists(out));
        std::string content = file_read(out);
        REQUIRE(content.find("name = \"imp_app\"") != std::string::npos);
        REQUIRE(content.find("version = \"0.5.0\"") != std::string::npos);
        REQUIRE(content.find("src_dirs = [\"src\"]") != std::string::npos);
        REQUIRE(content.find("\"FOO\" = \"1\"") != std::string::npos);
    }

    SECTION("case-insensitive --from") {
        ProcResult r = run_ezmk("project import --from CMAKE", tmp.path);
        INFO("stderr: " << r.err);
        REQUIRE(r.exit_code == 0);
        REQUIRE(fs::exists(tmp.path / "ezmk.toml"));
    }

    SECTION("refuses overwrite without --overwrite") {
        ProcResult first = run_ezmk("project import", tmp.path);
        REQUIRE(first.exit_code == 0);

        ProcResult second = run_ezmk("project import", tmp.path);
        INFO("stderr: " << second.err);
        REQUIRE(second.exit_code != 0);
        std::string combined = second.out + second.err;
        REQUIRE(combined.find("overwrite") != std::string::npos);

        ProcResult third = run_ezmk("project import --overwrite", tmp.path);
        REQUIRE(third.exit_code == 0);
    }

    SECTION("imported project builds and runs") {
        REQUIRE(run_ezmk("project import", tmp.path).exit_code == 0);
        ProcResult build = run_ezmk("build", tmp.path);
        INFO("stderr: " << build.err);
        REQUIRE(build.exit_code == 0);
        std::string run_out = run_ezmk("run", tmp.path).out;
        REQUIRE(run_out.find("1") != std::string::npos);
    }

    SECTION("rejects non-standard custom commands transactionally") {
        file_write(tmp.path / "CMakeLists.txt",
            "project(x LANGUAGES CXX)\n"
            "add_executable(x main.cpp)\n"
            "add_custom_command(TARGET x POST_BUILD COMMAND echo hi)\n");
        ProcResult r = run_ezmk("project import", tmp.path);
        INFO("stderr: " << r.err);
        REQUIRE(r.exit_code != 0);
        REQUIRE(!fs::exists(tmp.path / "ezmk.toml"));  // 不产出半成品
    }
}

// 1.2.0-dev.3: default template embeds debug/release profiles + default_profile = "debug";
// no --profile build falls back to the default profile.
TEST_CASE("integration: default template profiles + default_profile fallback", "[integration][1.2.0-dev.3]") {
    if (!ezmk_available()) {
        SKIP("ezmk binary not found — build it first with: bash build.sh");
    }
    EnvGuard lang_guard("EZMK_LANG", "en");

    TempDir tmp;
    std::string proj_name = "dev3_tpl";
    ProcResult new_r = run_ezmk(
        "project new " + proj_name + " --disable-git-init --disable-gitignore",
        tmp.path);
    REQUIRE(new_r.exit_code == 0);
    fs::path proj_dir = tmp.path / proj_name;

    SECTION("generated ezmk.toml embeds profiles + default_profile") {
        std::string toml = file_read(proj_dir / "ezmk.toml");
        REQUIRE(toml.find("default_profile = \"debug\"") != std::string::npos);
        REQUIRE(toml.find("[compile.profile.debug]") != std::string::npos);
        REQUIRE(toml.find("[compile.profile.release]") != std::string::npos);
        // 1.4.9: the release profile enables object export by default.
        REQUIRE(toml.find("export_objs = true") != std::string::npos);
        // base [compile].flags is warnings-only — no -O* in the base line
        REQUIRE(toml.find("flags = [\"-Wall\", \"-Wextra\"]") != std::string::npos);
    }

    SECTION("default build (no --profile) applies debug flags") {
        ProcResult r = run_ezmk("build -v", proj_dir);
        INFO("stderr: " << r.err);
        INFO("stdout: " << r.out);
        REQUIRE(r.exit_code == 0);
        std::string combined = r.out + r.err;
        REQUIRE(combined.find("-g") != std::string::npos);
        REQUIRE(combined.find("-O0") != std::string::npos);
    }

    SECTION("--profile debug and --profile release both succeed") {
        ProcResult dbg = run_ezmk("build --profile debug -v", proj_dir);
        INFO("stderr: " << dbg.err);
        REQUIRE(dbg.exit_code == 0);
        REQUIRE((dbg.out + dbg.err).find("-O0") != std::string::npos);

        ProcResult rel = run_ezmk("build --profile release -v", proj_dir);
        INFO("stderr: " << rel.err);
        REQUIRE(rel.exit_code == 0);
        std::string rel_out = rel.out + rel.err;
        REQUIRE(rel_out.find("-O2") != std::string::npos);
        REQUIRE(rel_out.find("-DNDEBUG") != std::string::npos);
    }
}

// 1.4.9: build hooks must observe the RESOLVED active profile (CLI --profile >
// [compile].default_profile), not the raw CLI option. Regression: with only
// default_profile set, ctx.profile used to be "" even though the compiler
// applied that profile.
TEST_CASE("integration: build hooks receive the resolved profile (1.4.9)", "[integration][1.4.9]") {
    if (!ezmk_available()) {
        SKIP("ezmk binary not found — build it first with: bash build.sh");
    }
    EnvGuard lang_guard("EZMK_LANG", "en");

    TempDir tmp;
    std::string proj_name = "hookprofile";
    ProcResult new_r = run_ezmk(
        "project new " + proj_name + " --disable-git-init --disable-gitignore",
        tmp.path);
    REQUIRE(new_r.exit_code == 0);
    fs::path proj_dir = tmp.path / proj_name;

    auto hook_profile = [](const fs::path& dir) {
        std::string s = file_read(dir / "hook_profile.txt");
        while (!s.empty() && (s.back() == '\n' || s.back() == '\r' || s.back() == ' '))
            s.pop_back();
        return s;
    };

    // post_build hook records ctx.profile into the project root.
    fs::create_directories(proj_dir / "scripts");
    file_write(proj_dir / "scripts" / "post.lua", R"(
function run(ctx)
    ezmk.file_write(ctx.project_root .. "/hook_profile.txt", "[" .. tostring(ctx.profile) .. "]")
    return 0
end
)");
    {
        std::ifstream in(proj_dir / "ezmk.toml");
        std::string content((std::istreambuf_iterator<char>(in)),
                            std::istreambuf_iterator<char>());
        content += "\n[hooks]\npost_build = \"scripts/post.lua\"\n";
        file_write(proj_dir / "ezmk.toml", content);
    }

    // The generated template ships default_profile = "debug".
    ProcResult d = run_ezmk("build", proj_dir);
    INFO("stderr: " << d.err);
    REQUIRE(d.exit_code == 0);
    REQUIRE(hook_profile(proj_dir) == "[debug]");

    // An explicit --profile overrides the default.
    ProcResult rel = run_ezmk("build --profile release", proj_dir);
    INFO("stderr: " << rel.err);
    REQUIRE(rel.exit_code == 0);
    REQUIRE(hook_profile(proj_dir) == "[release]");

    // A project with no profiles at all keeps the empty string.
    fs::path bare_dir = tmp.path / "hooknoprofile";
    fs::create_directories(bare_dir / "src");
    fs::create_directories(bare_dir / "scripts");
    file_write(bare_dir / "src" / "main.cpp", R"(int main() { return 0; }
)");
    file_write(bare_dir / "scripts" / "post.lua", R"(
function run(ctx)
    ezmk.file_write(ctx.project_root .. "/hook_profile.txt", "[" .. tostring(ctx.profile) .. "]")
    return 0
end
)");
    file_write(bare_dir / "ezmk.toml", R"EZT([project]
name = "hooknoprofile"
type = "executable"
version = "0.1.0"
language = "C++17"

[compile]
src_dirs = ["src"]

[hooks]
post_build = "scripts/post.lua"
)EZT");
    ProcResult none = run_ezmk("build", bare_dir);
    INFO("stderr: " << none.err);
    REQUIRE(none.exit_code == 0);
    REQUIRE(hook_profile(bare_dir) == "[]");
}

// 1.4.9: [compile.profile.<name>].export_objs packs all project objects into
// an archive (default build/obj_files.zip; the path suffix selects zip/tar.gz).
// The archive is written after compiling (link failure must not discard it) and
// contains exactly the current source set — stale objects never leak in.
TEST_CASE("integration: profile export_objs archive (1.4.9)", "[integration][1.4.9]") {
    if (!ezmk_available()) {
        SKIP("ezmk binary not found — build it first with: bash build.sh");
    }
    EnvGuard lang_guard("EZMK_LANG", "en");

    TempDir tmp;
    std::string proj_name = "objexport";
    ProcResult new_r = run_ezmk(
        "project new " + proj_name + " --disable-git-init --disable-gitignore",
        tmp.path);
    REQUIRE(new_r.exit_code == 0);
    fs::path proj_dir = tmp.path / proj_name;

    auto object_present = [](const fs::path& extracted) {
        return fs::exists(extracted / "src" / "main.o") ||
               fs::exists(extracted / "src" / "main.obj");
    };

    // The default profile (debug) does not opt in → no archive.
    ProcResult dbg = run_ezmk("build", proj_dir);
    INFO("stderr: " << dbg.err);
    REQUIRE(dbg.exit_code == 0);
    REQUIRE(!fs::exists(proj_dir / "build" / "obj_files.zip"));

    // The generated release profile enables export_objs → build/obj_files.zip.
    ProcResult rel = run_ezmk("build --profile release", proj_dir);
    INFO("stderr: " << rel.err);
    REQUIRE(rel.exit_code == 0);
    fs::path zip = proj_dir / "build" / "obj_files.zip";
    REQUIRE(fs::exists(zip));
    fs::path unzip_dir = tmp.path / "unzip";
    REQUIRE_NOTHROW(ezmk::common::extract_archive(zip, unzip_dir));
    REQUIRE(object_present(unzip_dir));
    // Linking still produced the executable.
    REQUIRE((fs::exists(proj_dir / "build" / (proj_name + ".exe")) ||
             fs::exists(proj_dir / "build" / proj_name)));

    // Explicit .tar.gz path + stale-object removal across rebuilds.
    fs::path proj2 = tmp.path / "objexport2";
    fs::create_directories(proj2 / "src");
    file_write(proj2 / "src" / "main.cpp", R"(int main() { return 0; }
)");
    file_write(proj2 / "src" / "extra.cpp", R"(int helper() { return 1; }
)");
    file_write(proj2 / "ezmk.toml", R"EZT([project]
name = "objexport2"
type = "executable"
version = "0.1.0"
language = "C++17"

[compile]
default_profile = "rel"

[compile.profile.rel]
export_objs = "dist/objs.tar.gz"
)EZT");
    ProcResult t = run_ezmk("build", proj2);
    INFO("stderr: " << t.err);
    REQUIRE(t.exit_code == 0);
    fs::path tgz = proj2 / "dist" / "objs.tar.gz";
    REQUIRE(fs::exists(tgz));
    fs::path untar_dir = tmp.path / "untar";
    REQUIRE_NOTHROW(ezmk::common::extract_archive(tgz, untar_dir));
    REQUIRE((fs::exists(untar_dir / "src" / "main.o") ||
             fs::exists(untar_dir / "src" / "main.obj")));
    REQUIRE((fs::exists(untar_dir / "src" / "extra.o") ||
             fs::exists(untar_dir / "src" / "extra.obj")));

    // Drop a source and rebuild: the archive must contain only the current set.
    fs::remove(proj2 / "src" / "extra.cpp");
    ProcResult t2 = run_ezmk("build", proj2);
    INFO("stderr: " << t2.err);
    REQUIRE(t2.exit_code == 0);
    fs::path untar_dir2 = tmp.path / "untar2";
    REQUIRE_NOTHROW(ezmk::common::extract_archive(tgz, untar_dir2));
    REQUIRE(!fs::exists(untar_dir2 / "src" / "extra.o"));
    REQUIRE(!fs::exists(untar_dir2 / "src" / "extra.obj"));
    REQUIRE((fs::exists(untar_dir2 / "src" / "main.o") ||
             fs::exists(untar_dir2 / "src" / "main.obj")));
}

// 1.2.0-dev.5: ezmk test links catch2 v3 (multi-header). The project has no
// include/vendor/catch2.hpp single-header, so run_tests takes the multi-header
// path and emits a v3-compatible main (`Catch::Session().run(argc, argv)`)
// instead of the removed `CATCH_CONFIG_MAIN`.
TEST_CASE("integration: ezmk test works with catch2 v3", "[integration][1.2.0-dev.5]") {
    if (!ezmk_available()) {
        SKIP("ezmk binary not found — build it first with: bash build.sh");
    }
    if (offline_mode()) {
        SKIP("EZMK_TEST_OFFLINE=1 — network package install disabled");
    }
    EnvGuard lang_guard("EZMK_LANG", "en");

    TempDir tmp;
    std::string proj_name = "catch2v3_test";
    ProcResult new_r = run_ezmk(
        "project new " + proj_name + " --disable-git-init --disable-gitignore",
        tmp.path);
    REQUIRE(new_r.exit_code == 0);
    fs::path proj_dir = tmp.path / proj_name;

    // v3 multi-header test source.
    fs::create_directories(proj_dir / "test");
    file_write(proj_dir / "test" / "test_math.cpp",
        "#include <catch2/catch_test_macros.hpp>\n"
        "\n"
        "TEST_CASE(\"addition works\", \"[math]\") {\n"
        "    REQUIRE(1 + 1 == 2);\n"
        "}\n");

    // [depends] catch2 (hard dep) + explicit [test] config.
    {
        std::ofstream of(proj_dir / "ezmk.toml");
        of << "[project]\nname = \"" << proj_name << "\"\ntype = \"executable\"\n"
              "version = \"0.1.0\"\nlanguage = \"C++17\"\n\n"
              "[compile]\nflags = [\"-Wall\"]\ninclude_dirs = [\"include\"]\n\n"
              "[link]\nflags = []\nlink_dirs = []\ntargets = []\n\n"
              "[depends]\nlib = [\"catch2\"]\n\n"
              "[test]\ndirs = [\"test\"]\nframework = \"catch2\"\n";
    }

    // Install catch2 into project scope (needs a registered repo; skip offline).
    ProcResult inst = run_ezmk("pkg install catch2 -p -y", proj_dir);
    if (inst.exit_code != 0) {
        SKIP("catch2 install failed (no repo / offline) — skipping");
    }

    ProcResult r = run_ezmk("test", proj_dir);
    INFO("stdout: " << r.out);
    INFO("stderr: " << r.err);

    std::string combined = r.out + r.err;
    // Defensive: if catch2 still isn't resolvable, skip rather than fail.
    if (r.exit_code != 0 && combined.find("Catch2 not found") != std::string::npos) {
        SKIP("catch2 not available — skipping");
    }

    REQUIRE(r.exit_code == 0);
    REQUIRE(combined.find("failed: 0") != std::string::npos);
}

// 1.2.0-dev.6: per-file build timing detail.
// `-v` build prints the "slowest compile units" breakdown; a small default
// build (well under the 5s threshold) does not spam the detail. Timing values
// are non-deterministic, so only the header's presence/absence is asserted.
// `-j4` pins the parallel path so the timing logic (not the serial fallback)
// is what gets exercised.
TEST_CASE("integration: build timing detail (dev.6)", "[integration][1.2.0-dev.6]") {
    if (!ezmk_available()) {
        SKIP("ezmk binary not found — build it first with: bash build.sh");
    }
    EnvGuard lang_guard("EZMK_LANG", "en");

    TempDir tmp;
    std::string proj_name = "timing_test";
    ProcResult new_r = run_ezmk(
        "project new " + proj_name + " --disable-git-init --disable-gitignore",
        tmp.path);
    REQUIRE(new_r.exit_code == 0);
    fs::path proj_dir = tmp.path / proj_name;

    // Add extra sources so the parallel path (num_jobs>1 && >1 source) runs.
    for (int i = 0; i < 3; ++i) {
        file_write(proj_dir / "src" / ("extra" + std::to_string(i) + ".cpp"),
                   "int extra" + std::to_string(i) + "() { return " +
                       std::to_string(i) + "; }\n");
    }

    // -v build → full detail header appears.
    ProcResult v = run_ezmk("build -v -j4", proj_dir);
    INFO("stderr: " << v.err);
    REQUIRE(v.exit_code == 0);
    REQUIRE((v.out + v.err).find("slowest compile units") != std::string::npos);

    // default small build (forced recompile, but fast) → no detail spam.
    ProcResult d = run_ezmk("build --disable-cache -j4", proj_dir);
    INFO("stderr: " << d.err);
    REQUIRE(d.exit_code == 0);
    REQUIRE((d.out + d.err).find("slowest compile units") == std::string::npos);
}

// 1.2.0-dev.7: pkg install <dir> — install a package straight from a source
// directory (no archive, no SHA-256). The installed package must be visible
// to `pkg list -p`.
TEST_CASE("integration: pkg install from a source directory (project scope)", "[integration][1.2.0-dev.7]") {
    if (!ezmk_available()) {
        SKIP("ezmk binary not found — build it first with: bash build.sh");
    }
    EnvGuard lang_guard("EZMK_LANG", "en");

    TempDir tmp;
    std::string proj_name = "dirinstall_app";
    ProcResult new_r = run_ezmk(
        "project new " + proj_name + " --disable-git-init --disable-gitignore",
        tmp.path);
    REQUIRE(new_r.exit_code == 0);
    fs::path proj_dir = tmp.path / proj_name;

    // A source-directory package: include/ + src/ + ezmk.toml
    fs::path pkg_dir = tmp.path / "greet_pkg";
    fs::create_directories(pkg_dir / "include" / "greet");
    fs::create_directories(pkg_dir / "src");
    file_write(pkg_dir / "ezmk.toml",
        "[project]\nname = \"greet\"\ntype = \"static\"\nversion = \"1.0.0\"\n");
    file_write(pkg_dir / "include" / "greet" / "greet.hpp",
        "#pragma once\nint greet();\n");
    file_write(pkg_dir / "src" / "greet.cpp",
        "#include \"greet/greet.hpp\"\nint greet() { return 42; }\n");

    // Install from the directory into project scope
    ProcResult r = run_ezmk("pkg install \"" + pkg_dir.string() + "\" -p", proj_dir);
    INFO("install stderr: " << r.err);
    INFO("install stdout: " << r.out);
    REQUIRE(r.exit_code == 0);

    // The package must be installed under the project's .ezmk/pkg and listed
    // (pkg list prints to stderr — inspect the combined output)
    ProcResult l = run_ezmk("pkg list -p", proj_dir);
    INFO("list stderr: " << l.err);
    INFO("list stdout: " << l.out);
    REQUIRE(l.exit_code == 0);
    REQUIRE((l.out + l.err).find("greet") != std::string::npos);
    REQUIRE(fs::exists(proj_dir / ".ezmk" / "pkg" / "greet" / "ezmk.toml"));
}

// 1.2.0-dev.7: a directory that is not a valid package (ezmk.toml but no
// src/ and no include/) must be rejected.
TEST_CASE("integration: pkg install from an invalid directory is rejected", "[integration][1.2.0-dev.7]") {
    if (!ezmk_available()) {
        SKIP("ezmk binary not found — build it first with: bash build.sh");
    }
    EnvGuard lang_guard("EZMK_LANG", "en");

    TempDir tmp;
    std::string proj_name = "dirinstall_bad";
    ProcResult new_r = run_ezmk(
        "project new " + proj_name + " --disable-git-init --disable-gitignore",
        tmp.path);
    REQUIRE(new_r.exit_code == 0);
    fs::path proj_dir = tmp.path / proj_name;

    fs::path bad_dir = tmp.path / "badpkg";
    fs::create_directories(bad_dir);
    file_write(bad_dir / "ezmk.toml",
        "[project]\nname = \"badpkg\"\ntype = \"static\"\nversion = \"0.1.0\"\n");

    ProcResult r = run_ezmk("pkg install \"" + bad_dir.string() + "\" -p", proj_dir);
    INFO("stderr: " << r.err);
    INFO("stdout: " << r.out);
    REQUIRE(r.exit_code != 0);
    std::string combined = r.out + r.err;
    REQUIRE(combined.find("src/") != std::string::npos);
}

// 1.4.0-dev.3: compile negotiation (semantics B) — a source package compiles
// at max(pkg_min, consumer_min) capped by the toolchain capability; the
// negotiated standard participates in the package cache signature.
TEST_CASE("integration: source package compiles at the negotiated standard (dev.3)", "[integration][1.4.0-dev.3]") {
    if (!ezmk_available()) {
        SKIP("ezmk binary not found — build it first with: bash build.sh");
    }
    EnvGuard lang_guard("EZMK_LANG", "en");

    TempDir tmp;
    fs::path proj_dir = tmp.path / "nego_consumer";
    fs::create_directories(proj_dir / "src");
    auto write_consumer = [&](const std::string& language) {
        file_write(proj_dir / "ezmk.toml",
            "[project]\nname = \"nego_consumer\"\ntype = \"executable\"\n"
            "version = \"0.1.0\"\nlanguage = \"" + language + "\"\n\n"
            "[compile]\ninclude_dirs = [\"include\"]\nsrc_dirs = [\"src\"]\n");
    };
    write_consumer("C++17");
    file_write(proj_dir / "src" / "main.cpp", "int main() { return 0; }\n");

    // A source package declaring C++11 whose source needs C++17 (structured
    // bindings) with -Werror — compiles ONLY when negotiated up to the
    // consumer's C++17 (gcc 16 treats newer features as a warning in older
    // modes; -Werror turns that into a hard error, proving the standard).
    fs::path pkg_dir = tmp.path / "nego_pkg";
    fs::create_directories(pkg_dir / "include");
    fs::create_directories(pkg_dir / "src");
    file_write(pkg_dir / "ezmk.toml",
        "[project]\nname = \"negopkg\"\ntype = \"static\"\nversion = \"1.0.0\"\n"
        "language = \"C++11\"\n\n[compile]\nflags = [\"-Werror\"]\n");
    file_write(pkg_dir / "src" / "s.cpp",
        "#include <utility>\n"
        "int nego_value() { auto [a, b] = std::pair<int,int>{1, 2}; return a + b; }\n");

    // Consumer C++17 → negotiated to C++17 → the C++17-only source compiles;
    // and since the negotiated value >= pkg min, no 1.3.1 warning fires.
    ProcResult r = run_ezmk("pkg install \"" + pkg_dir.string() + "\" -p -y", proj_dir);
    INFO("install stderr: " << r.err);
    INFO("install stdout: " << r.out);
    REQUIRE(r.exit_code == 0);
    REQUIRE((r.out + r.err).find("requires at least") == std::string::npos);
    REQUIRE(fs::exists(proj_dir / ".ezmk" / "pkg" / "negopkg"));

    // Same consumer + same package → the package cache now hits (the
    // signature includes the negotiated std_flag; the pre-dev.3 "" never
    // matched the per-source signature, so packages always recompiled).
    ProcResult r2 = run_ezmk("pkg install \"" + pkg_dir.string() + "\" -p -y", proj_dir);
    INFO("reinstall stderr: " << r2.err);
    REQUIRE(r2.exit_code == 0);
    REQUIRE((r2.out + r2.err).find("1 cached, 0 compiled") != std::string::npos);

    // Consumer standard drops to C++11 → no negotiation (consumer not higher)
    // → the package compiles at C++11 → the C++17-only source FAILS, proving
    // the earlier success really was the negotiated standard.
    write_consumer("C++11");
    ProcResult r3 = run_ezmk("pkg install \"" + pkg_dir.string() + "\" -p -y", proj_dir);
    INFO("downgraded consumer stderr: " << r3.err);
    REQUIRE(r3.exit_code != 0);
    const std::string r3_out = r3.out + r3.err;
    const bool compile_failed = (r3_out.find("failed") != std::string::npos) ||
                                (r3_out.find("error") != std::string::npos);
    REQUIRE(compile_failed);
}

// 1.2.0-dev.7: upward project-root search — ezmk build works from a nested
// subdirectory, and artifacts land in the located project root's build/.
TEST_CASE("integration: build works from a subdirectory (upward search)", "[integration][1.2.0-dev.7]") {
    if (!ezmk_available()) {
        SKIP("ezmk binary not found — build it first with: bash build.sh");
    }
    EnvGuard lang_guard("EZMK_LANG", "en");

    TempDir tmp;
    std::string proj_name = "upward_app";
    ProcResult new_r = run_ezmk(
        "project new " + proj_name + " --disable-git-init --disable-gitignore",
        tmp.path);
    REQUIRE(new_r.exit_code == 0);
    fs::path proj_dir = tmp.path / proj_name;

    // Build from a subdirectory (2 levels below the project root)
    fs::path subdir = proj_dir / "docs" / "guide";
    fs::create_directories(subdir);
    ProcResult r = run_ezmk("build", subdir);
    INFO("stderr: " << r.err);
    INFO("stdout: " << r.out);
    REQUIRE(r.exit_code == 0);

    // Artifacts land in the project root's build/, not the subdirectory
    fs::path exe = proj_dir / "build" / (proj_name + EZMK_EXE_SUFFIX);
    REQUIRE(fs::exists(exe));
}

// 1.2.0-dev.7: beyond the 5-level upward-search boundary, the command must
// fail rather than silently use a wrong directory.
TEST_CASE("integration: build beyond the 5-level upward search fails", "[integration][1.2.0-dev.7]") {
    if (!ezmk_available()) {
        SKIP("ezmk binary not found — build it first with: bash build.sh");
    }
    EnvGuard lang_guard("EZMK_LANG", "en");

    TempDir tmp;
    std::string proj_name = "deep_app";
    ProcResult new_r = run_ezmk(
        "project new " + proj_name + " --disable-git-init --disable-gitignore",
        tmp.path);
    REQUIRE(new_r.exit_code == 0);
    fs::path proj_dir = tmp.path / proj_name;

    // 6 levels deep → the project root is beyond the search limit
    fs::path deep = proj_dir;
    for (int i = 0; i < 6; ++i) deep = deep / "d";
    fs::create_directories(deep);

    ProcResult r = run_ezmk("build", deep);
    INFO("stderr: " << r.err);
    INFO("stdout: " << r.out);
    REQUIRE(r.exit_code != 0);
}

// 1.2.0-dev.7: no ezmk.toml anywhere within the search boundary → a clear
// fatal error (rather than the old generic "config file not found").
TEST_CASE("integration: build with no ezmk.toml fails with clear message", "[integration][1.2.0-dev.7]") {
    if (!ezmk_available()) {
        SKIP("ezmk binary not found — build it first with: bash build.sh");
    }
    EnvGuard lang_guard("EZMK_LANG", "en");

    TempDir tmp;
    fs::path work = tmp.path / "work";
    fs::create_directories(work);

    ProcResult r = run_ezmk("build", work);
    INFO("stderr: " << r.err);
    INFO("stdout: " << r.out);
    REQUIRE(r.exit_code != 0);
    REQUIRE((r.out + r.err).find("ezmk.toml") != std::string::npos);
}

// 1.2.0-dev.8: the standalone ezmk-lua runtime runs a hook script, injects ctx
// from CLI flags, and propagates run(ctx)'s return value as the exit code.
TEST_CASE("integration: ezmk-lua runs a sample hook with ctx + return code", "[integration][1.2.0-dev.8]") {
    if (!ezmk_available()) {
        SKIP("ezmk binary not found — build it first with: bash build.sh");
    }
    fs::path lua_bin = find_ezmk_lua_binary();
    if (lua_bin.empty()) {
        SKIP("ezmk-lua binary not found — build it first with: bash build.sh");
    }
    EnvGuard lang_guard("EZMK_LANG", "en");

    TempDir tmp;
    fs::path proj = tmp.path / "hookproj";
    fs::create_directories(proj);
    file_write(proj / "ezmk.toml",
        "[project]\nname = \"hookproj\"\ntype = \"executable\"\nversion = \"1.0.0\"\n");
    file_write(proj / "hook.lua", R"(
function run(ctx)
    assert(ctx.project_root:find("hookproj"), "project_root: " .. tostring(ctx.project_root))
    assert(ctx.output:find("app"), "output: " .. tostring(ctx.output))
    assert(ctx.profile == "release", "profile: " .. tostring(ctx.profile))
    -- ezmk.* API resolves config from --project-root
    assert(ezmk.project_name() == "hookproj", "project_name: " .. tostring(ezmk.project_name()))
    return 9
end
)");

    std::string bin = "\"" + lua_bin.string() + "\"";
    std::string script = "\"" + (proj / "hook.lua").string() + "\"";
    std::string cmd = bin + " " + script +
        " --project-root \"" + proj.string() + "\"" +
        " --profile release" +
        " --output \"" + (proj / "build" / "app" EZMK_EXE_SUFFIX).string() + "\"";
    ProcResult r = run_command(cmd);
    INFO("stderr: " << r.err);
    INFO("stdout: " << r.out);
    REQUIRE(r.exit_code == 9);
}

// 1.2.0-dev.8: `ezmk build` still runs hooks via the sandboxed runtime —
// the sandbox path must be unchanged (hard regression gate for dev.8).
TEST_CASE("integration: ezmk build runs hooks (sandbox path unchanged)", "[integration][1.2.0-dev.8]") {
    if (!ezmk_available()) {
        SKIP("ezmk binary not found — build it first with: bash build.sh");
    }
    EnvGuard lang_guard("EZMK_LANG", "en");

    TempDir tmp;
    std::string proj_name = "hookbuild";
    ProcResult new_r = run_ezmk(
        "project new " + proj_name + " --disable-git-init --disable-gitignore",
        tmp.path);
    REQUIRE(new_r.exit_code == 0);
    fs::path proj_dir = tmp.path / proj_name;

    // A pre_build hook that writes a marker file via ezmk.file_write, AND
    // attempts to escape the project root (../escaped.marker) — the write hard
    // limit must deny it (1.2.0-dev.11: real assertion, not a vacuous check).
    fs::create_directories(proj_dir / "scripts");
    file_write(proj_dir / "scripts" / "pre.lua", R"(
function run(ctx)
    ezmk.file_write(".ezmk/prehook.marker", "ran")
    local ok, err = ezmk.file_write("../escaped.marker", "x")
    if ok then
        error("escape write unexpectedly succeeded: " .. tostring(err))
    end
    return 0
end
)");
    // Append the hooks section to the generated ezmk.toml.
    {
        std::ifstream in(proj_dir / "ezmk.toml");
        std::string content((std::istreambuf_iterator<char>(in)),
                            std::istreambuf_iterator<char>());
        content += "\n[hooks]\npre_build = \"scripts/pre.lua\"\n";
        file_write(proj_dir / "ezmk.toml", content);
    }

    ProcResult r = run_ezmk("build", proj_dir);
    INFO("stderr: " << r.err);
    INFO("stdout: " << r.out);
    REQUIRE(r.exit_code == 0);
    REQUIRE(fs::exists(proj_dir / ".ezmk" / "prehook.marker"));
    // The hook's escape attempt was denied — the marker must not exist.
    REQUIRE(!fs::exists(proj_dir.parent_path() / "escaped.marker"));
}

// 1.2.0-dev.8: `ezmk project export cmake` emits the ezmk-lua hook commands and
// prints the hooks note.
TEST_CASE("integration: export cmake emits ezmk-lua hook commands + note", "[integration][1.2.0-dev.8]") {
    if (!ezmk_available()) {
        SKIP("ezmk binary not found — build it first with: bash build.sh");
    }
    EnvGuard lang_guard("EZMK_LANG", "en");

    TempDir tmp;
    std::string proj_name = "hookexport";
    ProcResult new_r = run_ezmk(
        "project new " + proj_name + " --disable-git-init --disable-gitignore",
        tmp.path);
    REQUIRE(new_r.exit_code == 0);
    fs::path proj_dir = tmp.path / proj_name;

    fs::create_directories(proj_dir / "scripts");
    file_write(proj_dir / "scripts" / "pre.lua", "function run(ctx) return 0 end\n");
    {
        std::ifstream in(proj_dir / "ezmk.toml");
        std::string content((std::istreambuf_iterator<char>(in)),
                            std::istreambuf_iterator<char>());
        content += "\n[hooks]\npre_build = \"scripts/pre.lua\"\n";
        file_write(proj_dir / "ezmk.toml", content);
    }

    ProcResult r = run_ezmk("project export cmake --overwrite", proj_dir);
    INFO("stderr: " << r.err);
    INFO("stdout: " << r.out);
    REQUIRE(r.exit_code == 0);
    std::string cmake = file_read(proj_dir / "CMakeLists.txt");
    REQUIRE(cmake.find("find_program(EZMK_LUA ezmk-lua)") != std::string::npos);
    REQUIRE(cmake.find("add_custom_command(TARGET " + proj_name + " PRE_BUILD")
            != std::string::npos);
    REQUIRE(cmake.find("${CMAKE_CURRENT_SOURCE_DIR}/scripts/pre.lua") != std::string::npos);
    // The export-time note about the ezmk-lua dependency.
    REQUIRE((r.out + r.err).find("hooks exported") != std::string::npos);
}

// 1.2.0-dev.9: a package with custom [compile].src_dirs + include_dirs is
// installed from a source directory, compiled from BOTH src dirs, and linked
// into a consumer project. The package is type = "executable" with NO main.cpp
// — packages are always static libs, so require_main=false must apply. pkg info
// shows the src_dirs; the consumer's compile_commands.json carries the
// package's custom include dir.
TEST_CASE("integration: custom src_dirs+include_dirs package builds and links (dev.9)", "[integration][1.2.0-dev.9]") {
    if (!ezmk_available()) {
        SKIP("ezmk binary not found — build it first with: bash build.sh");
    }
    EnvGuard lang_guard("EZMK_LANG", "en");

    TempDir tmp;
    std::string proj_name = "convapp";
    ProcResult new_r = run_ezmk(
        "project new " + proj_name + " --disable-git-init --disable-gitignore",
        tmp.path);
    REQUIRE(new_r.exit_code == 0);
    fs::path proj_dir = tmp.path / proj_name;

    // Source-directory package: src_dirs = ["src","generated"] and
    // include_dirs = ["include","extra"]. type = "executable" + no main.cpp
    // exercises the require_main=false path end-to-end.
    fs::path pkg_dir = tmp.path / "conv_pkg";
    fs::create_directories(pkg_dir / "include" / "conv");
    fs::create_directories(pkg_dir / "extra");
    fs::create_directories(pkg_dir / "src");
    fs::create_directories(pkg_dir / "generated");
    file_write(pkg_dir / "ezmk.toml",
        "[project]\nname = \"conv\"\ntype = \"executable\"\nversion = \"1.0.0\"\n\n"
        "[compile]\nsrc_dirs = [\"src\", \"generated\"]\ninclude_dirs = [\"include\", \"extra\"]\n");
    file_write(pkg_dir / "include" / "conv" / "conv.hpp",
        "#pragma once\nint conv_add(int a, int b);\nint conv_mul(int a, int b);\n");
    // gen.cpp sits in the non-default src_dir "generated" and includes a header
    // from the CUSTOM include dir "extra" — proves self-compile resolves
    // src_dirs + include_dirs relative to the package root.
    file_write(pkg_dir / "extra" / "conv_extra.hpp",
        "#pragma once\n#define CONV_SCALE 2\n");
    file_write(pkg_dir / "src" / "conv.cpp",
        "#include \"conv/conv.hpp\"\nint conv_add(int a, int b) { return a + b; }\n");
    file_write(pkg_dir / "generated" / "gen.cpp",
        "#include \"conv_extra.hpp\"\nint conv_mul(int a, int b) { return a * b * CONV_SCALE; }\n");

    // Install from the directory into project scope.
    ProcResult r = run_ezmk("pkg install \"" + pkg_dir.string() + "\" -p", proj_dir);
    INFO("install stderr: " << r.err);
    INFO("install stdout: " << r.out);
    REQUIRE(r.exit_code == 0);
    // The static library must have been built (GCC/Clang: .a, MSVC: .lib).
    bool lib_exists =
        fs::exists(proj_dir / ".ezmk" / "pkg" / "conv" / "build" / "libconv.a") ||
        fs::exists(proj_dir / ".ezmk" / "pkg" / "conv" / "build" / "libconv.lib");
    REQUIRE(lib_exists);

    // pkg info displays the configured src_dirs (en locale).
    ProcResult info_r = run_ezmk("pkg info conv", proj_dir);
    INFO("info stderr: " << info_r.err);
    INFO("info stdout: " << info_r.out);
    REQUIRE(info_r.exit_code == 0);
    REQUIRE((info_r.out + info_r.err).find("Source dirs: src generated")
            != std::string::npos);

    // Consumer project: depends on conv and uses both functions.
    {
        std::ofstream of(proj_dir / "ezmk.toml");
        of << "[project]\nname = \"" << proj_name << "\"\ntype = \"executable\"\n"
              "version = \"0.1.0\"\nlanguage = \"C++17\"\n\n"
              "[compile]\nflags = [\"-Wall\"]\ncompile_commands = true\n\n"
              "[link]\nflags = []\nlink_dirs = []\ntargets = []\n\n"
              "[depends]\nlib = [\"conv\"]\n";
    }
    file_write(proj_dir / "src" / "main.cpp",
        "#include \"conv/conv.hpp\"\n#include <cstdio>\n"
        "int main() { std::printf(\"%d %d\\n\", conv_add(2, 3), conv_mul(2, 3)); return 0; }\n");

    ProcResult b = run_ezmk("build", proj_dir);
    INFO("build stderr: " << b.err);
    INFO("build stdout: " << b.out);
    REQUIRE(b.exit_code == 0);

    // Run the executable: conv_add(2,3)=5, conv_mul(2,3)=2*3*2=12.
    fs::path exe = proj_dir / "build" / (proj_name + EZMK_EXE_SUFFIX);
    REQUIRE(fs::exists(exe));
    ProcResult run_r = run_command("\"" + exe.string() + "\"");
    INFO("run stderr: " << run_r.err);
    INFO("run stdout: " << run_r.out);
    REQUIRE(run_r.exit_code == 0);
    REQUIRE(run_r.out.find("5 12") != std::string::npos);

    // compile_commands.json carries the package's custom include dir
    // (installed location) — proves the consumer-side include_dirs wiring.
    fs::path cc_file = proj_dir / "compile_commands.json";
    REQUIRE(fs::exists(cc_file));
    auto j = nlohmann::json::parse(file_read(cc_file));
    REQUIRE(j.is_array());
    std::string expected_inc = "-I" +
        (proj_dir / ".ezmk" / "pkg" / "conv" / "extra").string();
    // Windows fs::path may mix '/' and '\' (e.g. proj_root / ".ezmk/pkg" in
    // build.cpp), so compare with normalized separators.
    auto norm_sep = [](const std::string& s) {
        std::string out = s;
#ifdef EZMK_WIN
        std::replace(out.begin(), out.end(), '/', '\\');
#endif
        return out;
    };
    bool found_extra_inc = false;
    for (auto& entry : j) {
        auto args = entry["arguments"].get<std::vector<std::string>>();
        for (auto& a : args) {
            if (norm_sep(a) == norm_sep(expected_inc)) { found_extra_inc = true; break; }
        }
        if (found_extra_inc) break;
    }
    REQUIRE(found_extra_inc);
}

// 1.2.0-dev.12: [test].default_profile / include_dirs / link_targets take
// effect, --profile overrides default_profile, and the deprecated [test].flags
// fires a warning while still working. Uses the ezmk built-in framework (no
// catch2 / network needed) and -V so the test stdout + compile command surface.
TEST_CASE("integration: [test] default_profile + include_dirs + link_targets (dev.12)", "[integration][1.2.0-dev.12]") {
    if (!ezmk_available()) {
        SKIP("ezmk binary not found — build it first with: bash build.sh");
    }
    EnvGuard lang_guard("EZMK_LANG", "en");

    TempDir tmp;
    std::string proj_name = "testprof";
    ProcResult new_r = run_ezmk(
        "project new " + proj_name + " --disable-git-init --disable-gitignore",
        tmp.path);
    REQUIRE(new_r.exit_code == 0);
    fs::path proj_dir = tmp.path / proj_name;

    // Test source in test/ that needs BOTH the profile macro (TEST_PROFILE,
    // defined by the selected compile profile) and the custom include dir
    // test/helpers (via [test].include_dirs — NOT the source file's dir).
    fs::create_directories(proj_dir / "test" / "helpers");
    file_write(proj_dir / "test" / "helpers" / "helper.hpp",
        "#pragma once\n#define HELP 7\n");
    file_write(proj_dir / "test" / "t.cpp",
        "#include \"helper.hpp\"\n#include <cstdio>\n"
        "int main() {\n"
        "    std::printf(\"PROFILE=%d HELP=%d\\n\", TEST_PROFILE, HELP);\n"
        "    return 0;\n"
        "}\n");

    {
        std::ofstream of(proj_dir / "ezmk.toml");
        of << "[project]\nname = \"" << proj_name << "\"\ntype = \"executable\"\n"
              "version = \"0.1.0\"\nlanguage = \"C++17\"\n\n"
              "[compile]\nflags = [\"-Wall\"]\n\n"
              "[compile.profile.tsan]\n"
              "macros.TEST_PROFILE = 1\n\n"
              "[compile.profile.debug]\n"
              "macros.TEST_PROFILE = 2\n\n"
              "[link]\nflags = []\nlink_dirs = []\ntargets = []\n\n"
              "[depends]\nlib = []\n\n"
              "[test]\ndirs = [\"test\"]\nframework = \"ezmk\"\n"
              "default_profile = \"tsan\"\n"
              "include_dirs = [\"test/helpers\"]\n"
              "link_targets = [\"m\"]\n"
              "flags = [\"-DTEST_FLAG\"]\n";   // deprecated — must warn
    }

    // 1) default_profile = "tsan" applies the profile macro (PROFILE=1) and the
    //    include_dirs header resolves (HELP=7); deprecated flags warn.
    ProcResult r1 = run_ezmk("test -V", proj_dir);
    INFO("run1 stderr: " << r1.err);
    INFO("run1 stdout: " << r1.out);
    std::string c1 = r1.out + r1.err;
    REQUIRE(r1.exit_code == 0);
    REQUIRE(c1.find("PROFILE=1") != std::string::npos);
    REQUIRE(c1.find("HELP=7") != std::string::npos);
    REQUIRE(c1.find("deprecated") != std::string::npos);

    // 2) link_targets: the verbose compile command carries -lm. On MSVC the
    //    ezmk-framework link command never took -l flags (pre-existing
    //    GCC/Clang-only behavior), so that assertion is skipped there.
    bool is_msvc = (ezmk::common::build::detect_toolchain().family ==
                    ezmk::common::build::CompilerFamily::Msvc);
    if (!is_msvc) {
        REQUIRE(c1.find("-lm") != std::string::npos);
    }

    // 3) --profile overrides default_profile → debug profile macro (PROFILE=2).
    ProcResult r2 = run_ezmk("test --profile debug -V", proj_dir);
    INFO("run2 stderr: " << r2.err);
    INFO("run2 stdout: " << r2.out);
    std::string c2 = r2.out + r2.err;
    REQUIRE(r2.exit_code == 0);
    REQUIRE(c2.find("PROFILE=2") != std::string::npos);
}

// 1.2.0-dev.10: a precompiled package with a toolchain-tagged archive
// (lib<name>.<os>-<arch>-<compiler>.a, L3) is selected over a bare decoy with
// DIFFERENT symbols — if the wrong archive were chosen the link would fail.
// The installed package's `pkg info` lists the variants.
TEST_CASE("integration: precompiled toolchain-tagged archive selected + linked (dev.10)", "[integration][1.2.0-dev.10]") {
    if (!ezmk_available()) {
        SKIP("ezmk binary not found — build it first with: bash build.sh");
    }
    EnvGuard lang_guard("EZMK_LANG", "en");
    TempDir tmp;

    auto tc = ezmk::common::build::detect_toolchain();
    if (tc.family == ezmk::common::build::CompilerFamily::Msvc) {
        SKIP("archive creation via ar is GCC/Clang-only — skipping");
    }
    std::string plat = ezmk::common::detect_platform_tag();
    // 1.2.0-dev.11: independent oracle — see independent_compiler_tag().
    std::string comp = independent_compiler_tag(tc);
    REQUIRE_FALSE(comp.empty());
    std::string tag = plat + "-" + comp;

    std::string proj_name = "precapp";
    ProcResult new_r = run_ezmk(
        "project new " + proj_name + " --disable-git-init --disable-gitignore",
        tmp.path);
    REQUIRE(new_r.exit_code == 0);
    fs::path proj_dir = tmp.path / proj_name;

    // Precompiled package: lib/<tag>.a provides prec_answer(); the bare decoy
    // libprec.a provides only prec_decoy() — linking must use the tagged one.
    fs::path pkg_dir = tmp.path / "prec_pkg";
    fs::create_directories(pkg_dir / "include");
    fs::create_directories(pkg_dir / "lib");
    file_write(pkg_dir / "ezmk.toml",
        "[project]\nname = \"prec\"\ntype = \"static\"\nversion = \"1.0.0\"\nprecompiled = true\n");
    std::string cxx = tc.cxx_compiler.string();
    fs::path good_src = tmp.path / "good.cpp";
    file_write(good_src, "int prec_answer() { return 42; }\n");
    fs::path good_obj = tmp.path / "good.o";
    REQUIRE(run_command("\"" + cxx + "\" -c \"" + good_src.string() +
                        "\" -o \"" + good_obj.string() + "\"").exit_code == 0);
    fs::path good_ar = pkg_dir / "lib" / ("libprec." + tag + ".a");
    REQUIRE(run_command("ar rcs \"" + good_ar.string() + "\" \"" +
                        good_obj.string() + "\"").exit_code == 0);
    fs::path bad_src = tmp.path / "bad.cpp";
    file_write(bad_src, "int prec_decoy() { return 1; }\n");
    fs::path bad_obj = tmp.path / "bad.o";
    REQUIRE(run_command("\"" + cxx + "\" -c \"" + bad_src.string() +
                        "\" -o \"" + bad_obj.string() + "\"").exit_code == 0);
    fs::path bad_ar = pkg_dir / "lib" / "libprec.a";
    REQUIRE(run_command("ar rcs \"" + bad_ar.string() + "\" \"" +
                        bad_obj.string() + "\"").exit_code == 0);

    ProcResult inst = run_ezmk("pkg install \"" + pkg_dir.string() + "\" -p", proj_dir);
    INFO("install stderr: " << inst.err);
    INFO("install stdout: " << inst.out);
    REQUIRE(inst.exit_code == 0);

    // pkg info lists the variants (sorted; bare + toolchain tag).
    ProcResult info_r = run_ezmk("pkg info prec", proj_dir);
    INFO("info stderr: " << info_r.err);
    REQUIRE(info_r.exit_code == 0);
    REQUIRE((info_r.out + info_r.err).find("Precompiled variants") != std::string::npos);
    REQUIRE((info_r.out + info_r.err).find(tag) != std::string::npos);

    // Consumer depends on prec and calls prec_answer().
    {
        std::ofstream of(proj_dir / "ezmk.toml");
        of << "[project]\nname = \"" << proj_name << "\"\ntype = \"executable\"\n"
              "version = \"0.1.0\"\nlanguage = \"C++17\"\n\n"
              "[compile]\nflags = [\"-Wall\"]\n\n"
              "[link]\nflags = []\nlink_dirs = []\ntargets = []\n\n"
              "[depends]\nlib = [\"prec\"]\n";
    }
    file_write(proj_dir / "src" / "main.cpp",
        "#include <cstdio>\nint prec_answer();\n"
        "int main() { std::printf(\"%d\\n\", prec_answer()); return 0; }\n");

    ProcResult b = run_ezmk("build", proj_dir);
    INFO("build stderr: " << b.err);
    INFO("build stdout: " << b.out);
    REQUIRE(b.exit_code == 0);
    // Toolchain-tagged selection is safe — no ABI fallback warning.
    REQUIRE((b.out + b.err).find("may be ABI-incompatible") == std::string::npos);

    // prec_answer() = 42 proves the tagged archive (not the bare decoy) linked.
    fs::path exe = proj_dir / "build" / (proj_name + EZMK_EXE_SUFFIX);
    REQUIRE(fs::exists(exe));
    ProcResult run_r = run_command("\"" + exe.string() + "\"");
    INFO("run stdout: " << run_r.out);
    REQUIRE(run_r.exit_code == 0);
    REQUIRE(run_r.out.find("42") != std::string::npos);
}

// 1.2.0-dev.10: a precompiled package with only an os-arch archive (no toolchain
// tag) still builds — with an explicit ABI fallback warning.
TEST_CASE("integration: precompiled os-arch fallback warns (dev.10)", "[integration][1.2.0-dev.10]") {
    if (!ezmk_available()) {
        SKIP("ezmk binary not found — build it first with: bash build.sh");
    }
    EnvGuard lang_guard("EZMK_LANG", "en");
    TempDir tmp;

    auto tc = ezmk::common::build::detect_toolchain();
    if (tc.family == ezmk::common::build::CompilerFamily::Msvc) {
        SKIP("archive creation via ar is GCC/Clang-only — skipping");
    }
    std::string plat = ezmk::common::detect_platform_tag();

    std::string proj_name = "precwarn";
    ProcResult new_r = run_ezmk(
        "project new " + proj_name + " --disable-git-init --disable-gitignore",
        tmp.path);
    REQUIRE(new_r.exit_code == 0);
    fs::path proj_dir = tmp.path / proj_name;

    fs::path pkg_dir = tmp.path / "prec2_pkg";
    fs::create_directories(pkg_dir / "include");
    fs::create_directories(pkg_dir / "lib");
    file_write(pkg_dir / "ezmk.toml",
        "[project]\nname = \"prec2\"\ntype = \"static\"\nversion = \"1.0.0\"\nprecompiled = true\n");
    fs::path srcf = tmp.path / "p.cpp";
    file_write(srcf, "int prec2_answer() { return 7; }\n");
    fs::path objf = tmp.path / "p.o";
    REQUIRE(run_command("\"" + tc.cxx_compiler.string() + "\" -c \"" + srcf.string() +
                        "\" -o \"" + objf.string() + "\"").exit_code == 0);
    fs::path ar = pkg_dir / "lib" / ("libprec2." + plat + ".a");
    REQUIRE(run_command("ar rcs \"" + ar.string() + "\" \"" + objf.string() + "\"").exit_code == 0);

    ProcResult inst = run_ezmk("pkg install \"" + pkg_dir.string() + "\" -p", proj_dir);
    INFO("install stderr: " << inst.err);
    REQUIRE(inst.exit_code == 0);
    // The install-time selection also degrades → warning expected.
    REQUIRE((inst.out + inst.err).find("may be ABI-incompatible") != std::string::npos);

    {
        std::ofstream of(proj_dir / "ezmk.toml");
        of << "[project]\nname = \"" << proj_name << "\"\ntype = \"executable\"\n"
              "version = \"0.1.0\"\nlanguage = \"C++17\"\n\n"
              "[compile]\nflags = [\"-Wall\"]\n\n"
              "[link]\nflags = []\nlink_dirs = []\ntargets = []\n\n"
              "[depends]\nlib = [\"prec2\"]\n";
    }
    file_write(proj_dir / "src" / "main.cpp",
        "#include <cstdio>\nint prec2_answer();\n"
        "int main() { std::printf(\"%d\\n\", prec2_answer()); return 0; }\n");

    ProcResult b = run_ezmk("build", proj_dir);
    INFO("build stderr: " << b.err);
    INFO("build stdout: " << b.out);
    REQUIRE(b.exit_code == 0);
    REQUIRE((b.out + b.err).find("may be ABI-incompatible") != std::string::npos);

    fs::path exe = proj_dir / "build" / (proj_name + EZMK_EXE_SUFFIX);
    REQUIRE(fs::exists(exe));
    ProcResult run_r = run_command("\"" + exe.string() + "\"");
    REQUIRE(run_r.exit_code == 0);
    REQUIRE(run_r.out.find("7") != std::string::npos);
}

// 1.2.0-dev.10: [project].precompiled_strict = true turns the toolchain
// fallback into a fail-fast error (install path).
TEST_CASE("integration: precompiled_strict refuses toolchain fallback (dev.10)", "[integration][1.2.0-dev.10]") {
    if (!ezmk_available()) {
        SKIP("ezmk binary not found — build it first with: bash build.sh");
    }
    EnvGuard lang_guard("EZMK_LANG", "en");
    TempDir tmp;

    auto tc = ezmk::common::build::detect_toolchain();
    if (tc.family == ezmk::common::build::CompilerFamily::Msvc) {
        SKIP("archive creation via ar is GCC/Clang-only — skipping");
    }
    std::string plat = ezmk::common::detect_platform_tag();

    std::string proj_name = "precstrict";
    ProcResult new_r = run_ezmk(
        "project new " + proj_name + " --disable-git-init --disable-gitignore",
        tmp.path);
    REQUIRE(new_r.exit_code == 0);
    fs::path proj_dir = tmp.path / proj_name;

    fs::path pkg_dir = tmp.path / "prec3_pkg";
    fs::create_directories(pkg_dir / "include");
    fs::create_directories(pkg_dir / "lib");
    file_write(pkg_dir / "ezmk.toml",
        "[project]\nname = \"prec3\"\ntype = \"static\"\nversion = \"1.0.0\"\n"
        "precompiled = true\nprecompiled_strict = true\n");
    fs::path srcf = tmp.path / "p.cpp";
    file_write(srcf, "int prec3_answer() { return 1; }\n");
    fs::path objf = tmp.path / "p.o";
    REQUIRE(run_command("\"" + tc.cxx_compiler.string() + "\" -c \"" + srcf.string() +
                        "\" -o \"" + objf.string() + "\"").exit_code == 0);
    fs::path ar = pkg_dir / "lib" / ("libprec3." + plat + ".a");  // no toolchain tag
    REQUIRE(run_command("ar rcs \"" + ar.string() + "\" \"" + objf.string() + "\"").exit_code == 0);

    // Install must fail fast with the strict mismatch error.
    ProcResult inst = run_ezmk("pkg install \"" + pkg_dir.string() + "\" -p", proj_dir);
    INFO("install stderr: " << inst.err);
    INFO("install stdout: " << inst.out);
    REQUIRE(inst.exit_code != 0);
    REQUIRE((inst.out + inst.err).find("precompiled_strict") != std::string::npos);
}

// 1.2.0-dev.11: run_tests derives project objects from the project's sources
// (object at .ezmk/temp/<rel>.o), so tests referencing project functions link.
// Regression: the old top-level scan of .ezmk/temp missed "src/helper.cpp" —
// its object lives at .ezmk/temp/src/helper.o — so the runner linked with no
// project objects and any reference was an undefined symbol.
TEST_CASE("integration: ezmk test links project objects (dev.11)", "[integration][1.2.0-dev.11]") {
    if (!ezmk_available()) {
        SKIP("ezmk binary not found — build it first with: bash build.sh");
    }
    EnvGuard lang_guard("EZMK_LANG", "en");
    TempDir tmp;
    std::string proj_name = "projobj";
    ProcResult new_r = run_ezmk(
        "project new " + proj_name + " --disable-git-init --disable-gitignore",
        tmp.path);
    REQUIRE(new_r.exit_code == 0);
    fs::path proj_dir = tmp.path / proj_name;

    // A second project source directly under src/ — its object lands at
    // .ezmk/temp/src/helper.o, nested under temp/.
    file_write(proj_dir / "src" / "helper.cpp", "int test_helper() { return 5; }\n");

    // EZMK-framework test that calls the project function.
    fs::create_directories(proj_dir / "test");
    file_write(proj_dir / "test" / "t.cpp",
        "int test_helper();\nint main() { return test_helper() == 5 ? 0 : 1; }\n");

    {
        std::ofstream of(proj_dir / "ezmk.toml");
        of << "[project]\nname = \"" << proj_name << "\"\ntype = \"executable\"\n"
              "version = \"0.1.0\"\nlanguage = \"C++17\"\n\n"
              "[compile]\nflags = [\"-Wall\"]\n\n"
              "[link]\nflags = []\nlink_dirs = []\ntargets = []\n\n"
              "[depends]\nlib = []\n\n"
              "[test]\ndirs = [\"test\"]\nframework = \"ezmk\"\n";
    }

    ProcResult r = run_ezmk("test", proj_dir);
    INFO("stderr: " << r.err);
    INFO("stdout: " << r.out);
    REQUIRE(r.exit_code == 0);
    REQUIRE((r.out + r.err).find("[PASS]") != std::string::npos);
}

// 1.2.0-dev.11: the test compile path goes through build_compile_args +
// join_shell_args (1.1.3 S4 blacklist) — a shell-expansion flag like
// -DTESTINJ=$(touch ...) must be passed to the compiler literally, not executed.
// (On Windows CreateProcessA never interprets $(...) — the assertion is
// trivially true there, but harmless; on POSIX it is a real regression gate.)
TEST_CASE("integration: ezmk test compile path is injection-safe (dev.11)", "[integration][1.2.0-dev.11]") {
    if (!ezmk_available()) {
        SKIP("ezmk binary not found — build it first with: bash build.sh");
    }
    EnvGuard lang_guard("EZMK_LANG", "en");
    TempDir tmp;
    std::string proj_name = "injtest";
    ProcResult new_r = run_ezmk(
        "project new " + proj_name + " --disable-git-init --disable-gitignore",
        tmp.path);
    REQUIRE(new_r.exit_code == 0);
    fs::path proj_dir = tmp.path / proj_name;

    fs::create_directories(proj_dir / "test");
    file_write(proj_dir / "test" / "t.cpp", "int main() { return 0; }\n");
    {
        std::ofstream of(proj_dir / "ezmk.toml");
        of << "[project]\nname = \"" << proj_name << "\"\ntype = \"executable\"\n"
              "version = \"0.1.0\"\nlanguage = \"C++17\"\n\n"
              "[compile]\nflags = [\"-DTESTINJ=$(touch injected.marker)\"]\n\n"
              "[link]\nflags = []\nlink_dirs = []\ntargets = []\n\n"
              "[depends]\nlib = []\n\n"
              "[test]\ndirs = [\"test\"]\nframework = \"ezmk\"\n";
    }

    ProcResult r = run_ezmk("test", proj_dir);
    INFO("stderr: " << r.err);
    INFO("stdout: " << r.out);
    REQUIRE(r.exit_code == 0);
    REQUIRE(!fs::exists(proj_dir / "injected.marker"));
}

// 1.2.0-dev.11: mutual hard dependencies (A⇄B) must not recurse unboundedly
// during auto-install — the recursion guard turns it into a clear error.
// Uses a local repo (project scope) + `project pack` archives.
TEST_CASE("integration: mutual deps stop auto-install recursion (dev.11)", "[integration][1.2.0-dev.11]") {
    if (!ezmk_available()) {
        SKIP("ezmk binary not found — build it first with: bash build.sh");
    }
    EnvGuard lang_guard("EZMK_LANG", "en");
    TempDir tmp;

    std::string proj_name = "circapp";
    ProcResult new_r = run_ezmk(
        "project new " + proj_name + " --disable-git-init --disable-gitignore",
        tmp.path);
    REQUIRE(new_r.exit_code == 0);
    fs::path proj_dir = tmp.path / proj_name;

    auto make_lib = [&](const std::string& name, const std::string& deps) {
        fs::path d = tmp.path / name;
        fs::create_directories(d / "src");
        fs::create_directories(d / "include");
        std::ofstream(d / "src" / (name + ".cpp"))
            << "int " << name << "_f() { return 1; }\n";
        {
            std::ofstream of(d / "ezmk.toml");
            of << "[project]\nname = \"" << name << "\"\ntype = \"static\"\n"
                  "version = \"1.0.0\"\nlanguage = \"C++17\"\n\n"
                  "[compile]\nflags = []\ninclude_dirs = [\"include\"]\n\n"
                  "[link]\nflags = []\nlink_dirs = []\ntargets = []\n\n"
                  "[depends]\nlib = [" << deps << "]\n";
        }
        return d;
    };
    // A stub installed dep so `project pack`'s build-first step passes the
    // hard-dep pre-check (static libs never link against their deps, so the
    // stub's archive content is irrelevant). The PACKED archive only carries
    // ezmk.toml + include/ + lib/, never the stub.
    auto make_stub = [&](const fs::path& pkg_proj, const std::string& dep_name) {
        fs::path stub = pkg_proj / ".ezmk" / "pkg" / dep_name;
        fs::create_directories(stub / "build");
        std::ofstream(stub / "ezmk.toml")
            << "[project]\nname = \"" << dep_name
            << "\"\ntype = \"static\"\nversion = \"1.0.0\"\n";
        std::ofstream(stub / "build" / ("lib" + dep_name + ".a"),
                      std::ios::binary) << "stub";
    };

    fs::path repo_dir = tmp.path / "repo";
    fs::create_directories(repo_dir);

    auto pack_lib = [&](const std::string& name, const std::string& deps,
                        const std::string& stub_dep) {
        auto d = make_lib(name, deps);
        if (!stub_dep.empty()) make_stub(d, stub_dep);
        ProcResult p = run_ezmk("project pack --output \"" + repo_dir.string() + "\"", d);
        INFO(name << " pack stderr: " << p.err);
        REQUIRE(p.exit_code == 0);
    };
    pack_lib("a_circ", "\"b_circ\"", "b_circ");
    pack_lib("b_circ", "\"a_circ\"", "a_circ");

    file_write(repo_dir / "index.toml",
        "[repo]\nname = \"localdev11\"\n\n"
        "[[packages]]\nname = \"a_circ\"\nversion = \"1.0.0\"\n"
        "file = \"a_circ-1.0.0.tar.gz\"\n\n"
        "[[packages]]\nname = \"b_circ\"\nversion = \"1.0.0\"\n"
        "file = \"b_circ-1.0.0.tar.gz\"\n");

    ProcResult ra = run_ezmk("repo add -p \"" + repo_dir.string() + "\"", proj_dir);
    INFO("repo add stderr: " << ra.err);
    REQUIRE(ra.exit_code == 0);

    ProcResult r = run_ezmk("pkg install a_circ -p -y", proj_dir);
    INFO("install stderr: " << r.err);
    INFO("install stdout: " << r.out);
    REQUIRE(r.exit_code != 0);
    REQUIRE((r.out + r.err).find("circular") != std::string::npos);
}

// 1.5.2: repo-level trust is persisted, displayed, and enforced in CI:
// --trust_level no refuses the package before any archive handling.
TEST_CASE("integration: repo trust_level no refuses in CI (1.5.2)",
          "[integration][1.5.2]") {
    if (!ezmk_available()) {
        SKIP("ezmk binary not found — build it first with: bash build.sh");
    }
    EnvGuard lang("EZMK_LANG", "en");
    TempDir tmp;
    {
        ProcResult r = run_ezmk(
            "project new trustapp --disable-git-init --disable-gitignore", tmp.path);
        REQUIRE(r.exit_code == 0);
    }
    fs::path proj = tmp.path / "trustapp";
    fs::path repo_dir = tmp.path / "trustrepo";
    fs::create_directories(repo_dir);
    file_write(repo_dir / "trustpkg-1.0.0.tar.gz", "not a real archive");
    file_write(repo_dir / "index.toml",
        "[repo]\nname = \"trustrepo\"\n\n"
        "[[packages]]\nname = \"trustpkg\"\nversion = \"1.0.0\"\n"
        "file = \"trustpkg-1.0.0.tar.gz\"\n"
        "sha256 = \"0000000000000000000000000000000000000000000000000000000000000000\"\n");

    ProcResult ra = run_ezmk("repo add -p \"" + repo_dir.string() +
                             "\" --trust_level no", proj);
    INFO("repo add stderr: " << ra.err);
    REQUIRE(ra.exit_code == 0);

    ProcResult list = run_ezmk("repo list -p", proj);
    INFO("repo list stderr: " << list.err);
    REQUIRE(list.err.find("[no]") != std::string::npos);

    EnvGuard ci("EZMK_CI_MODE", "normal");
    ProcResult inst = run_ezmk("pkg install trustpkg -p -y", proj);
    INFO("install stderr: " << inst.err);
    INFO("install stdout: " << inst.out);
    REQUIRE(inst.exit_code != 0);
    REQUIRE((inst.out + inst.err).find("CI mode refuses") != std::string::npos);
}

// 1.5.0-dev.12 (A-04): a repo package whose index.toml omits sha256 cannot be
// verified. Install must warn (confirmation auto-accepted by -y) instead of
// silently skipping integrity checks; a repo-supplied .sha256 sidecar is not
// trusted as proof.
TEST_CASE("integration: repo pkg without index sha256 warns (1.5.0-dev.12)",
          "[integration][1.5.0-dev.12]") {
    if (!ezmk_available()) {
        SKIP("ezmk binary not found — build it first with: bash build.sh");
    }
    EnvGuard lang_guard("EZMK_LANG", "en");
    TempDir tmp;

    fs::path repo_dir = tmp.path / "repo";
    fs::create_directories(repo_dir);

    fs::path lib = tmp.path / "nohash";
    fs::create_directories(lib / "src");
    fs::create_directories(lib / "include");
    std::ofstream(lib / "src" / "nohash.cpp") << "int nohash_f() { return 1; }\n";
    {
        std::ofstream of(lib / "ezmk.toml");
        of << "[project]\nname = \"nohash\"\ntype = \"static\"\n"
              "version = \"1.0.0\"\nlanguage = \"C++17\"\n\n"
              "[compile]\nflags = []\ninclude_dirs = [\"include\"]\n\n"
              "[link]\nflags = []\nlink_dirs = []\ntargets = []\n";
    }
    ProcResult packed =
        run_ezmk("project pack --output \"" + repo_dir.string() + "\"", lib);
    REQUIRE(packed.exit_code == 0);

    // Deliberately no sha256 for the package.
    file_write(repo_dir / "index.toml",
        "[repo]\nname = \"nohashrepo\"\n\n"
        "[[packages]]\nname = \"nohash\"\nversion = \"1.0.0\"\n"
        "file = \"nohash-1.0.0.tar.gz\"\n");

    fs::path proj = tmp.path / "proj";
    fs::create_directories(proj / "src");
    std::ofstream(proj / "src" / "main.cpp") << "int main() { return 0; }\n";
    {
        std::ofstream of(proj / "ezmk.toml");
        of << "[project]\nname = \"proj\"\ntype = \"executable\"\n"
              "version = \"0.1.0\"\nlanguage = \"C++17\"\n\n"
              "[depends]\nlib = [\"nohash\"]\n";
    }

    ProcResult ra = run_ezmk("repo add -p \"" + repo_dir.string() + "\"", proj);
    REQUIRE(ra.exit_code == 0);

    ProcResult r = run_ezmk("pkg install nohash -p -y", proj);
    INFO("stdout: " << r.out);
    INFO("stderr: " << r.err);
    REQUIRE(r.exit_code == 0);
    REQUIRE((r.out + r.err).find("has no sha256 in index.toml") !=
            std::string::npos);
}


// 1.4.6 Q-02: a SUCCESSFUL directory-source install must keep the dependencies
// it auto-installed. The directory / git / repo-dir return paths left the
// outermost transaction uncommitted, so TxnGuard rolled the fresh deps back and
// the lockfile listed packages that no longer existed.
TEST_CASE("integration: dir install keeps auto-installed deps (1.4.6 Q-02)", "[integration][1.4.6]") {
    if (!ezmk_available()) {
        SKIP("ezmk binary not found — build it first with: bash build.sh");
    }
    EnvGuard lang_guard("EZMK_LANG", "en");
    TempDir tmp;

    // 1) Dependency package packed into a local (project-scope) repo.
    fs::path repo_dir = tmp.path / "repo";
    fs::create_directories(repo_dir);
    fs::path dep = tmp.path / "qd_dep";
    fs::create_directories(dep / "src");
    fs::create_directories(dep / "include");
    std::ofstream(dep / "src" / "qd_dep.cpp") << "int qd_dep_f() { return 1; }\n";
    {
        std::ofstream of(dep / "ezmk.toml");
        of << "[project]\nname = \"qd_dep\"\ntype = \"static\"\n"
              "version = \"1.0.0\"\nlanguage = \"C++17\"\n\n"
              "[compile]\nflags = []\ninclude_dirs = [\"include\"]\n\n"
              "[link]\nflags = []\nlink_dirs = []\ntargets = []\n\n"
              "[depends]\nlib = []\n";
    }
    ProcResult pk = run_ezmk("project pack --output \"" + repo_dir.string() + "\"", dep);
    INFO("pack stderr: " << pk.err);
    REQUIRE(pk.exit_code == 0);
    file_write(repo_dir / "index.toml",
        "[repo]\nname = \"q146\"\n\n"
        "[[packages]]\nname = \"qd_dep\"\nversion = \"1.0.0\"\n"
        "file = \"qd_dep-1.0.0.tar.gz\"\n");

    // 2) Consumer project with that repo registered (project scope).
    std::string proj_name = "qapp";
    ProcResult new_r = run_ezmk(
        "project new " + proj_name + " --disable-git-init --disable-gitignore",
        tmp.path);
    REQUIRE(new_r.exit_code == 0);
    fs::path proj_dir = tmp.path / proj_name;
    ProcResult ra = run_ezmk("repo add -p \"" + repo_dir.string() + "\"", proj_dir);
    INFO("repo add stderr: " << ra.err);
    REQUIRE(ra.exit_code == 0);

    // 3) Directory-source package hard-depending on qd_dep (not yet installed).
    fs::path pkg_dir = tmp.path / "qsrc";
    fs::create_directories(pkg_dir / "src");
    fs::create_directories(pkg_dir / "include");
    std::ofstream(pkg_dir / "src" / "qsrc.cpp") << "int qsrc_f() { return 2; }\n";
    {
        std::ofstream of(pkg_dir / "ezmk.toml");
        of << "[project]\nname = \"qsrc\"\ntype = \"static\"\n"
              "version = \"1.0.0\"\nlanguage = \"C++17\"\n\n"
              "[compile]\nflags = []\ninclude_dirs = [\"include\"]\n\n"
              "[link]\nflags = []\nlink_dirs = []\ntargets = []\n\n"
              "[depends]\nlib = [\"qd_dep\"]\n";
    }

    ProcResult r = run_ezmk("pkg install \"" + pkg_dir.string() + "\" -p -y", proj_dir);
    INFO("install stdout: " << r.out);
    INFO("install stderr: " << r.err);
    REQUIRE(r.exit_code == 0);
    // The package itself and the dependency auto-installed to satisfy it.
    REQUIRE(fs::exists(proj_dir / ".ezmk" / "pkg" / "qsrc"));
    REQUIRE(fs::exists(proj_dir / ".ezmk" / "pkg" / "qd_dep"));
}


// ===================================================================
// 1.4.7 M-04/M-06: EZMK_TOOLCHAIN explicit toolchain selection
// ===================================================================

TEST_CASE("integration: EZMK_TOOLCHAIN rejects an invalid value (1.4.7)", "[integration][1.4.7]") {
    if (!ezmk_available()) {
        SKIP("ezmk binary not found — build it first with: bash build.sh");
    }
    EnvGuard lang_guard("EZMK_LANG", "en");
    EnvGuard tool_guard("EZMK_TOOLCHAIN", "bogus");
    TempDir tmp;
    fs::create_directories(tmp.path / "src");
    file_write(tmp.path / "src" / "main.cpp", "int main() { return 0; }\n");
    write_minimal_config(tmp.path, "t147bad");
    ProcResult r = run_ezmk("build", tmp.path);
    REQUIRE(r.exit_code != 0);
    REQUIRE((r.out + r.err).find("invalid EZMK_TOOLCHAIN") != std::string::npos);
}

TEST_CASE("integration: EZMK_TOOLCHAIN=gcc builds with g++ (1.4.7)", "[integration][1.4.7]") {
    if (!ezmk_available()) {
        SKIP("ezmk binary not found — build it first with: bash build.sh");
    }
    EnvGuard lang_guard("EZMK_LANG", "en");
    EnvGuard tool_guard("EZMK_TOOLCHAIN", "gcc");
    TempDir tmp;
    fs::create_directories(tmp.path / "src");
    file_write(tmp.path / "src" / "main.cpp", "int main() { return 0; }\n");
    write_minimal_config(tmp.path, "t147gcc");
    ProcResult r = run_ezmk("build", tmp.path);
    std::string all = r.out + r.err;
    if (r.exit_code != 0 && all.find("was not found") != std::string::npos) {
        SKIP("g++ is not available in this environment");
    }
    INFO(all);
    REQUIRE(r.exit_code == 0);
}

TEST_CASE("integration: EZMK_TOOLCHAIN=msvc builds with cl/link (1.4.7)", "[integration][1.4.7]") {
    if (!ezmk_available()) {
        SKIP("ezmk binary not found — build it first with: bash build.sh");
    }
    EnvGuard lang_guard("EZMK_LANG", "en");
    EnvGuard tool_guard("EZMK_TOOLCHAIN", "msvc");
    TempDir tmp;
    // A path with a space also exercises the MSVCRT quoting (Q-20).
    fs::path proj = tmp.path / "with space";
    fs::create_directories(proj / "src");
    file_write(proj / "src" / "main.cpp",
               "#include <iostream>\nint main() { std::cout << \"ok\"; return 0; }\n");
    write_minimal_config(proj, "t147msvc");
    ProcResult r = run_ezmk("build", proj);
    std::string all = r.out + r.err;
    if (r.exit_code != 0 &&
        (all.find("was not found") != std::string::npos ||
         all.find("only supported on Windows") != std::string::npos)) {
        SKIP("MSVC (vcvars64.bat + cl) is not available in this environment");
    }
    INFO(all);
    REQUIRE(r.exit_code == 0);
    REQUIRE(fs::exists(proj / "build" / ("t147msvc" EZMK_EXE_SUFFIX)));
}

// 1.2.0-dev.11: auto-install re-validates the freshly installed version against
// the caller's constraint — B@^1.0 must not silently get repo B 2.0.0.
TEST_CASE("integration: auto-install enforces version constraint (dev.11)", "[integration][1.2.0-dev.11]") {
    if (!ezmk_available()) {
        SKIP("ezmk binary not found — build it first with: bash build.sh");
    }
    EnvGuard lang_guard("EZMK_LANG", "en");
    TempDir tmp;

    std::string proj_name = "consapp";
    ProcResult new_r = run_ezmk(
        "project new " + proj_name + " --disable-git-init --disable-gitignore",
        tmp.path);
    REQUIRE(new_r.exit_code == 0);
    fs::path proj_dir = tmp.path / proj_name;

    auto make_lib = [&](const std::string& name, const std::string& version,
                        const std::string& deps) {
        fs::path d = tmp.path / name;
        fs::create_directories(d / "src");
        fs::create_directories(d / "include");
        std::ofstream(d / "src" / (name + ".cpp"))
            << "int " << name << "_f() { return 1; }\n";
        {
            std::ofstream of(d / "ezmk.toml");
            of << "[project]\nname = \"" << name << "\"\ntype = \"static\"\n"
                  "version = \"" << version << "\"\nlanguage = \"C++17\"\n\n"
                  "[compile]\nflags = []\ninclude_dirs = [\"include\"]\n\n"
                  "[link]\nflags = []\nlink_dirs = []\ntargets = []\n\n"
                  "[depends]\nlib = [" << deps << "]\n";
        }
        return d;
    };

    fs::path repo_dir = tmp.path / "repo";
    fs::create_directories(repo_dir);

    auto pack_lib = [&](const std::string& name, const std::string& version,
                        const std::string& deps, const std::string& stub_dep) {
        auto d = make_lib(name, version, deps);
        if (!stub_dep.empty()) {
            fs::path stub = d / ".ezmk" / "pkg" / stub_dep;
            fs::create_directories(stub / "build");
            std::ofstream(stub / "ezmk.toml")
                << "[project]\nname = \"" << stub_dep
                << "\"\ntype = \"static\"\nversion = \"1.0.0\"\n";
            std::ofstream(stub / "build" / ("lib" + stub_dep + ".a"),
                          std::ios::binary) << "stub";
        }
        ProcResult p = run_ezmk("project pack --output \"" + repo_dir.string() + "\"", d);
        INFO(name << " pack stderr: " << p.err);
        REQUIRE(p.exit_code == 0);
    };
    // A wants B^1.0 (compatible); the repo only carries B 2.0.0 → auto-install
    // must fail.
    pack_lib("b_cons", "2.0.0", "", "");
    pack_lib("a_cons", "1.0.0", "\"b_cons^1.0\"", "b_cons");

    file_write(repo_dir / "index.toml",
        "[repo]\nname = \"localdev11b\"\n\n"
        "[[packages]]\nname = \"b_cons\"\nversion = \"2.0.0\"\n"
        "file = \"b_cons-2.0.0.tar.gz\"\n\n"
        "[[packages]]\nname = \"a_cons\"\nversion = \"1.0.0\"\n"
        "file = \"a_cons-1.0.0.tar.gz\"\n");

    ProcResult ra = run_ezmk("repo add -p \"" + repo_dir.string() + "\"", proj_dir);
    INFO("repo add stderr: " << ra.err);
    REQUIRE(ra.exit_code == 0);

    ProcResult r = run_ezmk("pkg install a_cons -p -y", proj_dir);
    INFO("install stderr: " << r.err);
    INFO("install stdout: " << r.out);
    REQUIRE(r.exit_code != 0);
    REQUIRE((r.out + r.err).find("constraint") != std::string::npos);
}

// =============================================================
// 1.2.3: ezmk example — list / scaffold / errors / build
// =============================================================

// Repo-root res/examples/ dir — the source of truth for the embedded table.
static fs::path example_source_dir() {
    return find_repo_root() / "res" / "examples";
}

TEST_CASE("integration: ezmk example lists all built-in examples (1.2.3)", "[integration][1.2.3]") {
    if (!ezmk_available()) {
        SKIP("ezmk binary not found — build it first with: bash build.sh");
    }
    TempDir tmp;

    // Bare `ezmk example` and explicit `ezmk example list` both list 6 examples.
    for (std::string_view args : {"example", "example list"}) {
        ProcResult r = run_ezmk(std::string(args), tmp.path);
        INFO("stderr: " << r.err);
        INFO("stdout: " << r.out);
        REQUIRE(r.exit_code == 0);
        for (std::string_view name :
             {"hello", "greeter", "with-packages", "with-tests", "with-hooks", "cmake-interop"}) {
            INFO("list must contain: " << name);
            REQUIRE((r.out + r.err).find(name) != std::string::npos);
        }
    }
}

TEST_CASE("integration: ezmk example scaffolds match source tree (1.2.3)", "[integration][1.2.3]") {
    if (!ezmk_available()) {
        SKIP("ezmk binary not found — build it first with: bash build.sh");
    }
    TempDir tmp;

    // Generate `hello` and `with-hooks`; every file must byte-match the source.
    for (std::string_view name : {"hello", "with-hooks"}) {
        ProcResult g = run_ezmk("example " + std::string(name), tmp.path);
        INFO(name << " stderr: " << g.err);
        REQUIRE(g.exit_code == 0);
        fs::path out_dir = tmp.path / name;
        fs::path src_dir = example_source_dir() / name;
        for (auto& e : fs::recursive_directory_iterator(src_dir)) {
            if (!e.is_regular_file()) continue;
            auto rel = fs::relative(e.path(), src_dir).generic_string();
            if (rel == "description.txt") continue;  // metadata, not scaffolded
            INFO(name << ": " << rel);
            REQUIRE(fs::exists(out_dir / rel));
            REQUIRE(file_read(out_dir / rel) == file_read(e.path()));
        }
    }

    // --output <dir> scaffolds to <dir>/<name>/.
    fs::path out_root = tmp.path / "out";
    ProcResult o = run_ezmk("example greeter --output \"" + out_root.string() + "\"", tmp.path);
    INFO("greeter -o stderr: " << o.err);
    REQUIRE(o.exit_code == 0);
    REQUIRE(fs::exists(out_root / "greeter" / "ezmk.toml"));
    REQUIRE(fs::exists(out_root / "greeter" / "include" / "greeter.hpp"));
}

TEST_CASE("integration: ezmk example error paths (1.2.3)", "[integration][1.2.3]") {
    if (!ezmk_available()) {
        SKIP("ezmk binary not found — build it first with: bash build.sh");
    }
    EnvGuard lang_guard("EZMK_LANG", "en");  // error messages are localized
    TempDir tmp;

    // Existing directory → fatal.
    ProcResult g1 = run_ezmk("example hello", tmp.path);
    REQUIRE(g1.exit_code == 0);
    ProcResult g2 = run_ezmk("example hello", tmp.path);
    INFO("exists stderr: " << g2.err);
    REQUIRE(g2.exit_code != 0);
    REQUIRE((g2.out + g2.err).find("exist") != std::string::npos);

    // Unknown example name → fatal listing available names.
    ProcResult u = run_ezmk("example no_such_example", tmp.path);
    INFO("unknown stderr: " << u.err);
    REQUIRE(u.exit_code != 0);
    REQUIRE((u.out + u.err).find("hello") != std::string::npos);
    REQUIRE((u.out + u.err).find("no_such_example") != std::string::npos);
}

TEST_CASE("integration: ezmk example generated projects build (1.2.3)", "[integration][1.2.3]") {
    if (!ezmk_available()) {
        SKIP("ezmk binary not found — build it first with: bash build.sh");
    }
    TempDir tmp;

    // Dependency-free examples: hello / greeter / with-hooks / cmake-interop build
    // out of the box.
    for (std::string_view name :
         {"hello", "greeter", "with-hooks", "cmake-interop"}) {
        ProcResult g = run_ezmk("example " + std::string(name), tmp.path);
        INFO(name << " gen stderr: " << g.err);
        REQUIRE(g.exit_code == 0);
        fs::path proj = tmp.path / name;

        ProcResult b = run_ezmk("build", proj);
        INFO(name << " build stderr: " << b.err);
        INFO(name << " build stdout: " << b.out);
        REQUIRE(b.exit_code == 0);
    }

    // with-tests: Catch2 framework — install catch2 (network/repo), then
    // `ezmk test` passes the two TEST_CASEs. Skip if the install cannot succeed.
    {
        ProcResult g = run_ezmk("example with-tests", tmp.path);
        REQUIRE(g.exit_code == 0);
        fs::path proj = tmp.path / "with-tests";
        std::string toml = file_read(proj / "ezmk.toml");
        REQUIRE(toml.find("catch2") != std::string::npos);

        ProcResult inst{1, "", ""};
        if (!offline_mode()) inst = run_ezmk("pkg install catch2 -p -y", proj);
        INFO("catch2 install stderr: " << inst.err);
        if (offline_mode() || inst.exit_code != 0) {
            SKIP("catch2 install unavailable (network/repo) — test verification skipped");
        }
        ProcResult t = run_ezmk("test", proj);
        INFO("with-tests stderr: " << t.err);
        INFO("with-tests stdout: " << t.out);
        REQUIRE(t.exit_code == 0);
        REQUIRE((t.out + t.err).find("passed") != std::string::npos);
    }

    // with-packages: needs fmt — install (network/repo), then build. Skip the
    // build verification when the install cannot succeed (offline / broken repo),
    // but always verify the scaffold content above.
    {
        ProcResult g = run_ezmk("example with-packages", tmp.path);
        REQUIRE(g.exit_code == 0);
        fs::path proj = tmp.path / "with-packages";
        // fmt constraint is declared in the example's ezmk.toml.
        std::string toml = file_read(proj / "ezmk.toml");
        REQUIRE(toml.find("fmt") != std::string::npos);

        ProcResult inst{1, "", ""};
        if (!offline_mode()) inst = run_ezmk("pkg install fmt -p -y", proj);
        INFO("fmt install stderr: " << inst.err);
        if (!offline_mode() && inst.exit_code == 0) {
            ProcResult b = run_ezmk("build", proj);
            INFO("with-packages build stderr: " << b.err);
            REQUIRE(b.exit_code == 0);
        } else {
            SKIP("fmt install unavailable (network/repo) — build verification skipped");
        }
    }
}

// =============================================================
// 1.2.4: repo-hosted directory packages
// =============================================================

TEST_CASE("integration: repo directory package installs (1.2.4)", "[integration][1.2.4]") {
    if (!ezmk_available()) {
        SKIP("ezmk binary not found — build it first with: bash build.sh");
    }
    TempDir tmp;

    // A local repo with a `type = "dir"` package (no sha256 — dir packages have
    // no archive hash). `pkg install <name>` must reuse the directory-install path.
    fs::path repo_dir = tmp.path / "dirrepo";
    fs::path pkg_dir = repo_dir / "packages" / "greetdir";
    fs::create_directories(pkg_dir / "include");
    fs::create_directories(pkg_dir / "src");
    file_write(pkg_dir / "ezmk.toml",
        "[project]\nname = \"greetdir\"\ntype = \"static\"\nversion = \"1.0.0\"\n"
        "language = \"C++17\"\n\n[compile]\nflags = []\ninclude_dirs = [\"include\"]\n");
    file_write(pkg_dir / "include" / "greetdir.hpp",
        "#pragma once\nconst char* greetdir_hi();\n");
    file_write(pkg_dir / "src" / "greetdir.cpp",
        "#include \"greetdir.hpp\"\nconst char* greetdir_hi() { return \"hi\"; }\n");
    file_write(repo_dir / "index.toml",
        "[repo]\nname = \"dirrepo\"\n\n"
        "[[packages]]\nname = \"greetdir\"\nversion = \"1.0.0\"\n"
        "type = \"dir\"\nfile = \"packages/greetdir\"\n");

    std::string proj_name = "dir_app";
    ProcResult new_r = run_ezmk(
        "project new " + proj_name + " --disable-git-init --disable-gitignore",
        tmp.path);
    REQUIRE(new_r.exit_code == 0);
    fs::path proj_dir = tmp.path / proj_name;

    ProcResult ra = run_ezmk("repo add -p \"" + repo_dir.string() + "\" --name dirrepo", proj_dir);
    INFO("repo add stderr: " << ra.err);
    REQUIRE(ra.exit_code == 0);

    ProcResult r = run_ezmk("pkg install greetdir -p -y", proj_dir);
    INFO("install stderr: " << r.err);
    INFO("install stdout: " << r.out);
    REQUIRE(r.exit_code == 0);
    REQUIRE(fs::exists(proj_dir / ".ezmk/pkg/greetdir/ezmk.toml"));
    REQUIRE(fs::exists(proj_dir / ".ezmk/pkg/greetdir/include/greetdir.hpp"));
    // The dir package was compiled into an archive (not just copied).
    REQUIRE(fs::exists(proj_dir / ".ezmk/pkg/greetdir/build/libgreetdir.a"));
}

TEST_CASE("integration: repo directory package missing dir errors (1.2.4)", "[integration][1.2.4]") {
    if (!ezmk_available()) {
        SKIP("ezmk binary not found — build it first with: bash build.sh");
    }
    TempDir tmp;

    // index `file` points at a directory that does not exist → repo validation
    // fails at `repo add` (same friendly missing-file path as archive packages).
    fs::path repo_dir = tmp.path / "dirrepo_missing";
    fs::create_directories(repo_dir);
    file_write(repo_dir / "index.toml",
        "[repo]\nname = \"dirrepo_missing\"\n\n"
        "[[packages]]\nname = \"ghostdir\"\nversion = \"1.0.0\"\n"
        "type = \"dir\"\nfile = \"packages/ghostdir\"\n");

    std::string proj_name = "dir_miss_app";
    ProcResult new_r = run_ezmk(
        "project new " + proj_name + " --disable-git-init --disable-gitignore",
        tmp.path);
    REQUIRE(new_r.exit_code == 0);
    fs::path proj_dir = tmp.path / proj_name;

    ProcResult ra = run_ezmk("repo add -p \"" + repo_dir.string() + "\" --name dirrepo_missing", proj_dir);
    INFO("repo add stderr: " << ra.err);
    REQUIRE(ra.exit_code != 0);
    REQUIRE((ra.out + ra.err).find("ghostdir") != std::string::npos);
}


// ==============================================================
// 1.3.0-dev.5: consumer commands always build fresh artifacts first —
// `ezmk test` and `ezmk project pack --precompiled` no longer gate on
// artifact existence (stale-artifact trap lock).
// ==============================================================

// 1.3.0-dev.5: `ezmk test` must ALWAYS build first (incremental). The lock:
// change the project source + the test expectation, then run `ezmk test`
// directly — the fresh build recompiles the project object, so the test links
// the NEW value and passes. The old existence-only gate skipped the build,
// linked the stale object and the test FAILED (the stale-artifact trap).
TEST_CASE("integration: ezmk test always builds fresh artifacts (1.3.0-dev.5)", "[integration][1.3.0-dev.5]") {
    if (!ezmk_available()) {
        SKIP("ezmk binary not found — build it first with: bash build.sh");
    }
    EnvGuard lang_guard("EZMK_LANG", "en");
    TempDir tmp;
    std::string proj_name = "staletest";
    ProcResult new_r = run_ezmk(
        "project new " + proj_name + " --disable-git-init --disable-gitignore",
        tmp.path);
    REQUIRE(new_r.exit_code == 0);
    fs::path proj_dir = tmp.path / proj_name;

    // Project source with a value the EZMK-framework test checks (the test
    // links the project's own objects minus main.o).
    file_write(proj_dir / "src" / "answer.cpp", "int answer() { return 1; }\n");
    fs::create_directories(proj_dir / "test");
    file_write(proj_dir / "test" / "t.cpp",
        "int answer();\nint main() { return answer() == 1 ? 0 : 1; }\n");
    {
        std::ofstream of(proj_dir / "ezmk.toml");
        of << "[project]\nname = \"" << proj_name << "\"\ntype = \"executable\"\n"
              "version = \"0.1.0\"\nlanguage = \"C++17\"\n\n"
              "[compile]\nflags = [\"-Wall\"]\n\n"
              "[depends]\nlib = []\n\n"
              "[test]\ndirs = [\"test\"]\nframework = \"ezmk\"\n";
    }

    // 1) Baseline: test passes against answer() == 1.
    ProcResult r1 = run_ezmk("test", proj_dir);
    INFO("baseline stderr: " << r1.err);
    REQUIRE(r1.exit_code == 0);
    REQUIRE((r1.out + r1.err).find("[PASS]") != std::string::npos);

    // 2) Change the PROJECT source AND the test expectation, then run
    //    `ezmk test` DIRECTLY (no `ezmk build` in between). Always-build
    //    recompiles answer.o → the test links the new value → passes.
    file_write(proj_dir / "src" / "answer.cpp", "int answer() { return 2; }\n");
    file_write(proj_dir / "test" / "t.cpp",
        "int answer();\nint main() { return answer() == 2 ? 0 : 1; }\n");
    ProcResult r2 = run_ezmk("test", proj_dir);
    INFO("post-change stderr: " << r2.err);
    REQUIRE(r2.exit_code == 0);
    std::string out2 = r2.out + "\n" + r2.err;
    REQUIRE(out2.find("building project before tests") != std::string::npos);

    // 3) Fresh artifacts → the always-build is incremental (cache hit, no
    //    recompile) and the test still passes. The project build (2 sources:
    //    main.cpp + answer.cpp) reports a full cache hit.
    ProcResult r3 = run_ezmk("test", proj_dir);
    REQUIRE(r3.exit_code == 0);
    std::string out3 = r3.out + "\n" + r3.err;
    REQUIRE(out3.find("0 cached, 1 compiled") == std::string::npos);  // no recompile
    REQUIRE(out3.find("2 cached, 0 compiled") != std::string::npos);
    REQUIRE(out3.find("[PASS]") != std::string::npos);
}

// 1.3.0-dev.5: `pack --precompiled` must ALWAYS build first (incremental).
// The lock: change the static-lib source, then pack directly — the fresh
// build embeds the NEW lib in the archive (different sha256). The old
// existence-only gate packed the stale archive (identical hash).
TEST_CASE("integration: pack --precompiled always builds fresh artifacts (1.3.0-dev.5)", "[integration][1.3.0-dev.5]") {
    if (!ezmk_available()) {
        SKIP("ezmk binary not found — build it first with: bash build.sh");
    }
    EnvGuard lang_guard("EZMK_LANG", "en");
    TempDir tmp;
    fs::path pkg_dir = tmp.path / "stale-pack";
    fs::create_directories(pkg_dir / "src");
    fs::create_directories(pkg_dir / "include");
    file_write(pkg_dir / "ezmk.toml",
        "[project]\nname = \"stale-pack\"\ntype = \"static\"\nversion = \"1.0.0\"\n");
    file_write(pkg_dir / "include" / "sp.hpp", "#pragma once\nint sp_answer();\n");
    file_write(pkg_dir / "src" / "sp.cpp", "#include \"sp.hpp\"\nint sp_answer() { return 1; }\n");
    fs::path out = tmp.path / "out";
    fs::create_directories(out);

    // 1) Baseline pack.
    ProcResult p1 = run_ezmk(
        "project pack --precompiled --output \"" + out.string() + "\"", pkg_dir);
    INFO("pack1 stderr: " << p1.err);
    REQUIRE(p1.exit_code == 0);
    fs::path arch = out / "stale-pack-1.0.0.tar.gz";
    REQUIRE(fs::exists(arch));
    std::string h1 = ezmk::common::sha256_file(arch);

    // 2) Change the source, then pack DIRECTLY (no `ezmk build` in between).
    //    Always-build recompiles sp.o → the archive embeds the NEW lib →
    //    different hash (the old gate produced an identical archive).
    file_write(pkg_dir / "src" / "sp.cpp", "#include \"sp.hpp\"\nint sp_answer() { return 2; }\n");
    ProcResult p2 = run_ezmk(
        "project pack --precompiled --output \"" + out.string() + "\"", pkg_dir);
    INFO("pack2 stderr: " << p2.err);
    REQUIRE(p2.exit_code == 0);
    REQUIRE(fs::exists(arch));
    std::string h2 = ezmk::common::sha256_file(arch);
    REQUIRE(h2 != h1);  // fresh artifacts packed

    // 3) Fresh artifacts → incremental build (no recompile) before packing.
    ProcResult p3 = run_ezmk(
        "project pack --precompiled --output \"" + out.string() + "\"", pkg_dir);
    REQUIRE(p3.exit_code == 0);
    std::string out3 = p3.out + "\n" + p3.err;
    REQUIRE(out3.find("0 cached, 1 compiled") == std::string::npos);  // no recompile
    REQUIRE(out3.find("1 cached, 0 compiled") != std::string::npos);
}

// ==============================================================
// 1.4.2 phase 3: build cache correctness (F-09 / F-11 / F-12)
// ==============================================================
namespace {

// Count regular files under a directory tree (cache-state assertions).
size_t count_files(const fs::path& dir) {
    size_t n = 0;
    std::error_code ec;
    if (!fs::exists(dir, ec)) return 0;
    for (auto it = fs::recursive_directory_iterator(dir, ec);
         !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
        if (it->is_regular_file(ec)) ++n;
    }
    return n;
}

// First archive (.a/.lib) inside a project's build/ dir, or empty.
fs::path find_built_archive(const fs::path& build_dir) {
    std::error_code ec;
    if (!fs::exists(build_dir, ec)) return {};
    for (auto& e : fs::directory_iterator(build_dir, ec)) {
        auto ext = e.path().extension().string();
        if (ext == ".a" || ext == ".lib") return e.path();
    }
    return {};
}

} // anonymous namespace

// F-09: --disable-cache must not write cache objects or record entries, and the
// next normal build must recompile everything (escape the incremental state).
TEST_CASE("integration: --disable-cache leaves no cache state behind (1.4.2 F-09)", "[integration][1.4.2]") {
    if (!ezmk_available()) {
        SKIP("ezmk binary not found — build it first with: bash build.sh");
    }
    EnvGuard lang_guard("EZMK_LANG", "en");
    TempDir tmp;
    fs::path proj = tmp.path / "dc";
    fs::create_directories(proj);
    write_minimal_config(proj, "dc");
    fs::create_directories(proj / "src");
    file_write(proj / "src" / "main.cpp", "int main() { return 0; }\n");

    // 1) Normal build populates the cache + record.
    ProcResult b1 = run_ezmk("build", proj);
    INFO("build1: " << b1.err);
    REQUIRE(b1.exit_code == 0);
    fs::path cache_obj_dir = proj / ".ezmk/cache/obj";
    fs::path record_path = proj / ".ezmk/cache/record.json";
    size_t cached_before = count_files(cache_obj_dir);
    REQUIRE(cached_before > 0);
    REQUIRE(fs::exists(record_path));

    // 2) Change the source, rebuild with --disable-cache: compiles, but writes
    //    neither the cache copy nor a record entry.
    file_write(proj / "src" / "main.cpp", "int main() { return 1; }\n");
    ProcResult b2 = run_ezmk("build --disable-cache", proj);
    INFO("build2: " << b2.err);
    REQUIRE(b2.exit_code == 0);
    REQUIRE(count_files(cache_obj_dir) == cached_before);

    {
        std::ifstream in(record_path);
        std::string text((std::istreambuf_iterator<char>(in)),
                         std::istreambuf_iterator<char>());
        auto j = nlohmann::json::parse(text, nullptr, false);
        REQUIRE_FALSE(j.is_discarded());
        REQUIRE(j.contains("files"));
        REQUIRE(j["files"].empty());
    }

    // 3) The next normal build has no record entries left → full recompile.
    ProcResult b3 = run_ezmk("build", proj);
    INFO("build3: " << b3.err);
    REQUIRE(b3.exit_code == 0);
    std::string out3 = b3.out + "\n" + b3.err;
    REQUIRE(out3.find("0 cached, 1 compiled") != std::string::npos);
}

// F-11: a test that references a dependency package symbol must link — the test
// link now includes the package archives exactly like a real build.
TEST_CASE("integration: ezmk test links dependency package archives (1.4.2 F-11)", "[integration][1.4.2]") {
    if (!ezmk_available()) {
        SKIP("ezmk binary not found — build it first with: bash build.sh");
    }
    EnvGuard lang_guard("EZMK_LANG", "en");
    TempDir tmp;

    // Dependency package (static library) source dir.
    fs::path dep = tmp.path / "dep1";
    fs::create_directories(dep / "include");
    fs::create_directories(dep / "src");
    file_write(dep / "ezmk.toml",
        "[project]\nname = \"dep1\"\ntype = \"static\"\nversion = \"1.0.0\"\nlanguage = \"C++17\"\n");
    file_write(dep / "include" / "dep1.hpp",
        "#pragma once\nnamespace dep1 { int answer(); }\n");
    file_write(dep / "src" / "dep1.cpp",
        "#include \"dep1.hpp\"\nnamespace dep1 { int answer() { return 42; } }\n");

    // Consumer project with an EZMK-framework test that uses the package symbol.
    fs::path proj = tmp.path / "consumer";
    fs::create_directories(proj / "src");
    fs::create_directories(proj / "test");
    file_write(proj / "ezmk.toml",
        "[project]\nname = \"consumer\"\ntype = \"executable\"\nversion = \"0.1.0\"\nlanguage = \"C++17\"\n\n"
        "[depends]\nlib = [\"dep1\"]\n\n"
        "[test]\nframework = \"ezmk\"\ndirs = [\"test\"]\n");
    file_write(proj / "src" / "main.cpp",
        "#include \"dep1.hpp\"\nint main() { return dep1::answer() == 42 ? 0 : 1; }\n");
    file_write(proj / "test" / "test_dep.cpp",
        "#include \"dep1.hpp\"\nint main() { return dep1::answer() == 42 ? 0 : 1; }\n");

    // Install the package into the project scope (.ezmk/pkg/dep1).
    ProcResult inst = run_ezmk("pkg install \"" + dep.string() + "\" -y", proj);
    INFO("install: " << inst.err);
    REQUIRE(inst.exit_code == 0);
    REQUIRE(fs::exists(proj / ".ezmk/pkg/dep1"));

    ProcResult t = run_ezmk("test", proj);
    INFO("test out:\n" << t.out << "\ntest err:\n" << t.err);
    REQUIRE(t.exit_code == 0);
}

// F-12: a build invoked from a SUBDIRECTORY resolves relative [link].link_dirs
// (and path-carrying flags) against the project root, so linking works exactly
// like a build from the root.
TEST_CASE("integration: subdirectory build resolves relative link dirs (1.4.2 F-12)", "[integration][1.4.2]") {
    if (!ezmk_available()) {
        SKIP("ezmk binary not found — build it first with: bash build.sh");
    }
    EnvGuard lang_guard("EZMK_LANG", "en");
    TempDir tmp;

    // 1) Build a static helper library with ezmk.
    fs::path helper = tmp.path / "helper";
    fs::create_directories(helper / "include");
    fs::create_directories(helper / "src");
    file_write(helper / "ezmk.toml",
        "[project]\nname = \"helper\"\ntype = \"static\"\nversion = \"1.0.0\"\nlanguage = \"C++17\"\n");
    file_write(helper / "include" / "helper.hpp",
        "#pragma once\nint helper_value();\n");
    file_write(helper / "src" / "helper.cpp",
        "#include \"helper.hpp\"\nint helper_value() { return 7; }\n");
    ProcResult hb = run_ezmk("build", helper);
    INFO("helper build: " << hb.err);
    REQUIRE(hb.exit_code == 0);
    fs::path helper_lib = find_built_archive(helper / "build");
    REQUIRE_FALSE(helper_lib.empty());

    // 2) Consumer project: relative include + link dirs, library copied in.
    fs::path proj = tmp.path / "consumer";
    fs::create_directories(proj / "src");
    fs::create_directories(proj / "libs");
    fs::copy_file(helper_lib, proj / "libs" / helper_lib.filename(),
                  fs::copy_options::overwrite_existing);
    fs::copy_file(helper / "include" / "helper.hpp", proj / "libs" / "helper.hpp",
                  fs::copy_options::overwrite_existing);
    file_write(proj / "ezmk.toml",
        "[project]\nname = \"consumer\"\ntype = \"executable\"\nversion = \"0.1.0\"\nlanguage = \"C++17\"\n\n"
        "[compile]\ninclude_dirs = [\"libs\"]\n\n"
        "[link]\nlink_dirs = [\"libs\"]\ntargets = [\"helper\"]\n");
    file_write(proj / "src" / "main.cpp",
        "#include \"helper.hpp\"\nint main() { return helper_value() == 7 ? 0 : 1; }\n");

    // 3) Build from inside src/ — the relative link dir must resolve against the
    //    project root, not the process CWD.
    ProcResult b = run_ezmk("build", proj / "src");
    INFO("subdir build out:\n" << b.out << "\nsubdir build err:\n" << b.err);
    REQUIRE(b.exit_code == 0);
    REQUIRE(fs::exists(proj / "build" / ("consumer" EZMK_EXE_SUFFIX)));
}

// ==============================================================
// 1.4.2 phase 4: CLI / config semantics (F-06 / F-16 / F-17)
// ==============================================================

// F-06: omitting [test].framework must use the documented Catch2 default — the
// old lowercase default made `ezmk test` fatal with "unknown test framework".
TEST_CASE("integration: ezmk test without [test].framework uses the Catch2 default (1.4.2 F-06)", "[integration][1.4.2]") {
    if (!ezmk_available()) {
        SKIP("ezmk binary not found — build it first with: bash build.sh");
    }
    EnvGuard lang_guard("EZMK_LANG", "en");
    TempDir tmp;
    fs::path proj = tmp.path / "fwdefault";
    fs::create_directories(proj / "src");
    fs::create_directories(proj / "test");
    // Deliberately NO [test] section: the framework default must apply.
    file_write(proj / "ezmk.toml",
        "[project]\nname = \"fwdefault\"\ntype = \"executable\"\nversion = \"0.1.0\"\nlanguage = \"C++17\"\n");
    file_write(proj / "src" / "main.cpp", "int main() { return 0; }\n");
    file_write(proj / "test" / "test_x.cpp",
        "int main() { return 0; }\n");

    ProcResult t = run_ezmk("test", proj);
    std::string combined = t.out + "\n" + t.err;
    INFO("test out:\n" << t.out << "\ntest err:\n" << t.err);
    // It must reach the Catch2 runner (which reports the missing header) —
    // never the "unknown test framework" fatal from the un-normalized default.
    REQUIRE(combined.find("unknown test framework") == std::string::npos);
    REQUIRE(combined.find("Catch2") != std::string::npos);
}

// F-16: `ezmk example --help` must print usage instead of being read as an
// example name, and `example -o <dir> <name>` must honor the option order.
TEST_CASE("integration: ezmk example --help and option-before-name (1.4.2 F-16)", "[integration][1.4.2]") {
    if (!ezmk_available()) {
        SKIP("ezmk binary not found — build it first with: bash build.sh");
    }
    EnvGuard lang_guard("EZMK_LANG", "en");
    TempDir tmp;

    ProcResult h = run_ezmk("example --help", tmp.path);
    std::string hout = h.out + "\n" + h.err;
    INFO("help out:\n" << h.out << "\nhelp err:\n" << h.err);
    REQUIRE(h.exit_code == 0);
    REQUIRE(hout.find("unknown example") == std::string::npos);
    REQUIRE(hout.find("example") != std::string::npos);

    // A real scaffold with the option placed before the name.
    ProcResult g = run_ezmk("example -o \"" + tmp.path.string() + "\" hello", tmp.path);
    INFO("gen out:\n" << g.out << "\ngen err:\n" << g.err);
    REQUIRE(g.exit_code == 0);
    REQUIRE(fs::exists(tmp.path / "hello" / "ezmk.toml"));
}

// F-17: a FAILED initial build must not print the "Build succeeded." watching
// text — watch keeps running with the neutral watching message instead.
TEST_CASE("integration: watch failure prints watching text, not success (1.4.2 F-17)", "[integration][1.4.2]") {
    if (!ezmk_available()) {
        SKIP("ezmk binary not found — build it first with: bash build.sh");
    }
    EnvGuard lang_guard("EZMK_LANG", "en");
    TempDir tmp;
    fs::path proj = tmp.path / "wfail";
    fs::create_directories(proj / "src");
    file_write(proj / "ezmk.toml",
        "[project]\nname = \"wfail\"\ntype = \"executable\"\nversion = \"0.1.0\"\nlanguage = \"C++17\"\n");
    // A source that cannot compile → the initial build fails.
    file_write(proj / "src" / "main.cpp", "this is not valid C++ @@@\n");

    // `ezmk watch` blocks by design — start it BACKGROUNDED with its output
    // redirected to a log, poll the log, then kill the process tree (never let
    // the blocking watcher hold the test's output pipes open).
    fs::path log_file = tmp.path / "watch.log";
    std::string ezmk_bin = find_ezmk_binary().string();
    std::string start_cmd;
#ifdef EZMK_WIN
    start_cmd = "cmd /c start \"\" /D \"" + proj.string() + "\" /B " +
                escape_shell_arg(ezmk_bin) + " watch > \"" + log_file.string() +
                "\" 2>&1";
#else
    start_cmd = "cd \"" + escape_shell_arg(proj.string()) + "\" && \"" +
                escape_shell_arg(ezmk_bin) + "\" watch > \"" +
                escape_shell_arg(log_file.string()) + "\" 2>&1 &";
#endif
    run_command(start_cmd);

    struct WatchKiller {
        bool armed = true;
        ~WatchKiller() {
            if (!armed) return;
#ifdef EZMK_WIN
            run_command("cmd /c taskkill /F /IM ezmk.exe 2>nul");
#else
            run_command("pkill -f \"ezmk watch\" 2>/dev/null || true");
#endif
        }
    } killer;

    bool saw_failure = poll_log(log_file, "initial build failed", std::chrono::seconds(30));
    bool saw_watching = poll_log(log_file, "Watching for changes", std::chrono::seconds(15));
    std::string content = fs::exists(log_file) ? file_read(log_file) : "";

    killer.armed = false;
#ifdef EZMK_WIN
    run_command("cmd /c taskkill /F /IM ezmk.exe 2>nul");
#else
    run_command("pkill -f \"ezmk watch\" 2>/dev/null || true");
#endif

    INFO("watch log:\n" << content);
    REQUIRE(saw_failure);
    REQUIRE(saw_watching);                                     // watch_watching
    REQUIRE(content.find("Build succeeded") == std::string::npos);  // no false success
}

// ==============================================================
// 1.4.2 phase 5: wide API / non-ASCII paths (F-20)
// ==============================================================
namespace {

// Run ezmk with RunOptions.cwd instead of `cmd /c cd ...`: cmd.exe would decode
// the command line as ANSI, so a non-ASCII cwd never reaches ezmk intact. Going
// straight to CreateProcessW keeps the path UTF-8/wide end-to-end.
ProcResult run_ezmk_at(const std::string& args, const fs::path& cwd) {
    RunOptions ro;
    ro.cwd = cwd;
    std::string cmd = quote_cli_arg(find_ezmk_binary().string()) + " " + args;
    return run_command(cmd, ro);
}

} // anonymous namespace

// F-20: a non-ASCII (Chinese) project path must work for EazyMake's OWN file
// paths — ZIP creation (miniz narrow API → wide FILE*), ZIP extraction and the
// header-only install path. The compile step is toolchain-dependent: MSYS2
// GCC's `as`/`cc1plus` cannot create files under a non-ASCII directory at all
// (reproducible with a plain `g++ -c` from any launcher), so it is skipped for
// GCC and exercised only with MSVC, which uses UTF-16 paths natively.
TEST_CASE("integration: non-ASCII project path packs and installs a package (1.4.2 F-20)", "[integration][1.4.2]") {
    if (!ezmk_available()) {
        SKIP("ezmk binary not found — build it first with: bash build.sh");
    }
    EnvGuard lang_guard("EZMK_LANG", "en");
    TempDir tmp;
    fs::path zh_dir = tmp.path / "中文项目";
    fs::create_directories(zh_dir / "include");

    // Header-only package (no compiler involved) living under the non-ASCII dir.
    file_write(zh_dir / "ezmk.toml",
        "[project]\nname = \"zhhdr\"\ntype = \"static\"\nheader_only = true\n"
        "version = \"0.1.0\"\nlanguage = \"C++17\"\n");
    file_write(zh_dir / "include" / "zhhdr.hpp", "#pragma once\nint zh_answer();\n");

    // 1) ZIP creation into the non-ASCII directory (F-20 wide writer path).
    ProcResult p = run_ezmk_at("project pack --format zip", zh_dir);
    INFO("ezmk binary: " << find_ezmk_binary().string()
         << "\ncwd: " << zh_dir.string()
         << "\npack out:\n" << p.out << "\npack err:\n" << p.err);
    REQUIRE(p.exit_code == 0);
    fs::path zip;
    for (auto& e : fs::directory_iterator(zh_dir)) {
        if (e.path().extension() == ".zip") { zip = e.path(); break; }
    }
    REQUIRE_FALSE(zip.empty());

    // 2) Install it (relative ASCII argument, resolved against the non-ASCII
    //    cwd) — extraction opens/writes through the wide CRT.
    ProcResult i = run_ezmk_at("pkg install " + quote_cli_arg(zip.filename().string()) + " -y",
                               zh_dir);
    INFO("install out:\n" << i.out << "\ninstall err:\n" << i.err);
    REQUIRE(i.exit_code == 0);
    REQUIRE(fs::exists(zh_dir / ".ezmk" / "pkg" / "zhhdr" / "include" / "zhhdr.hpp"));

    // 3) A full compile inside the non-ASCII path: only meaningful where the
    //    toolchain supports it (MSVC). MSYS2 GCC/`as` cannot — SKIP there.
    auto tc = ezmk::common::build::detect_toolchain();
    if (tc.family != ezmk::common::build::CompilerFamily::Msvc) {
        SKIP("MSYS2 GCC cannot create objects under a non-ASCII path — "
             "compile step verified on MSVC only");
    }
    fs::create_directories(zh_dir / "src");
    file_write(zh_dir / "src" / "main.cpp", "int main() { return 0; }\n");
    ProcResult b = run_ezmk_at("build", zh_dir);
    INFO("build out:\n" << b.out << "\nbuild err:\n" << b.err);
    REQUIRE(b.exit_code == 0);
}

// ==============================================================
// 1.4.2 phase 6: pkg / repo / lockfile (F-23 / F-25 / F-27 / F-30)
// ==============================================================
namespace {

// A minimal static-library package project at `dir` with the given version.
void write_lib_pkg(const fs::path& dir, const std::string& name,
                   const std::string& version) {
    fs::create_directories(dir / "src");
    fs::create_directories(dir / "include");
    file_write(dir / "ezmk.toml",
        "[project]\nname = \"" + name + "\"\ntype = \"static\"\nversion = \"" +
        version + "\"\nlanguage = \"C++17\"\n");
    file_write(dir / "include" / (name + ".hpp"),
        "#pragma once\nint " + name + "_f();\n");
    file_write(dir / "src" / (name + ".cpp"),
        "#include \"" + name + ".hpp\"\nint " + name + "_f() { return 1; }\n");
}

} // anonymous namespace

// F-23: an index.toml `file` (or `[platform]` prefix) that escapes the repo
// directory must be rejected when the repo is added — otherwise a hostile index
// could point the installer at any local path.
TEST_CASE("integration: repo index paths escaping the repo are rejected (1.4.2 F-23)", "[integration][1.4.2]") {
    if (!ezmk_available()) {
        SKIP("ezmk binary not found — build it first with: bash build.sh");
    }
    EnvGuard lang_guard("EZMK_LANG", "en");
    TempDir tmp;
    fs::path proj = tmp.path / "proj";
    fs::create_directories(proj);
    write_lib_pkg(proj, "f23app", "0.1.0");

    // Escape via `file`.
    fs::path repo1 = tmp.path / "repo_escape_file";
    fs::create_directories(repo1);
    file_write(tmp.path / "evil.tar.gz", "not really an archive");
    file_write(repo1 / "index.toml",
        "[repo]\nname = \"evil\"\n\n"
        "[[packages]]\nname = \"evil\"\nversion = \"1.0.0\"\n"
        "file = \"../evil.tar.gz\"\n");
    ProcResult r1 = run_ezmk("repo add -p \"" + repo1.string() + "\"", proj);
    INFO("repo1 err: " << r1.err);
    REQUIRE(r1.exit_code != 0);
    REQUIRE((r1.out + r1.err).find("escapes the repo directory") != std::string::npos);

    // Escape via the [platform] prefix.
    fs::path repo2 = tmp.path / "repo_escape_platform";
    fs::create_directories(repo2);
    file_write(repo2 / "ok.tar.gz", "archive");
    file_write(repo2 / "index.toml",
        "[repo]\nname = \"evil2\"\n\n"
        "[platform]\n"
        "windows_x86_64_gcc = \"../../..\"\n"
        "linux_x86_64_gcc = \"../../..\"\n"
        "darwin_x86_64_clang = \"../../..\"\n\n"
        "[[packages]]\nname = \"evil2\"\nversion = \"1.0.0\"\n"
        "file = \"ok.tar.gz\"\n");
    ProcResult r2 = run_ezmk("repo add -p \"" + repo2.string() + "\"", proj);
    INFO("repo2 err: " << r2.err);
    REQUIRE(r2.exit_code != 0);
    REQUIRE((r2.out + r2.err).find("escapes the repo directory") != std::string::npos);
}

// F-27: with 1.0.0-rc.1 listed BEFORE 1.0.0, the release must win — the old
// core-only comparison treated them as equal and kept the first entry.
TEST_CASE("integration: repo selection prefers the release over its rc (1.4.2 F-27)", "[integration][1.4.2]") {
    if (!ezmk_available()) {
        SKIP("ezmk binary not found — build it first with: bash build.sh");
    }
    EnvGuard lang_guard("EZMK_LANG", "en");
    TempDir tmp;
    fs::path proj = tmp.path / "consproj";
    fs::create_directories(proj);
    write_lib_pkg(proj, "consproj", "0.1.0");   // consumer project (provides ezmk.toml)

    fs::path repo_dir = tmp.path / "repo";
    fs::create_directories(repo_dir);
    for (const char* ver : {"1.0.0-rc.1", "1.0.0"}) {
        fs::path pkg = tmp.path / ("src_" + std::string(ver));
        write_lib_pkg(pkg, "pickme", ver);
        ProcResult p = run_ezmk("project pack --output \"" + repo_dir.string() + "\"", pkg);
        INFO("pack " << ver << ": " << p.err);
        REQUIRE(p.exit_code == 0);
    }
    // Pre-release FIRST — index order must not decide the winner.
    file_write(repo_dir / "index.toml",
        "[repo]\nname = \"pickrepo\"\n\n"
        "[[packages]]\nname = \"pickme\"\nversion = \"1.0.0-rc.1\"\n"
        "file = \"pickme-1.0.0-rc.1.tar.gz\"\n\n"
        "[[packages]]\nname = \"pickme\"\nversion = \"1.0.0\"\n"
        "file = \"pickme-1.0.0.tar.gz\"\n");

    ProcResult ra = run_ezmk("repo add -p \"" + repo_dir.string() + "\"", proj);
    INFO("repo add err: " << ra.err);
    REQUIRE(ra.exit_code == 0);

    ProcResult inst = run_ezmk("pkg install pickme -y", proj);
    INFO("install out:\n" << inst.out << "\ninstall err:\n" << inst.err);
    REQUIRE(inst.exit_code == 0);

    auto cfg = ezmk::config::parse_config(proj / ".ezmk/pkg/pickme/ezmk.toml");
    REQUIRE(cfg.project.version == "1.0.0");}

// F-30: a non-existent LOCAL path must not be mistaken for a URL (it used to be
// turned into https://dist/missing.zip and "downloaded").
TEST_CASE("integration: missing local archive path is not treated as a URL (1.4.2 F-30)", "[integration][1.4.2]") {
    if (!ezmk_available()) {
        SKIP("ezmk binary not found — build it first with: bash build.sh");
    }
    EnvGuard lang_guard("EZMK_LANG", "en");
    TempDir tmp;
    fs::path proj = tmp.path / "urlproj";
    fs::create_directories(proj);
    write_lib_pkg(proj, "urlproj", "0.1.0");

    ProcResult r = run_ezmk("pkg install dist/missing-package.zip -y", proj);
    std::string combined = r.out + "\n" + r.err;
    INFO("out:\n" << r.out << "\nerr:\n" << r.err);
    REQUIRE(r.exit_code != 0);
    // No download attempt: no https:// URL was synthesised from the path.
    REQUIRE(combined.find("https://") == std::string::npos);
    REQUIRE(combined.find("dist/missing-package.zip") != std::string::npos);
}

// F-25: a preinstall hook must run from a directory that EXISTS (the old cwd was
// the not-yet-created install dir → the hook failed on every fresh install).
TEST_CASE("integration: preinstall hook runs with a valid cwd (1.4.2 F-25)", "[integration][1.4.2]") {
    if (!ezmk_available()) {
        SKIP("ezmk binary not found — build it first with: bash build.sh");
    }
    EnvGuard lang_guard("EZMK_LANG", "en");
    TempDir tmp;
    fs::path proj = tmp.path / "hookproj";
    fs::create_directories(proj);

    // Header-only package (no compiler needed) with a CWD-writing preinstall hook.
    fs::path pkg = tmp.path / "hookpkg";
    fs::create_directories(pkg / "include");
    file_write(pkg / "ezmk.toml",
        "[project]\nname = \"hookpkg\"\ntype = \"static\"\nheader_only = true\n"
        "version = \"0.1.0\"\nlanguage = \"C++17\"\n");
    file_write(pkg / "include" / "hookpkg.hpp", "#pragma once\n");
    fs::create_directories(pkg / "script");   // install hooks live under script/
#ifdef EZMK_WIN
    file_write(pkg / "script" / "preinstall.bat", "cd > preinstall_cwd.txt\r\n");
#else
    file_write(pkg / "script" / "preinstall.sh", "pwd > preinstall_cwd.txt\n");
#endif

    ProcResult inst = run_ezmk("pkg install \"" + pkg.string() + "\" -y", proj);
    INFO("install out:\n" << inst.out << "\ninstall err:\n" << inst.err);
    REQUIRE(inst.exit_code == 0);

    // The hook wrote the marker into its cwd, which was the staged package root —
    // that tree is copied into the installed package.
    fs::path marker = proj / ".ezmk/pkg/hookpkg/preinstall_cwd.txt";
    REQUIRE(fs::exists(marker));
}

// 1.5.4 Q-05: pkg update used to hand the cached repo archive path straight to
// install(), which took it for a local file: no repo trust gate (a "no" trusted
// repo in CI was bypassed, -y skipped the normal prompt) and lockfile
// provenance downgraded to source="local" with an absolute cache path.
TEST_CASE("integration: pkg update keeps repo trust gate and provenance (1.5.4)",
          "[integration][pkg][1.5.4]") {
    if (!ezmk_available()) {
        SKIP("ezmk binary not found — build it first with: bash build.sh");
    }
    EnvGuard lang_guard("EZMK_LANG", "en");
    TempDir tmp;
    fs::path proj = tmp.path / "updproj";
    fs::create_directories(proj);
    write_lib_pkg(proj, "updproj", "0.1.0");

    fs::path repo_dir = tmp.path / "updrepo";
    fs::create_directories(repo_dir);
    for (const char* ver : {"1.0.0", "1.1.0"}) {
        fs::path pkg = tmp.path / ("updlib_" + std::string(ver));
        write_lib_pkg(pkg, "updlib", ver);
        ProcResult p = run_ezmk("project pack --output \"" + repo_dir.string() + "\"", pkg);
        INFO("pack " << ver << ": " << p.err);
        REQUIRE(p.exit_code == 0);
    }
    const std::string index_head = "[repo]\nname = \"updrepo\"\n\n";
    const std::string entry_100 =
        "[[packages]]\nname = \"updlib\"\nversion = \"1.0.0\"\n"
        "file = \"updlib-1.0.0.tar.gz\"\n";
    const std::string entry_110 =
        "[[packages]]\nname = \"updlib\"\nversion = \"1.1.0\"\n"
        "file = \"updlib-1.1.0.tar.gz\"\n";
    file_write(repo_dir / "index.toml", index_head + entry_100);

    ProcResult ra = run_ezmk("repo add -p \"" + repo_dir.string() + "\" --trust_level full", proj);
    INFO("repo add: " << ra.err);
    REQUIRE(ra.exit_code == 0);

    ProcResult inst = run_ezmk("pkg install updlib -p -y", proj);
    INFO("install out:\n" << inst.out << "\ninstall err:\n" << inst.err);
    REQUIRE(inst.exit_code == 0);
    REQUIRE(ezmk::config::parse_config(proj / ".ezmk/pkg/updlib/ezmk.toml").project.version == "1.0.0");

    // New version appears in the repo, and the repo is downgraded to no trust.
    file_write(repo_dir / "index.toml", index_head + entry_100 + "\n" + entry_110);
    ProcResult rr = run_ezmk("repo remove -p updrepo", proj);
    INFO("repo remove: " << rr.err);
    REQUIRE(rr.exit_code == 0);
    ProcResult ra2 = run_ezmk("repo add -p \"" + repo_dir.string() + "\" --trust_level no", proj);
    INFO("repo re-add: " << ra2.err);
    REQUIRE(ra2.exit_code == 0);

    {
        EnvGuard ci("EZMK_CI_MODE", "normal");
        ProcResult upd = run_ezmk("pkg update updlib -p -y", proj);
        std::string combined = upd.out + "\n" + upd.err;
        INFO("CI update out:\n" << upd.out << "\nCI update err:\n" << upd.err);
        REQUIRE(upd.exit_code != 0);
        REQUIRE(combined.find("CI mode refuses") != std::string::npos);
    }
    // Refused update must leave the installed version untouched.
    REQUIRE(ezmk::config::parse_config(proj / ".ezmk/pkg/updlib/ezmk.toml").project.version == "1.0.0");

    // Restore full trust: update succeeds and the lockfile still says "repo".
    REQUIRE(run_ezmk("repo remove -p updrepo", proj).exit_code == 0);
    REQUIRE(run_ezmk("repo add -p \"" + repo_dir.string() + "\" --trust_level full", proj).exit_code == 0);
    ProcResult upd2 = run_ezmk("pkg update updlib -p -y", proj);
    INFO("update out:\n" << upd2.out << "\nupdate err:\n" << upd2.err);
    REQUIRE(upd2.exit_code == 0);
    REQUIRE(ezmk::config::parse_config(proj / ".ezmk/pkg/updlib/ezmk.toml").project.version == "1.1.0");

    auto lf = nlohmann::json::parse(file_read(proj / "ezmk.lock.json"));
    bool seen = false;
    for (const auto& p : lf["packages"]) {
        if (p.value("name", "") == "updlib") {
            seen = true;
            REQUIRE(p.value("source", "") == "repo");
            REQUIRE(p.value("source_url", "") == "updrepo");
            REQUIRE(p.value("archive_sha256", "") != "");
        }
    }
    REQUIRE(seen);
}

// 1.5.4 Q-07: a relative src_dirs entry with ".." resolved BOTH the source
// (outside the project) and the staging destination outside stage_dir, so pack
// read and wrote outside its own staging tree. It must now be a fatal error
// and leave neither the escaped copy nor an archive behind.
TEST_CASE("integration: pack rejects src_dirs escaping the stage (1.5.4)",
          "[integration][pack][1.5.4]") {
    if (!ezmk_available()) {
        SKIP("ezmk binary not found — build it first with: bash build.sh");
    }
    TempDir tmp;
    fs::path proj = tmp.path / "nested" / "proj";
    fs::create_directories(proj / "src");
    fs::path victim = tmp.path / "victim";
    fs::create_directories(victim);
    std::ofstream(victim / "leak.h") << "// outside the project\n";
    std::ofstream(proj / "ezmk.toml") <<
        "[project]\nname = \"packescape\"\ntype = \"executable\"\nversion = \"0.1.0\"\n"
        "language = \"C++17\"\n\n[compile]\nsrc_dirs = [\"src\", \"../../victim\"]\n";
    std::ofstream(proj / "src" / "main.cpp") << "int main() { return 0; }\n";
    fs::path out = tmp.path / "out";
    fs::create_directories(out);

    ProcResult r = run_ezmk(
        "project pack --output \"" + out.string() + "\"", proj);
    INFO("stderr: " << r.err);
    INFO("stdout: " << r.out);
    REQUIRE(r.exit_code != 0);
    REQUIRE((r.out + r.err).find("escapes the project") != std::string::npos);
    // The destination would have been out/victim (stage is out/.ezmk-pack-*/base,
    // so "../../victim" from there is out/victim). Nothing may be written there.
    REQUIRE_FALSE(fs::exists(out / "victim"));
    REQUIRE_FALSE(fs::exists(out / "packescape-0.1.0.tar.gz"));
}

#ifdef EZMK_WIN
// 1.5.4 Q-09: the CRT hands main() argv in the ANSI code page, while the rest of
// ezmk expects UTF-8. Rebuild argv from GetCommandLineW so non-ASCII names and
// paths survive (they used to become mojibake / U+FFFD on cp936 and cp1252).
// `project new` rejects non-ASCII project names by design, so pass the
// non-ASCII text through --config (an explicitly requested file must exist:
// a mangled argv path fails before the command runs).
TEST_CASE("integration: Windows argv accepts a non-ASCII --config path (1.5.4)",
          "[integration][windows][1.5.4]") {
    if (!ezmk_available()) {
        SKIP("ezmk binary not found — build it first with: bash build.sh");
    }
    TempDir tmp;
    const fs::path cfg = tmp.path / std::wstring(L"中文配置.toml");
    { std::ofstream out(cfg); out << "[settings]\ncolor_mode = \"off\"\n"; }
    REQUIRE(fs::exists(cfg));
    const std::string cfg_arg = ezmk::common::wide_to_utf8(cfg.wstring());
    ProcResult r = run_ezmk("--config \"" + cfg_arg + "\" version", tmp.path);
    INFO("stderr: " << r.err);
    INFO("stdout: " << r.out);
    REQUIRE(r.exit_code == 0);
}
#endif

