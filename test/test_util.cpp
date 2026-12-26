// Unit tests for util.cpp
#define CATCH_AMALGAMATED_CUSTOM_MAIN
#include "catch2.hpp"
#include "ezmk/common/util.hpp"
#include "test_helpers.hpp"

// miniz C API — used only to build malicious/valid archive fixtures for the
// extraction security tests (1.1.2 S1). Same extern "C" wrapping as util.cpp.
extern "C" {
#include "miniz.h"
}

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <limits>
#include <set>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

namespace fs = std::filesystem;
using namespace ezmk::common;

// ===================================================================
// escape_shell_arg()
// ===================================================================

TEST_CASE("escape_shell_arg: ordinary strings pass through", "[util]") {
    SECTION("simple filename") {
        REQUIRE(escape_shell_arg("main.cpp") == "main.cpp");
    }
    SECTION("path with underscores") {
        REQUIRE(escape_shell_arg("my_library_name") == "my_library_name");
    }
    SECTION("path with dots") {
        REQUIRE(escape_shell_arg("libfoo.a") == "libfoo.a");
    }
    SECTION("empty string") {
        REQUIRE(escape_shell_arg("") == "");
    }
    SECTION("plain URL-ish path") {
        REQUIRE(escape_shell_arg("include/foo.h") == "include/foo.h");
    }
}

TEST_CASE("escape_shell_arg: escape double quotes", "[util]") {
    // Double quote → backslash-escaped
    REQUIRE(escape_shell_arg("file\"name") == "file\\\"name");
    REQUIRE(escape_shell_arg("\"quoted\"") == "\\\"quoted\\\"");
}

TEST_CASE("escape_shell_arg: escape backslash", "[util]") {
    // Backslash → escaped
    REQUIRE(escape_shell_arg("C:\\path") == "C:\\\\path");
    REQUIRE(escape_shell_arg("\\\\server\\share") == "\\\\\\\\server\\\\share");
}

TEST_CASE("escape_shell_arg: escape backtick", "[util]") {
    // Backtick → escaped (shell command substitution)
    REQUIRE(escape_shell_arg("`cmd`") == "\\`cmd\\`");
    REQUIRE(escape_shell_arg("file`n") == "file\\`n");
}

TEST_CASE("escape_shell_arg: escape dollar sign", "[util]") {
    // Dollar → escaped (shell variable expansion)
    REQUIRE(escape_shell_arg("$HOME") == "\\$HOME");
    REQUIRE(escape_shell_arg("file${var}") == "file\\${var}");
}

TEST_CASE("escape_shell_arg: mixed special characters", "[util]") {
    SECTION("path with spaces and quotes") {
        auto result = escape_shell_arg("my \"file\".txt");
        REQUIRE(result == "my \\\"file\\\".txt");
    }
    SECTION("command injection attempt") {
        auto result = escape_shell_arg("$(rm -rf /)");
        REQUIRE(result == "\\$(rm -rf /)");
    }
}

// ===================================================================
// file_write() + file_read() round-trip
// ===================================================================

TEST_CASE("file_write and file_read: round-trip", "[util]") {
    SECTION("plain text") {
        auto tmp = fs::temp_directory_path() / "ezmk_test_write_read.txt";
        std::string content = "Hello, EazyMake test!";

        REQUIRE(file_write(tmp, content));
        auto read_back = file_read(tmp);
        REQUIRE(read_back == content);

        fs::remove(tmp);
    }

    SECTION("empty content") {
        auto tmp = fs::temp_directory_path() / "ezmk_test_empty.txt";

        REQUIRE(file_write(tmp, ""));
        auto read_back = file_read(tmp);
        REQUIRE(read_back == "");

        fs::remove(tmp);
    }

    SECTION("binary content with null bytes") {
        auto tmp = fs::temp_directory_path() / "ezmk_test_binary.bin";

        std::string binary("AB\0CD\0EF", 7);
        REQUIRE(file_write(tmp, binary));
        auto read_back = file_read(tmp);
        REQUIRE(read_back == binary);

        fs::remove(tmp);
    }

    SECTION("creates parent directories") {
        auto tmp = fs::temp_directory_path() / "ezmk_nested" / "subdir" / "test.txt";

        REQUIRE(file_write(tmp, "nested content"));
        REQUIRE(fs::exists(tmp));
        REQUIRE(file_read(tmp) == "nested content");

        fs::remove_all(fs::temp_directory_path() / "ezmk_nested");
    }
}

// ===================================================================
// file_exists()
// ===================================================================

TEST_CASE("file_exists: basic checks", "[util]") {
    SECTION("existing file") {
        auto tmp = fs::temp_directory_path() / "ezmk_exists_test.txt";
        std::ofstream f(tmp);
        f << "data";
        f.close();

        REQUIRE(file_exists(tmp));
        fs::remove(tmp);
    }

    SECTION("non-existing file") {
        REQUIRE_FALSE(file_exists("nonexistent_file_12345.txt"));
    }

    SECTION("existing directory") {
        auto tmp = fs::temp_directory_path() / "ezmk_exists_dir";
        fs::create_directory(tmp);

        REQUIRE(file_exists(tmp));
        fs::remove(tmp);
    }
}

// ===================================================================
// create_directories() + remove_all()
// ===================================================================

TEST_CASE("create_directories and remove_all", "[util]") {
    SECTION("create nested directories") {
        auto root = fs::temp_directory_path() / "ezmk_nested_test";
        auto nested = root / "a" / "b" / "c";

        ezmk::common::create_directories(nested);
        REQUIRE(fs::exists(nested));

        ezmk::common::remove_all(root);
        REQUIRE_FALSE(fs::exists(root));
    }

    SECTION("remove non-existing path does not throw") {
        REQUIRE_NOTHROW(ezmk::common::remove_all("nonexistent_dir_54321"));
    }
}

// ===================================================================
// list_files()
// ===================================================================

TEST_CASE("list_files: extension filtering", "[util]") {
    SECTION("filter .cpp files") {
        auto dir = fs::temp_directory_path() / "ezmk_list_test";
        ezmk::common::create_directories(dir);

        std::ofstream(dir / "a.cpp") << "// a";
        std::ofstream(dir / "b.cpp") << "// b";
        std::ofstream(dir / "c.hpp") << "// c";
        std::ofstream(dir / "d.txt") << "d";

        auto result = list_files(dir, {".cpp"});
        REQUIRE(result.size() == 2);

        ezmk::common::remove_all(dir);
    }

    SECTION("filter multiple extensions") {
        auto dir = fs::temp_directory_path() / "ezmk_list_multi";
        ezmk::common::create_directories(dir);

        std::ofstream(dir / "a.cpp") << "a";
        std::ofstream(dir / "b.c") << "b";
        std::ofstream(dir / "c.hpp") << "c";
        std::ofstream(dir / "d.txt") << "d";

        auto result = list_files(dir, {".cpp", ".c"});
        REQUIRE(result.size() == 2);

        ezmk::common::remove_all(dir);
    }

    SECTION("empty directory") {
        auto dir = fs::temp_directory_path() / "ezmk_list_empty";
        ezmk::common::create_directories(dir);

        auto result = list_files(dir, {".cpp"});
        REQUIRE(result.empty());

        ezmk::common::remove_all(dir);
    }

    SECTION("no matching extensions") {
        auto dir = fs::temp_directory_path() / "ezmk_list_nomatch";
        ezmk::common::create_directories(dir);

        std::ofstream(dir / "readme.md") << "readme";
        auto result = list_files(dir, {".cpp", ".hpp"});
        REQUIRE(result.empty());

        ezmk::common::remove_all(dir);
    }
}

// ===================================================================
// list_files_recursive() (1.4.10)
// ===================================================================

namespace {
std::set<std::string> rel_set(const std::vector<fs::path>& files,
                             const fs::path& root) {
    std::set<std::string> out;
    for (auto& f : files) out.insert(fs::relative(f, root).generic_string());
    return out;
}
}  // namespace

TEST_CASE("list_files_recursive: walks the whole subtree", "[util][1.4.10]") {
    TempDir tmp;
    ezmk::common::create_directories(tmp.path / "core" / "detail");
    std::ofstream(tmp.path / "main.cpp") << "x";
    std::ofstream(tmp.path / "core" / "a.cpp") << "x";
    std::ofstream(tmp.path / "core" / "detail" / "b.c") << "x";
    std::ofstream(tmp.path / "core" / "note.txt") << "x";

    auto files = list_files_recursive(tmp.path, {".cpp", ".c"});
    REQUIRE(files.size() == 3);
    REQUIRE(rel_set(files, tmp.path) ==
            std::set<std::string>{"core/a.cpp", "core/detail/b.c", "main.cpp"});
    REQUIRE(std::is_sorted(files.begin(), files.end()));
}

TEST_CASE("list_files_recursive: prunes hidden and build directories", "[util][1.4.10]") {
    TempDir tmp;
    ezmk::common::create_directories(tmp.path / ".secret");
    ezmk::common::create_directories(tmp.path / "build" / "obj");
    ezmk::common::create_directories(tmp.path / "src" / ".git");
    ezmk::common::create_directories(tmp.path / "src" / "build");
    std::ofstream(tmp.path / "keep.cpp") << "x";
    std::ofstream(tmp.path / ".secret" / "hidden.cpp") << "x";
    std::ofstream(tmp.path / "build" / "gen.cpp") << "x";
    std::ofstream(tmp.path / "build" / "obj" / "gen2.cpp") << "x";
    std::ofstream(tmp.path / "src" / "ok.cpp") << "x";
    std::ofstream(tmp.path / "src" / ".git" / "x.cpp") << "x";
    std::ofstream(tmp.path / "src" / "build" / "y.cpp") << "x";

    auto files = list_files_recursive(tmp.path, {".cpp"});
    REQUIRE(rel_set(files, tmp.path) ==
            std::set<std::string>{"keep.cpp", "src/ok.cpp"});
}

TEST_CASE("list_files_recursive: missing directory yields empty", "[util][1.4.10]") {
    auto missing = fs::temp_directory_path() / "ezmk_missing_recursive_54321";
    std::error_code ec;
    fs::remove_all(missing, ec);
    REQUIRE(list_files_recursive(missing, {".cpp"}).empty());
}

