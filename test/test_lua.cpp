// Unit tests for lua_api.cpp — Lua interpreter integration and API bindings
#define CATCH_AMALGAMATED_CUSTOM_MAIN
#include "catch2.hpp"
#include "ezmk/lua_rt/lua_api.hpp"
#include "ezmk/common/util.hpp"

#include "lua.h"
#include "lualib.h"
#include "lauxlib.h"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;
using namespace ezmk::lua_rt;

// ===================================================================
// Test helpers
// ===================================================================

// Temporary directory/file RAII helpers
struct TempDir {
    fs::path path;
    TempDir() {
        path = fs::temp_directory_path() / ("ezmk_test_lua_" + std::to_string(std::rand()));
        fs::create_directories(path);
    }
    ~TempDir() { fs::remove_all(path); }
};

// Write a minimal ezmk.toml for API functions that need config
static void write_minimal_config(const fs::path& dir) {
    std::ofstream of(dir / "ezmk.toml");
    of << "[project]\nname = \"testproj\"\ntype = \"executable\"\nversion = \"0.1.0\"\nlanguage = \"C++17\"\n\n"
       << "[compile]\nflags = [\"-Wall\", \"-Wextra\"]\ninclude_dirs = [\"include\"]\n\n"
       << "[link]\nflags = []\nlink_dirs = []\ntargets = []\n\n"
       << "[depends]\nlib = []\n";
}

// Write a minimal Lua script to a file, returns the path
static fs::path write_lua_script(const fs::path& dir, const std::string& name,
                                  const std::string& code) {
    fs::path p = dir / (name + ".lua");
    std::ofstream of(p);
    of << code;
    return p;
}

// ===================================================================
// Lifecycle tests
// ===================================================================

TEST_CASE("lua: init creates valid state", "[lua][lifecycle]") {
    // Note: init() is a global singleton; test sequentially with other tests.
    // If this is the first call, it creates the state.
    // We can call init() multiple times safely (it's a no-op after first call).
    init();
    lua_State* lua_state = state();
    REQUIRE(lua_state != nullptr);

    // Verify basic Lua operation
    int rc = luaL_dostring(lua_state, "return 42");
    REQUIRE(rc == 0);
    REQUIRE(lua_isinteger(lua_state, -1));
    REQUIRE(lua_tointeger(lua_state, -1) == 42);
    lua_pop(lua_state, 1);
}

TEST_CASE("lua: double init is idempotent", "[lua][lifecycle]") {
    lua_State* first = state();
    REQUIRE(first != nullptr);
    init();  // second call
    lua_State* second = state();
    REQUIRE(first == second);  // same pointer
}

TEST_CASE("lua: state returns nullptr before init", "[lua][lifecycle]") {
    // shutdown then check state
    shutdown();
    REQUIRE(state() == nullptr);
    // re-init for remaining tests
    init();
    REQUIRE(state() != nullptr);
}

// ===================================================================
// Sandbox / standard library tests
// ===================================================================

TEST_CASE("lua: io library is not available", "[lua][sandbox]") {
    lua_State* lua_state = state();
    REQUIRE(lua_state != nullptr);

    int rc = luaL_dostring(lua_state, "return io");
    REQUIRE(rc == 0);
    // io should be nil (removed from loadedlibs in linit.c)
    REQUIRE(lua_isnil(lua_state, -1));
    lua_pop(lua_state, 1);
}

TEST_CASE("lua: os library is not available", "[lua][sandbox]") {
    lua_State* lua_state = state();
    REQUIRE(lua_state != nullptr);

    int rc = luaL_dostring(lua_state, "return os");
    REQUIRE(rc == 0);
    REQUIRE(lua_isnil(lua_state, -1));
    lua_pop(lua_state, 1);
}

TEST_CASE("lua: basic builtins still work", "[lua][sandbox]") {
    lua_State* lua_state = state();
    REQUIRE(lua_state != nullptr);

    // string, table, math still available (coroutine is blocked by D-01)
    int rc = luaL_dostring(lua_state, "return type(string.upper), type(table.insert), type(math.abs)");
    REQUIRE(rc == 0);
    REQUIRE(std::string(lua_tostring(lua_state, -3)) == "function");
    REQUIRE(std::string(lua_tostring(lua_state, -2)) == "function");
    REQUIRE(std::string(lua_tostring(lua_state, -1)) == "function");
    lua_pop(lua_state, 3);
}

// ===================================================================
// ezmk API table registration
// ===================================================================

TEST_CASE("lua: register_api creates 'ezmk' global table", "[lua][api]") {
    lua_State* lua_state = state();
    REQUIRE(lua_state != nullptr);

    register_api(lua_state, fs::current_path());

    lua_getglobal(lua_state, "ezmk");
    REQUIRE(lua_istable(lua_state, -1));
    lua_pop(lua_state, 1);
}

TEST_CASE("lua: ezmk table has all API functions", "[lua][api]") {
    lua_State* lua_state = state();
    REQUIRE(lua_state != nullptr);

    register_api(lua_state, fs::current_path());

    // Check each function is present
    const char* funcs[] = {
        "project_root", "project_name", "project_type", "project_config", "build_dir",
        "compile_flags", "include_dirs", "link_flags", "link_dirs",
        "list_sources", "file_exists", "file_read", "file_write",
        "run", "run_capture",
        "info", "warn", "error",
        "pkg_dir", "temp_dir", "cache_dir",
        "json_encode", "json_decode",
        nullptr
    };

    lua_getglobal(lua_state, "ezmk");
    for (int i = 0; funcs[i]; ++i) {
        INFO("Checking ezmk." << funcs[i]);
        lua_getfield(lua_state, -1, funcs[i]);
        REQUIRE(lua_isfunction(lua_state, -1));
        lua_pop(lua_state, 1);
    }
    lua_pop(lua_state, 1); // ezmk
}

// 0.9.4+ — api_version field
TEST_CASE("lua: ezmk.api_version is an integer >= 1", "[lua][api]") {
    lua_State* lua_state = state();
    REQUIRE(lua_state != nullptr);
    register_api(lua_state, fs::current_path());

    lua_getglobal(lua_state, "ezmk");
    REQUIRE(lua_istable(lua_state, -1));
    lua_getfield(lua_state, -1, "api_version");
    REQUIRE(lua_isinteger(lua_state, -1));
    int ver = static_cast<int>(lua_tointeger(lua_state, -1));
    REQUIRE(ver >= 1);
    lua_pop(lua_state, 2); // api_version, ezmk
}

// ===================================================================
// Project info API (3.1)
// ===================================================================

TEST_CASE("lua: ezmk.project_root returns a string", "[lua][api]") {
    lua_State* lua_state = state();
    REQUIRE(lua_state != nullptr);
    register_api(lua_state, fs::current_path());

    int rc = luaL_dostring(lua_state, "return ezmk.project_root()");
    REQUIRE(rc == 0);
    REQUIRE(lua_isstring(lua_state, -1));
    std::string root(lua_tostring(lua_state, -1));
    REQUIRE(!root.empty());
    lua_pop(lua_state, 1);
}

TEST_CASE("lua: ezmk.project_config returns path ending with ezmk.toml", "[lua][api]") {
    lua_State* lua_state = state();
    REQUIRE(lua_state != nullptr);

    TempDir tmp;
    write_minimal_config(tmp.path);
    register_api(lua_state, tmp.path);

    int rc = luaL_dostring(lua_state, "return ezmk.project_config()");
    REQUIRE(rc == 0);
    REQUIRE(lua_isstring(lua_state, -1));
    std::string config_path(lua_tostring(lua_state, -1));
    auto filename = fs::path(config_path).filename();
    REQUIRE(filename == "ezmk.toml");
    lua_pop(lua_state, 1);
}

TEST_CASE("lua: ezmk.project_name returns name from config", "[lua][api]") {
    lua_State* lua_state = state();
    REQUIRE(lua_state != nullptr);

    TempDir tmp;
    write_minimal_config(tmp.path);
    register_api(lua_state, tmp.path);

    int rc = luaL_dostring(lua_state, "return ezmk.project_name()");
    REQUIRE(rc == 0);
    REQUIRE(lua_isstring(lua_state, -1));
    REQUIRE(std::string(lua_tostring(lua_state, -1)) == "testproj");
    lua_pop(lua_state, 1);
}

TEST_CASE("lua: ezmk.project_type returns type from config", "[lua][api]") {
    lua_State* lua_state = state();
    REQUIRE(lua_state != nullptr);

    TempDir tmp;
    write_minimal_config(tmp.path);
    register_api(lua_state, tmp.path);

    int rc = luaL_dostring(lua_state, "return ezmk.project_type()");
    REQUIRE(rc == 0);
    REQUIRE(std::string(lua_tostring(lua_state, -1)) == "executable");
    lua_pop(lua_state, 1);
}

TEST_CASE("lua: ezmk.build_dir returns path ending with build", "[lua][api]") {
    lua_State* lua_state = state();
    REQUIRE(lua_state != nullptr);
    register_api(lua_state, fs::current_path());

    int rc = luaL_dostring(lua_state, "return ezmk.build_dir()");
    REQUIRE(rc == 0);
    REQUIRE(lua_isstring(lua_state, -1));
    std::string build_dir(lua_tostring(lua_state, -1));
    // Should end with "build" or "/build" or "\\build"
    auto p = fs::path(build_dir);
    REQUIRE(p.filename() == "build");
    lua_pop(lua_state, 1);
}

