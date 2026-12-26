// Unit tests for cache.cpp
#define CATCH_AMALGAMATED_CUSTOM_MAIN
#include "catch2.hpp"
#include "ezmk/common/build/cache.hpp"
#include "ezmk/config/config.hpp"
#include "ezmk/common/crypto.hpp"
#include "ezmk/common/build/lockfile.hpp"
#include "ezmk/common/util.hpp"
#include "test_helpers.hpp"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;
using namespace ezmk::common::build;
using namespace ezmk::config;
using namespace ezmk::common;

// ===================================================================
// compile_options_signature()
// ===================================================================

TEST_CASE("compile_options_signature: deterministic", "[cache]") {
    CompileSection cs;
    cs.flags = {"-Wall", "-O2"};
    cs.include_dirs = {"include", "thirdparty/include"};

    auto sig1 = compile_options_signature(cs);
    auto sig2 = compile_options_signature(cs);

    REQUIRE(sig1 == sig2);
    REQUIRE(sig1.size() == 64); // SHA-256 hex output
}

TEST_CASE("compile_options_signature: different flags → different signature", "[cache]") {
    CompileSection cs1;
    cs1.flags = {"-Wall", "-O2"};
    cs1.include_dirs = {"include"};

    CompileSection cs2;
    cs2.flags = {"-Wall", "-O0"};
    cs2.include_dirs = {"include"};

    auto sig1 = compile_options_signature(cs1);
    auto sig2 = compile_options_signature(cs2);

    REQUIRE(sig1 != sig2);
}

TEST_CASE("compile_options_signature: different include dirs → different signature", "[cache]") {
    CompileSection cs1;
    cs1.include_dirs = {"include"};
    CompileSection cs2;
    cs2.include_dirs = {"include", "extra"};

    REQUIRE(compile_options_signature(cs1) != compile_options_signature(cs2));
}

TEST_CASE("compile_options_signature: with extra includes", "[cache]") {
    CompileSection cs;
    cs.flags = {"-Wall"};
    cs.include_dirs = {"include"};

    auto sig1 = compile_options_signature(cs, {});
    auto sig2 = compile_options_signature(cs, {fs::path("/extra/include")});

    REQUIRE(sig1 != sig2);
}

TEST_CASE("compile_options_signature: msvc_flags affect signature", "[cache]") {
    CompileSection cs1, cs2;
    cs1.flags = {"-Wall"};
    cs2.flags = {"-Wall"};
    cs2.msvc_flags = {"/utf-8"};

    REQUIRE(compile_options_signature(cs1) != compile_options_signature(cs2));
}

TEST_CASE("compile_options_signature: std_flag affects signature", "[cache]") {
    CompileSection cs;
    cs.flags = {"-Wall"};

    auto sig1 = compile_options_signature(cs, {}, "-std=c++17");
    auto sig2 = compile_options_signature(cs, {}, "-std=c++20");

    REQUIRE(sig1 != sig2);
}

TEST_CASE("compile_options_signature: empty compile section", "[cache]") {
    CompileSection cs;
    auto sig = compile_options_signature(cs);
    REQUIRE(sig.size() == 64); // Still a valid hash
}

TEST_CASE("compile_options_signature: stdlib affects signature", "[cache][1.1.2]") {
    CompileSection cs;
    // 1.1.2 C2: changing [project].stdlib must invalidate the cache
    auto sig1 = compile_options_signature(cs, {}, "", "libstdc++", false);
    auto sig2 = compile_options_signature(cs, {}, "", "libc++", false);
    REQUIRE(sig1 != sig2);
}

TEST_CASE("compile_options_signature: use_pic affects signature", "[cache][1.1.2]") {
    CompileSection cs;
    // 1.1.2 C2: switching type static↔shared toggles -fPIC and must invalidate
    auto sig1 = compile_options_signature(cs, {}, "", "", false);
    auto sig2 = compile_options_signature(cs, {}, "", "", true);
    REQUIRE(sig1 != sig2);
}

// ===================================================================
// iso_time()
// ===================================================================