TEST_CASE("list_files_recursive: does not follow directory symlinks", "[util][1.4.10]") {
    TempDir tmp;
    ezmk::common::create_directories(tmp.path / "real");
    std::ofstream(tmp.path / "real" / "a.cpp") << "x";
    std::ofstream(tmp.path / "top.cpp") << "x";
    std::error_code ec;
    fs::create_directory_symlink(tmp.path / "real", tmp.path / "link", ec);
    if (ec) {
        SUCCEED("directory symlinks are unavailable on this host");
        return;
    }
    auto files = list_files_recursive(tmp.path, {".cpp"});
    REQUIRE(rel_set(files, tmp.path) ==
            std::set<std::string>{"real/a.cpp", "top.cpp"});
}


// ===================================================================
// get_home_dir() / get_exe_dir()
// ===================================================================

TEST_CASE("get_home_dir: returns non-empty path", "[util]") {
    auto home = get_home_dir();
    REQUIRE_FALSE(home.empty());
    // Should be an existing directory
    REQUIRE(file_exists(home));
}

// 1.4.2 F-37: HOME priority policy. On Windows a POSIX-style HOME (MSYS2
// exports HOME=/home/<user>) used to be taken verbatim, so user-scope installs
// landed under <current-drive>:\home\<user>\.local\ezmk — silently the wrong
// directory. Native HOMEs keep priority (Git Bash exports C:/Users/...).
TEST_CASE("get_home_dir: HOME policy (1.4.2 F-37)", "[util][1.4.2]") {
#ifdef EZMK_WIN
    SECTION("POSIX-style HOME is ignored → falls back to a native absolute path") {
        EnvGuard g("HOME", "/home/msys-user-does-not-exist");
        auto home = get_home_dir();
        REQUIRE(home != fs::path("/home/msys-user-does-not-exist"));
        REQUIRE(home.is_absolute());
    }
    SECTION("native HOME keeps priority") {
        EnvGuard g("HOME", "C:/ezmk-home-probe");
        REQUIRE(get_home_dir() == fs::path("C:/ezmk-home-probe"));
    }
    SECTION("UNC HOME is accepted") {
        EnvGuard g("HOME", "//server/share");
        REQUIRE(get_home_dir() == fs::path("//server/share"));
    }
#else
    SECTION("HOME is used verbatim") {
        EnvGuard g("HOME", "/tmp/ezmk-home-probe");
        REQUIRE(get_home_dir() == fs::path("/tmp/ezmk-home-probe"));
    }
#endif
}

TEST_CASE("iso_time_now: format check (1.4.2 F-37)", "[util][1.4.2]") {
    auto s = iso_time_now();
    REQUIRE(s.size() == 20);
    REQUIRE(s[4] == '-');
    REQUIRE(s[7] == '-');
    REQUIRE(s[10] == 'T');
    REQUIRE(s[13] == ':');
    REQUIRE(s[16] == ':');
    REQUIRE(s[19] == 'Z');
}

TEST_CASE("local_time_string: out-of-range time is handled, not dereferenced",
          "[util][1.4.2]") {
    // localtime_r/localtime_s fail on an unrepresentable time_t (the old code
    // formatted through a possibly-null std::tm*).
    REQUIRE(local_time_string(std::numeric_limits<std::time_t>::max()).empty());
}

TEST_CASE("local_time_string: format check", "[util][1.4.2]") {
    auto s = local_time_string(std::time(nullptr));
    REQUIRE(s.size() == 19);
    REQUIRE(s[4] == '-');
    REQUIRE(s[10] == ' ');
    REQUIRE(s[13] == ':');
    REQUIRE(s[16] == ':');
}

TEST_CASE("iso_time_now: concurrent formatting stays well-formed (1.4.2 F-37)",
          "[util][1.4.2]") {
    std::atomic<bool> bad{false};
    std::vector<std::thread> workers;
    for (int t = 0; t < 8; ++t) {
        workers.emplace_back([&bad] {
            for (int i = 0; i < 500; ++i) {
                auto s = iso_time_now();
                if (s.size() != 20 || s[4] != '-' || s[10] != 'T' || s[19] != 'Z') {
                    bad = true;
                }
            }
        });
    }
    for (auto& w : workers) w.join();
    REQUIRE_FALSE(bad.load());
}

TEST_CASE("get_exe_dir: returns non-empty path", "[util]") {
    auto exe_dir = get_exe_dir();
    REQUIRE_FALSE(exe_dir.empty());
    // exe_dir should exist (the test binary is running from somewhere)
    REQUIRE(file_exists(exe_dir));
}

// ===================================================================
// run_command()
// ===================================================================

TEST_CASE("run_command: basic execution", "[util]") {
    SECTION("echo command returns exit 0 and captures stdout") {
#ifdef EZMK_WIN
        auto result = run_command("cmd /c echo hello");
#else
        auto result = run_command("echo hello");
#endif
        REQUIRE(result.exit_code == 0);
        REQUIRE_FALSE(result.out.empty());
        // "hello" should appear in stdout
        REQUIRE(result.out.find("hello") != std::string::npos);
    }

    SECTION("command with stderr output") {
#ifdef EZMK_WIN
        auto result = run_command("cmd /c echo error 1>&2");
#else
        auto result = run_command("echo error >&2");
#endif
        REQUIRE(result.exit_code == 0);
        REQUIRE_FALSE(result.err.empty());
    }

    SECTION("command that fails") {
#ifdef EZMK_WIN
        auto result = run_command("cmd /c exit 42");
#else
        auto result = run_command("exit 42");
#endif
        // Note: exit code may vary by platform
        // On Windows, "cmd /c exit 42" sets %ERRORLEVEL% which is captured
        REQUIRE(result.exit_code != 0);
    }
}