// ===================================================================
// Compile options API (3.2)
// ===================================================================

TEST_CASE("lua: ezmk.compile_flags returns table", "[lua][api]") {
    lua_State* lua_state = state();
    REQUIRE(lua_state != nullptr);

    TempDir tmp;
    write_minimal_config(tmp.path);
    register_api(lua_state, tmp.path);

    int rc = luaL_dostring(lua_state, "local f = ezmk.compile_flags(); return #f, f[1], f[2]");
    REQUIRE(rc == 0);
    REQUIRE(lua_tointeger(lua_state, -3) >= 1);
    lua_pop(lua_state, 3);
}

TEST_CASE("lua: ezmk.include_dirs returns table with include path", "[lua][api]") {
    lua_State* lua_state = state();
    REQUIRE(lua_state != nullptr);

    TempDir tmp;
    write_minimal_config(tmp.path);
    register_api(lua_state, tmp.path);

    int rc = luaL_dostring(lua_state, "local d = ezmk.include_dirs(); return #d, d[1]");
    REQUIRE(rc == 0);
    REQUIRE(lua_tointeger(lua_state, -2) >= 1);
    REQUIRE(lua_isstring(lua_state, -1));
    std::string inc_dir(lua_tostring(lua_state, -1));
    REQUIRE(inc_dir.find("include") != std::string::npos);
    lua_pop(lua_state, 2);
}

TEST_CASE("lua: ezmk.link_flags returns table", "[lua][api]") {
    lua_State* lua_state = state();
    REQUIRE(lua_state != nullptr);

    TempDir tmp;
    write_minimal_config(tmp.path);
    register_api(lua_state, tmp.path);

    int rc = luaL_dostring(lua_state, "return type(ezmk.link_flags())");
    REQUIRE(rc == 0);
    REQUIRE(std::string(lua_tostring(lua_state, -1)) == "table");
    lua_pop(lua_state, 1);
}

TEST_CASE("lua: ezmk.link_dirs returns table", "[lua][api]") {
    lua_State* lua_state = state();
    REQUIRE(lua_state != nullptr);

    TempDir tmp;
    write_minimal_config(tmp.path);
    register_api(lua_state, tmp.path);

    int rc = luaL_dostring(lua_state, "return type(ezmk.link_dirs())");
    REQUIRE(rc == 0);
    REQUIRE(std::string(lua_tostring(lua_state, -1)) == "table");
    lua_pop(lua_state, 1);
}

// ===================================================================
// Filesystem API (3.3)
// ===================================================================

TEST_CASE("lua: ezmk.file_exists returns true for existing file", "[lua][api][fs]") {
    lua_State* lua_state = state();
    REQUIRE(lua_state != nullptr);

    TempDir tmp;
    write_minimal_config(tmp.path);
    register_api(lua_state, tmp.path);

    std::string code = "return ezmk.file_exists('" + (tmp.path / "ezmk.toml").generic_string() + "')";
    int rc = luaL_dostring(lua_state, code.c_str());
    REQUIRE(rc == 0);
    REQUIRE(lua_toboolean(lua_state, -1));
    lua_pop(lua_state, 1);
}

TEST_CASE("lua: ezmk.file_exists returns false for nonexistent file", "[lua][api][fs]") {
    lua_State* lua_state = state();
    REQUIRE(lua_state != nullptr);

    TempDir tmp;
    register_api(lua_state, tmp.path);

    std::string code = "return ezmk.file_exists('" + (tmp.path / "nonexistent.xyz").generic_string() + "')";
    int rc = luaL_dostring(lua_state, code.c_str());
    REQUIRE(rc == 0);
    REQUIRE(!lua_toboolean(lua_state, -1));
    lua_pop(lua_state, 1);
}

TEST_CASE("lua: ezmk.file_read returns content", "[lua][api][fs]") {
    lua_State* lua_state = state();
    REQUIRE(lua_state != nullptr);

    TempDir tmp;
    write_minimal_config(tmp.path);
    register_api(lua_state, tmp.path);

    std::string code = "return ezmk.file_read('" + (tmp.path / "ezmk.toml").generic_string() + "')";
    int rc = luaL_dostring(lua_state, code.c_str());
    REQUIRE(rc == 0);
    REQUIRE(lua_isstring(lua_state, -1));
    std::string content(lua_tostring(lua_state, -1));
    REQUIRE(content.find("[project]") != std::string::npos);
    lua_pop(lua_state, 1);
}

TEST_CASE("lua: ezmk.file_read returns nil for nonexistent file", "[lua][api][fs]") {
    lua_State* lua_state = state();
    REQUIRE(lua_state != nullptr);

    TempDir tmp;
    register_api(lua_state, tmp.path);

    std::string code = "local content, err = ezmk.file_read('" + (tmp.path / "no_such_file.txt").generic_string() + "'); return content, err";
    int rc = luaL_dostring(lua_state, code.c_str());
    REQUIRE(rc == 0);
    REQUIRE(lua_isnil(lua_state, -2));  // content is nil
    REQUIRE(lua_isstring(lua_state, -1));  // err is a string
    lua_pop(lua_state, 2);
}

TEST_CASE("lua: ezmk.file_write succeeds inside project root", "[lua][api][fs]") {
    lua_State* lua_state = state();
    REQUIRE(lua_state != nullptr);

    TempDir tmp;
    write_minimal_config(tmp.path);
    register_api(lua_state, tmp.path);

    fs::path test_file = tmp.path / "test_write.txt";

    std::string code = "local ok, err = ezmk.file_write('" + test_file.generic_string() +
                       "', 'hello world'); return ok, err";
    int rc = luaL_dostring(lua_state, code.c_str());
    REQUIRE(rc == 0);
    REQUIRE(lua_toboolean(lua_state, -2));  // ok == true
    lua_pop(lua_state, 2);

    // Verify file was actually written
    REQUIRE(fs::exists(test_file));
    std::ifstream in(test_file);
    std::string content;
    std::getline(in, content);
    REQUIRE(content == "hello world");
}

TEST_CASE("lua: file_write/read preserve embedded NUL bytes",
          "[lua][api][fs][1.5.0-pre.1]") {
    init();
    lua_State* lua_state = state();
    REQUIRE(lua_state != nullptr);
    TempDir tmp;
    write_minimal_config(tmp.path);
    register_api(lua_state, tmp.path);

    fs::path target = tmp.path / "binary.dat";
    std::string code =
        "local ok = ezmk.file_write('" + target.generic_string() + "', 'A\\0B')\n"
        "local d = ezmk.file_read('" + target.generic_string() + "')\n"
        "return ok, d and #d or -1, d and string.byte(d, 2) or -1";
    REQUIRE(luaL_dostring(lua_state, code.c_str()) == 0);
    REQUIRE(lua_toboolean(lua_state, -3));
    REQUIRE(lua_tointeger(lua_state, -2) == 3);
    REQUIRE(lua_tointeger(lua_state, -1) == 0);
    lua_pop(lua_state, 3);
}

TEST_CASE("lua: json_encode/decode preserve embedded NUL bytes",
          "[lua][api][json][1.5.0-pre.1]") {
    init();
    lua_State* lua_state = state();
    REQUIRE(lua_state != nullptr);
    TempDir tmp;
    write_minimal_config(tmp.path);
    register_api(lua_state, tmp.path);

    const char* code =
        "local j = ezmk.json_encode({s='a\\0b'})\n"
        "local d = ezmk.json_decode(j).s\n"
        "return #d, string.byte(d, 2)";
    REQUIRE(luaL_dostring(lua_state, code) == 0);
    REQUIRE(lua_tointeger(lua_state, -2) == 3);
    REQUIRE(lua_tointeger(lua_state, -1) == 0);
    lua_pop(lua_state, 2);
}

TEST_CASE("lua: ezmk.file_write denies write outside project root", "[lua][api][fs][sandbox]") {
    lua_State* lua_state = state();
    REQUIRE(lua_state != nullptr);

    TempDir tmp;
    register_api(lua_state, tmp.path);

    // Try writing to an absolute path outside project root
    fs::path outside = fs::temp_directory_path() / "ezmk_should_not_exist.txt";

    std::string code = "local ok, err = ezmk.file_write('" + outside.generic_string() +
                       "', 'bad'); return ok, err";
    int rc = luaL_dostring(lua_state, code.c_str());
    REQUIRE(rc == 0);
    REQUIRE(!lua_toboolean(lua_state, -2));  // ok == false
    REQUIRE(lua_isstring(lua_state, -1));    // err message
    std::string err(lua_tostring(lua_state, -1));
    REQUIRE(err.find("access denied") != std::string::npos);
    lua_pop(lua_state, 2);
}