TEST_CASE("iso_time: format check", "[cache]") {
    auto t = iso_time();
    // Expected format: 2026-06-22T12:34:56Z
    REQUIRE(t.size() >= 20);
    REQUIRE(t.find('T') != std::string::npos);
    REQUIRE(t.back() == 'Z');
}

// 1.4.2 F-37: the record version gate.
TEST_CASE("load_record: version gate (1.4.2 F-37)", "[cache][1.4.2]") {
    TempDir tmp;
    auto rec_path = tmp.path / "record.json";

    SECTION("a record from a newer ezmk is ignored instead of partially read") {
        std::ofstream(rec_path) << R"({
  "version": 3,
  "compiler": "g++",
  "files": {
    "src/main.cpp": {
      "source_hash": "abc",
      "object_file": "build/main.o",
      "compiler": "g++",
      "compile_opts": [],
      "dependencies": []
    }
  }
})";
        auto rec = load_record(rec_path);
        // Empty record ⇒ every source is a cache miss (a full, correct rebuild).
        REQUIRE(rec.files.empty());
        REQUIRE(rec.compiler.empty());
    }

    SECTION("the current version still loads") {
        std::ofstream(rec_path) << R"({
  "version": 2,
  "compiler": "g++",
  "files": {
    "src/main.cpp": {
      "source_hash": "abc",
      "object_file": "build/main.o",
      "compiler": "g++",
      "compile_opts": [],
      "dependencies": []
    }
  }
})";
        auto rec = load_record(rec_path);
        REQUIRE(rec.version == 2);
        REQUIRE(rec.compiler == "g++");
        REQUIRE(rec.files.count("src/main.cpp") == 1);
    }

    SECTION("a legacy v1 record (no compiler_version) still loads") {
        std::ofstream(rec_path) << R"({
  "version": 1,
  "compiler": "g++",
  "files": {}
})";
        auto rec = load_record(rec_path);
        REQUIRE(rec.version == 1);
        REQUIRE(rec.compiler == "g++");
    }
}

// ===================================================================
// same_dependency_paths()
// ===================================================================

TEST_CASE("same_dependency_paths: identical sets", "[cache]") {
    std::vector<DepEntry> a = {
        {"include/foo.h", "hash1"},
        {"include/bar.h", "hash2"},
    };
    std::vector<DepEntry> b = {
        {"include/bar.h", "different_hash"},
        {"include/foo.h", "another_hash"},
    };

    REQUIRE(same_dependency_paths(a, b));
}

TEST_CASE("same_dependency_paths: different sets", "[cache]") {
    std::vector<DepEntry> a = {
        {"include/foo.h", "hash1"},
    };
    std::vector<DepEntry> b = {
        {"include/bar.h", "hash2"},
    };

    REQUIRE_FALSE(same_dependency_paths(a, b));
}

TEST_CASE("same_dependency_paths: different sizes", "[cache]") {
    std::vector<DepEntry> a = {
        {"include/foo.h", "hash1"},
        {"include/bar.h", "hash2"},
    };
    std::vector<DepEntry> b = {
        {"include/foo.h", "hash3"},
    };

    REQUIRE_FALSE(same_dependency_paths(a, b));
}

TEST_CASE("same_dependency_paths: both empty", "[cache]") {
    std::vector<DepEntry> a;
    std::vector<DepEntry> b;
    REQUIRE(same_dependency_paths(a, b));
}

TEST_CASE("same_dependency_paths: one empty one not", "[cache]") {
    std::vector<DepEntry> a;
    std::vector<DepEntry> b = {{"include/x.h", "hash"}};
    REQUIRE_FALSE(same_dependency_paths(a, b));
}

// ===================================================================
// load_record() / save_record() round-trip
// ===================================================================

static fs::path temp_record_path() {
    return fs::temp_directory_path() / ("ezmk_test_record_" +
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) +
        ".json");
}

TEST_CASE("load_record: empty when file doesn't exist", "[cache]") {
    auto rec = load_record("nonexistent_record_12345.json");
    REQUIRE(rec.version == 2);
    REQUIRE(rec.compile_options_signature.empty());
    REQUIRE(rec.files.empty());
}