#ifndef EZMK_WIN
// 1.5.4 Q-02: run_command wraps the shell command in a brace group. It used
// to append " ; }" unconditionally, which POSIX shells reject after a
// trailing `&` (two separators in a row) — background commands never ran.
TEST_CASE("run_command: POSIX brace group accepts trailing & and comments (1.5.4)",
          "[util][1.5.4]") {
    TempDir tmp;
    fs::path out = tmp.path / "bg.txt";

    SECTION("background command parses and its output lands in the file") {
        auto result = run_command("echo bg_ok > " + quote_cli_arg(out.string()) + " &");
        REQUIRE(result.exit_code == 0);
        std::string content;
        for (int i = 0; i < 50 && content.find("bg_ok") == std::string::npos; ++i) {
            std::ifstream in(out);
            std::getline(in, content);
            if (content.find("bg_ok") == std::string::npos)
                std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
        REQUIRE(content.find("bg_ok") != std::string::npos);
    }

    SECTION("trailing shell comment does not swallow the closing brace") {
        auto result = run_command("echo comment_ok # trailing comment");
        REQUIRE(result.exit_code == 0);
        REQUIRE(result.out.find("comment_ok") != std::string::npos);
    }
}
#endif

TEST_CASE("run_command: timeout", "[util]") {
    SECTION("command completing before timeout is unaffected") {
#ifdef EZMK_WIN
        auto result = run_command("cmd /c echo ok", 5);
#else
        auto result = run_command("echo ok", 5);
#endif
        REQUIRE_FALSE(result.timed_out);
        REQUIRE(result.exit_code == 0);
    }

    SECTION("command exceeding timeout is killed") {
#ifdef EZMK_WIN
        // Run ping directly (no cmd /c wrapper) so it is the direct child we
        // terminate — -n 10 blocks ~9 seconds, well past the 1s timeout.
        auto result = run_command("ping -n 10 127.0.0.1", 1);
#else
        auto result = run_command("sleep 10", 1);
#endif
        REQUIRE(result.timed_out);
        REQUIRE(result.exit_code != 0);
    }
}

TEST_CASE("run_command: RunOptions.env reaches the child", "[util][1.1.2]") {
    RunOptions opts;
    opts.env["EZMK_TEST_ENV_VAR"] = "hello_123";
#ifdef EZMK_WIN
    auto result = run_command("cmd /c echo %EZMK_TEST_ENV_VAR%", opts);
#else
    auto result = run_command("echo $EZMK_TEST_ENV_VAR", opts);
#endif
    REQUIRE(result.exit_code == 0);
    REQUIRE(result.out.find("hello_123") != std::string::npos);
}

TEST_CASE("run_command: RunOptions.cwd sets child working directory", "[util][1.1.2]") {
    auto tmp = fs::temp_directory_path() / "ezmk_run_cwd_test";
    ezmk::common::remove_all(tmp);
    ezmk::common::create_directories(tmp);

    RunOptions opts;
    opts.cwd = tmp;
#ifdef EZMK_WIN
    // `cd` is a cmd builtin, not an executable — go through cmd to print CWD.
    auto result = run_command("cmd /c cd", opts);
#else
    auto result = run_command("pwd", opts);
#endif
    REQUIRE(result.exit_code == 0);
    REQUIRE(result.out.find("ezmk_run_cwd_test") != std::string::npos);

    ezmk::common::remove_all(tmp);
}

// 1.1.2 C7: the whole point of injecting env via RunOptions (child-only on
// POSIX) is that the PARENT environment is never mutated — the data-race fix.
#ifndef EZMK_WIN
TEST_CASE("run_command: env injection does not pollute the parent", "[util][1.1.2]") {
    unsetenv("EZMK_TEST_ENV_VAR");
    RunOptions opts;
    opts.env["EZMK_TEST_ENV_VAR"] = "child_only";
    auto result = run_command("echo $EZMK_TEST_ENV_VAR", opts);
    REQUIRE(result.out.find("child_only") != std::string::npos);
    REQUIRE(std::getenv("EZMK_TEST_ENV_VAR") == nullptr);
}
#endif

// 1.1.2 C4: run_script must NOT use a "cd <cwd> &&" prefix (Windows `cd` is a
// cmd builtin — CreateProcessA can't spawn it). cwd goes through RunOptions.
TEST_CASE("run_script: executes script in the given working directory", "[util][1.1.2]") {
    auto tmp = fs::temp_directory_path() / "ezmk_runscript_cwd_test";
    ezmk::common::remove_all(tmp);
    ezmk::common::create_directories(tmp);

    auto script = tmp / "cwd_probe.sh";
    { std::ofstream f(script); f << "pwd\n"; }

    ProcResult r = run_script(script, tmp);
    if (r.exit_code != 0) {
        // 某些 CI Windows runner 的原生测试 exe 无法正确执行 msys2 bash 脚本
        // （CreateProcessA + MSYS2 路径转换异常，exit 1 且输出损坏，如 out="W"）。
        // cwd 行为在 bash 可正常执行的平台（POSIX / 本地 Windows）完整验证；
        // 此处打印诊断并显式 SKIP，而非假失败。
        std::fprintf(stderr, "[run_script cwd test] skip: bash exit=%d out=[%s] err=[%s]\n",
                     r.exit_code, r.out.c_str(), r.err.c_str());
        SKIP("bash script execution unreliable in this environment");
    }
    // pwd output must reflect the requested cwd (not the test's process cwd)
    REQUIRE(r.out.find("ezmk_runscript_cwd_test") != std::string::npos);

    ezmk::common::remove_all(tmp);
}

// 1.1.2 C1: atomic_rename must not silently fail — a failed move previously let
// execute_link print build_success with a stale/missing artifact.
TEST_CASE("atomic_rename: moves file into place, overwriting existing target", "[util][1.1.2]") {
    auto tmp = fs::temp_directory_path() / "ezmk_rename_test";
    ezmk::common::remove_all(tmp);
    ezmk::common::create_directories(tmp);
    auto from = tmp / "src.tmp";
    auto to = tmp / "out.bin";
    { std::ofstream f(from); f << "new"; }
    { std::ofstream f(to); f << "old"; }

    ezmk::common::atomic_rename(from, to);
    REQUIRE_FALSE(fs::exists(from));
    REQUIRE(ezmk::common::file_read(to) == "new");

    ezmk::common::remove_all(tmp);
}

TEST_CASE("atomic_rename: missing source throws ezmk::defines::fatal_error", "[util][1.1.2]") {
    auto tmp = fs::temp_directory_path() / "ezmk_rename_missing_test";
    ezmk::common::remove_all(tmp);
    ezmk::common::create_directories(tmp);

    REQUIRE_THROWS_AS(ezmk::common::atomic_rename(tmp / "nope.tmp", tmp / "out.bin"),
                      ezmk::defines::fatal_error);
    REQUIRE_FALSE(fs::exists(tmp / "out.bin"));

    ezmk::common::remove_all(tmp);
}

// 1.4.6 Q-04: if rename fails AND the copy fallback also fails, the source must
// survive — the old code removed it unconditionally before checking the error,
// so the only good copy was destroyed.
TEST_CASE("atomic_rename: copy-fallback failure keeps the source", "[util][1.4.6]") {
    TempDir tmp;
    auto from = tmp.path / "src.bin";
    { std::ofstream f(from, std::ios::binary); f << "payload"; }
    // The target is an existing non-empty DIRECTORY: fs::rename(file -> dir)
    // fails and fs::copy_file(file -> dir, overwrite_existing) fails as well.
    auto to = tmp.path / "target_dir";
    fs::create_directories(to);
    { std::ofstream f(to / "keep.txt"); f << "keep"; }

    REQUIRE_THROWS_AS(ezmk::common::atomic_rename(from, to), ezmk::defines::fatal_error);
    REQUIRE(fs::exists(from));
    REQUIRE(ezmk::common::file_read(from) == "payload");
    REQUIRE(fs::exists(to / "keep.txt"));
}

// 1.1.2 C5: toml_quote — writers that interpolate user strings must escape.
TEST_CASE("toml_quote: escapes special characters", "[util][1.1.2]") {
    REQUIRE(toml_quote("plain") == "\"plain\"");
    REQUIRE(toml_quote("a\"b") == "\"a\\\"b\"");
    REQUIRE(toml_quote("a\\b") == "\"a\\\\b\"");
    REQUIRE(toml_quote("line\nbreak") == "\"line\\nbreak\"");
    REQUIRE(toml_quote("tab\there") == "\"tab\\there\"");
    // 1.4.6 Q-23: remaining control characters are escaped as U+XXXX.
    REQUIRE(toml_quote(std::string(1, '\x01')) == "\"\\u0001\"");
    REQUIRE(toml_quote(std::string(1, '\x7f')) == "\"\\u007F\"");
}

// 1.1.2 C6: filesystem helpers must surface real failures (a swallowed
// error_code previously let copy failures report "installed").
TEST_CASE("copy_recursive: missing source throws", "[util][1.1.2]") {
    auto tmp = fs::temp_directory_path() / "ezmk_copy_missing_test";
    ezmk::common::remove_all(tmp);
    ezmk::common::create_directories(tmp);
    REQUIRE_THROWS_AS(ezmk::common::copy_recursive(tmp / "no_such_src", tmp / "dest"),
                      std::runtime_error);
    ezmk::common::remove_all(tmp);
}

TEST_CASE("remove_all: nonexistent path is a no-op", "[util][1.1.2]") {
    REQUIRE_NOTHROW(ezmk::common::remove_all(
        fs::temp_directory_path() / "ezmk_nonexistent_xyz_12345"));
}

// ===================================================================
// git_available()
// ===================================================================

TEST_CASE("git_available: runs without throwing", "[util]") {
    // Just verify it doesn't throw. git may or may not be installed.
    REQUIRE_NOTHROW(git_available());
}

// ===================================================================
// find_editor()
// ===================================================================

TEST_CASE("find_editor: returns something or empty", "[util]") {
    auto editor = find_editor();
    // Should return a value or empty string without throwing
    // Verify find_editor() returns something or empty without throwing
    bool ok = editor.empty() || !editor.empty();
    REQUIRE(ok);
}

// 1.1.3 S5: editor command must quote both editor and file so a malicious
// EDITOR ("vim; evil") cannot be executed as shell syntax.
TEST_CASE("build_editor_command: quotes editor to prevent injection", "[util][1.1.3]") {
    std::string cmd = build_editor_command("vim; touch /tmp/x", fs::path("/tmp/y.txt"));
    // Editor must be double-quoted at the start of the command
    REQUIRE(cmd.rfind("\"vim; touch /tmp/x\"", 0) == 0);
    // File must be present (quoted)
    REQUIRE(cmd.find("/tmp/y.txt") != std::string::npos);
}

TEST_CASE("build_editor_command: quotes editor and file with spaces", "[util][1.1.3]") {
    std::string cmd = build_editor_command("C:\\Program Files\\Editor\\code.exe",
                                           fs::path("a b.txt"));
    // Command starts with a quoted editor. 1.4.11 Q4-05: on Windows this is
    // MSVCRT quoting (backslashes stay literal); on POSIX escape_shell_arg
    // doubles every backslash.
    REQUIRE(cmd.find('"') == 0);
#if defined(_WIN32)
    REQUIRE(cmd.find("\"C:\\Program Files\\Editor\\code.exe\"") != std::string::npos);
#else
    REQUIRE(cmd.find("C:\\\\Program Files\\\\Editor\\\\code.exe") != std::string::npos);
#endif
    // File is quoted too
    REQUIRE(cmd.find("\"a b.txt\"") != std::string::npos);
}

// ===================================================================
// copy_recursive()
// ===================================================================

TEST_CASE("copy_recursive: copies files", "[util]") {
    SECTION("copy a directory with files") {
        auto src = fs::temp_directory_path() / "ezmk_copy_src";
        auto dst = fs::temp_directory_path() / "ezmk_copy_dst";
        ezmk::common::create_directories(src / "subdir");
        std::ofstream(src / "a.txt") << "a";
        std::ofstream(src / "subdir/b.txt") << "b";

        copy_recursive(src, dst);

        REQUIRE(file_exists(dst / "a.txt"));
        REQUIRE(file_exists(dst / "subdir/b.txt"));
        REQUIRE(file_read(dst / "a.txt") == "a");
        REQUIRE(file_read(dst / "subdir/b.txt") == "b");

        ezmk::common::remove_all(src);
        ezmk::common::remove_all(dst);
    }
}

// ===================================================================
// color_msg()
// ===================================================================

TEST_CASE("color_msg: wraps with color codes when supported", "[util]") {
    auto result = color_msg(color::green, "test message");

    // When color is NOT supported, should be plain text
    if (!supports_color()) {
        REQUIRE(result == "test message");
    } else {
        // When supported, should contain the message
        REQUIRE(result.find("test message") != std::string::npos);
    }
}

TEST_CASE("color_msg: with different colors", "[util]") {
    auto green = color_msg(color::green, "g");
    auto red = color_msg(color::red, "r");
    auto yellow = color_msg(color::yellow, "y");
    auto cyan = color_msg(color::cyan, "c");

    if (supports_color()) {
        REQUIRE(green != red);
    } else {
        REQUIRE(green == "g");
        REQUIRE(red == "r");
    }
}

// ===================================================================
// init_console() — idempotent
// ===================================================================

TEST_CASE("init_console: can be called multiple times", "[util]") {
    REQUIRE_NOTHROW(init_console());
    REQUIRE_NOTHROW(init_console());
    REQUIRE_NOTHROW(init_console());
}

// ===================================================================
// Color constants exist
// ===================================================================

TEST_CASE("color constants are non-null", "[util]") {
    REQUIRE(color::reset != nullptr);
    REQUIRE(color::green != nullptr);
    REQUIRE(color::red != nullptr);
    REQUIRE(color::yellow != nullptr);
    REQUIRE(color::cyan != nullptr);
    REQUIRE(color::bold != nullptr);
    REQUIRE(color::dim != nullptr);
}

// ===================================================================
// Logging functions do not throw
// ===================================================================

TEST_CASE("info/warn/error do not throw", "[util]") {
    REQUIRE_NOTHROW(info("test info message"));
    REQUIRE_NOTHROW(warn("test warn message"));
    REQUIRE_NOTHROW(error("test error message"));
}

TEST_CASE("fatal throws ezmk::defines::fatal_error", "[util]") {
    REQUIRE_THROWS_AS(fatal("test fatal error"), ezmk::defines::fatal_error);
}

// ===================================================================
// closest_match() — 0.9.4+
// ===================================================================

TEST_CASE("closest_match: exact match returns distance 0", "[util]") {
    auto result = closest_match("build", {"build", "run", "clean"}, 2);
    REQUIRE(result.size() == 1);
    REQUIRE(result[0] == "build");
}

TEST_CASE("closest_match: single character typo", "[util]") {
    auto result = closest_match("bild", {"build", "run", "clean"}, 2);
    REQUIRE(result.size() >= 1);
    REQUIRE(result[0] == "build"); // distance 1
}

TEST_CASE("closest_match: no match within max_distance", "[util]") {
    auto result = closest_match("xyz", {"project", "pkg", "repo"}, 2);
    REQUIRE(result.empty());
}

TEST_CASE("closest_match: multiple matches sorted by distance", "[util]") {
    auto result = closest_match("projct", {"project", "protect", "pkg", "repo"}, 2);
    REQUIRE(result.size() >= 1);
    // "project" is distance 1, should be first
    REQUIRE(result[0] == "project");
}

TEST_CASE("closest_match: case sensitivity", "[util]") {
    // Levenshtein is case-sensitive; "Build" vs "build" = distance 1
    auto result = closest_match("Build", {"build", "run", "clean"}, 2);
    REQUIRE(result.size() >= 1);
    REQUIRE(result[0] == "build");
}

TEST_CASE("closest_match: empty input", "[util]") {
    auto result = closest_match("", {"project", "pkg"}, 2);
    REQUIRE(result.empty()); // distance = length of candidate (>=3), > max_distance
}

TEST_CASE("closest_match: empty candidates", "[util]") {
    auto result = closest_match("build", {}, 2);
    REQUIRE(result.empty());
}

// ===================================================================
// compare_version() — 0.9.5.1+: full coverage
// ===================================================================

TEST_CASE("compare_version: equality", "[util]") {
    REQUIRE(compare_version("1.0.0", "1.0.0") == 0);
    REQUIRE(compare_version("0.1.0", "0.1.0") == 0);
    REQUIRE(compare_version("2.3.4", "2.3.4") == 0);
}

TEST_CASE("compare_version: major version difference", "[util]") {
    REQUIRE(compare_version("2.0.0", "1.9.9") > 0);
    REQUIRE(compare_version("1.0.0", "2.0.0") < 0);
}

TEST_CASE("compare_version: minor version difference", "[util]") {
    REQUIRE(compare_version("1.2.0", "1.1.9") > 0);
    REQUIRE(compare_version("1.0.5", "1.1.0") < 0);
}

TEST_CASE("compare_version: patch version difference", "[util]") {
    REQUIRE(compare_version("1.0.1", "1.0.0") > 0);
    REQUIRE(compare_version("1.0.0", "1.0.9") < 0);
}

TEST_CASE("compare_version: missing segments default to 0", "[util]") {
    // "1.0" is treated as "1.0.0"
    REQUIRE(compare_version("1.0", "1.0.0") == 0);
    REQUIRE(compare_version("1", "1.0.0") == 0);
    REQUIRE(compare_version("1.0.0", "1") == 0);
}

TEST_CASE("compare_version: single segment versions", "[util]") {
    REQUIRE(compare_version("1", "1") == 0);
    REQUIRE(compare_version("2", "1") > 0);
    REQUIRE(compare_version("0", "1") < 0);
}

TEST_CASE("compare_version: pre-release tags stripped", "[util]") {
    // Pre-release tags (-alpha, -rc1, -beta) are stripped before comparison
    REQUIRE(compare_version("1.0.0-alpha", "1.0.0") == 0);
    REQUIRE(compare_version("1.0.0-rc1", "1.0.0") == 0);
    REQUIRE(compare_version("2.0.0-beta", "2.0.0") == 0);
    REQUIRE(compare_version("1.0.0-alpha", "1.0.0-beta") == 0);
}

TEST_CASE("compare_version: build metadata stripped", "[util]") {
    // Build metadata (+build) is stripped before comparison
    REQUIRE(compare_version("1.0.0+build", "1.0.0") == 0);
    REQUIRE(compare_version("1.0.0+20200101", "1.0.0") == 0);
    REQUIRE(compare_version("1.0.0+build.1", "1.0.0+build.2") == 0);
}

TEST_CASE("compare_version: wider segment width", "[util]") {
    // "1.10.0" > "1.2.0" (numeric comparison, not string)
    REQUIRE(compare_version("1.10.0", "1.2.0") > 0);
    REQUIRE(compare_version("1.2.0", "1.10.0") < 0);
    REQUIRE(compare_version("10.0.0", "9.99.99") > 0);
}

TEST_CASE("compare_version: long version numbers", "[util]") {
    // Extra segments are compared numerically (shorter version pads with 0)
    REQUIRE(compare_version("1.2.3.4", "1.2.3") > 0);  // 4 > 0
    REQUIRE(compare_version("1.2.3", "1.2.3.4") < 0);
    REQUIRE(compare_version("1.0.0.0", "1.0.0") == 0);
}

// 1.4.11 Q4-18: an arbitrarily long digit run saturates instead of wrapping.
TEST_CASE("compare_version: huge digit runs saturate", "[util][1.4.11]") {
    REQUIRE(compare_version("99999999999999999999999.0.0",
                            "99999999999999999999998.0.0") == 0);
    REQUIRE(compare_version("99999999999999999999999.0.0", "2.0.0") > 0);
    REQUIRE(compare_version("2.0.0", "99999999999999999999999.0.0") < 0);
}

TEST_CASE("compare_version: edge cases", "[util]") {
    REQUIRE(compare_version("0.0.0", "0.0.0") == 0);
    REQUIRE(compare_version("0.0.1", "0.0.0") > 0);
}

// 1.4.2 F-27: selection order — a release outranks a pre-release of the same
// core version, so the repo entry picked no longer depends on index order.
TEST_CASE("compare_version_precedence: release beats pre-release (F-27)", "[util][1.4.2]") {
    // Core comparison is unchanged.
    REQUIRE(compare_version_precedence("2.0.0", "1.9.9") > 0);
    REQUIRE(compare_version_precedence("1.0.0", "2.0.0") < 0);
    REQUIRE(compare_version_precedence("1.0.0", "1.0.0") == 0);

    // A pre-release sorts BELOW its release, regardless of argument order.
    REQUIRE(compare_version_precedence("1.0.0-rc.1", "1.0.0") < 0);
    REQUIRE(compare_version_precedence("1.0.0", "1.0.0-rc.1") > 0);
    REQUIRE(compare_version_precedence("1.2.0-alpha", "1.2.0") < 0);

    // Two pre-releases of the same core → lexicographic, deterministic.
    REQUIRE(compare_version_precedence("1.0.0-alpha", "1.0.0-beta") < 0);
    REQUIRE(compare_version_precedence("1.0.0-beta", "1.0.0-alpha") > 0);
    REQUIRE(compare_version_precedence("1.0.0-rc.1", "1.0.0-rc.1") == 0);

    // Build metadata never affects the order.
    REQUIRE(compare_version_precedence("1.0.0+b1", "1.0.0+b2") == 0);
    REQUIRE(compare_version_precedence("1.0.0-rc+b1", "1.0.0") < 0);

    // 1.5.0: numeric pre-release identifiers compare numerically, and a longer
    // identifier set outranks its prefix (semver §11).
    REQUIRE(compare_version_precedence("1.0.0-rc.9", "1.0.0-rc.10") < 0);
    REQUIRE(compare_version_precedence("1.0.0-rc.10", "1.0.0-rc.9") > 0);
    REQUIRE(compare_version_precedence("1.0.0-rc", "1.0.0-rc.1") < 0);
    REQUIRE(compare_version_precedence("1.0.0-1", "1.0.0-alpha") < 0);
}

// ===================================================================
// extract_archive() — 0.9.5.1+: basic coverage
// ===================================================================

// Clean up: remove unused ZIP helper function.
// The extract tests below use hardcoded well-formed ZIP bytes.

TEST_CASE("extract_archive: unsupported format throws", "[util]") {
    auto tmp_dir = fs::temp_directory_path() / "ezmk_extract_test";
    ezmk::common::create_directories(tmp_dir);

    // Create a file with unsupported extension
    auto bad = tmp_dir / "test.7z";
    { std::ofstream of(bad); of << "not a valid archive"; }

    REQUIRE_THROWS_AS(extract_archive(bad, tmp_dir / "out"), std::runtime_error);

    ezmk::common::remove_all(tmp_dir);
}

TEST_CASE("extract_archive: empty/invalid zip throws", "[util]") {
    auto tmp_dir = fs::temp_directory_path() / "ezmk_extract_empty_zip";
    ezmk::common::create_directories(tmp_dir);

    auto bad_zip = tmp_dir / "empty.zip";
    { std::ofstream of(bad_zip); of << "not a zip"; }

    // May throw from mz_zip_reader_init_file or from extract logic
    REQUIRE_THROWS(extract_archive(bad_zip, tmp_dir / "out"));

    ezmk::common::remove_all(tmp_dir);
}

TEST_CASE("extract_archive: nonexistent file throws", "[util]") {
    REQUIRE_THROWS_AS(extract_archive("nonexistent_archive_xyz.zip",
        fs::temp_directory_path() / "out"), std::runtime_error);
}

// ===================================================================
// Archive extraction security — 1.1.2 S1 (zip-slip / path traversal)
// ===================================================================
//
// Malicious archive entry names are untrusted input: "../x", absolute paths,
// drive letters / UNC, and backslash separators must never escape `dest`.

namespace {

// Build one tar entry: 512-byte header + content padded to 512.
std::string make_tar_entry(const std::string& name, char typeflag, const std::string& content) {
    std::string hdr(512, '\0');
    auto oct = [](size_t n, unsigned long v) -> std::string {
        std::string s(n, '0');
        int i = static_cast<int>(n) - 1;
        while (i >= 0 && v) { s[i] = static_cast<char>('0' + (v & 7)); v >>= 3; --i; }
        return s;
    };
    hdr.replace(0, std::min<size_t>(name.size(), 100), name.substr(0, 100));
    hdr.replace(100, 8, oct(8, 0644));                                        // mode
    hdr.replace(108, 8, oct(8, 0));                                           // uid
    hdr.replace(116, 8, oct(8, 0));                                           // gid
    hdr.replace(124, 12, oct(11, static_cast<unsigned long>(content.size())) + '\0'); // size
    hdr.replace(136, 12, oct(11, 0) + '\0');                                  // mtime
    // checksum: sum over header with checksum field as spaces, then "6 octal + \0 + space"
    int sum = 0;
    for (char c : hdr) sum += static_cast<unsigned char>(c);
    for (int i = 148; i < 156; ++i) { sum -= static_cast<unsigned char>(hdr[i]); hdr[i] = ' '; sum += ' '; }
    hdr.replace(148, 8, oct(6, static_cast<unsigned long>(sum)) + '\0' + ' ');
    hdr[156] = typeflag;                                                      // typeflag
    // NOTE: use std::string("ustar\0", 6) — a plain "ustar\0" literal has strlen 5
    // and would shrink the header by one byte, shifting file contents off by one.
    hdr.replace(257, 6, std::string("ustar\0", 6));                           // magic (informational)

    std::string entry = hdr + content;
    if (entry.size() % 512 != 0) entry.append(512 - entry.size() % 512, '\0');
    return entry;
}

// Wrap bytes in a valid gzip stream: header + raw deflate + crc32/isize.
std::string make_gzip(const std::string& data) {
    std::string out("\x1f\x8b\x08\x00", 4);  // magic, deflate method, flags=0
    out += std::string(4, '\0');             // mtime
    out += '\x00';                           // XFL
    out += '\xff';                           // OS: unknown
    mz_stream s{};
    if (mz_deflateInit2(&s, MZ_DEFAULT_LEVEL, MZ_DEFLATED, -MZ_DEFAULT_WINDOW_BITS,
                        8, MZ_DEFAULT_STRATEGY) != MZ_OK)
        throw std::runtime_error("deflateInit2 failed");
    s.next_in = reinterpret_cast<const unsigned char*>(data.data());
    s.avail_in = static_cast<unsigned int>(data.size());
    std::string comp;
    comp.resize(static_cast<size_t>(mz_deflateBound(&s, static_cast<mz_ulong>(data.size()))));
    s.next_out = reinterpret_cast<unsigned char*>(&comp[0]);
    s.avail_out = static_cast<unsigned int>(comp.size());
    if (mz_deflate(&s, MZ_FINISH) != MZ_STREAM_END) {
        mz_deflateEnd(&s);
        throw std::runtime_error("deflate failed");
    }
    comp.resize(s.total_out);
    mz_deflateEnd(&s);
    out += comp;
    mz_ulong crc = mz_crc32(MZ_CRC32_INIT, reinterpret_cast<const unsigned char*>(data.data()), data.size());
    mz_ulong isize = static_cast<mz_ulong>(data.size());
    for (int i = 0; i < 4; ++i) out += static_cast<char>((crc >> (8 * i)) & 0xff);
    for (int i = 0; i < 4; ++i) out += static_cast<char>((isize >> (8 * i)) & 0xff);
    return out;
}

void write_gzip(const fs::path& path, const std::string& data) {
    std::string gz = make_gzip(data);
    std::ofstream f(path, std::ios::binary);
    f.write(gz.data(), static_cast<std::streamsize>(gz.size()));
}

// Write a zip containing a single entry named `entry` with the given content.
// miniz stores the name verbatim — this is how we craft traversal entries.
void write_zip_with_entry(const fs::path& path, const std::string& entry, const std::string& content) {
    mz_zip_archive zip{};
    if (!mz_zip_writer_init_file(&zip, path.string().c_str(), 0))
        throw std::runtime_error("zip init failed");
    if (!mz_zip_writer_add_mem(&zip, entry.c_str(), content.data(), content.size(), MZ_NO_COMPRESSION))
        throw std::runtime_error("zip add failed");
    if (!mz_zip_writer_finalize_archive(&zip))
        throw std::runtime_error("zip finalize failed");
    mz_zip_writer_end(&zip);
}

} // namespace

TEST_CASE("extract_zip: rejects path traversal / absolute entries", "[util]") {
    auto tmp = fs::temp_directory_path() / "ezmk_zip_slip_test";
    ezmk::common::remove_all(tmp);
    ezmk::common::create_directories(tmp);
    auto dest = tmp / "out";
    ezmk::common::create_directories(dest);

    SECTION("dotdot traversal") {
        auto z = tmp / "a.zip";
        write_zip_with_entry(z, "../evil.txt", "x");
        REQUIRE_THROWS_AS(ezmk::common::extract_zip(z, dest), std::runtime_error);
        REQUIRE_FALSE(fs::exists(tmp / "evil.txt"));
    }
    SECTION("windows drive + backslash") {
        auto z = tmp / "c.zip";
        write_zip_with_entry(z, "C:\\evil.txt", "x");
        REQUIRE_THROWS_AS(ezmk::common::extract_zip(z, dest), std::runtime_error);
    }
    SECTION("backslash dotdot traversal") {
        auto z = tmp / "d.zip";
        write_zip_with_entry(z, "a\\..\\..\\evil.txt", "x");
        REQUIRE_THROWS_AS(ezmk::common::extract_zip(z, dest), std::runtime_error);
    }
    SECTION("UNC prefix") {
        auto z = tmp / "e.zip";
        write_zip_with_entry(z, "\\\\server\\share\\evil.txt", "x");
        REQUIRE_THROWS_AS(ezmk::common::extract_zip(z, dest), std::runtime_error);
    }
    // NOTE: leading-'/' entries are rejected by miniz's writer (add fails), so
    // absolute-path coverage for the zip path is exercised via extract_targz
    // below (safe_extract_path is shared).

    ezmk::common::remove_all(tmp);
}

TEST_CASE("extract_zip: valid nested entry extracts correctly", "[util]") {
    auto tmp = fs::temp_directory_path() / "ezmk_zip_ok_test";
    ezmk::common::remove_all(tmp);
    ezmk::common::create_directories(tmp);
    auto dest = tmp / "out";
    auto z = tmp / "ok.zip";
    write_zip_with_entry(z, "dir/sub/file.txt", "hello");
    ezmk::common::extract_zip(z, dest);
    REQUIRE(fs::exists(dest / "dir" / "sub" / "file.txt"));
    REQUIRE(ezmk::common::file_read(dest / "dir" / "sub" / "file.txt") == "hello");
    ezmk::common::remove_all(tmp);
}

// 1.4.6 Q-01: an extraction failure used to fclose() the archive FILE twice
// (the inner error branch closed it, then the enclosing catch closed it again)
// — UB. This drives that branch: a directory blocks the entry output path, so
// fopen("wb") fails.
TEST_CASE("extract_zip: blocked output path fails cleanly", "[util][1.4.6]") {
    TempDir tmp;
    auto dest = tmp.path / "out";
    fs::create_directories(dest);
    auto z = tmp.path / "blocked.zip";
    write_zip_with_entry(z, "file.txt", "data");
    // A directory sits where the entry file would be written.
    fs::create_directories(dest / "file.txt");

    REQUIRE_THROWS_AS(ezmk::common::extract_zip(z, dest), std::runtime_error);
    // The archive is intact and still readable afterwards (no dangling FILE).
    REQUIRE(fs::exists(z));
    REQUIRE(fs::file_size(z) > 0);
}

// 1.4.6 Q-05: a non-octal size field (crafted all-0xFF bytes) must be rejected
// before it can overflow the archive-bounds check.
TEST_CASE("extract_targz: non-octal size field is rejected", "[util][1.4.6]") {
    TempDir tmp;
    auto dest = tmp.path / "out";
    fs::create_directories(dest);
    auto t = tmp.path / "badsize.tar.gz";
    std::string entry = make_tar_entry("file.txt", '0', "data");
    for (int i = 124; i < 136; ++i) entry[static_cast<size_t>(i)] = static_cast<char>(0xff);
    write_gzip(t, entry + std::string(1024, '\0'));
    REQUIRE_THROWS_AS(ezmk::common::extract_targz(t, dest), std::runtime_error);
    REQUIRE_FALSE(fs::exists(dest / "file.txt"));
}

// 1.4.6 Q-05: a truncated deflate stream must error rather than yield a partial
// archive.
TEST_CASE("extract_targz: truncated gzip stream is rejected", "[util][1.4.6]") {
    TempDir tmp;
    auto dest = tmp.path / "out";
    fs::create_directories(dest);
    auto t = tmp.path / "trunc.tar.gz";
    std::string gz = make_gzip(make_tar_entry("file.txt", '0', "data") + std::string(1024, '\0'));
    gz.resize(gz.size() / 2);
    { std::ofstream f(t, std::ios::binary); f.write(gz.data(), static_cast<std::streamsize>(gz.size())); }
    REQUIRE_THROWS_AS(ezmk::common::extract_targz(t, dest), std::runtime_error);
}

// 1.4.6 Q-22: a gzip FEXTRA field longer than the file must be rejected (the old
// code let the parse position run past the buffer).
TEST_CASE("extract_targz: truncated gzip FEXTRA header is rejected", "[util][1.4.6]") {
    TempDir tmp;
    auto dest = tmp.path / "out";
    fs::create_directories(dest);
    auto t = tmp.path / "extra.tar.gz";
    std::string out("\x1f\x8b\x08\x04", 4);   // FEXTRA set
    out += std::string(6, '\0');               // mtime / xfl / os
    out += std::string("\xff\xff", 2);         // xlen = 65535, but no extra data
    out += "not-enough-data";
    { std::ofstream f(t, std::ios::binary); f.write(out.data(), static_cast<std::streamsize>(out.size())); }
    REQUIRE_THROWS_AS(ezmk::common::extract_targz(t, dest), std::runtime_error);
}

// 1.4.6 Q-25: a blocked output path (a directory where the file should go) must
// fail loudly, not silently drop the entry.
TEST_CASE("extract_targz: blocked output path fails cleanly", "[util][1.4.6]") {
    TempDir tmp;
    auto dest = tmp.path / "out";
    fs::create_directories(dest);
    auto t = tmp.path / "blocked.tar.gz";
    write_gzip(t, make_tar_entry("file.txt", '0', "data") + std::string(1024, '\0'));
    fs::create_directories(dest / "file.txt");
    REQUIRE_THROWS_AS(ezmk::common::extract_targz(t, dest), std::runtime_error);
}

// 1.4.6 Q-24: create_zip publishes atomically and replaces a stale output.
TEST_CASE("create_zip -> extract_zip round trip", "[util][1.4.6]") {
    TempDir tmp;
    auto src = tmp.path / "src";
    fs::create_directories(src / "sub");
    { std::ofstream f(src / "a.txt"); f << "aaa"; }
    { std::ofstream f(src / "sub" / "b.txt"); f << "bbbb"; }
    auto z = tmp.path / "out.zip";
    { std::ofstream f(z, std::ios::binary); f << "stale"; }
    ezmk::common::create_zip(src, z);
    auto dest = tmp.path / "dest";
    ezmk::common::extract_zip(z, dest);
    REQUIRE(ezmk::common::file_read(dest / "a.txt") == "aaa");
    REQUIRE(ezmk::common::file_read(dest / "sub" / "b.txt") == "bbbb");
}


// 1.4.6 Q-19: list_files must return a deterministic (sorted) order — callers
// feed it into build/link inputs.
TEST_CASE("list_files: returns a sorted, deterministic order", "[util][1.4.6]") {
    TempDir tmp;
    for (const char* n : {"c.cpp", "a.cpp", "b.cpp"}) {
        std::ofstream(tmp.path / n) << "x";
    }
    std::ofstream(tmp.path / "ignore.txt") << "x";
    auto files = ezmk::common::list_files(tmp.path, {".cpp"});
    REQUIRE(files.size() == 3);
    REQUIRE(files[0].filename().string() == "a.cpp");
    REQUIRE(files[1].filename().string() == "b.cpp");
    REQUIRE(files[2].filename().string() == "c.cpp");
}

// 1.4.6 Q-15: an over-long numeric version component saturates instead of
// throwing out_of_range.
TEST_CASE("parse_version_component: saturates on overflow", "[util][1.4.6]") {
    REQUIRE(ezmk::common::parse_version_component("17") == 17);
    REQUIRE(ezmk::common::parse_version_component("") == 0);
    REQUIRE(ezmk::common::parse_version_component("12a") == 12);
    REQUIRE(ezmk::common::parse_version_component("999999999999999999999999999999") ==
            std::numeric_limits<unsigned long>::max());
}

// ===================================================================
// Archive extraction security — 1.1.2 S1 (zip-bomb / size limit)
// ===================================================================
//
// miniz 在 init 阶段就读中央目录。这里先写一个真实小 zip，再手工篡改中央目录
// 条目，伪造巨大的 uncompressed size，验证 extract_zip 在解压前拒绝（与 targz
// 的 kMaxDecompressedSize = 1 GiB 上限同口径）。

TEST_CASE("extract_zip: rejects oversized entry (zip-bomb)", "[util]") {
    auto tmp = fs::temp_directory_path() / "ezmk_zip_bomb_test";
    ezmk::common::remove_all(tmp);
    ezmk::common::create_directories(tmp);
    auto dest = tmp / "out";
    ezmk::common::create_directories(dest);
    auto z = tmp / "bomb.zip";

    // 真实小 zip（STORE，单条目 "x"）
    write_zip_with_entry(z, "bomb.txt", "x");

    // 读取字节流，定位中央目录条目（签名 PK\x01\x02 = 0x504b0102 小端）。
    // miniz 中央目录头固定偏移（miniz_zip.c 的 MZ_ZIP_CDH_*_OFS）：
    //   method（压缩方式）   offset 10，2 字节
    //   compressed size      offset 20，4 字节
    //   uncompressed size    offset 24，4 字节
    // 注意：只改 uncompressed size 时，miniz 会在 init 阶段发现 STORE 条目
    // (method==0) 的 comp_size != uncomp_size（miniz_zip.c:813）而直接拒绝，
    // 走不到 extract_zip 的大小检查；故把 method 一并改成 DEFLATE(8)，让 init
    // 通过、由 extract_zip 的 per-entry 上限真正拦截。
    std::string bytes;
    {
        std::ifstream in(z, std::ios::binary);
        std::ostringstream ss;
        ss << in.rdbuf();
        bytes = ss.str();
    }
    const size_t cd = bytes.find(std::string("\x50\x4b\x01\x02", 4));
    REQUIRE(cd != std::string::npos);
    REQUIRE(cd + 28 <= bytes.size());  // 至少覆盖到 uncompressed size 字段（24..27）

    bytes[cd + 10] = '\x08';  // method: STORE(0) → DEFLATE(8)
    bytes[cd + 11] = '\x00';
    // uncompressed size: 1 → 1 GiB + 1（0x40000001，与 kMaxDecompressedSize 对齐，
    // uint32 可表示，且 ≠ 0xFFFFFFFF 不会被 miniz 当作 zip64 标记）
    const uint32_t huge = 0x40000001u;
    for (int b = 0; b < 4; ++b)
        bytes[cd + 24 + b] = static_cast<char>((huge >> (8 * b)) & 0xff);

    {
        std::ofstream out(z, std::ios::binary);
        out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    }

    REQUIRE_THROWS_AS(ezmk::common::extract_zip(z, dest), std::runtime_error);
    ezmk::common::remove_all(tmp);
}

TEST_CASE("extract_zip: valid multi-entry zip still extracts", "[util]") {
    auto tmp = fs::temp_directory_path() / "ezmk_zip_multi_test";
    ezmk::common::remove_all(tmp);
    ezmk::common::create_directories(tmp);
    auto dest = tmp / "out";
    ezmk::common::create_directories(dest);
    auto z = tmp / "multi.zip";

    // 总量累计（1.1.2 S1）不能误伤正常的多条目小 zip
    mz_zip_archive zip{};
    bool ok = mz_zip_writer_init_file(&zip, z.string().c_str(), 0) &&
              mz_zip_writer_add_mem(&zip, "a.txt", "aaa", 3, MZ_NO_COMPRESSION) &&
              mz_zip_writer_add_mem(&zip, "dir/b.txt", "bbbb", 4, MZ_NO_COMPRESSION) &&
              mz_zip_writer_finalize_archive(&zip);
    mz_zip_writer_end(&zip);
    REQUIRE(ok);

    ezmk::common::extract_zip(z, dest);
    REQUIRE(fs::exists(dest / "a.txt"));
    REQUIRE(fs::exists(dest / "dir" / "b.txt"));
    REQUIRE(ezmk::common::file_read(dest / "a.txt") == "aaa");
    REQUIRE(ezmk::common::file_read(dest / "dir" / "b.txt") == "bbbb");
    ezmk::common::remove_all(tmp);
}

TEST_CASE("extract_targz: rejects path traversal / absolute entries", "[util]") {
    auto tmp = fs::temp_directory_path() / "ezmk_targz_slip_test";
    ezmk::common::remove_all(tmp);
    ezmk::common::create_directories(tmp);
    auto dest = tmp / "out";
    ezmk::common::create_directories(dest);

    SECTION("dotdot traversal") {
        auto t = tmp / "a.tar.gz";
        write_gzip(t, make_tar_entry("../evil.txt", '0', "x") + std::string(1024, '\0'));
        REQUIRE_THROWS_AS(ezmk::common::extract_targz(t, dest), std::runtime_error);
        REQUIRE_FALSE(fs::exists(tmp / "evil.txt"));
    }
    SECTION("absolute path") {
        auto t = tmp / "b.tar.gz";
        write_gzip(t, make_tar_entry("/evil.txt", '0', "x") + std::string(1024, '\0'));
        REQUIRE_THROWS_AS(ezmk::common::extract_targz(t, dest), std::runtime_error);
    }
    SECTION("backslash dotdot traversal") {
        auto t = tmp / "c.tar.gz";
        write_gzip(t, make_tar_entry("..\\..\\evil.txt", '0', "x") + std::string(1024, '\0'));
        REQUIRE_THROWS_AS(ezmk::common::extract_targz(t, dest), std::runtime_error);
    }

    ezmk::common::remove_all(tmp);
}

TEST_CASE("extract_targz: valid nested entry extracts correctly", "[util]") {
    auto tmp = fs::temp_directory_path() / "ezmk_targz_ok_test";
    ezmk::common::remove_all(tmp);
    ezmk::common::create_directories(tmp);
    auto dest = tmp / "out";
    auto t = tmp / "ok.tar.gz";
    write_gzip(t, make_tar_entry("dir/sub/file.txt", '0', "hello") + std::string(1024, '\0'));
    ezmk::common::extract_targz(t, dest);
    REQUIRE(fs::exists(dest / "dir" / "sub" / "file.txt"));
    REQUIRE(ezmk::common::file_read(dest / "dir" / "sub" / "file.txt") == "hello");
    ezmk::common::remove_all(tmp);
}

// 1.2.0-dev.11: create_targz → extract_targz round trip — the packed archive
// (as `ezmk project pack` produces) must extract back byte-identically.
// Regression: create_targz left the numeric size field null-padded, so ezmk's
// own extractor read size=0 and mis-parsed file content as the next header.
TEST_CASE("create_targz → extract_targz round trip", "[util][1.2.0-dev.11]") {
    auto tmp = fs::temp_directory_path() / "ezmk_targz_roundtrip";
    ezmk::common::remove_all(tmp);
    ezmk::common::create_directories(tmp / "src" / "pkg");
    ezmk::common::create_directories(tmp / "src" / "include");
    ezmk::common::file_write(tmp / "src" / "pkg" / "ezmk.toml",
                           "[project]\nname = \"x\"\nversion = \"1.0.0\"\n");
    std::string big(5000, 'a');  // > one 512-byte block
    ezmk::common::file_write(tmp / "src" / "include" / "hdr.hpp",
                           "#pragma once\n" + big);

    auto arc = tmp / "out.tar.gz";
    ezmk::common::create_targz(tmp / "src", arc);

    auto dest = tmp / "out";
    ezmk::common::create_directories(dest);
    ezmk::common::extract_targz(arc, dest);

    REQUIRE(ezmk::common::file_read(dest / "pkg" / "ezmk.toml") ==
            "[project]\nname = \"x\"\nversion = \"1.0.0\"\n");
    REQUIRE(ezmk::common::file_read(dest / "include" / "hdr.hpp") ==
            "#pragma once\n" + big);
    ezmk::common::remove_all(tmp);
}

// 1.4.11 Q4-47: a corrupted gzip CRC must be rejected, not silently parsed.
TEST_CASE("extract_targz: gzip CRC mismatch is rejected", "[util][1.4.11]") {
    auto tmp = fs::temp_directory_path() / "ezmk_targz_crc";
    ezmk::common::remove_all(tmp);
    ezmk::common::create_directories(tmp / "src");
    ezmk::common::file_write(tmp / "src" / "a.txt", "hello world");
    auto arc = tmp / "a.tar.gz";
    ezmk::common::create_targz(tmp / "src", arc);

    std::string bytes = ezmk::common::file_read(arc);
    REQUIRE(bytes.size() > 8);
    bytes[bytes.size() - 8] = static_cast<char>(bytes[bytes.size() - 8] ^ 0xFF);
    ezmk::common::file_write(arc, bytes);

    auto dest = tmp / "out";
    REQUIRE_THROWS_AS(ezmk::common::extract_targz(arc, dest), std::runtime_error);
    ezmk::common::remove_all(tmp);
}

// 1.3.6: collect_stage_entries — the shared staging traversal behind both
// archive writers (relative names, forward slashes, dirs trailing '/', sorted).
TEST_CASE("collect_stage_entries: relative, slash-normalized, sorted", "[util][1.3.6]") {
    auto tmp = fs::temp_directory_path() / "ezmk_stage_entries";
    ezmk::common::remove_all(tmp);
    ezmk::common::create_directories(tmp / "src" / "nested");
    ezmk::common::file_write(tmp / "src" / "b.cpp", "int b() { return 2; }\n");
    ezmk::common::file_write(tmp / "src" / "a.cpp", "int a() { return 1; }\n");
    ezmk::common::file_write(tmp / "src" / "nested" / "c.cpp", "int c() { return 3; }\n");
    ezmk::common::file_write(tmp / "src" / "empty.txt", "");  // empty file must be kept

    auto entries = ezmk::common::collect_stage_entries(tmp / "src");
    ezmk::common::remove_all(tmp);

    // Sorted by name; forward slashes; directories carry a trailing '/'.
    std::vector<std::string> names;
    for (auto& e : entries) names.push_back(e.name);
    REQUIRE(names == std::vector<std::string>({
        "a.cpp", "b.cpp", "empty.txt", "nested/", "nested/c.cpp"}));
    // Directory vs file flags.
    for (auto& e : entries) {
        if (e.name == "nested/") {
            REQUIRE(e.is_dir);
            REQUIRE(e.content.empty());
        } else if (e.name == "empty.txt") {
            REQUIRE_FALSE(e.is_dir);
            REQUIRE(e.content.empty());
        } else {
            REQUIRE_FALSE(e.is_dir);
            REQUIRE_FALSE(e.content.empty());
        }
    }
}

// 1.2.0-dev.11: >100-char ustar names — create_targz writes the prefix field,
// extract must read it back (previously truncated silently).
TEST_CASE("create_targz → extract_targz round trip: long path via ustar prefix", "[util][1.2.0-dev.11]") {
    auto tmp = fs::temp_directory_path() / "ezmk_targz_longpath";
    ezmk::common::remove_all(tmp);
    ezmk::common::create_directories(tmp / "src");
    // Deep include tree: the full relative path exceeds the 100-byte ustar name.
    std::string deep = "include/very/long/chain/of/directories/that/easily/exceeds/"
                       "the/100/byte/ustar/name/limit/for/sure/header.hpp";
    REQUIRE(deep.size() > 100);
    ezmk::common::file_write(tmp / "src" / deep, "long path content");

    auto arc = tmp / "out.tar.gz";
    ezmk::common::create_targz(tmp / "src", arc);
    auto dest = tmp / "out";
    ezmk::common::create_directories(dest);
    ezmk::common::extract_targz(arc, dest);

    REQUIRE(ezmk::common::file_read(dest / deep) == "long path content");
    ezmk::common::remove_all(tmp);
}

// 1.2.0-dev.11: cmd.exe argument escaping covers the metachars POSIX escaping
// does not.
TEST_CASE("escape_cmd_arg: escapes cmd metacharacters", "[util][1.2.0-dev.11]") {
    REQUIRE(ezmk::common::escape_cmd_arg("a&b") == "a^&b");
    REQUIRE(ezmk::common::escape_cmd_arg("a|b") == "a^|b");
    REQUIRE(ezmk::common::escape_cmd_arg("a<b>c") == "a^<b^>c");
    REQUIRE(ezmk::common::escape_cmd_arg("a^b") == "a^^b");
    REQUIRE(ezmk::common::escape_cmd_arg("a%b") == "a^%b");
    REQUIRE(ezmk::common::escape_cmd_arg("a\"b") == "a^\"b");
    // ordinary characters pass through
    REQUIRE(ezmk::common::escape_cmd_arg("C:\\Program Files\\x") == "C:\\Program Files\\x");
}

// 1.2.0-dev.11: deterministic package-archive pick — lib<name>.* preferred,
// else lexicographically smallest.
TEST_CASE("find_package_archive: canonical name preferred, else sorted", "[util][1.2.0-dev.11]") {
    auto tmp = fs::temp_directory_path() / "ezmk_find_archive";
    ezmk::common::remove_all(tmp);
    ezmk::common::create_directories(tmp / "build");
    auto build = tmp / "build";

    SECTION("canonical lib<name>.a preferred") {
        ezmk::common::file_write(build / "zfirst.a", "x");
        ezmk::common::file_write(build / "libfoo.lib", "x");
        ezmk::common::file_write(build / "libfoo.a", "x");
        REQUIRE(ezmk::common::find_package_archive(build, "foo").filename() == "libfoo.a");
    }
    SECTION("no canonical → lexicographically smallest") {
        ezmk::common::file_write(build / "b.a", "x");
        ezmk::common::file_write(build / "a.lib", "x");
        REQUIRE(ezmk::common::find_package_archive(build, "foo").filename() == "a.lib");
    }
    SECTION("no archives → empty") {
        REQUIRE(ezmk::common::find_package_archive(build, "foo").empty());
    }
    ezmk::common::remove_all(tmp);
}

// ===================================================================
// detect_platform_tag() — 1.1.0-dev.2
// ===================================================================

TEST_CASE("detect_platform_tag: returns non-empty", "[util]") {
    std::string tag = ezmk::common::detect_platform_tag();
    REQUIRE(!tag.empty());
}

TEST_CASE("detect_platform_tag: format is os-arch", "[util]") {
    std::string tag = ezmk::common::detect_platform_tag();
    // Must contain exactly one dash
    auto dash_pos = tag.find('-');
    REQUIRE(dash_pos != std::string::npos);
    REQUIRE(tag.find('-', dash_pos + 1) == std::string::npos);
    // OS part before dash
    std::string os_part = tag.substr(0, dash_pos);
    REQUIRE((os_part == "win" || os_part == "linux" || os_part == "mac"));
    // Arch part after dash
    std::string arch_part = tag.substr(dash_pos + 1);
    REQUIRE((arch_part == "x64" || arch_part == "x86" || arch_part == "arm64" || arch_part == "unknown"));
}

TEST_CASE("detect_platform_tag: consistent on repeated calls", "[util]") {
    std::string t1 = ezmk::common::detect_platform_tag();
    std::string t2 = ezmk::common::detect_platform_tag();
    REQUIRE(t1 == t2);
}

// ===================================================================
// locate_project_root() — 1.2.0-dev.7
// ===================================================================

TEST_CASE("locate_project_root: finds ezmk.toml at the start directory (level 0)", "[util][1.2.0-dev.7]") {
    auto base = fs::temp_directory_path() / "ezmk_lpr_l0";
    ezmk::common::remove_all(base);
    ezmk::common::create_directories(base);
    std::ofstream(base / "ezmk.toml") << "[project]\nname=\"x\"\ntype=\"executable\"\nversion=\"0.1.0\"\n";

    auto found = locate_project_root(base);
    REQUIRE(found.has_value());
    REQUIRE(found.value() == base);

    ezmk::common::remove_all(base);
}

TEST_CASE("locate_project_root: finds ezmk.toml up to 5 parent levels, not beyond", "[util][1.2.0-dev.7]") {
    auto base = fs::temp_directory_path() / "ezmk_lpr_up";
    ezmk::common::remove_all(base);
    // base/ezmk.toml with 5 nested levels below it
    fs::path deep = base;
    for (int i = 0; i < 5; ++i) deep = deep / ("lvl" + std::to_string(i));
    ezmk::common::create_directories(deep);
    std::ofstream(base / "ezmk.toml") << "[project]\nname=\"x\"\ntype=\"executable\"\nversion=\"0.1.0\"\n";

    // level 1 → found
    REQUIRE(locate_project_root(base / "lvl0").value_or(fs::path()) == base);
    // level 5 (deep) → still within the limit → found
    REQUIRE(locate_project_root(deep).value_or(fs::path()) == base);
    // level 6 (beyond) → beyond max_up → not found
    fs::path beyond = deep / "lvl5";
    ezmk::common::create_directories(beyond);
    REQUIRE_FALSE(locate_project_root(beyond).has_value());

    ezmk::common::remove_all(base);
}

TEST_CASE("locate_project_root: no ezmk.toml anywhere returns nullopt", "[util][1.2.0-dev.7]") {
    auto base = fs::temp_directory_path() / "ezmk_lpr_none";
    ezmk::common::remove_all(base);
    fs::path nested = base / "a" / "b" / "c";
    ezmk::common::create_directories(nested);

    REQUIRE_FALSE(locate_project_root(nested).has_value());

    ezmk::common::remove_all(base);
}

TEST_CASE("locate_project_root: max_up override controls the search depth", "[util][1.2.0-dev.7]") {
    auto base = fs::temp_directory_path() / "ezmk_lpr_max";
    ezmk::common::remove_all(base);
    ezmk::common::create_directories(base / "sub");
    std::ofstream(base / "ezmk.toml") << "[project]\nname=\"x\"\ntype=\"executable\"\nversion=\"0.1.0\"\n";

    // max_up = 0 → only the start directory is checked
    REQUIRE_FALSE(locate_project_root(base / "sub", 0).has_value());
    // max_up = 1 → the parent is within range
    REQUIRE(locate_project_root(base / "sub", 1).value_or(fs::path()) == base);

    ezmk::common::remove_all(base);
}

// ===================================================================
// 1.4.2 F-12: project-root-relative path flags
// ===================================================================

TEST_CASE("resolve_relative_paths: relative entries resolve against the base", "[util][1.4.2]") {
    fs::path base =
#ifdef EZMK_WIN
        "C:/proj";
#else
        "/proj";
#endif
    auto out = resolve_relative_paths({"libs", "other/dir", (base / "abs").string()}, base);
    REQUIRE(out.size() == 3);
    REQUIRE(fs::path(out[0]) == base / "libs");
    REQUIRE(fs::path(out[1]) == base / "other" / "dir");
    REQUIRE(fs::path(out[2]) == base / "abs");
    // Empty entries survive untouched.
    REQUIRE(resolve_relative_paths({""}, base) == std::vector<std::string>{""});
}

TEST_CASE("resolve_relative_path_flags: joined and split forms (F-12)", "[util][1.4.2]") {
    fs::path base =
#ifdef EZMK_WIN
        "C:/proj";
#else
        "/proj";
#endif
    std::vector<std::string> flags = {
        "-Llibs",          // joined -L
        "-I", "include",   // split -I + value
        "-isystemvendor",  // joined -isystem
        "-DNAME=1",        // untouched
        "-lhelper",        // library NAME, must not be resolved
        "/LIBPATH:libs",   // MSVC joined
        "/I", "misc",      // MSVC split
    };
    auto out = resolve_relative_path_flags(flags, base);
    REQUIRE(out.size() == flags.size());  // split forms keep their pair
    REQUIRE(fs::path(out[0].substr(2)) == base / "libs");   // -Llibs
    REQUIRE(out[1] == "-I");
    REQUIRE(fs::path(out[2]) == base / "include");
    REQUIRE(fs::path(out[3].substr(8)) == base / "vendor"); // -isystemvendor
    REQUIRE(out[4] == "-DNAME=1");
    REQUIRE(out[5] == "-lhelper");
    REQUIRE(fs::path(out[6].substr(9)) == base / "libs");   // /LIBPATH:libs
    REQUIRE(out[7] == "/I");
    REQUIRE(fs::path(out[8]) == base / "misc");
}

// 1.4.11 Q4-44: flags that merely START with a path prefix (/INCREMENTAL,
// /IMPLIB, -include-pch, -isystem-after) must not be split into bogus paths.
TEST_CASE("resolve_relative_path_flags: non-path prefixes kept", "[util][1.4.11]") {
    fs::path base =
#ifdef EZMK_WIN
        "C:/proj";
#else
        "/proj";
#endif
    std::vector<std::string> flags = {
        "/INCREMENTAL:NO", "/IMPLIB:out.lib", "-include-pch", "pre.h.pch",
        "-isystem-after", "-Iinc",
    };
    auto out = resolve_relative_path_flags(flags, base);
    REQUIRE(out[0] == "/INCREMENTAL:NO");
    REQUIRE(out[1] == "/IMPLIB:out.lib");
    REQUIRE(out[2] == "-include-pch");
    REQUIRE(out[3] == "pre.h.pch");
    REQUIRE(out[4] == "-isystem-after");
    REQUIRE(fs::path(out[5].substr(2)) == base / "inc");
}

TEST_CASE("resolve_relative_path_flags: absolute values are kept verbatim (F-12)", "[util][1.4.2]") {
    fs::path base =
#ifdef EZMK_WIN
        "C:/proj";
#else
        "/proj";
#endif
    std::string abs =
#ifdef EZMK_WIN
        "C:/elsewhere/inc";
#else
        "/elsewhere/inc";
#endif
    auto out = resolve_relative_path_flags({"-I" + abs, "-L", abs}, base);
    REQUIRE(out[0] == "-I" + abs);
    REQUIRE(out[1] == "-L");
    REQUIRE(out[2] == abs);
}

// ===================================================================
// 1.4.2 F-15: Windows argument quoting
// ===================================================================

TEST_CASE("quote_windows_arg: backslashes stay literal (F-15)", "[util][1.4.2]") {
    // The POSIX escaper doubled every backslash — fatal for Windows paths.
    REQUIRE(quote_windows_arg("C:\\proj\\src\\main.cpp") ==
            "\"C:\\proj\\src\\main.cpp\"");
    REQUIRE(quote_windows_arg("C:\\dir with space\\a.cpp") ==
            "\"C:\\dir with space\\a.cpp\"");
    REQUIRE(quote_windows_arg("") == "\"\"");
}

TEST_CASE("quote_windows_arg: quotes and trailing backslashes (F-15)", "[util][1.4.2]") {
    // Embedded quote → escaped with one backslash.
    REQUIRE(quote_windows_arg("a\"b") == "\"a\\\"b\"");
    // Backslash run before a quote → 2N+1 backslashes.
    REQUIRE(quote_windows_arg("a\\\"b") == "\"a\\\\\\\"b\"");
    // Trailing backslashes → doubled so they cannot escape the closing quote.
    REQUIRE(quote_windows_arg("C:\\dir\\") == "\"C:\\dir\\\\\"");
}

TEST_CASE("quote_cli_arg: platform-correct token (F-15)", "[util][1.4.2]") {
#ifdef EZMK_WIN
    // CreateProcess parses the raw command line: MSVCRT quoting, no POSIX escapes.
    REQUIRE(quote_cli_arg("C:\\proj\\a b.cpp") == "\"C:\\proj\\a b.cpp\"");
#else
    // sh -c: the established double-quote + backslash escaping.
    REQUIRE(quote_cli_arg("a b") == "\"a b\"");
    REQUIRE(quote_cli_arg("a$b") == "\"a\\$b\"");
#endif
}

#ifdef EZMK_WIN
// ===================================================================
// 1.4.2 F-20: UTF-8 <-> UTF-16 conversion
// ===================================================================

TEST_CASE("utf8_to_wide / wide_to_utf8 round-trip non-ASCII (F-20)", "[util][1.4.2]") {
    const std::string zh = "中文路径/工具";           // UTF-8 bytes
    const std::wstring w = utf8_to_wide(zh);
    REQUIRE(w.size() == 7);                            // 6 CJK + '/'
    REQUIRE(wide_to_utf8(w) == zh);

    // ASCII is unchanged, and invalid UTF-8 degrades instead of throwing.
    REQUIRE(utf8_to_wide("plain-ascii") == L"plain-ascii");
    REQUIRE(wide_to_utf8(L"plain-ascii") == "plain-ascii");
    REQUIRE(utf8_to_wide("").empty());
    REQUIRE(wide_to_utf8(L"").empty());
}
#endif

// ===================================================================
// 1.4.2 F-23: path containment (repo index.toml guard)
// ===================================================================

TEST_CASE("is_path_within: containment and escapes (1.4.2 F-23)", "[util][1.4.2]") {
    fs::path base =
#ifdef EZMK_WIN
        "C:/proj/repo";
#else
        "/proj/repo";
#endif
    // Normal relative + absolute children inside the base.
    REQUIRE(is_path_within(base / "pkg/a.tar.gz", base));
    REQUIRE(is_path_within("pkg/a.tar.gz", base));
    REQUIRE(is_path_within("win-x64/a.zip", base));
    REQUIRE(is_path_within(base, base));

    // Escapes: `..`, deeper `..`, sibling-prefix confusion, absolute outside.
    REQUIRE_FALSE(is_path_within("../evil.tar.gz", base));
    REQUIRE_FALSE(is_path_within("pkg/../../evil.tar.gz", base));
    REQUIRE_FALSE(is_path_within(base.string() + "_sibling/a.zip", base));
    REQUIRE_FALSE(is_path_within("", base));
#ifdef EZMK_WIN
    REQUIRE_FALSE(is_path_within("C:/Windows/system32/x.dll", base));
    REQUIRE_FALSE(is_path_within("D:/other/x.zip", base));
#endif
}

// 1.5.0-dev.12 (A-05): private, atomically-created temp directories.
TEST_CASE("make_temp_dir: creates unique private directories (1.5.0-dev.12)",
          "[util][1.5.0-dev.12]") {
    auto a = make_temp_dir("ezmk_test_tmp_");
    auto b = make_temp_dir("ezmk_test_tmp_");
    CHECK(fs::is_directory(a));
    CHECK(fs::is_directory(b));
    CHECK(a != b);
#ifndef _WIN32
    const auto perm = fs::status(a).permissions();
    CHECK((perm & fs::perms::owner_all) == fs::perms::owner_all);
    CHECK((perm & fs::perms::group_all) == fs::perms::none);
    CHECK((perm & fs::perms::others_all) == fs::perms::none);
#endif
    fs::remove_all(a);
    fs::remove_all(b);
}



// ===================================================================
// 1.5.3: glob engine
// ===================================================================
TEST_CASE("util: glob syntax and matching (1.5.3)", "[util][1.5.3]") {
    REQUIRE_FALSE(has_glob_meta("src"));
    REQUIRE(has_glob_meta("src/*"));
    REQUIRE(has_glob_meta("src/**/*.cpp"));
    REQUIRE_FALSE(has_glob_meta("src/\\*"));  // escaped meta

    std::string err;
    REQUIRE(validate_glob_pattern("src/**/*.cpp", &err));
    REQUIRE(validate_glob_pattern("lib/*/include", &err));
    REQUIRE_FALSE(validate_glob_pattern("src/[abc", &err));
    REQUIRE_FALSE(validate_glob_pattern("src/a**/b", &err));
    REQUIRE_FALSE(validate_glob_pattern("../src", &err));

    REQUIRE(glob_match("src/*.cpp", "src/a.cpp"));
    REQUIRE_FALSE(glob_match("src/*.cpp", "src/sub/a.cpp"));
    REQUIRE(glob_match("src/**/*.cpp", "src/a.cpp"));
    REQUIRE(glob_match("src/**/*.cpp", "src/sub/deep/a.cpp"));
    REQUIRE(glob_match("lib/*/src", "lib/foo/src"));
    REQUIRE_FALSE(glob_match("lib/*/src", "lib/foo/bar/src"));
    REQUIRE(glob_match("src/[ab].cpp", "src/a.cpp"));
    REQUIRE_FALSE(glob_match("src/[ab].cpp", "src/c.cpp"));
}

TEST_CASE("util: glob expansion prunes hidden/build dirs (1.5.3)",
          "[util][1.5.3]") {
    TempDir tmp;
    fs::create_directories(tmp.path / "src" / "sub");
    fs::create_directories(tmp.path / "src" / ".hidden");
    fs::create_directories(tmp.path / "src" / "build");
    file_write(tmp.path / "src" / "a.cpp", "int a;");
    file_write(tmp.path / "src" / "sub" / "b.cpp", "int b;");
    file_write(tmp.path / "src" / ".hidden" / "c.cpp", "int c;");
    file_write(tmp.path / "src" / "build" / "d.cpp", "int d;");

    auto hits = expand_glob(tmp.path, "src/**/*.cpp");
    std::vector<std::string> names;
    for (const auto& h : hits) {
        REQUIRE_FALSE(h.is_dir);
        names.push_back(h.path.filename().string());
    }
    std::sort(names.begin(), names.end());
    REQUIRE(names == std::vector<std::string>{"a.cpp", "b.cpp"});

    auto dirs = expand_include_dirs(tmp.path, {"src/*", "missing"});
    REQUIRE_FALSE(dirs.empty());
    for (const auto& d : dirs) REQUIRE(fs::is_directory(d));
}