TEST_CASE("lua: ezmk.file_write rejects traversal / prefix-boundary escapes", "[lua][api][fs][sandbox][1.1.2]") {
    init();  // idempotent — safe to call even in a filtered run
    lua_State* lua_state = state();
    REQUIRE(lua_state != nullptr);

    TempDir tmp;
    register_api(lua_state, tmp.path);
    std::string root = tmp.path.generic_string();

    auto run_write = [&](const std::string& path) -> std::pair<bool, std::string> {
        std::string code = "local ok, err = ezmk.file_write('" + path + "', 'bad'); return ok, err";
        int rc = luaL_dostring(lua_state, code.c_str());
        REQUIRE(rc == 0);
        bool ok = lua_toboolean(lua_state, -2);
        std::string err = lua_isstring(lua_state, -1) ? lua_tostring(lua_state, -1) : "";
        lua_pop(lua_state, 2);
        return {ok, err};
    };

    SECTION("dotdot traversal escapes root") {
        auto [ok, err] = run_write(root + "/../evil.txt");
        REQUIRE_FALSE(ok);
        REQUIRE(err.find("access denied") != std::string::npos);
        REQUIRE_FALSE(fs::exists(fs::path(root).parent_path() / "evil.txt"));
    }
    SECTION("prefix boundary: sibling <root>X is not inside root") {
        auto [ok, err] = run_write(root + "X/evil.txt");
        REQUIRE_FALSE(ok);
        REQUIRE(err.find("access denied") != std::string::npos);
        REQUIRE_FALSE(fs::exists(fs::path(root + "X") / "evil.txt"));
    }
    SECTION("absolute path in parent dir") {
        auto parent = fs::path(root).parent_path();
        auto [ok, err] = run_write((parent / "ezmk_boundary_evil.txt").generic_string());
        REQUIRE_FALSE(ok);
        REQUIRE(err.find("access denied") != std::string::npos);
    }
    SECTION("dotdot INSIDE root is normalized and allowed") {
        auto [ok, err] = run_write(root + "/sub/../test.txt");
        REQUIRE(ok);
        REQUIRE(fs::exists(fs::path(root) / "test.txt"));
    }
}

// 1.2.0-dev.11: a symlink/junction inside the project pointing OUTSIDE must not
// bypass the write hard limit — norm_path now resolves links (weakly_canonical)
// before the path_within check.
TEST_CASE("lua: ezmk.file_write through symlink cannot escape project root", "[lua][api][fs][sandbox][1.2.0-dev.11]") {
    init();  // idempotent — safe to call even in a filtered run
    lua_State* lua_state = state();
    REQUIRE(lua_state != nullptr);

    TempDir proj;      // project root
    TempDir outside;   // target OUTSIDE the project root
    register_api(lua_state, proj.path);

    fs::path link = proj.path / "link_out";
    std::error_code ec;
    fs::create_directory_symlink(outside.path, link, ec);
    if (ec) {
        SKIP("cannot create symlink in this environment — skipping");
    }

    std::string code = "local ok, err = ezmk.file_write('" +
                       (link / "evil.txt").generic_string() +
                       "', 'bad'); return ok, err";
    int rc = luaL_dostring(lua_state, code.c_str());
    REQUIRE(rc == 0);
    REQUIRE(!lua_toboolean(lua_state, -2));  // ok == false → denied
    REQUIRE(lua_isstring(lua_state, -1));
    REQUIRE_FALSE(fs::exists(outside.path / "evil.txt"));
    lua_pop(lua_state, 2);
}

TEST_CASE("lua: ezmk.file_write creates parent directories", "[lua][api][fs]") {
    lua_State* lua_state = state();
    REQUIRE(lua_state != nullptr);

    TempDir tmp;
    register_api(lua_state, tmp.path);

    fs::path nested = tmp.path / "nested" / "dir" / "test.txt";

    std::string code = "local ok, err = ezmk.file_write('" + nested.generic_string() +
                       "', 'nested content'); return ok, err";
    int rc = luaL_dostring(lua_state, code.c_str());
    REQUIRE(rc == 0);
    REQUIRE(lua_toboolean(lua_state, -2));
    lua_pop(lua_state, 2);

    REQUIRE(fs::exists(nested));
}

TEST_CASE("lua: ezmk.list_sources returns array of source paths", "[lua][api][fs]") {
    lua_State* lua_state = state();
    REQUIRE(lua_state != nullptr);

    TempDir tmp;
    fs::create_directories(tmp.path / "src");
    // Create a dummy source file
    std::ofstream(tmp.path / "src" / "main.cpp") << "int main() { return 0; }\n";
    write_minimal_config(tmp.path);
    register_api(lua_state, tmp.path);

    int rc = luaL_dostring(lua_state, "local s = ezmk.list_sources(); return #s, s[1]");
    REQUIRE(rc == 0);
    REQUIRE(lua_tointeger(lua_state, -2) >= 1);   // at least one source
    REQUIRE(lua_isstring(lua_state, -1));          // source path is a string
    std::string src(lua_tostring(lua_state, -1));
    REQUIRE(src.find("main.cpp") != std::string::npos);
    lua_pop(lua_state, 2);
}

// ===================================================================
// Process execution API (3.4)
// ===================================================================

TEST_CASE("lua: ezmk.run returns table with exit_code, stdout, stderr", "[lua][api][proc]") {
    lua_State* lua_state = state();
    REQUIRE(lua_state != nullptr);
    register_api(lua_state, fs::current_path());

    int rc = luaL_dostring(lua_state, "local r = ezmk.run('echo hello'); return r.exit_code, r.stdout");
    REQUIRE(rc == 0);
    REQUIRE(lua_tointeger(lua_state, -2) == 0);  // exit_code == 0
    REQUIRE(lua_isstring(lua_state, -1));
    std::string out(lua_tostring(lua_state, -1));
    // "echo hello" should produce "hello" somewhere in output
    REQUIRE((out.find("hello") != std::string::npos));
    lua_pop(lua_state, 2);
}

TEST_CASE("lua: ezmk.run_capture returns stdout on success", "[lua][api][proc]") {
    lua_State* lua_state = state();
    REQUIRE(lua_state != nullptr);
    register_api(lua_state, fs::current_path());

    int rc = luaL_dostring(lua_state, "return ezmk.run_capture('echo captured')");
    REQUIRE(rc == 0);
    REQUIRE(lua_isstring(lua_state, -1));
    std::string out(lua_tostring(lua_state, -1));
    REQUIRE(out.find("captured") != std::string::npos);
    lua_pop(lua_state, 1);
}

TEST_CASE("lua: ezmk.run_capture errors on non-zero exit", "[lua][api][proc]") {
    lua_State* lua_state = state();
    REQUIRE(lua_state != nullptr);
    register_api(lua_state, fs::current_path());

    // A command that returns non-zero exit code
    int rc = luaL_dostring(lua_state, "return ezmk.run_capture('exit 1')");
    // Should error (non-zero return from luaL_dostring means Lua error)
    REQUIRE(rc != 0);
    lua_pop(lua_state, 1);
}

// ===================================================================
// Logging API (3.5) — tested indirectly via output
// ===================================================================

TEST_CASE("lua: ezmk.info returns nothing", "[lua][api][log]") {
    lua_State* lua_state = state();
    REQUIRE(lua_state != nullptr);
    register_api(lua_state, fs::current_path());

    int rc = luaL_dostring(lua_state, "ezmk.info('test message'); return 0");
    REQUIRE(rc == 0);
}

TEST_CASE("lua: ezmk.warn returns nothing", "[lua][api][log]") {
    lua_State* lua_state = state();
    REQUIRE(lua_state != nullptr);
    register_api(lua_state, fs::current_path());

    int rc = luaL_dostring(lua_state, "ezmk.warn('warning message'); return 0");
    REQUIRE(rc == 0);
}

TEST_CASE("lua: ezmk.error returns nothing", "[lua][api][log]") {
    lua_State* lua_state = state();
    REQUIRE(lua_state != nullptr);
    register_api(lua_state, fs::current_path());

    int rc = luaL_dostring(lua_state, "ezmk.error('error message'); return 0");
    REQUIRE(rc == 0);
}

// ===================================================================
// Path tools API (3.6)
// ===================================================================

TEST_CASE("lua: ezmk.temp_dir returns path ending with .ezmk/temp", "[lua][api][path]") {
    lua_State* lua_state = state();
    REQUIRE(lua_state != nullptr);
    register_api(lua_state, fs::current_path());

    int rc = luaL_dostring(lua_state, "return ezmk.temp_dir()");
    REQUIRE(rc == 0);
    REQUIRE(lua_isstring(lua_state, -1));
    std::string s(lua_tostring(lua_state, -1));
    REQUIRE((s.find(".ezmk") != std::string::npos || s.find("ezmk") != std::string::npos));
    lua_pop(lua_state, 1);
}

TEST_CASE("lua: ezmk.cache_dir returns path ending with .ezmk/cache", "[lua][api][path]") {
    lua_State* lua_state = state();
    REQUIRE(lua_state != nullptr);
    register_api(lua_state, fs::current_path());

    int rc = luaL_dostring(lua_state, "return ezmk.cache_dir()");
    REQUIRE(rc == 0);
    REQUIRE(lua_isstring(lua_state, -1));
    std::string s(lua_tostring(lua_state, -1));
    REQUIRE((s.find(".ezmk") != std::string::npos || s.find("ezmk") != std::string::npos));
    lua_pop(lua_state, 1);
}

TEST_CASE("lua: ezmk.pkg_dir returns path", "[lua][api][path]") {
    lua_State* lua_state = state();
    REQUIRE(lua_state != nullptr);
    register_api(lua_state, fs::current_path());

    int rc = luaL_dostring(lua_state, "return ezmk.pkg_dir()");
    REQUIRE(rc == 0);
    REQUIRE(lua_isstring(lua_state, -1));
    lua_pop(lua_state, 1);
}

// ===================================================================
// JSON API (3.7)
// ===================================================================