TEST_CASE("save_record + load_record: round-trip", "[cache]") {
    auto path = temp_record_path();

    CacheRecord rec;
    rec.version = 2;
    rec.compile_options_signature = "test_signature_abc";

    FileEntry fe;
    fe.source_hash = "abc123";
    fe.object_file = ".ezmk/cache/obj/main.o";
    fe.compiler = "g++";
    fe.compile_opts = {"-Wall", "-O2"};
    fe.dependencies = {
        {"include/foo.h", "hash_foo"},
        {"include/bar.h", "hash_bar"},
    };
    fe.last_build_time = "2026-06-22T12:00:00Z";
    rec.files["src/main.cpp"] = fe;

    save_record(rec, path);
    REQUIRE(ezmk::common::file_exists(path));

    auto loaded = load_record(path);
    REQUIRE(loaded.version == 2);
    REQUIRE(loaded.compile_options_signature == "test_signature_abc");
    REQUIRE(loaded.files.size() == 1);

    auto& loaded_fe = loaded.files["src/main.cpp"];
    REQUIRE(loaded_fe.source_hash == "abc123");
    REQUIRE(loaded_fe.object_file == ".ezmk/cache/obj/main.o");
    REQUIRE(loaded_fe.compiler == "g++");
    REQUIRE(loaded_fe.compile_opts.size() == 2);
    REQUIRE(loaded_fe.compile_opts[0] == "-Wall");
    REQUIRE(loaded_fe.compile_opts[1] == "-O2");
    REQUIRE(loaded_fe.dependencies.size() == 2);
    REQUIRE(loaded_fe.dependencies[0].path == "include/foo.h");
    REQUIRE(loaded_fe.dependencies[0].hash == "hash_foo");
    REQUIRE(loaded_fe.dependencies[1].path == "include/bar.h");
    REQUIRE(loaded_fe.dependencies[1].hash == "hash_bar");
    REQUIRE(loaded_fe.last_build_time == "2026-06-22T12:00:00Z");

    fs::remove(path);
}

TEST_CASE("save_record + load_record: multiple files", "[cache]") {
    auto path = temp_record_path();

    CacheRecord rec;
    rec.compile_options_signature = "multi_sig";

    FileEntry fe1;
    fe1.source_hash = "hash1";
    fe1.compiler = "g++";
    rec.files["src/a.cpp"] = fe1;

    FileEntry fe2;
    fe2.source_hash = "hash2";
    fe2.compiler = "g++";
    rec.files["src/b.cpp"] = fe2;

    save_record(rec, path);
    auto loaded = load_record(path);

    REQUIRE(loaded.files.size() == 2);
    REQUIRE(loaded.files["src/a.cpp"].source_hash == "hash1");
    REQUIRE(loaded.files["src/b.cpp"].source_hash == "hash2");

    fs::remove(path);
}

TEST_CASE("save_record + load_record: empty record", "[cache]") {
    auto path = temp_record_path();

    CacheRecord rec;
    save_record(rec, path);
    auto loaded = load_record(path);

    REQUIRE(loaded.version == 2);
    REQUIRE(loaded.files.empty());

    fs::remove(path);
}

TEST_CASE("load_record: corrupted JSON returns empty record", "[cache]") {
    auto path = temp_record_path();

    // Write invalid JSON
    std::ofstream f(path);
    f << "this is not valid JSON {{{";
    f.close();

    auto rec = load_record(path);
    // Should return empty record on parse failure (not throw)
    REQUIRE(rec.version == 2);
    REQUIRE(rec.files.empty());

    fs::remove(path);
}

// ===================================================================
// check_cache() — basic tests
// ===================================================================