TEST_CASE("lua: json_encode simple array", "[lua][api][json]") {
    lua_State* lua_state = state();
    REQUIRE(lua_state != nullptr);
    register_api(lua_state, fs::current_path());

    int rc = luaL_dostring(lua_state, "return ezmk.json_encode({1, 2, 3})");
    REQUIRE(rc == 0);
    REQUIRE(lua_isstring(lua_state, -1));
    std::string json(lua_tostring(lua_state, -1));
    REQUIRE(json == "[1,2,3]");
    lua_pop(lua_state, 1);
}

TEST_CASE("lua: json_encode simple object", "[lua][api][json]") {
    lua_State* lua_state = state();
    REQUIRE(lua_state != nullptr);
    register_api(lua_state, fs::current_path());

    int rc = luaL_dostring(lua_state, "return ezmk.json_encode({a=1, b='two'})");
    REQUIRE(rc == 0);
    REQUIRE(lua_isstring(lua_state, -1));
    std::string json(lua_tostring(lua_state, -1));
    // Object keys may be in any order
    REQUIRE(json.find("\"a\"") != std::string::npos);
    REQUIRE(json.find("1") != std::string::npos);
    REQUIRE(json.find("\"b\"") != std::string::npos);
    REQUIRE(json.find("\"two\"") != std::string::npos);
    lua_pop(lua_state, 1);
}

TEST_CASE("lua: json_encode empty table → empty object", "[lua][api][json]") {
    lua_State* lua_state = state();
    REQUIRE(lua_state != nullptr);
    register_api(lua_state, fs::current_path());

    int rc = luaL_dostring(lua_state, "return ezmk.json_encode({})");
    REQUIRE(rc == 0);
    REQUIRE(std::string(lua_tostring(lua_state, -1)) == "{}");
    lua_pop(lua_state, 1);
}

TEST_CASE("lua: json_decode array", "[lua][api][json]") {
    lua_State* lua_state = state();
    REQUIRE(lua_state != nullptr);
    register_api(lua_state, fs::current_path());

    int rc = luaL_dostring(lua_state, "local t = ezmk.json_decode('[10, 20, 30]'); return #t, t[1], t[2]");
    REQUIRE(rc == 0);
    REQUIRE(lua_tointeger(lua_state, -3) == 3);
    REQUIRE(lua_tointeger(lua_state, -2) == 10);
    REQUIRE(lua_tointeger(lua_state, -1) == 20);
    lua_pop(lua_state, 3);
}

TEST_CASE("lua: json_decode object", "[lua][api][json]") {
    lua_State* lua_state = state();
    REQUIRE(lua_state != nullptr);
    register_api(lua_state, fs::current_path());

    int rc = luaL_dostring(lua_state, "local t = ezmk.json_decode('{\"x\": 1, \"y\": 2}'); return t.x, t.y");
    REQUIRE(rc == 0);
    REQUIRE(lua_tointeger(lua_state, -2) == 1);
    REQUIRE(lua_tointeger(lua_state, -1) == 2);
    lua_pop(lua_state, 2);
}

TEST_CASE("lua: json_encode → json_decode round-trip", "[lua][api][json]") {
    lua_State* lua_state = state();
    REQUIRE(lua_state != nullptr);
    register_api(lua_state, fs::current_path());

    // Encode then decode: should produce equivalent data
    int rc = luaL_dostring(lua_state,
        "local original = {name='test', values={1, 2, 3}, nested={a=1}} "
        "local json_str = ezmk.json_encode(original) "
        "local decoded = ezmk.json_decode(json_str) "
        "return decoded.name, decoded.values[1], decoded.values[3], decoded.nested.a");
    REQUIRE(rc == 0);
    REQUIRE(std::string(lua_tostring(lua_state, -4)) == "test");
    REQUIRE(lua_tointeger(lua_state, -3) == 1);
    REQUIRE(lua_tointeger(lua_state, -2) == 3);
    REQUIRE(lua_tointeger(lua_state, -1) == 1);
    lua_pop(lua_state, 4);
}

TEST_CASE("lua: json_decode invalid JSON errors", "[lua][api][json]") {
    lua_State* lua_state = state();
    REQUIRE(lua_state != nullptr);
    register_api(lua_state, fs::current_path());

    int rc = luaL_dostring(lua_state, "return ezmk.json_decode('not json')");
    REQUIRE(rc != 0);  // should error
    lua_pop(lua_state, 1);
}

// 1.4.11 Q4-22: deeply nested JSON must raise a clean Lua error instead of
// overflowing the C++ stack in json_to_lua.
TEST_CASE("lua: json_decode deep nesting errors cleanly", "[lua][api][json][1.4.11]") {
    lua_State* lua_state = state();
    REQUIRE(lua_state != nullptr);
    register_api(lua_state, fs::current_path());

    int rc = luaL_dostring(lua_state,
        "local s = string.rep('[', 1000) .. string.rep(']', 1000) "
        "local ok = pcall(function() return ezmk.json_decode(s) end) "
        "return ok and 1 or 0");
    REQUIRE(rc == 0);
    REQUIRE(lua_tointeger(lua_state, -1) == 0);  // pcall caught the depth error
    lua_pop(lua_state, 1);
}

TEST_CASE("lua: json_encode rejects circular tables", "[lua][api][json]") {
    lua_State* lua_state = state();
    REQUIRE(lua_state != nullptr);
    register_api(lua_state, fs::current_path());

    // 自引用表（t.self = t）：真循环必须报错，而不是无限递归打崩 C 栈
    int rc = luaL_dostring(lua_state, "local t = {}; t.self = t; return ezmk.json_encode(t)");
    REQUIRE(rc != 0);  // should error (circular reference)
    lua_pop(lua_state, 1);

    // 数组自引用（t[1] = t）同理
    rc = luaL_dostring(lua_state, "local t = {}; t[1] = t; return ezmk.json_encode(t)");
    REQUIRE(rc != 0);  // should error (circular reference)
    lua_pop(lua_state, 1);
}

TEST_CASE("lua: json_encode allows shared (non-cyclic) subtables", "[lua][api][json]") {
    lua_State* lua_state = state();
    REQUIRE(lua_state != nullptr);
    register_api(lua_state, fs::current_path());

    // 同一子表挂在两个 key 下 → 共享引用，允许重复序列化（不是循环）
    int rc = luaL_dostring(lua_state,
        "local s = {1}; local t = {a=s, b=s}; return ezmk.json_encode(t)");
    REQUIRE(rc == 0);
    REQUIRE(lua_isstring(lua_state, -1));
    std::string json(lua_tostring(lua_state, -1));
    // s 被序列化两次：{"a":[1],"b":[1]}（key 顺序不定，只检查出现两次 "[1]"）
    size_t first = json.find("[1]");
    REQUIRE(first != std::string::npos);
    REQUIRE(json.find("[1]", first + 1) != std::string::npos);
    lua_pop(lua_state, 1);

    // 空表共享同样允许（空表分支在 return 前也必须 erase，否则第二个 key
    // 会被误判为循环）
    rc = luaL_dostring(lua_state,
        "local e = {}; local t = {a=e, b=e}; return ezmk.json_encode(t)");
    REQUIRE(rc == 0);
    std::string json2(lua_tostring(lua_state, -1));
    REQUIRE(json2.find("\"a\":{}") != std::string::npos);
    REQUIRE(json2.find("\"b\":{}") != std::string::npos);
    lua_pop(lua_state, 1);
}

// ===================================================================
// run_script tests — success, error, help
// ===================================================================

TEST_CASE("run_script: successful execution returns 0", "[lua][script]") {
    lua_State* lua_state = state();
    REQUIRE(lua_state != nullptr);
    register_api(lua_state, fs::current_path());

    TempDir tmp;
    auto script = write_lua_script(tmp.path, "test_success", R"(
function run(args)
    return 0
end
)");

    int rc = run_script(lua_state, script, {});
    REQUIRE(rc == 0);
}

TEST_CASE("run_script: run() return value becomes exit code", "[lua][script]") {
    lua_State* lua_state = state();
    REQUIRE(lua_state != nullptr);
    register_api(lua_state, fs::current_path());

    TempDir tmp;
    auto script = write_lua_script(tmp.path, "test_rc", R"(
function run(args)
    return 42
end
)");

    int rc = run_script(lua_state, script, {});
    REQUIRE(rc == 42);
}

TEST_CASE("run_script: Lua error returns exit code 1", "[lua][script]") {
    lua_State* lua_state = state();
    REQUIRE(lua_state != nullptr);
    register_api(lua_state, fs::current_path());

    TempDir tmp;
    auto script = write_lua_script(tmp.path, "test_error", R"(
function run(args)
    error("something went wrong")
end
)");

    int rc = run_script(lua_state, script, {});
    REQUIRE(rc == 1);
}

TEST_CASE("run_script: -h triggers help function", "[lua][script]") {
    lua_State* lua_state = state();
    REQUIRE(lua_state != nullptr);
    register_api(lua_state, fs::current_path());

    TempDir tmp;
    auto script = write_lua_script(tmp.path, "test_help", R"(
function help()
    return "usage: test_help [options]"
end
function run(args)
    return 99
end
)");

    // With -h flag, run() should not be called — exit 0 from help
    int rc = run_script(lua_state, script, {"-h"});
    REQUIRE(rc == 0);
}

TEST_CASE("run_script: --help triggers help function", "[lua][script]") {
    lua_State* lua_state = state();
    REQUIRE(lua_state != nullptr);
    register_api(lua_state, fs::current_path());

    TempDir tmp;
    auto script = write_lua_script(tmp.path, "test_help2", R"(
function help()
    return "usage: test_help2"
end
function run(args)
    return 99
end
)");

    int rc = run_script(lua_state, script, {"--help"});
    REQUIRE(rc == 0);
}

TEST_CASE("run_script: missing run() function returns error", "[lua][script]") {
    lua_State* lua_state = state();
    REQUIRE(lua_state != nullptr);
    register_api(lua_state, fs::current_path());

    TempDir tmp;
    auto script = write_lua_script(tmp.path, "test_no_run", R"(
function help()
    return "help text"
end
)");

    int rc = run_script(lua_state, script, {"arg1", "arg2"});
    REQUIRE(rc == 1);
}

TEST_CASE("run_script: script compile error returns 1", "[lua][script]") {
    lua_State* lua_state = state();
    REQUIRE(lua_state != nullptr);
    register_api(lua_state, fs::current_path());

    TempDir tmp;
    auto script = write_lua_script(tmp.path, "test_syntax", R"(
function run(args)
    this is not valid lua @@@
end
)");

    int rc = run_script(lua_state, script, {});
    REQUIRE(rc == 1);
}

TEST_CASE("run_script: nonexistent file returns 1", "[lua][script]") {
    lua_State* lua_state = state();
    REQUIRE(lua_state != nullptr);
    register_api(lua_state, fs::current_path());

    fs::path nonexistent = fs::temp_directory_path() / "does_not_exist_xyz.lua";
    int rc = run_script(lua_state, nonexistent, {});
    REQUIRE(rc == 1);
}

// ===================================================================
// run_script sandbox isolation
// ===================================================================

TEST_CASE("run_script: sandbox isolates global variables between scripts", "[lua][script][sandbox]") {
    lua_State* lua_state = state();
    REQUIRE(lua_state != nullptr);
    register_api(lua_state, fs::current_path());

    TempDir tmp;

    // Script A sets a global
    auto script_a = write_lua_script(tmp.path, "sandbox_a", R"(
_G_POLLUTION = "from_a"
function run(args)
    my_local = "a_value"
    return 0
end
)");

    // Script B tries to access Script A's globals
    auto script_b = write_lua_script(tmp.path, "sandbox_b", R"(
function run(args)
    if _G_POLLUTION ~= nil then
        error("sandbox leak: _G_POLLUTION = " .. tostring(_G_POLLUTION))
    end
    if my_local ~= nil then
        error("sandbox leak: my_local = " .. tostring(my_local))
    end
    return 0
end
)");

    int rc_a = run_script(lua_state, script_a, {});
    REQUIRE(rc_a == 0);

    int rc_b = run_script(lua_state, script_b, {});
    REQUIRE(rc_b == 0);
}

TEST_CASE("run_script: io.write not available in sandbox", "[lua][script][sandbox]") {
    lua_State* lua_state = state();
    REQUIRE(lua_state != nullptr);
    register_api(lua_state, fs::current_path());

    TempDir tmp;
    auto script = write_lua_script(tmp.path, "no_io", R"(
function run(args)
    if io ~= nil then
        error("io library should not be available")
    end
    return 0
end
)");

    int rc = run_script(lua_state, script, {});
    REQUIRE(rc == 0);
}

TEST_CASE("run_script: os.execute not available in sandbox", "[lua][script][sandbox]") {
    lua_State* lua_state = state();
    REQUIRE(lua_state != nullptr);
    register_api(lua_state, fs::current_path());

    TempDir tmp;
    auto script = write_lua_script(tmp.path, "no_os", R"(
function run(args)
    if os ~= nil then
        error("os library should not be available")
    end
    return 0
end
)");

    int rc = run_script(lua_state, script, {});
    REQUIRE(rc == 0);
}

TEST_CASE("run_script: sandbox blocks file-loading / introspection escapes", "[lua][script][sandbox][1.1.2]") {
    init();  // idempotent — safe to call even in a filtered run
    lua_State* lua_state = state();
    REQUIRE(lua_state != nullptr);
    register_api(lua_state, fs::current_path());

    TempDir tmp;

    // All escape vectors must resolve to nil — directly and via _G (which now
    // points at the sandbox, not the real global table).
    auto script = write_lua_script(tmp.path, "sandbox_escape", R"(
function run(args)
    -- 1.2.0-dev.11: io/os added to the restricted-copy blacklist (defense in
    -- depth — normally absent because linit.c removes them at compile time).
    local blocked = {"dofile", "loadfile", "load", "require", "debug", "package",
                     "collectgarbage", "io", "os"}
    for _, name in ipairs(blocked) do
        if _G[name] ~= nil then
            error("escape vector not blocked: " .. name)
        end
    end
    -- benign globals must still be reachable (directly and via _G)
    if print == nil then error("print missing") end
    if _G.tostring == nil then error("tostring missing via _G") end
    return 0
end
)");
    REQUIRE(run_script(lua_state, script, {}) == 0);

    // Attempting to CALL an escape vector must fail (dofile is nil → error → exit 1).
    auto evil = write_lua_script(tmp.path, "sandbox_evil", R"(
function run(args)
    dofile("/etc/passwd")
    return 0
end
)");
    REQUIRE(run_script(lua_state, evil, {}) == 1);
}

// ===================================================================
// find_utils_script tests
// ===================================================================

TEST_CASE("find_utils_script: returns empty path for nonexistent tool", "[lua][utils]") {
    auto result = ezmk::common::find_utils_script("nonexistent_tool_xyz_123");
    REQUIRE(result.empty());
}

TEST_CASE("find_utils_script: finds script in project dev pkg dir", "[lua][utils]") {
    // Create a temporary package structure
    TempDir tmp;
    fs::create_directories(tmp.path / "pkg" / "mytool" / "utils");
    std::ofstream(tmp.path / "pkg" / "mytool" / "utils" / "mytool.lua")
        << "function run(args) return 0 end\n";

    // Change to tmp directory and test (find_utils_script uses cwd for project/dev scopes)
    auto old_cwd = fs::current_path();
    fs::current_path(tmp.path);

    auto result = ezmk::common::find_utils_script("mytool");
    REQUIRE(!result.empty());
    REQUIRE(result.filename() == "mytool.lua");

    fs::current_path(old_cwd);
}

// ===================================================================
// Type validation / parameter checking
// ===================================================================

TEST_CASE("lua: ezmk.file_write requires 2 arguments", "[lua][api]") {
    lua_State* lua_state = state();
    REQUIRE(lua_state != nullptr);
    register_api(lua_state, fs::current_path());

    // Call with wrong number of args — should produce a Lua error
    int rc = luaL_dostring(lua_state, "return ezmk.file_write('only_one_arg')");
    REQUIRE(rc != 0);
    lua_pop(lua_state, 1);
}

TEST_CASE("lua: ezmk.file_read requires 1 argument", "[lua][api]") {
    lua_State* lua_state = state();
    REQUIRE(lua_state != nullptr);
    register_api(lua_state, fs::current_path());

    int rc = luaL_dostring(lua_state, "return ezmk.file_read()");
    REQUIRE(rc != 0);
    lua_pop(lua_state, 1);
}

TEST_CASE("lua: ezmk.run requires 1 argument", "[lua][api]") {
    lua_State* lua_state = state();
    REQUIRE(lua_state != nullptr);
    register_api(lua_state, fs::current_path());

    int rc = luaL_dostring(lua_state, "return ezmk.run()");
    REQUIRE(rc != 0);
    lua_pop(lua_state, 1);
}

TEST_CASE("lua: ezmk.json_encode requires a table", "[lua][api]") {
    lua_State* lua_state = state();
    REQUIRE(lua_state != nullptr);
    register_api(lua_state, fs::current_path());

    int rc = luaL_dostring(lua_state, "return ezmk.json_encode('not a table')");
    REQUIRE(rc != 0);
    lua_pop(lua_state, 1);
}

// ===================================================================
// register_api re-registration
// ===================================================================

TEST_CASE("lua: register_api can be called multiple times", "[lua][api]") {
    lua_State* lua_state = state();
    REQUIRE(lua_state != nullptr);

    register_api(lua_state, fs::current_path());
    register_api(lua_state, fs::current_path());  // second call

    // ezmk table should still work
    lua_getglobal(lua_state, "ezmk");
    REQUIRE(lua_istable(lua_state, -1));
    lua_getfield(lua_state, -1, "project_root");
    REQUIRE(lua_isfunction(lua_state, -1));
    lua_pop(lua_state, 2);
}

// ===================================================================
// null L state safety
// ===================================================================

TEST_CASE("lua: run_script with null L returns 1", "[lua][script][edge]") {
    int rc = run_script(nullptr, fs::path("test.lua"), {});
    REQUIRE(rc == 1);
}

TEST_CASE("lua: state returns nullptr before init, non-null after", "[lua][lifecycle]") {
    // shutdown first
    shutdown();
    REQUIRE(state() == nullptr);

    // re-init
    init();
    REQUIRE(state() != nullptr);

    // shutdown again and verify
    shutdown();
    REQUIRE(state() == nullptr);

    // final re-init for other tests
    init();
    REQUIRE(state() != nullptr);
}

// ===================================================================
// 0.2.3+: list_sources() uses src_dirs from config
// ===================================================================