TEST_CASE("check_cache: no entry → nullopt", "[cache]") {
    auto tmp_dir = fs::temp_directory_path() / ("ezmk_cache_test_" +
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::create_directories(tmp_dir);

    fs::path src = tmp_dir / "test.cpp";
    { std::ofstream f(src); f << "int main() { return 0; }"; }

    CompileSection compile;
    CacheRecord record;

    auto result = check_cache(src, compile, record, tmp_dir);
    REQUIRE_FALSE(result.has_value());

    fs::remove_all(tmp_dir);
}

TEST_CASE("check_cache: matching entry → cache hit", "[cache]") {
    auto tmp_dir = fs::temp_directory_path() / ("ezmk_cache_hit_" +
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::create_directories(tmp_dir);
    fs::create_directories(tmp_dir / "include");
    fs::create_directories(tmp_dir / ".ezmk/cache/obj");

    // Create source, header, and cache object files
    fs::path src = tmp_dir / "src_file.cpp";
    { std::ofstream f(src); f << "// test source"; }

    fs::path hdr = tmp_dir / "include/test.h";
    { std::ofstream f(hdr); f << "// test header"; }

    fs::path obj = tmp_dir / ".ezmk/cache/obj/src_file.o";
    { std::ofstream f(obj); f << "fake object"; }

    // Build a cache record with current hashes
    CompileSection compile;
    compile.flags = {"-Wall"};

    CacheRecord record;
    record.compile_options_signature = compile_options_signature(compile);

    FileEntry fe;
    fe.source_hash = sha256_file(src);
    fe.object_file = ".ezmk/cache/obj/src_file.o";
    fe.compiler = "g++";
    fe.compile_opts = {"-Wall"};
    DepEntry dep;
    dep.path = "include/test.h";
    dep.hash = sha256_file(hdr);
    fe.dependencies.push_back(dep);
    record.files["src_file.cpp"] = fe;

    auto result = check_cache(src, compile, record, tmp_dir);
    REQUIRE(result.has_value());
    REQUIRE(*result == (tmp_dir / ".ezmk/cache/obj/src_file.o"));

    fs::remove_all(tmp_dir);
}

TEST_CASE("check_cache: source hash changed → nullopt", "[cache]") {
    auto tmp_dir = fs::temp_directory_path() / ("ezmk_cache_chg_" +
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::create_directories(tmp_dir);
    fs::create_directories(tmp_dir / ".ezmk/cache/obj");

    fs::path src = tmp_dir / "changing.cpp";
    std::ofstream(src) << "// version 1";

    CompileSection compile;
    CacheRecord record;
    record.compile_options_signature = compile_options_signature(compile);

    FileEntry fe;
    fe.source_hash = "old_different_hash";
    fe.object_file = ".ezmk/cache/obj/changing.o";
    fe.compiler = "g++";
    record.files["changing.cpp"] = fe;

    auto result = check_cache(src, compile, record, tmp_dir);
    REQUIRE_FALSE(result.has_value());

    fs::remove_all(tmp_dir);
}

TEST_CASE("check_cache: header hash changed → nullopt", "[cache]") {
    auto tmp_dir = fs::temp_directory_path() / ("ezmk_cache_hdr_" +
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::create_directories(tmp_dir);
    fs::create_directories(tmp_dir / "include");
    fs::create_directories(tmp_dir / ".ezmk/cache/obj");

    fs::path src = tmp_dir / "src.cpp";
    std::ofstream(src) << "// source";

    fs::path hdr = tmp_dir / "include/updated.h";
    std::ofstream(hdr) << "// new header content";

    CompileSection compile;
    CacheRecord record;
    record.compile_options_signature = compile_options_signature(compile);

    FileEntry fe;
    fe.source_hash = sha256_file(src);
    fe.object_file = ".ezmk/cache/obj/src.o";
    fe.compiler = "g++";
    fe.dependencies = {
        {"include/updated.h", "old_hash_that_no_longer_matches"},
    };
    record.files["src.cpp"] = fe;

    auto result = check_cache(src, compile, record, tmp_dir);
    REQUIRE_FALSE(result.has_value());

    fs::remove_all(tmp_dir);
}

// ===================================================================
// 1.4.0-pre.1: 跨盘符/跨根缓存键 — safe_relative 空路径回退
// ===================================================================
//
// Windows 跨盘符（绝对 src_dir 在 D:\、项目根在 C:\ 等）时 fs::relative 返回
// 空路径：旧代码把空串当缓存键，不同源文件键碰撞（对象覆盖、增量构建结果
// 错误）。修复后键回退为绝对路径。以下用例通过公共 API（check_cache）验证。

TEST_CASE("check_cache: cross-root source never hits an empty-key entry", "[cache][1.4.0-pre.1]") {
    // 旧代码在跨盘符下会把键写成空串（fs::relative 返回空）——含空键的条目
    // 不得再被任何跨根/跨盘符源文件命中，否则就是不同源文件共享同一键。
    auto tmp_dir = fs::temp_directory_path() / ("ezmk_cache_emptykey_" +
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::create_directories(tmp_dir);

    fs::path src = tmp_dir / "a.cpp";
    { std::ofstream f(src); f << "// source"; }

    // 项目根与源文件不同根（Windows 跨盘符；POSIX 用不存在的根目录）
#ifdef EZMK_WIN
    fs::path proj_root = (tmp_dir.root_name() == "C:" ? fs::path("D:/root")
                                                      : fs::path("C:/root"));
#else
    fs::path proj_root("/nonexistent_ezmk_root_xyz");
#endif

    CompileSection compile;
    CacheRecord record;
    record.compile_options_signature = compile_options_signature(compile);

    // 条目刻意填成「旧代码会写出的空键」，且 hash/签名都匹配——若空键仍可被
    // 命中，说明修复失效（误命中即对象覆盖）。
    FileEntry fe;
    fe.source_hash = sha256_file(src);
    fe.object_file = "obj/a.o";
    fe.compiler = "g++";
    record.files[""] = fe;

    auto result = check_cache(src, compile, record, proj_root);
    REQUIRE_FALSE(result.has_value());

    fs::remove_all(tmp_dir);
}

#ifdef EZMK_WIN
TEST_CASE("check_cache: cross-drive sources map to distinct absolute keys", "[cache][1.4.0-pre.1]") {
    // 修复后键回退为绝对 generic 路径：两个不同位置的源文件在跨盘符 proj_root
    // 下各自命中自己的条目（键不碰撞），而不是都 miss 或互相命中。
    auto tmp_dir = fs::temp_directory_path() / ("ezmk_cache_xdrive_" +
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::create_directories(tmp_dir / "sub");

    fs::path src_a = tmp_dir / "a.cpp";
    fs::path src_b = tmp_dir / "sub" / "b.cpp";
    { std::ofstream f(src_a); f << "// source a"; }
    { std::ofstream f(src_b); f << "// source b"; }

    // 项目根固定在与源文件不同盘符的绝对路径（无需真实存在——fs::relative
    // 只比较根名，跨盘符即返回空路径）。
    fs::path proj_root = (tmp_dir.root_name() == "C:" ? fs::path("D:/root")
                                                      : fs::path("C:/root"));

    CompileSection compile;
    CacheRecord record;
    record.compile_options_signature = compile_options_signature(compile);

    FileEntry fe_a;
    fe_a.source_hash = sha256_file(src_a);
    fe_a.object_file = "obj/a.o";
    fe_a.compiler = "g++";

    FileEntry fe_b;
    fe_b.source_hash = sha256_file(src_b);
    fe_b.object_file = "obj/b.o";
    fe_b.compiler = "g++";

    // 键 = 回退后的绝对 generic 路径，两个源文件互不相同
    std::string key_a = fs::absolute(src_a).generic_string();
    std::string key_b = fs::absolute(src_b).generic_string();
    REQUIRE(key_a != key_b);
    record.files[key_a] = fe_a;
    record.files[key_b] = fe_b;

    auto hit_a = check_cache(src_a, compile, record, proj_root);
    auto hit_b = check_cache(src_b, compile, record, proj_root);

    REQUIRE(hit_a.has_value());
    REQUIRE(hit_b.has_value());
    REQUIRE(*hit_a == proj_root / "obj/a.o");
    REQUIRE(*hit_b == proj_root / "obj/b.o");
    REQUIRE(*hit_a != *hit_b);

    fs::remove_all(tmp_dir);
}
#endif

// ===================================================================
// parse_depfile_and_hash()
// ===================================================================

TEST_CASE("parse_depfile_and_hash: empty when file doesn't exist", "[cache]") {
    auto deps = parse_depfile_and_hash("nonexistent_depfile.d");
    REQUIRE(deps.empty());
}

TEST_CASE("parse_depfile_and_hash: basic parsing", "[cache]") {
    auto tmp_dir = fs::temp_directory_path() / ("ezmk_dep_" +
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::create_directories(tmp_dir);

    // Create a simple .d file
    auto depfile = tmp_dir / "test.d";
    {
        std::ofstream f(depfile);
        // Standard GCC -MMD output format:
        //   target.o: dep1.h dep2.h
        f << "test.o: include/foo.h include/bar.h\n";
    }

    // Create the actual header files so sha256_file() works
    fs::create_directories(tmp_dir / "include");
    std::ofstream(tmp_dir / "include/foo.h") << "// foo";
    std::ofstream(tmp_dir / "include/bar.h") << "// bar";

    // Note: parse_depfile_and_hash reads absolute paths from the .d file.
    // Our test file has relative paths, so sha256_file will look at cwd/include/
    // This is an edge case; the actual .d files have absolute paths.
    // We just verify the function runs without throwing.
    REQUIRE_NOTHROW(parse_depfile_and_hash(depfile));

    fs::remove_all(tmp_dir);
}

// 1.1.3 C1: SOURCE_DATE_EPOCH resolution must not throw on non-numeric input
// (it runs on worker threads under -jN — a throw crashes the thread).
TEST_CASE("resolve_source_date_epoch: invalid env SDE returns 0 without throwing", "[cache][1.1.3]") {
    CompileSection cfg;
    cfg.deterministic = true;
    cfg.source_date_epoch = 0;
    EnvGuard env("SOURCE_DATE_EPOCH", "abc");
    REQUIRE_NOTHROW(resolve_source_date_epoch(cfg));
    REQUIRE(resolve_source_date_epoch(cfg) == 0);
}

TEST_CASE("resolve_source_date_epoch: valid env SDE is parsed", "[cache][1.1.3]") {
    CompileSection cfg;
    cfg.deterministic = true;
    cfg.source_date_epoch = 0;
    EnvGuard env("SOURCE_DATE_EPOCH", "1700000000");
    REQUIRE(resolve_source_date_epoch(cfg) == 1700000000ull);
}

TEST_CASE("resolve_source_date_epoch: config value wins over env", "[cache][1.1.3]") {
    CompileSection cfg;
    cfg.deterministic = true;
    cfg.source_date_epoch = 42;
    EnvGuard env("SOURCE_DATE_EPOCH", "999");
    REQUIRE(resolve_source_date_epoch(cfg) == 42);
}

TEST_CASE("resolve_source_date_epoch: non-deterministic ignores env", "[cache][1.1.3]") {
    CompileSection cfg;
    cfg.deterministic = false;
    cfg.source_date_epoch = 0;
    EnvGuard env("SOURCE_DATE_EPOCH", "123");
    REQUIRE(resolve_source_date_epoch(cfg) == 0);
}

// 1.2.0-dev.9: include_dirs 含默认 "include" 时与 def_inc (proj_root/include) 重复，
// 必须保序去重（GCC 分支）。
TEST_CASE("build_compile_args: def_inc + include_dirs dedup (GCC)", "[cache][1.2.0-dev.9]") {
    TempDir tmp;
    fs::create_directories(tmp.path / "include");
    fs::create_directories(tmp.path / "extra");
    fs::create_directories(tmp.path / "src");
    fs::create_directories(tmp.path / "build");
    std::ofstream(tmp.path / "src" / "main.cpp") << "int main() { return 0; }\n";

    CompileInput in;
    in.proj_root = tmp.path;
    in.compile.include_dirs = {"include", "extra"};  // "include" duplicates def_inc
    in.lang.compiler = "g++";
    in.lang.std_flag = "-std=c++17";

    auto args = build_compile_args(in, tmp.path / "src" / "main.cpp",
                                   tmp.path / "build" / "main.o");

    std::string inc = "-I" + (tmp.path / "include").string();
    std::string extra = "-I" + (tmp.path / "extra").string();
    REQUIRE(std::count(args.begin(), args.end(), inc) == 1);
    REQUIRE(std::count(args.begin(), args.end(), extra) == 1);

    // 保序：include 在 extra 之前
    auto it_inc = std::find(args.begin(), args.end(), inc);
    auto it_extra = std::find(args.begin(), args.end(), extra);
    REQUIRE(it_inc != args.end());
    REQUIRE(it_extra != args.end());
    REQUIRE(it_inc < it_extra);
}

// 1.2.0-dev.9: 同上，MSVC 分支（/I 形式）。
TEST_CASE("build_compile_args: def_inc + include_dirs dedup (MSVC)", "[cache][1.2.0-dev.9]") {
    TempDir tmp;
    fs::create_directories(tmp.path / "include");
    fs::create_directories(tmp.path / "src");
    fs::create_directories(tmp.path / "build");
    std::ofstream(tmp.path / "src" / "main.cpp") << "int main() { return 0; }\n";

    CompileInput in;
    in.proj_root = tmp.path;
    in.compile.include_dirs = {"include"};  // duplicates def_inc
    in.lang.compiler = "cl.exe";
    in.lang.std_flag = "-std=c++17";
    in.tc.family = ezmk::common::build::CompilerFamily::Msvc;

    auto args = build_compile_args(in, tmp.path / "src" / "main.cpp",
                                   tmp.path / "build" / "main.obj");

    std::string inc = "/I" + (tmp.path / "include").string();
    REQUIRE(std::count(args.begin(), args.end(), inc) == 1);
}

// 1.5.0-dev.12 (MSVC verification): /Zi used to make every parallel cl.exe
// write the same default .pdb (C1041/C1090 with many sources). Each object
// must get its own /Fd path.
TEST_CASE("build_compile_args: /Zi gets a per-object /Fd (1.5.0-dev.12)",
          "[cache][1.5.0-dev.12]") {
    TempDir tmp;
    fs::create_directories(tmp.path / "src");
    fs::create_directories(tmp.path / "build");
    std::ofstream(tmp.path / "src" / "main.cpp") << "int main() { return 0; }\n";

    CompileInput in;
    in.proj_root = tmp.path;
    in.lang.compiler = "cl.exe";
    in.lang.std_flag = "-std=c++17";
    in.tc.family = ezmk::common::build::CompilerFamily::Msvc;
    in.compile.flags = {"-g"};  // → /Zi

    const fs::path obj = tmp.path / "build" / "main.obj";
    auto args = build_compile_args(in, tmp.path / "src" / "main.cpp", obj);

    bool has_zi = false;
    bool has_fd = false;
    for (const auto& a : args) {
        if (a == "/Zi") has_zi = true;
        if (a.rfind("/Fd", 0) == 0) {
            has_fd = true;
            CHECK(a.find(obj.string()) != std::string::npos);
        }
    }
    CHECK(has_zi);
    CHECK(has_fd);
}

// 1.2.0-dev.11: the RESOLVED SOURCE_DATE_EPOCH must be part of the cache
// signature — it is injected via the child env and embedded in objects, so a
// change must invalidate cached objects even though the command line is the
// same.
TEST_CASE("compile_options_signature: source_date_epoch is folded in", "[cache][1.2.0-dev.11]") {
    CompileSection cs;
    cs.deterministic = true;
    cs.source_date_epoch = 1700000000;
    auto sig1 = compile_options_signature(cs);
    cs.source_date_epoch = 1800000000;
    auto sig2 = compile_options_signature(cs);
    REQUIRE(sig1 != sig2);

    // zero (unset) vs set must also differ
    cs.source_date_epoch = 0;
    auto sig0 = compile_options_signature(cs);
    REQUIRE(sig0 != sig2);
}

// 1.2.0-dev.11: GCC depfiles escape spaces with a backslash — a Windows path
// like "C:\My Project\hdr.hpp" is written as "C:\My\ Project\hdr.hpp". The
// parser must not split the token at the escaped space, or the header path is
// never hashed and changes go undetected.
TEST_CASE("parse_depfile_and_hash: escaped spaces stay in the path", "[cache][1.2.0-dev.11]") {
    TempDir tmp;
    fs::path depfile = tmp.path / "x.d";
    // Raw depfile bytes: the space in "My Project" is escaped as "\ "
    std::string content = "src/main.o: C:\\My\\ Project\\include\\hdr.hpp \\\n"
                          "  C:\\Other\\ Path\\a.hpp\n";
    { std::ofstream(depfile) << content; }

    auto deps = parse_depfile_and_hash(depfile);
    REQUIRE(deps.size() == 2);
    // Escaped space decoded, token not split
    REQUIRE(deps[0].path == "C:\\My Project\\include\\hdr.hpp");
    REQUIRE(deps[1].path == "C:\\Other Path\\a.hpp");
}

// ===================================================================
// 1.4.5: the deterministic signature hashes the ACTIVE lockfile
// ===================================================================

// build.cpp (save side) and cache.cpp (check side) must hash the SAME file. The
// old code hard-coded `proj_root / "ezmk.lock"` on both sides, which is fine
// only until the file is renamed: after migration the hard-coded name no longer
// resolves, that side silently drops the lock segment, and the two signatures
// can never match again — the exact failure mode 1.4.2 had to fix (every build
// recompiles everything). Both sides now go through ezmk::common::build::active_path().
TEST_CASE("check_cache: deterministic signature follows the active lockfile (1.4.5)",
          "[cache][1.4.5]") {
    TempDir tmp;
    fs::create_directories(tmp.path / ".ezmk/cache/obj");

    fs::path src = tmp.path / "src_file.cpp";
    { std::ofstream(src) << "// test source"; }
    { std::ofstream(tmp.path / ".ezmk/cache/obj/src_file.o") << "fake object"; }

    CompileSection compile;
    CacheRecord record;
    record.deterministic = true;

    FileEntry fe;
    fe.source_hash = sha256_file(src);
    fe.object_file = ".ezmk/cache/obj/src_file.o";
    fe.compiler = "g++";
    record.files["src_file.cpp"] = fe;

    // Pre-1.4.5 state: a TOML lockfile is the only one on disk. The save side's
    // signature = options + ":" + lockfile content hash.
    fs::path legacy = ezmk::common::build::legacy_lockfile_path(tmp.path);
    ezmk::common::file_write(legacy, "[metadata]\nversion = 1\ndirect_deps = []\n");
    record.compile_options_signature =
        compile_options_signature(compile) + ":" + sha256_file(legacy);
    REQUIRE(check_cache(src, compile, record, tmp.path).has_value());

    // Migration: ezmk.lock.json lands and the legacy file is removed.
    fs::path json_path = ezmk::common::build::lockfile_path(tmp.path);
    ezmk::common::file_write(json_path, "{\n  \"metadata\": {\n    \"version\": 1\n  }\n}\n");
    REQUIRE(ezmk::common::file_exists(legacy));
    fs::remove(legacy);

    // The signature recorded against the legacy file must not hit any more:
    // the check side now hashes the JSON file (format + name changed, so the
    // content hash changed too). This asserts the check side FOLLOWS the active
    // file — a hard-coded name would look up a missing file instead and drop the
    // lock segment, which is also a mismatch, but silently.
    REQUIRE_FALSE(check_cache(src, compile, record, tmp.path).has_value());

    // Re-signing against the new file restores the hit, and it stays stable:
    // migration costs exactly one full rebuild, not one per build.
    record.compile_options_signature =
        compile_options_signature(compile) + ":" + sha256_file(json_path);
    REQUIRE(check_cache(src, compile, record, tmp.path).has_value());
}

// 1.5.0-dev.9: compiler/linker diagnostic classification
TEST_CASE("cache: diagnostic warning detection", "[cache][1.5.0-dev.9]") {
    REQUIRE(has_diagnostic_warning("foo.cpp:1:2: warning: unused variable"));
    REQUIRE(has_diagnostic_warning("foo.cpp(1): warning C4996: deprecated"));
    REQUIRE(has_diagnostic_warning("LINK : warning LNK4006: duplicate"));
    REQUIRE(has_diagnostic_warning("ld: warning: cannot find entry"));
    REQUIRE_FALSE(has_diagnostic_warning("foo.cpp:1:2: error: boom"));
    REQUIRE_FALSE(has_diagnostic_warning(""));
}