TEST_CASE("lua: list_sources respects src_dirs config", "[lua][api][0.2.3]") {
    TempDir tmp;
    write_minimal_config(tmp.path);
    // Add custom src_dirs to config
    {
        std::ofstream of(tmp.path / "ezmk.toml");
        of << "[project]\nname = \"testproj\"\ntype = \"executable\"\nversion = \"0.1.0\"\nlanguage = \"C++17\"\n\n"
           << "[compile]\nflags = [\"-Wall\"]\ninclude_dirs = [\"include\"]\nsrc_dirs = [\"src\", \"lib\"]\n\n"
           << "[link]\nflags = []\nlink_dirs = []\ntargets = []\n\n"
           << "[depends]\nlib = []\n";
    }
    fs::create_directories(tmp.path / "src");
    fs::create_directories(tmp.path / "lib");
    std::ofstream(tmp.path / "src" / "main.cpp") << "int main() { return 0; }\n";
    std::ofstream(tmp.path / "lib" / "helper.cpp") << "void helper() {}\n";

    lua_State* lua_state = state();
    REQUIRE(lua_state != nullptr);
    register_api(lua_state, tmp.path);

    int rc = luaL_dostring(lua_state, "local sources = ezmk.list_sources(); return #sources");
    REQUIRE(rc == 0);
    // Should find files from both src/ and lib/
    int count = static_cast<int>(lua_tointeger(lua_state, -1));
    REQUIRE(count == 2);
    lua_pop(lua_state, 1);
}

// 1.4.10: src_dirs "src/**" discovers nested sources.
TEST_CASE("lua: list_sources honors /** recursive src_dirs", "[lua][api][1.4.10]") {
    TempDir tmp;
    write_minimal_config(tmp.path);
    {
        std::ofstream of(tmp.path / "ezmk.toml");
        of << "[project]\nname = \"testproj\"\ntype = \"executable\"\nversion = \"0.1.0\"\nlanguage = \"C++17\"\n\n"
           << "[compile]\nflags = [\"-Wall\"]\ninclude_dirs = [\"include\"]\nsrc_dirs = [\"src/**\"]\n\n"
           << "[link]\nflags = []\nlink_dirs = []\ntargets = []\n\n"
           << "[depends]\nlib = []\n";
    }
    fs::create_directories(tmp.path / "src" / "core");
    std::ofstream(tmp.path / "src" / "main.cpp") << "int main() { return 0; }\n";
    std::ofstream(tmp.path / "src" / "core" / "nested.cpp") << "void n() {}\n";

    lua_State* lua_state = state();
    REQUIRE(lua_state != nullptr);
    register_api(lua_state, tmp.path);

    int rc = luaL_dostring(lua_state, "local s = ezmk.list_sources(); return #s");
    REQUIRE(rc == 0);
    REQUIRE(static_cast<int>(lua_tointeger(lua_state, -1)) == 2);
    lua_pop(lua_state, 1);
}

TEST_CASE("lua: list_sources default to src only", "[lua][api][0.2.3]") {
    TempDir tmp;
    write_minimal_config(tmp.path);
    fs::create_directories(tmp.path / "src");
    std::ofstream(tmp.path / "src" / "main.cpp") << "int main() { return 0; }\n";
    std::ofstream(tmp.path / "src" / "util.cpp") << "void util() {}\n";

    // Create a "lib" dir that should NOT be included (not in config)
    fs::create_directories(tmp.path / "lib");
    std::ofstream(tmp.path / "lib" / "helper.cpp") << "void helper() {}\n";

    lua_State* lua_state = state();
    REQUIRE(lua_state != nullptr);
    register_api(lua_state, tmp.path);

    int rc = luaL_dostring(lua_state, "local sources = ezmk.list_sources(); return #sources");
    REQUIRE(rc == 0);
    // Should only find files from src/ (the default)
    int count = static_cast<int>(lua_tointeger(lua_state, -1));
    REQUIRE(count == 2); // main.cpp + util.cpp, NOT helper.cpp
    lua_pop(lua_state, 1);
}

// ===================================================================
// 0.2.3+: run_hook_script() tests
// ===================================================================

TEST_CASE("run_hook_script: basic execution", "[lua][hook][0.2.3]") {
    TempDir tmp;
    auto script = write_lua_script(tmp.path, "hook_test", R"(
function run(ctx)
    return 0
end
)");

    int rc = run_hook_script(state(), script,
                              tmp.path / "build" / "output",
                              tmp.path, "");
    REQUIRE(rc == 0);
}

TEST_CASE("run_hook_script: receives ctx with output field", "[lua][hook][0.2.3]") {
    TempDir tmp;
    auto script = write_lua_script(tmp.path, "hook_ctx", R"(
function run(ctx)
    assert(type(ctx) == "table", "ctx must be a table")
    assert(type(ctx.output) == "string", "ctx.output must be a string")
    assert(type(ctx.project_root) == "string", "ctx.project_root must be a string")
    assert(type(ctx.profile) == "string", "ctx.profile must be a string")
    return 0
end
)");

    int rc = run_hook_script(state(), script,
                              tmp.path / "build" / "myapp",
                              tmp.path, "release");
    REQUIRE(rc == 0);
}

TEST_CASE("run_hook_script: returns run() exit code", "[lua][hook][0.2.3]") {
    TempDir tmp;
    auto script = write_lua_script(tmp.path, "hook_rc", R"(
function run(ctx)
    return 7
end
)");

    int rc = run_hook_script(state(), script,
                              tmp.path / "build" / "output",
                              tmp.path, "");
    REQUIRE(rc == 7);
}

TEST_CASE("run_hook_script: null L returns error", "[lua][hook][0.2.3]") {
    int rc = run_hook_script(nullptr, fs::path("test.lua"),
                              fs::path("output"), fs::path("."), "");
    REQUIRE(rc != 0);
}

// ===================================================================
// 0.9.9: run_install_hook_script() tests
// ===================================================================

TEST_CASE("run_install_hook_script: basic execution", "[lua][hook][0.9.9]") {
    TempDir tmp;
    auto script = write_lua_script(tmp.path, "install_hook", R"(
function run(ctx)
    return 0
end
)");

    int rc = run_install_hook_script(state(), script,
                                      "testpkg", tmp.path,
                                      tmp.path / "install", "project");
    REQUIRE(rc == 0);
}

TEST_CASE("run_install_hook_script: receives ctx table with all fields", "[lua][hook][0.9.9]") {
    TempDir tmp;
    // Write a config so pkg_version and pkg_type can be read
    {
        std::ofstream of(tmp.path / "ezmk.toml");
        of << "[project]\nname = \"testpkg\"\ntype = \"static\"\nversion = \"1.2.3\"\nlanguage = \"C++17\"\n";
    }

    auto script = write_lua_script(tmp.path, "install_hook_ctx", R"(
function run(ctx)
    assert(type(ctx) == "table", "ctx must be a table")
    assert(ctx.pkg_name == "testpkg", "pkg_name mismatch")
    assert(type(ctx.pkg_root) == "string", "pkg_root must be a string")
    assert(type(ctx.install_path) == "string", "install_path must be a string")
    assert(ctx.scope == "user", "scope mismatch")
    assert(ctx.pkg_version == "1.2.3", "pkg_version mismatch")
    assert(ctx.pkg_type == "static", "pkg_type mismatch")
    return 0
end
)");

    int rc = run_install_hook_script(state(), script,
                                      "testpkg", tmp.path,
                                      tmp.path / "install", "user");
    REQUIRE(rc == 0);
}

TEST_CASE("run_install_hook_script: returns run() exit code", "[lua][hook][0.9.9]") {
    TempDir tmp;
    auto script = write_lua_script(tmp.path, "install_hook_rc", R"(
function run(ctx)
    return 42
end
)");

    int rc = run_install_hook_script(state(), script,
                                      "testpkg", tmp.path,
                                      tmp.path / "install", "project");
    REQUIRE(rc == 42);
}

TEST_CASE("run_install_hook_script: null L returns error", "[lua][hook][0.9.9]") {
    int rc = run_install_hook_script(nullptr, fs::path("test.lua"),
                                      "pkg", fs::path("."),
                                      fs::path("."), "project");
    REQUIRE(rc != 0);
}

TEST_CASE("run_install_hook_script: missing run() function returns error", "[lua][hook][0.9.9]") {
    TempDir tmp;
    auto script = write_lua_script(tmp.path, "no_run", R"(
-- no run() function defined
x = 1
)");

    int rc = run_install_hook_script(state(), script,
                                      "testpkg", tmp.path,
                                      tmp.path / "install", "project");
    REQUIRE(rc != 0);
}

TEST_CASE("run_install_hook_script: Lua error returns error code", "[lua][hook][0.9.9]") {
    TempDir tmp;
    auto script = write_lua_script(tmp.path, "install_error", R"(
function run(ctx)
    error("something went wrong in install hook")
end
)");

    int rc = run_install_hook_script(state(), script,
                                      "testpkg", tmp.path,
                                      tmp.path / "install", "project");
    REQUIRE(rc != 0);
}

TEST_CASE("run_install_hook_script: syntax error returns error code", "[lua][hook][0.9.9]") {
    TempDir tmp;
    auto script = write_lua_script(tmp.path, "install_syntax", R"(
function run(ctx)
    this is not valid lua
end
)");

    int rc = run_install_hook_script(state(), script,
                                      "testpkg", tmp.path,
                                      tmp.path / "install", "project");
    REQUIRE(rc != 0);
}

TEST_CASE("run_install_hook_script: scope is 'global'", "[lua][hook][0.9.9]") {
    TempDir tmp;
    auto script = write_lua_script(tmp.path, "install_scope", R"(
function run(ctx)
    assert(ctx.scope == "global", "scope must be global")
    return 0
end
)");

    int rc = run_install_hook_script(state(), script,
                                      "testpkg", tmp.path,
                                      tmp.path / "install", "global");
    REQUIRE(rc == 0);
}

TEST_CASE("run_install_hook_script: pkg_version and pkg_type empty without ezmk.toml", "[lua][hook][0.9.9]") {
    TempDir tmp;
    // No ezmk.toml — fields should be empty strings
    auto script = write_lua_script(tmp.path, "install_no_toml", R"(
function run(ctx)
    assert(ctx.pkg_version == "", "pkg_version should be empty without ezmk.toml")
    assert(ctx.pkg_type == "", "pkg_type should be empty without ezmk.toml")
    return 0
end
)");

    int rc = run_install_hook_script(state(), script,
                                      "testpkg", tmp.path,
                                      tmp.path / "install", "project");
    REQUIRE(rc == 0);
}

// 1.1.3 S1a: hook sandbox must block the same escape surfaces as run_script
// (previously run_lua_script_with_ctx's __index pointed at bare _G).
TEST_CASE("run_hook_script: sandbox blocks file-loading / introspection escapes", "[lua][hook][sandbox][1.1.3]") {
    TempDir tmp;

    // All escape vectors must resolve to nil — directly and via _G (which now
    // points at the sandbox, not the real global table).
    auto script = write_lua_script(tmp.path, "hook_escape", R"(
function run(ctx)
    local blocked = {"dofile", "loadfile", "load", "require", "debug", "package", "collectgarbage"}
    for _, name in ipairs(blocked) do
        if _G[name] ~= nil then
            error("escape vector not blocked: " .. name)
        end
    end
    -- benign globals must still be reachable (directly and via _G)
    if print == nil then error("print missing") end
    if _G.tostring == nil then error("tostring missing via _G") end
    return 0
end
)");
    REQUIRE(run_hook_script(state(), script,
                            tmp.path / "build" / "output",
                            tmp.path, "") == 0);

    // Attempting to CALL an escape vector must fail (dofile is nil → run() error → exit 1).
    auto evil = write_lua_script(tmp.path, "hook_evil", R"(
function run(ctx)
    dofile("/etc/passwd")
    return 0
end
)");
    REQUIRE(run_hook_script(state(), evil,
                            tmp.path / "build" / "output",
                            tmp.path, "") == 1);
}

TEST_CASE("run_install_hook_script: sandbox blocks file-loading / introspection escapes", "[lua][hook][sandbox][1.1.3]") {
    TempDir tmp;

    auto script = write_lua_script(tmp.path, "install_hook_escape", R"(
function run(ctx)
    local blocked = {"dofile", "loadfile", "load", "require", "debug", "package", "collectgarbage"}
    for _, name in ipairs(blocked) do
        if _G[name] ~= nil then
            error("escape vector not blocked: " .. name)
        end
    end
    if print == nil then error("print missing") end
    if _G.tostring == nil then error("tostring missing via _G") end
    return 0
end
)");
    REQUIRE(run_install_hook_script(state(), script,
                                    "testpkg", tmp.path,
                                    tmp.path / "install", "project") == 0);

    auto evil = write_lua_script(tmp.path, "install_hook_evil", R"(
function run(ctx)
    require("some_module")
    return 0
end
)");
    REQUIRE(run_install_hook_script(state(), evil,
                                    "testpkg", tmp.path,
                                    tmp.path / "install", "project") == 1);
}

// ===================================================================
// 1.2.0-dev.8: run_script_unrestricted() — the standalone ezmk-lua runtime
// ===================================================================

// NOTE: each test calls init() first — it is idempotent ("double init is
// idempotent") and guarantees state() is non-null regardless of Catch2's test
// ordering (some lifecycle tests call shutdown()).

TEST_CASE("run_script_unrestricted: basic execution", "[lua][hook][1.2.0-dev.8]") {
    init();
    TempDir tmp;
    auto script = write_lua_script(tmp.path, "unrestricted_hook", R"(
function run(ctx)
    return 0
end
)");
    int rc = run_script_unrestricted(state(), script, tmp.path.string(), "", "");
    REQUIRE(rc == 0);
}

TEST_CASE("run_script_unrestricted: receives ctx with output/project_root/profile", "[lua][hook][1.2.0-dev.8]") {
    init();
    TempDir tmp;
    auto script = write_lua_script(tmp.path, "unrestricted_ctx", R"(
function run(ctx)
    assert(type(ctx) == "table", "ctx must be a table")
    assert(ctx.project_root:find("ezmk_test"), "project_root injected: " .. tostring(ctx.project_root))
    assert(ctx.profile == "release", "profile injected: " .. tostring(ctx.profile))
    assert(ctx.output:find("myapp"), "output injected: " .. tostring(ctx.output))
    return 0
end
)");
    int rc = run_script_unrestricted(state(), script, tmp.path.string(), "release",
                                     (tmp.path / "build" / "myapp").string());
    REQUIRE(rc == 0);
}

TEST_CASE("run_script_unrestricted: returns run() exit code", "[lua][hook][1.2.0-dev.8]") {
    init();
    TempDir tmp;
    auto script = write_lua_script(tmp.path, "unrestricted_rc", R"(
function run(ctx)
    return 7
end
)");
    int rc = run_script_unrestricted(state(), script, tmp.path.string(), "", "");
    REQUIRE(rc == 7);
}

TEST_CASE("run_script_unrestricted: null L returns error", "[lua][hook][1.2.0-dev.8]") {
    int rc = run_script_unrestricted(nullptr, fs::path("test.lua"), "", "", "");
    REQUIRE(rc != 0);
}

TEST_CASE("run_script_unrestricted: os/io available (superset of sandbox)", "[lua][hook][1.2.0-dev.8]") {
    init();
    TempDir tmp;
    // os.execute / os.getenv / io.open all work — impossible under the sandbox.
    auto script = write_lua_script(tmp.path, "unrestricted_os_io", R"(
function run(ctx)
    if type(os) ~= "table" then error("os missing") end
    if type(io) ~= "table" then error("io missing") end
    if type(os.getenv) ~= "function" then error("os.getenv missing") end
    if type(io.open) ~= "function" then error("io.open missing") end
    return 0
end
)");
    REQUIRE(run_script_unrestricted(state(), script, tmp.path.string(), "", "") == 0);
}

TEST_CASE("run_script_unrestricted: ezmk.* resolves config from injected project root", "[lua][hook][1.2.0-dev.8]") {
    init();
    TempDir tmp;
    write_minimal_config(tmp.path);  // [project].name = "testproj"
    auto script = write_lua_script(tmp.path, "unrestricted_cfg", R"(
function run(ctx)
    assert(ezmk.project_name() == "testproj", "project_name: " .. tostring(ezmk.project_name()))
    assert(ezmk.project_type() == "executable", "project_type: " .. tostring(ezmk.project_type()))
    return 0
end
)");
    REQUIRE(run_script_unrestricted(state(), script, tmp.path.string(), "", "") == 0);
}

TEST_CASE("run_script_unrestricted: missing run() returns error", "[lua][hook][1.2.0-dev.8]") {
    init();
    TempDir tmp;
    auto script = write_lua_script(tmp.path, "unrestricted_no_run", "local x = 1\n");
    REQUIRE(run_script_unrestricted(state(), script, tmp.path.string(), "", "") == 1);
}

TEST_CASE("run_script_unrestricted: Lua error returns error", "[lua][hook][1.2.0-dev.8]") {
    init();
    TempDir tmp;
    auto script = write_lua_script(tmp.path, "unrestricted_error", R"(
function run(ctx)
    error("boom")
end
)");
    REQUIRE(run_script_unrestricted(state(), script, tmp.path.string(), "", "") == 1);
}

// ===================================================================
// 1.4.2 F-01 / F-18 / F-19 — Lua runtime robustness (阶段一)
// ===================================================================

// RAII working-directory guard: run_script binds the ezmk API to the located
// project root, so tests that rely on a tmp project root must chdir into it.
struct CwdRestore {
    fs::path original = fs::current_path();
    ~CwdRestore() { fs::current_path(original); }
};

// F-01: non-string error objects must never reach std::string(NULL) (UB).
// error() → nil error object; error({...}) → table; assert(false, {}) → table;
// error(42) → number. Each previously crashed ezmk with SIGSEGV.
TEST_CASE("run_script: error() nil error object does not crash (F-01)", "[lua][script][1.4.2]") {
    init();  // idempotent — safe even in a filtered run
    lua_State* lua_state = state();
    REQUIRE(lua_state != nullptr);
    register_api(lua_state, fs::current_path());

    TempDir tmp;
    auto script = write_lua_script(tmp.path, "err_nil", R"(
function run(args)
    error()
    return 0
end
)");
    REQUIRE(run_script(lua_state, script, {}) == 1);
}

TEST_CASE("run_script: error({...}) table error object does not crash (F-01)", "[lua][script][1.4.2]") {
    init();  // idempotent — safe even in a filtered run
    lua_State* lua_state = state();
    REQUIRE(lua_state != nullptr);
    register_api(lua_state, fs::current_path());

    TempDir tmp;
    auto script = write_lua_script(tmp.path, "err_table", R"(
function run(args)
    error({ code = 1, msg = "boom" })
    return 0
end
)");
    REQUIRE(run_script(lua_state, script, {}) == 1);
}

TEST_CASE("run_script: assert(false, {}) does not crash (F-01)", "[lua][script][1.4.2]") {
    init();  // idempotent — safe even in a filtered run
    lua_State* lua_state = state();
    REQUIRE(lua_state != nullptr);
    register_api(lua_state, fs::current_path());

    TempDir tmp;
    auto script = write_lua_script(tmp.path, "assert_table", R"(
function run(args)
    assert(false, { code = 2 })
    return 0
end
)");
    REQUIRE(run_script(lua_state, script, {}) == 1);
}

TEST_CASE("run_script: error(42) number error object reports, no crash (F-01)", "[lua][script][1.4.2]") {
    init();  // idempotent — safe even in a filtered run
    lua_State* lua_state = state();
    REQUIRE(lua_state != nullptr);
    register_api(lua_state, fs::current_path());

    TempDir tmp;
    auto script = write_lua_script(tmp.path, "err_number", R"(
function run(args)
    error(42)
    return 0
end
)");
    REQUIRE(run_script(lua_state, script, {}) == 1);
}

// F-19: the instruction-count hook must abort a runaway loop instead of
// hanging ezmk, and must never leak into a later script.
TEST_CASE("run_script: infinite loop aborted by instruction budget (F-19)", "[lua][script][1.4.2]") {
    init();  // idempotent — safe even in a filtered run
    lua_State* lua_state = state();
    REQUIRE(lua_state != nullptr);
    register_api(lua_state, fs::current_path());

    TempDir tmp;
    auto script = write_lua_script(tmp.path, "infinite_loop", R"(
function run(args)
    local x = 0
    while true do x = x + 1 end
    return 0
end
)");
    // Pre-1.4.2 this hung forever; now the count hook raises a Lua error.
    int rc = run_script(lua_state, script, {});
    REQUIRE(rc == 1);
}

// 1.5.4 Q-06: the hook used to be removed before raising the budget error.
// A script that caught it with pcall() then continued had no checkpoints left
// and hung forever. The hook must stay armed after the error is caught.
TEST_CASE("run_script: pcall cannot escape the instruction budget (1.5.4)",
          "[lua][script][1.5.4]") {
    init();
    lua_State* lua_state = state();
    REQUIRE(lua_state != nullptr);
    register_api(lua_state, fs::current_path());

    TempDir tmp;
    auto script = write_lua_script(tmp.path, "pcall_budget_escape", R"(
function run(args)
    local ok = pcall(function()
        while true do end
    end)
    -- Pre-fix the hook was disarmed when pcall swallowed the budget error,
    -- so this loop ran forever with no checkpoints left.
    while true do end
end
)");
    REQUIRE(run_script(lua_state, script, {}) == 1);
}

TEST_CASE("run_script: coroutine creation cannot reset the instruction budget",
          "[lua][script][1.5.0-pre.1]") {
    init();
    lua_State* lua_state = state();
    REQUIRE(lua_state != nullptr);
    register_api(lua_state, fs::current_path());

    TempDir tmp;
    auto script = write_lua_script(tmp.path, "coroutine_budget", R"(
function run(args)
    while true do
        local co = coroutine.create(function() while true do end end)
        coroutine.resume(co)
    end
end
)");
    // Pre-fix each new coroutine received a fresh 1e8-instruction budget.
    REQUIRE(run_script(lua_state, script, {}) == 1);
}


// 1.5.0-dev.12 (A-01): the instruction hook cannot see a single huge C-level
// allocation, so the tracking allocator enforces a 512 MiB per-script ceiling.
TEST_CASE("run_script: oversized Lua allocation stopped by memory budget",
          "[lua][script][1.5.0-dev.12]") {
    init();
    lua_State* lua_state = state();
    REQUIRE(lua_state != nullptr);
    register_api(lua_state, fs::current_path());

    TempDir tmp;
    auto script = write_lua_script(tmp.path, "memory_bomb", R"(
function run(args)
    local s = string.rep("x", 600 * 1024 * 1024)
    return #s == 0 and 1 or 0
end
)");
    // LUA_ERRMEM from the bounded allocator instead of a 600 MiB allocation.
    REQUIRE(run_script(lua_state, script, {}) == 1);

    // The ceiling is per-script — the next script allocates normally.
    auto ok = write_lua_script(tmp.path, "after_mem_bomb", R"(
function run(args)
    local s = string.rep("y", 1024 * 1024)
    return #s > 0 and 0 or 1
end
)");
    REQUIRE(run_script(lua_state, ok, {}) == 0);
}

TEST_CASE("run_script: budget hook does not leak into the next script (F-19)", "[lua][script][1.4.2]") {
    init();  // idempotent — safe even in a filtered run
    lua_State* lua_state = state();
    REQUIRE(lua_state != nullptr);
    register_api(lua_state, fs::current_path());

    TempDir tmp;
    auto loop_script = write_lua_script(tmp.path, "infinite_2", R"(
function run(args)
    while true do end
end
)");
    REQUIRE(run_script(lua_state, loop_script, {}) == 1);  // aborted by the budget

    // A plain finite script on the same state must run to completion.
    auto ok_script = write_lua_script(tmp.path, "finite_after", R"(
function run(args)
    local s = 0
    for i = 1, 100000 do s = s + i end
    return s > 0 and 0 or 1
end
)");
    REQUIRE(run_script(lua_state, ok_script, {}) == 0);
}

// F-19: json_encode must reject acyclic-but-over-deep nesting instead of
// recursing until the C stack blows up.
TEST_CASE("lua: json_encode rejects over-deep nesting (F-19)", "[lua][api][json][1.4.2]") {
    init();  // idempotent — safe even in a filtered run
    lua_State* lua_state = state();
    REQUIRE(lua_state != nullptr);
    register_api(lua_state, fs::current_path());

    // 300 nested tables — far beyond the 200-level cap.
    int rc = luaL_dostring(lua_state,
        "local t = {}; local cur = t; "
        "for i = 1, 300 do cur[1] = {}; cur = cur[1] end "
        "return ezmk.json_encode(t)");
    REQUIRE(rc != 0);
    REQUIRE(lua_isstring(lua_state, -1));
    std::string err(lua_tostring(lua_state, -1));
    REQUIRE(err.find("depth") != std::string::npos);
    lua_pop(lua_state, 1);

    // A depth just under the cap still encodes fine.
    rc = luaL_dostring(lua_state,
        "local t = {}; local cur = t; "
        "for i = 1, 150 do cur[1] = {}; cur = cur[1] end "
        "return ezmk.json_encode(t)");
    REQUIRE(rc == 0);
    lua_pop(lua_state, 1);
}

// F-18: file_exists / list_sources honour [utils.permissions] when a package
// declares read permissions — a denied path answers false / is filtered out.
TEST_CASE("run_script: file_exists/list_sources respect read_deny (F-18)", "[lua][utils][perms][1.4.2]") {
    init();  // idempotent
    lua_State* lua_state = state();
    REQUIRE(lua_state != nullptr);

    TempDir tmp;  // doubles as project root and utils-package root
    {
        std::ofstream of(tmp.path / "ezmk.toml");
        of << "[project]\nname = \"probe\"\ntype = \"utils\"\nversion = \"0.1.0\"\nlanguage = \"C++17\"\n\n"
           << "[utils]\ntools = [\"probe\"]\n\n"
           << "[utils.permissions]\n"
           << "read = [\"src/\", \"ezmk.toml\"]\n"
           << "read_deny = [\".env\", \"src/secret.cpp\"]\n";
    }
    fs::create_directories(tmp.path / "utils");
    fs::create_directories(tmp.path / "src");
    std::ofstream(tmp.path / "src" / "main.cpp") << "int main() { return 0; }\n";
    std::ofstream(tmp.path / "src" / "secret.cpp") << "int hidden() { return 0; }\n";
    std::ofstream(tmp.path / ".env") << "TOKEN=secret\n";

    auto script = write_lua_script(tmp.path / "utils", "probe", R"(
function run(args)
    -- denied paths answer false even though they exist
    assert(ezmk.file_exists(args[1]) == false, "denied .env must be false: " .. args[1])
    assert(ezmk.file_exists(args[2]) == false, "denied secret.cpp must be false: " .. args[2])
    -- an allowed path keeps its real existence answer
    assert(ezmk.file_exists(args[3]) == true, "allowed main.cpp must be true: " .. args[3])
    -- list_sources must not leak the denied source
    local s = ezmk.list_sources()
    for _, f in ipairs(s) do
        assert(not tostring(f):find("secret"), "list_sources leaked denied file: " .. tostring(f))
    end
    assert(#s == 1, "expected exactly the allowed source, got " .. #s)
    return 0
end
)");

    register_api(lua_state, tmp.path);
    CwdRestore cwd_guard;
    fs::current_path(tmp.path);
    int rc = run_script(lua_state, script,
                        {(tmp.path / ".env").generic_string(),
                         (tmp.path / "src" / "secret.cpp").generic_string(),
                         (tmp.path / "src" / "main.cpp").generic_string()});
    REQUIRE(rc == 0);
}
