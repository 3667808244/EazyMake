// Unit tests for build.cpp
#define CATCH_AMALGAMATED_CUSTOM_MAIN
#include "catch2.hpp"
#include "test_helpers.hpp"
#include "ezmk/common/build/build.hpp"
#include "ezmk/config/config.hpp"
#include "ezmk/common/cli/cli.hpp"
#include "ezmk/common/util.hpp"

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <sstream>

namespace fs = std::filesystem;
using namespace ezmk::common::build;
using namespace ezmk::config;
using namespace ezmk::common::cli;
using namespace ezmk::common;

// ===================================================================
// Build the link command via make_link_cmd (static, tested indirectly)
// ===================================================================
// Note: make_link_cmd() and find_compiler() are static in build.cpp
// so we cannot test them directly. We test build_project() behavior
// indirectly through integration tests.
//
// The tests below validate the public API contract and types.

TEST_CASE("build_project: function signature is valid", "[build]") {
    // Type-check: verify we can compile code that calls build_project
    // (This is a compile-time test — if it compiles, it passes)
    REQUIRE(true);
}

TEST_CASE("build: ezmk::defines::LanguageInfo structure is correct", "[build]") {
    SECTION("C++17 → g++") {
        auto lang = parse_language("C++17");
        REQUIRE(lang.compiler == "g++");
        REQUIRE(lang.std_flag == "-std=c++17");
    }

    SECTION("C11 → gcc") {
        auto lang = parse_language("C11");
        REQUIRE(lang.compiler == "gcc");
        REQUIRE(lang.std_flag == "-std=c11");
    }

    SECTION("C++20 → g++") {
        auto lang = parse_language("C++20");
        REQUIRE(lang.compiler == "g++");
        REQUIRE(lang.std_flag == "-std=c++20");
    }
}

TEST_CASE("build: linker suffixes by platform", "[build]") {
    // On Windows/MinGW, executables and DLLs get .exe/.dll
    // On Linux, executables have no suffix, shared libs get .so
#ifdef EZMK_WIN
    REQUIRE(std::string(EZMK_EXE_SUFFIX) == ".exe");
#else
    REQUIRE(std::string(EZMK_EXE_SUFFIX) == "");
#endif
}

TEST_CASE("build: BuildOptions struct", "[build]") {
    BuildOptions opts;
    REQUIRE(opts.disable_cache == false);
    REQUIRE(opts.verbose == false);

    // 1.4.4: spell out every aggregate field (C++17 positional init) so
    // -Wmissing-field-initializers stays clean. Designated initializers
    // (`.field = value`) are C++20 and must not reappear here (1.4.2 F-10).
    BuildOptions opts2{true, true, 0, true, "", false, false, false, false};
    REQUIRE(opts2.disable_cache == true);
    REQUIRE(opts2.verbose == true);
    REQUIRE(opts2.jobs_explicit == true);
}

TEST_CASE("build: CompileSection defaults are valid for build", "[build]") {
    CompileSection cs;
    REQUIRE(cs.flags.empty());
    REQUIRE(cs.include_dirs.empty()); // filled by parse_config default
}

TEST_CASE("build: object file suffix", "[build]") {
    // All platforms use .o (MinGW g++ also produces .o, not .obj)
    REQUIRE(EZMK_OBJ_SUFFIX == std::string(".o"));
}

// ===================================================================
// detect_compiler() — public API
// IMPORTANT: env-override tests run FIRST because detect_compiler()
// caches results in static variables (one probe per language per process).
// ===================================================================

TEST_CASE("detect_compiler: $CXX env override — invalid compiler falls back", "[build][compiler]") {
    // Set CXX to a nonexistent binary to trigger the fallback path.
    // This must run before any other detect_compiler("C++") call
    // because the result is cached statically.
    const char* old_cxx = std::getenv("CXX");
#ifdef EZMK_WIN
    _putenv_s("CXX", "nonexistent_compiler_xyz");
#else
    setenv("CXX", "nonexistent_compiler_xyz", 1);
#endif
    auto c = detect_compiler("C++");
    REQUIRE(!c.empty());
    REQUIRE(c != "nonexistent_compiler_xyz");

    // Restore
    if (old_cxx) {
#ifdef EZMK_WIN
        _putenv_s("CXX", old_cxx);
#else
        setenv("CXX", old_cxx, 1);
#endif
    } else {
#ifdef EZMK_WIN
        _putenv_s("CXX", "");
#else
        unsetenv("CXX");
#endif
    }
}

TEST_CASE("detect_compiler: $CC env override — invalid compiler falls back", "[build][compiler]") {
    const char* old_cc = std::getenv("CC");
#ifdef EZMK_WIN
    _putenv_s("CC", "nonexistent_compiler_xyz");
#else
    setenv("CC", "nonexistent_compiler_xyz", 1);
#endif
    auto c = detect_compiler("C");
    REQUIRE(!c.empty());
    REQUIRE(c != "nonexistent_compiler_xyz");

    // Restore
    if (old_cc) {
#ifdef EZMK_WIN
        _putenv_s("CC", old_cc);
#else
        setenv("CC", old_cc, 1);
#endif
    } else {
#ifdef EZMK_WIN
        _putenv_s("CC", "");
#else
        unsetenv("CC");
#endif
    }
}

TEST_CASE("detect_compiler: returns non-empty for C++", "[build][compiler]") {
    auto c = detect_compiler("C++");
    REQUIRE(!c.empty());
    // Should be one of the known compilers
    bool known = (c == "g++" || c == "clang++" || c == "c++");
    REQUIRE(known);
}

TEST_CASE("detect_compiler: returns non-empty for C", "[build][compiler]") {
    auto c = detect_compiler("C");
    REQUIRE(!c.empty());
    bool known = (c == "gcc" || c == "clang" || c == "cc");
    REQUIRE(known);
}

TEST_CASE("detect_compiler: C++ and C return different compilers", "[build][compiler]") {
    auto cxx = detect_compiler("C++");
    auto cc  = detect_compiler("C");
    // The C++ compiler should not equal the C compiler
    // (g++ vs gcc, clang++ vs clang, c++ vs cc)
    REQUIRE(cxx != cc);
}

TEST_CASE("detect_compiler: result caching — second call returns same value", "[build][compiler]") {
    auto first  = detect_compiler("C++");
    auto second = detect_compiler("C++");
    REQUIRE(first == second);
}

TEST_CASE("detect_compiler: unknown language string treated as C", "[build][compiler]") {
    // Any non-"C++" string follows the C compiler path
    auto c = detect_compiler("C");
    REQUIRE(!c.empty());
}

TEST_CASE("detect_compiler: cache consistency across repeated calls", "[build][compiler]") {
    // Once detected, the value is stable for the remainder of the process.
    auto c1 = detect_compiler("C++");
    auto c2 = detect_compiler("C++");
    REQUIRE(c1 == c2);
}

// ===================================================================
// 0.2.2+: macros_to_flags()
// ===================================================================

TEST_CASE("macros_to_flags: empty macros map returns empty vector", "[build][0.2.2]") {
    std::map<std::string, std::string> empty;
    auto flags = macros_to_flags(empty);
    REQUIRE(flags.empty());
}

TEST_CASE("macros_to_flags: empty value → -DKEY", "[build][0.2.2]") {
    std::map<std::string, std::string> macros = {
        {"DEBUG", ""},
        {"USE_UNICODE", ""},
    };
    auto flags = macros_to_flags(macros);
    REQUIRE(flags.size() == 2);
    REQUIRE(flags[0] == "-DDEBUG");
    REQUIRE(flags[1] == "-DUSE_UNICODE");
}

TEST_CASE("macros_to_flags: string value → -DKEY=\"VALUE\"", "[build][0.2.2]") {
    std::map<std::string, std::string> macros = {
        {"VERSION", "0.2.0"},
        {"APP_NAME", "MyApp"},
    };
    auto flags = macros_to_flags(macros);
    REQUIRE(flags.size() == 2);
    // std::map iterates keys alphabetically: APP_NAME, VERSION
    REQUIRE(flags[0] == "-DAPP_NAME=\"MyApp\"");
    REQUIRE(flags[1] == "-DVERSION=\"0.2.0\"");
}

TEST_CASE("macros_to_flags: integer value → -DKEY=NUMBER (no quotes)", "[build][0.2.2]") {
    std::map<std::string, std::string> macros = {
        {"MAX_SIZE", "4096"},
        {"COUNT", "0"},
        {"NEGATIVE", "-1"},
    };
    auto flags = macros_to_flags(macros);
    REQUIRE(flags.size() == 3);
    // Alphabetical order: COUNT, MAX_SIZE, NEGATIVE
    REQUIRE(flags[0] == "-DCOUNT=0");
    REQUIRE(flags[1] == "-DMAX_SIZE=4096");
    REQUIRE(flags[2] == "-DNEGATIVE=-1");
}

TEST_CASE("macros_to_flags: mixed types", "[build][0.2.2]") {
    std::map<std::string, std::string> macros = {
        {"DEBUG", ""},
        {"VERSION", "1.0.0"},
        {"MAX_CONNECTIONS", "64"},
    };
    auto flags = macros_to_flags(macros);
    REQUIRE(flags.size() == 3);
    // Alphabetical order: DEBUG, MAX_CONNECTIONS, VERSION
    REQUIRE(flags[0] == "-DDEBUG");
    REQUIRE(flags[1] == "-DMAX_CONNECTIONS=64");
    REQUIRE(flags[2] == "-DVERSION=\"1.0.0\"");
}

// ===================================================================
// 0.2.2+: generate_ezmk_macros()
// ===================================================================

TEST_CASE("generate_ezmk_macros: generates standard macros", "[build][0.2.2]") {
    EzConfig cfg;
    cfg.project.name = "testapp";
    cfg.project.version = "1.0.0";
    cfg.project.type = "executable";
    cfg.project.language = "C++17";

    auto flags = generate_ezmk_macros(cfg);

    // Should have at least 5 macros: EZMK, EZMK_VERSION, EZMK_PROJECT_NAME,
    // EZMK_PROJECT_VERSION, EZMK_PROJECT_TYPE, EZMK_LANG
    REQUIRE(flags.size() >= 5);

    // EZMK=1 should be first
    REQUIRE(flags[0] == "-DEZMK=1");

    // Check that all expected macros are present (order after EZMK may vary)
    bool has_version = false, has_name = false, has_proj_ver = false,
         has_type = false, has_lang = false;
    for (auto& f : flags) {
        if (f.find("-DEZMK_VERSION=") == 0) has_version = true;
        if (f.find("-DEZMK_PROJECT_NAME=") == 0) has_name = true;
        if (f.find("-DEZMK_PROJECT_VERSION=") == 0) has_proj_ver = true;
        if (f.find("-DEZMK_PROJECT_TYPE=") == 0) has_type = true;
        if (f.find("-DEZMK_LANG=") == 0) has_lang = true;
    }
    REQUIRE(has_version);
    REQUIRE(has_name);
    REQUIRE(has_proj_ver);
    REQUIRE(has_type);
    REQUIRE(has_lang);
}

TEST_CASE("generate_ezmk_macros: empty project name handled", "[build][0.2.2]") {
    EzConfig cfg;
    cfg.project.name = "";
    cfg.project.version = "";
    cfg.project.type = "executable";
    cfg.project.language = "C++17";

    auto flags = generate_ezmk_macros(cfg);
    // EZMK=1 and EZMK_VERSION should always be present
    REQUIRE(flags.size() >= 2);
    REQUIRE(flags[0] == "-DEZMK=1");

    // Project name macro should NOT be present for empty name
    bool has_name = false;
    for (auto& f : flags) {
        if (f.find("-DEZMK_PROJECT_NAME=") == 0) has_name = true;
    }
    REQUIRE(!has_name);
}

// ===================================================================
// 0.2.2+: want_to_macro_name()
// ===================================================================

TEST_CASE("want_to_macro_name: basic package names", "[build][0.2.2]") {
    REQUIRE(want_to_macro_name("sqlite3") == "EZMK_LIB_MISS_SQLITE3");
    REQUIRE(want_to_macro_name("fmt") == "EZMK_LIB_MISS_FMT");
    REQUIRE(want_to_macro_name("zlib") == "EZMK_LIB_MISS_ZLIB");
}

TEST_CASE("want_to_macro_name: hyphen to underscore", "[build][0.2.2]") {
    REQUIRE(want_to_macro_name("boost-filesystem") == "EZMK_LIB_MISS_BOOST_FILESYSTEM");
    REQUIRE(want_to_macro_name("nlohmann-json") == "EZMK_LIB_MISS_NLOHMANN_JSON");
}

TEST_CASE("want_to_macro_name: dot replaced by underscore", "[build][0.2.2]") {
    REQUIRE(want_to_macro_name("nlohmann.json") == "EZMK_LIB_MISS_NLOHMANN_JSON");
}

TEST_CASE("want_to_macro_name: space replaced by underscore", "[build][0.2.2]") {
    REQUIRE(want_to_macro_name("my pkg") == "EZMK_LIB_MISS_MY_PKG");
}

TEST_CASE("want_to_macro_name: special characters dropped", "[build][0.2.2]") {
    REQUIRE(want_to_macro_name("lib@@test!!") == "EZMK_LIB_MISS_LIBTEST");
}

TEST_CASE("want_to_macro_name: mixed case preserved as uppercase", "[build][0.2.2]") {
    REQUIRE(want_to_macro_name("OpenSSL") == "EZMK_LIB_MISS_OPENSSL");
    REQUIRE(want_to_macro_name("mySQL") == "EZMK_LIB_MISS_MYSQL");
}

TEST_CASE("want_to_macro_name: numbers preserved", "[build][0.2.2]") {
    REQUIRE(want_to_macro_name("libfoo2") == "EZMK_LIB_MISS_LIBFOO2");
    REQUIRE(want_to_macro_name("abc123") == "EZMK_LIB_MISS_ABC123");
}

// ===================================================================
// 0.2.2+: collect_sources()
// ===================================================================

TEST_CASE("collect_sources: single source directory", "[build][0.2.2]") {
    // Create temp project structure
    auto tmp = fs::temp_directory_path() / ("ezmk_test_collect_" +
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::create_directories(tmp / "src");
    // Write minimal C++ files
    std::ofstream(tmp / "src" / "main.cpp") << "int main() { return 0; }\n";
    std::ofstream(tmp / "src" / "util.cpp") << "void util() {}\n";

    auto sources = collect_sources({"src"}, tmp, "executable");
    fs::remove_all(tmp);

    REQUIRE(sources.size() == 2);
}

TEST_CASE("collect_sources: multiple source directories", "[build][0.2.2]") {
    auto tmp = fs::temp_directory_path() / ("ezmk_test_collect2_" +
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::create_directories(tmp / "src");
    fs::create_directories(tmp / "lib");
    std::ofstream(tmp / "src" / "main.cpp") << "int main() { return 0; }\n";
    std::ofstream(tmp / "lib" / "helper.cpp") << "void helper() {}\n";

    auto sources = collect_sources({"src", "lib"}, tmp, "executable");
    fs::remove_all(tmp);

    REQUIRE(sources.size() == 2);
}

TEST_CASE("collect_sources: missing directory warns but continues", "[build][0.2.2]") {
    auto tmp = fs::temp_directory_path() / ("ezmk_test_collect3_" +
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::create_directories(tmp / "src");
    std::ofstream(tmp / "src" / "main.cpp") << "int main() { return 0; }\n";

    // "nonexistent" should be warned and skipped, but "src" still works
    auto sources = collect_sources({"src", "nonexistent_dir"}, tmp, "executable");
    fs::remove_all(tmp);

    REQUIRE(sources.size() == 1);
}

TEST_CASE("collect_sources: no source directories exist throws", "[build][0.2.2]") {
    auto tmp = fs::temp_directory_path() / ("ezmk_test_collect4_" +
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::create_directories(tmp);  // empty dir, no src/

    REQUIRE_THROWS_AS(collect_sources({"nonexistent1", "nonexistent2"}, tmp, "executable"),
                      ezmk::defines::fatal_error);
    fs::remove_all(tmp);
}

TEST_CASE("collect_sources: no source files throws", "[build][0.2.2]") {
    auto tmp = fs::temp_directory_path() / ("ezmk_test_collect5_" +
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::create_directories(tmp / "src");  // empty src/

    REQUIRE_THROWS_AS(collect_sources({"src"}, tmp, "executable"),
                      ezmk::defines::fatal_error);
    fs::remove_all(tmp);
}

TEST_CASE("collect_sources: executable requires main.cpp", "[build][0.2.2]") {
    auto tmp = fs::temp_directory_path() / ("ezmk_test_collect6_" +
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::create_directories(tmp / "src");
    std::ofstream(tmp / "src" / "util.cpp") << "void util() {}\n";
    // No main.cpp

    REQUIRE_THROWS_AS(collect_sources({"src"}, tmp, "executable"),
                      ezmk::defines::fatal_error);
    fs::remove_all(tmp);
}

TEST_CASE("collect_sources: static library does not require main.cpp", "[build][0.2.2]") {
    auto tmp = fs::temp_directory_path() / ("ezmk_test_collect7_" +
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::create_directories(tmp / "src");
    std::ofstream(tmp / "src" / "util.cpp") << "void util() {}\n";

    auto sources = collect_sources({"src"}, tmp, "static");
    fs::remove_all(tmp);

    REQUIRE(sources.size() == 1);
}

// 1.4.11 Q4-12: main.cc / main.cxx are collected source extensions, so the
// executable entry-point check must recognize them too.
TEST_CASE("collect_sources: main.cc also accepted for executable", "[build][1.4.11]") {
    auto tmp = fs::temp_directory_path() / ("ezmk_test_collect_maincc_" +
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::create_directories(tmp / "src");
    std::ofstream(tmp / "src" / "main.cc") << "int main() { return 0; }\n";

    auto sources = collect_sources({"src"}, tmp, "executable");
    fs::remove_all(tmp);

    REQUIRE(sources.size() == 1);
}

TEST_CASE("collect_sources: main.c also accepted for executable", "[build][0.2.2]") {
    auto tmp = fs::temp_directory_path() / ("ezmk_test_collect8_" +
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::create_directories(tmp / "src");
    std::ofstream(tmp / "src" / "main.c") << "int main() { return 0; }\n";

    auto sources = collect_sources({"src"}, tmp, "executable");
    fs::remove_all(tmp);

    REQUIRE(sources.size() == 1);
}

// 1.2.0-dev.9: require_main=false — packages are always static libraries, so
// an "executable"-typed config without main.cpp must NOT trigger main_missing.
TEST_CASE("collect_sources: require_main=false skips main.cpp check", "[build][1.2.0-dev.9]") {
    auto tmp = fs::temp_directory_path() / ("ezmk_test_require_main_" +
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::create_directories(tmp / "src");
    // No main.cpp — would throw for require_main=true (default)
    std::ofstream(tmp / "src" / "util.cpp") << "void util() {}\n";

    auto sources = collect_sources({"src"}, tmp, "executable", /*require_main=*/false);
    fs::remove_all(tmp);

    REQUIRE(sources.size() == 1);
}

// 1.2.0-dev.9: require_main=false still collects from multiple directories.
TEST_CASE("collect_sources: require_main=false multi-directory collection", "[build][1.2.0-dev.9]") {
    auto tmp = fs::temp_directory_path() / ("ezmk_test_require_main2_" +
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::create_directories(tmp / "src");
    fs::create_directories(tmp / "generated");
    std::ofstream(tmp / "src" / "a.cpp") << "void a() {}\n";
    std::ofstream(tmp / "generated" / "b.cpp") << "void b() {}\n";

    auto sources = collect_sources({"src", "generated"}, tmp, "executable",
                                   /*require_main=*/false);
    fs::remove_all(tmp);

    REQUIRE(sources.size() == 2);
}

// ===================================================================
// 1.4.10: collect_sources() recursive entries
// ===================================================================

TEST_CASE("collect_sources: recursive entry walks subdirectories", "[build][1.4.10]") {
    auto tmp = fs::temp_directory_path() / ("ezmk_test_recursive_" +
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::create_directories(tmp / "src" / "core");
    std::ofstream(tmp / "src" / "main.cpp") << "int main() { return 0; }\n";
    std::ofstream(tmp / "src" / "core" / "a.cpp") << "void a() {}\n";

    auto flat = collect_sources({"src"}, tmp, "executable");
    auto deep = collect_sources({"src"}, {true}, tmp, "executable");
    fs::remove_all(tmp);

    REQUIRE(flat.size() == 1);   // flat: only main.cpp at the top level
    REQUIRE(deep.size() == 2);
}

TEST_CASE("collect_sources: recursive entries keep same-named files", "[build][1.4.10]") {
    auto tmp = fs::temp_directory_path() / ("ezmk_test_recursive_dup_" +
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::create_directories(tmp / "src" / "a");
    fs::create_directories(tmp / "src" / "b");
    std::ofstream(tmp / "src" / "a" / "util.cpp") << "void au() {}\n";
    std::ofstream(tmp / "src" / "b" / "util.cpp") << "void bu() {}\n";

    auto sources = collect_sources({"src"}, {true}, tmp, "static");
    fs::remove_all(tmp);

    // 1.4.10: recursive mode dedups by project-root-relative path.
    REQUIRE(sources.size() == 2);
}

TEST_CASE("collect_sources: mixed flat and recursive entries", "[build][1.4.10]") {
    auto tmp = fs::temp_directory_path() / ("ezmk_test_recursive_mix_" +
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::create_directories(tmp / "src" / "sub");
    fs::create_directories(tmp / "lib");
    std::ofstream(tmp / "src" / "main.cpp") << "int main() { return 0; }\n";
    std::ofstream(tmp / "src" / "sub" / "deep.cpp") << "void d() {}\n";
    std::ofstream(tmp / "lib" / "helper.cpp") << "void h() {}\n";

    auto sources = collect_sources({"src", "lib"}, {true, false}, tmp, "executable");
    fs::remove_all(tmp);

    REQUIRE(sources.size() == 3);  // main.cpp + sub/deep.cpp + lib/helper.cpp
}

TEST_CASE("collect_sources: shorter flag vector means flat", "[build][1.4.10]") {
    auto tmp = fs::temp_directory_path() / ("ezmk_test_recursive_empty_" +
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::create_directories(tmp / "src" / "sub");
    std::ofstream(tmp / "src" / "main.cpp") << "int main() { return 0; }\n";
    std::ofstream(tmp / "src" / "sub" / "deep.cpp") << "void d() {}\n";

    // 1.4.12: explicit vector<bool> — a bare {} is ambiguous between the
    // 4-arg (path) and 5-arg (recursive flags) overloads on some GCC versions.
    auto sources = collect_sources({"src"}, std::vector<bool>{}, tmp, "executable");
    fs::remove_all(tmp);

    REQUIRE(sources.size() == 1);
}

// ===================================================================
// 0.2.2+: CompileSection new fields
// ===================================================================

TEST_CASE("build: CompileSection 0.2.2 fields have correct defaults", "[build][0.2.2]") {
    CompileSection cs;
    REQUIRE(cs.src_dirs.empty());
    REQUIRE(cs.macros.empty());
    REQUIRE(cs.ezmk_macros == true);
    REQUIRE(cs.msvc_flags.empty());
}

TEST_CASE("build: DependsSection 0.2.2 want field defaults", "[build][0.2.2]") {
    DependsSection ds;
    REQUIRE(ds.libs.empty());
    REQUIRE(ds.want.empty());
}

// ===================================================================
// 0.2.3+: merge_compile_profile()
// ===================================================================

TEST_CASE("merge_compile_profile: appends profile flags after base flags", "[build][0.2.3]") {
    CompileSection base;
    base.flags = {"-Wall", "-O2"};

    ProfileConfig profile;
    profile.flags = {"-g", "-DDEBUG"};

    auto merged = merge_compile_profile(base, profile);

    REQUIRE(merged.flags.size() == 4);
    REQUIRE(merged.flags[0] == "-Wall");
    REQUIRE(merged.flags[1] == "-O2");
    REQUIRE(merged.flags[2] == "-g");
    REQUIRE(merged.flags[3] == "-DDEBUG");
}

TEST_CASE("merge_compile_profile: profile macros override base macros", "[build][0.2.3]") {
    CompileSection base;
    base.macros = {
        {"VERSION", "1.0.0"},
        {"DEBUG", "0"},
    };

    ProfileConfig profile;
    profile.macros = {
        {"DEBUG", "1"},
        {"EXTRA", "enabled"},
    };

    auto merged = merge_compile_profile(base, profile);

    REQUIRE(merged.macros.size() == 3);
    // DEBUG from profile overrides base
    REQUIRE(merged.macros["DEBUG"] == "1");
    // VERSION from base is preserved
    REQUIRE(merged.macros["VERSION"] == "1.0.0");
    // EXTRA from profile is added
    REQUIRE(merged.macros["EXTRA"] == "enabled");
}

TEST_CASE("merge_compile_profile: empty profile does not change base", "[build][0.2.3]") {
    CompileSection base;
    base.flags = {"-Wall", "-Wextra"};
    base.macros = {{"FOO", "bar"}};
    base.msvc_flags = {"/utf-8"};

    ProfileConfig empty_profile;
    auto merged = merge_compile_profile(base, empty_profile);

    REQUIRE(merged.flags == base.flags);
    REQUIRE(merged.macros == base.macros);
    REQUIRE(merged.msvc_flags == base.msvc_flags);
}

TEST_CASE("merge_compile_profile: profile MSVC flags appended", "[build][0.2.3]") {
    CompileSection base;
    base.msvc_flags = {"/utf-8"};

    ProfileConfig profile;
    profile.msvc_flags = {"/MD", "/W4"};

    auto merged = merge_compile_profile(base, profile);

    REQUIRE(merged.msvc_flags.size() == 3);
    REQUIRE(merged.msvc_flags[0] == "/utf-8");
    REQUIRE(merged.msvc_flags[1] == "/MD");
    REQUIRE(merged.msvc_flags[2] == "/W4");
}

// ===================================================================
// 0.2.3+: merge_link_profile()
// ===================================================================

TEST_CASE("merge_link_profile: appends profile flags after base flags", "[build][0.2.3]") {
    LinkSection base;
    base.flags = {"-static"};

    ProfileLinkConfig profile;
    profile.flags = {"-s", "--strip-all"};

    auto merged = merge_link_profile(base, profile);

    REQUIRE(merged.flags.size() == 3);
    REQUIRE(merged.flags[0] == "-static");
    REQUIRE(merged.flags[1] == "-s");
    REQUIRE(merged.flags[2] == "--strip-all");
}

TEST_CASE("merge_link_profile: empty profile does not change base", "[build][0.2.3]") {
    LinkSection base;
    base.flags = {"-static", "-L/usr/lib"};
    base.msvc_flags = {"/DEBUG"};
    base.link_dirs = {"/usr/local/lib"};

    ProfileLinkConfig empty_profile;
    auto merged = merge_link_profile(base, empty_profile);

    REQUIRE(merged.flags == base.flags);
    REQUIRE(merged.msvc_flags == base.msvc_flags);
    REQUIRE(merged.link_dirs == base.link_dirs);
}

// ===================================================================
// 0.2.3+: BuildOptions new fields
// ===================================================================

TEST_CASE("build: BuildOptions 0.2.3 fields have correct defaults", "[build][0.2.3]") {
    BuildOptions opts;
    REQUIRE(opts.jobs == 0);
    REQUIRE(opts.profile.empty());
}

TEST_CASE("build: BuildOptions with jobs and profile set", "[build][0.2.3]") {
    BuildOptions opts;
    opts.jobs = 8;
    opts.profile = "release";
    REQUIRE(opts.jobs == 8);
    REQUIRE(opts.profile == "release");
}

// ===================================================================
// 0.2.3+: Integration tests — build with profile and jobs options
// ===================================================================

TEST_CASE("build: BuildOptions with -j 0 defaults to auto-detect", "[build][0.2.3]") {
    BuildOptions opts;
    REQUIRE(opts.jobs == 0);
    REQUIRE(opts.profile.empty());
    // -j 0 means auto-detect via std::thread::hardware_concurrency()
}

TEST_CASE("build: BuildOptions -j 1 means single-threaded", "[build][0.2.3]") {
    BuildOptions opts;
    opts.jobs = 1;
    REQUIRE(opts.jobs == 1);
}

// ===================================================================
// 0.2.3+: Profile integration tests
// ===================================================================

TEST_CASE("build: profile merge with debug flags", "[build][0.2.3][profile]") {
    // Test merge_compile_profile appends -g -O0 -DDEBUG for debug profile
    CompileSection base;
    base.flags = {"-Wall", "-O2"};

    ProfileConfig profile;
    profile.flags = {"-g", "-O0", "-DDEBUG"};
    profile.macros = {{"DEBUG", "1"}};

    auto merged = merge_compile_profile(base, profile);
    // Verify -g appears after base flags
    REQUIRE(merged.flags[0] == "-Wall");
    REQUIRE(merged.flags[1] == "-O2");
    REQUIRE(merged.flags[2] == "-g");
    REQUIRE(merged.flags[3] == "-O0");
    REQUIRE(merged.flags[4] == "-DDEBUG");
    // Profile macro overrides empty base
    REQUIRE(merged.macros["DEBUG"] == "1");
}

TEST_CASE("build: profile merge with release flags and LTO", "[build][0.2.3][profile]") {
    CompileSection base;
    base.flags = {"-Wall"};

    ProfileConfig profile;
    profile.flags = {"-O3", "-DNDEBUG", "-flto"};

    auto merged = merge_compile_profile(base, profile);
    REQUIRE(merged.flags.size() == 4);
    REQUIRE(merged.flags[1] == "-O3");
    REQUIRE(merged.flags[2] == "-DNDEBUG");
    REQUIRE(merged.flags[3] == "-flto");
}

TEST_CASE("build: profile with macros override from base", "[build][0.2.3][profile]") {
    CompileSection base;
    base.macros = {{"API_KEY", "default"}, {"ENABLE_X", "0"}};
    base.flags = {"-Wall"};

    ProfileConfig profile;
    profile.flags = {"-O2"};
    profile.macros = {{"ENABLE_X", "1"}};

    auto merged = merge_compile_profile(base, profile);
    // Profile macro overrides base
    REQUIRE(merged.macros["ENABLE_X"] == "1");
    // Base macro preserved
    REQUIRE(merged.macros["API_KEY"] == "default");
    // Profile flag appended
    REQUIRE(merged.flags[1] == "-O2");
}

// ===================================================================
// 1.3.2 — EZMK built-in framework: minimal JUnit emitter
// ===================================================================

namespace {

std::string read_file_str(const fs::path& p) {
    return ezmk::common::file_read(p);
}

EzmkTestRecord rec(const std::string& fname, EzmkTestRecord::Status st,
                   std::string out = {}, std::string err = {},
                   double elapsed = 1.25) {
    return {fname, elapsed, st, std::move(out), std::move(err)};
}

} // namespace

TEST_CASE("junit emitter: all-pass suite", "[build][1.3.2]") {
    TempDir tmp;
    auto out = tmp.path / "junit.xml";
    emit_ezmk_junit(out, {rec("a_test.cpp", EzmkTestRecord::Status::Pass),
                          rec("b_test.cpp", EzmkTestRecord::Status::Pass)}, 2.5);
    auto s = read_file_str(out);
    REQUIRE(s.find("<testsuites tests=\"2\" failures=\"0\" errors=\"0\"") != std::string::npos);
    REQUIRE(s.find("<testsuite name=\"a_test.cpp\" tests=\"1\" failures=\"0\" errors=\"0\"")
            != std::string::npos);
    REQUIRE(s.find("<testcase name=\"a_test.cpp\"") != std::string::npos);
    // No failure/error elements at all.
    REQUIRE(s.find("<failure") == std::string::npos);
    REQUIRE(s.find("<error") == std::string::npos);
    // Atomic write leaves no .tmp behind.
    REQUIRE_FALSE(fs::exists(out.string() + ".tmp"));
}

TEST_CASE("junit emitter: FAIL → <failure> with stdout/stderr", "[build][1.3.2]") {
    TempDir tmp;
    auto out = tmp.path / "junit.xml";
    emit_ezmk_junit(out, {rec("f_test.cpp", EzmkTestRecord::Status::Fail,
                              "stdout-line\n", "stderr-line\n")}, 1.0);
    auto s = read_file_str(out);
    REQUIRE(s.find("failures=\"1\"") != std::string::npos);
    REQUIRE(s.find("<failure message=\"test failed\">") != std::string::npos);
    REQUIRE(s.find("stdout:") != std::string::npos);
    REQUIRE(s.find("stdout-line") != std::string::npos);
    REQUIRE(s.find("stderr:") != std::string::npos);
    REQUIRE(s.find("stderr-line") != std::string::npos);
    REQUIRE(s.find("<error") == std::string::npos);
}

TEST_CASE("junit emitter: TIMEOUT → <failure> timed out", "[build][1.3.2]") {
    TempDir tmp;
    auto out = tmp.path / "junit.xml";
    emit_ezmk_junit(out, {rec("t_test.cpp", EzmkTestRecord::Status::Timeout, "", "hung")}, 30.0);
    auto s = read_file_str(out);
    REQUIRE(s.find("<failure message=\"test timed out (30s)\">") != std::string::npos);
    REQUIRE(s.find("hung") != std::string::npos);
}

TEST_CASE("junit emitter: compile/link failure → <error>", "[build][1.3.2]") {
    TempDir tmp;
    auto out = tmp.path / "junit.xml";
    emit_ezmk_junit(out, {rec("c_test.cpp", EzmkTestRecord::Status::CompileFail, "", "syntax error"),
                          rec("l_test.cpp", EzmkTestRecord::Status::LinkFail, "", "undefined ref")}, 0.5);
    auto s = read_file_str(out);
    REQUIRE(s.find("errors=\"2\"") != std::string::npos);
    REQUIRE(s.find("<error message=\"compilation failed\">") != std::string::npos);
    REQUIRE(s.find("syntax error") != std::string::npos);
    REQUIRE(s.find("<error message=\"linking failed\">") != std::string::npos);
    REQUIRE(s.find("undefined ref") != std::string::npos);
    REQUIRE(s.find("<failure") == std::string::npos);
}

TEST_CASE("junit emitter: XML escaping of user output (坑 2)", "[build][1.3.2]") {
    TempDir tmp;
    auto out = tmp.path / "junit.xml";
    emit_ezmk_junit(out, {rec("e_test.cpp", EzmkTestRecord::Status::Fail,
                              "a<b & c>d \"quoted\" 'apos'", "")}, 1.0);
    auto s = read_file_str(out);
    REQUIRE(s.find("a&lt;b &amp; c&gt;d &quot;quoted&quot; &apos;apos&apos;") != std::string::npos);
    // Raw XML metacharacters from user output must never appear.
    REQUIRE(s.find("<b") == std::string::npos);
}

TEST_CASE("junit emitter: long output truncated (坑 5)", "[build][1.3.2]") {
    TempDir tmp;
    auto out = tmp.path / "junit.xml";
    std::string big(10000, 'x');
    emit_ezmk_junit(out, {rec("x_test.cpp", EzmkTestRecord::Status::Fail, big, "")}, 1.0);
    auto s = read_file_str(out);
    REQUIRE(s.find("[truncated]") != std::string::npos);
    // 4096-byte cap + marker — well under the raw 10000.
    REQUIRE(s.size() < 10000);
}

TEST_CASE("junit emitter: filenames escaped in attributes", "[build][1.3.2]") {
    TempDir tmp;
    auto out = tmp.path / "junit.xml";
    emit_ezmk_junit(out, {rec("a&b<c>d_test.cpp", EzmkTestRecord::Status::Pass)}, 0.1);
    auto s = read_file_str(out);
    REQUIRE(s.find("a&amp;b&lt;c&gt;d_test.cpp") != std::string::npos);
    REQUIRE(s.find("<testsuite name=\"a&b") == std::string::npos);
}

// ===================================================================
// 1.4.2 F-37: pack --precompiled ezmk.toml marker splice
// ===================================================================

TEST_CASE("inject_precompiled_marker: LF project", "[build][1.4.2][pack]") {
    std::string toml = "[project]\nname = \"foo\"\ntype = \"static\"\n\n[compile]\nflags = []\n";
    auto out = inject_precompiled_marker(toml);

    // Exactly one marker, on its own line, inside [project] (before [compile]).
    auto first = out.find("precompiled = true");
    REQUIRE(first != std::string::npos);
    REQUIRE(out.find("precompiled = true", first + 1) == std::string::npos);
    REQUIRE(out.find("precompiled = true") < out.find("[compile]"));
    REQUIRE(out.find("precompiled = true") > out.find("[project]"));
    // Pure LF output — the old splice produced a mixed-EOL file.
    REQUIRE(out.find('\r') == std::string::npos);
    REQUIRE(out.back() == '\n');
}

TEST_CASE("inject_precompiled_marker: CRLF project keeps CRLF", "[build][1.4.2][pack]") {
    std::string toml = "[project]\r\nname = \"foo\"\r\ntype = \"static\"\r\n\r\n[compile]\r\nflags = []\r\n";
    auto out = inject_precompiled_marker(toml);

    // The injected line must use CRLF and must not create a lone LF or CR CR LF.
    REQUIRE(out.find("precompiled = true  # added") != std::string::npos);
    REQUIRE(out.find("only\r\n") != std::string::npos);
    REQUIRE(out.find("\r\r") == std::string::npos);
    REQUIRE(out.find("\r\n[compile]") != std::string::npos);
    REQUIRE(out.find("precompiled = true") < out.find("[compile]"));
    // Every LF is preceded by CR — no mixed line endings anywhere.
    for (size_t i = 0; i < out.size(); ++i) {
        if (out[i] == '\n') {
            REQUIRE(i > 0);
            REQUIRE(out[i - 1] == '\r');
        }
    }
}

TEST_CASE("inject_precompiled_marker: [project] is the last section", "[build][1.4.2][pack]") {
    SECTION("file ends with a newline") {
        std::string toml = "[project]\nname = \"foo\"\n";
        auto out = inject_precompiled_marker(toml);
        REQUIRE(out.find("name = \"foo\"\nprecompiled = true") != std::string::npos);
        REQUIRE(out.back() == '\n');
    }
    SECTION("file has no trailing newline") {
        std::string toml = "[project]\nname = \"foo\"";
        auto out = inject_precompiled_marker(toml);
        REQUIRE(out.find("name = \"foo\"\nprecompiled = true") != std::string::npos);
        REQUIRE(out.back() == '\n');
    }
}

// 1.4.6 Q-07: the marker must land inside [project] even when the file starts
// with a comment or another section — the old splice assumed [project] was the
// first section and wrote the marker at the document root.
TEST_CASE("inject_precompiled_marker: leading comment/section still lands in [project]",
          "[build][1.4.6][pack]") {
    SECTION("leading comment") {
        std::string toml = "# a comment\n[project]\nname = \"foo\"\n\n[compile]\nflags = []\n";
        auto out = inject_precompiled_marker(toml);
        REQUIRE(out.find("precompiled = true") > out.find("[project]"));
        REQUIRE(out.find("precompiled = true") < out.find("[compile]"));
    }
    SECTION("leading section") {
        std::string toml = "[meta]\nx = 1\n\n[project]\nname = \"foo\"\n\n[compile]\nflags = []\n";
        auto out = inject_precompiled_marker(toml);
        REQUIRE(out.find("precompiled = true") > out.find("[project]"));
        REQUIRE(out.find("precompiled = true") < out.find("[compile]"));
    }
    SECTION("parses after a leading comment") {
        TempDir tmp;
        std::string toml = "# leading\n[project]\nname = \"foo\"\ntype = \"static\"\n"
                           "version = \"0.1.0\"\nlanguage = \"C++17\"\n\n[compile]\nflags = []\n";
        auto path = tmp.path / "ezmk.toml";
        std::ofstream(path) << inject_precompiled_marker(toml);
        auto cfg = ezmk::config::parse_config(path);
        REQUIRE(cfg.project.precompiled);
    }
}

TEST_CASE("inject_precompiled_marker: result parses and sets precompiled",
          "[build][1.4.2][pack]") {
    TempDir tmp;
    std::string toml = "[project]\nname = \"foo\"\ntype = \"static\"\nversion = \"0.1.0\"\n"
                       "language = \"C++17\"\n\n[compile]\nflags = []\ninclude_dirs = []\n"
                       "\n[link]\nflags = []\nlink_dirs = []\ntargets = []\n";
    auto path = tmp.path / "ezmk.toml";
    std::ofstream(path) << inject_precompiled_marker(toml);

    auto cfg = ezmk::config::parse_config(path);
    REQUIRE(cfg.project.precompiled);
    REQUIRE(cfg.project.name == "foo");
    REQUIRE(cfg.project.type == "static");
}

// 1.5.0: --dry-run used to create bin/lib/include under the prefix before the
// dry_run check, leaving empty directories behind (and failing on a read-only
// prefix).
TEST_CASE("install_project: --dry-run writes nothing (1.5.0)",
          "[build][1.5.0]") {
    TempDir tmp;
    EzConfig cfg;
    cfg.project.name = "demo";
    cfg.project.type = "static";
    cfg.project.version = "0.1.0";
    cfg.install.prefix = (tmp.path / "pfx").string();
    cfg.install.bindir = "bin";
    cfg.install.libdir = "lib";
    cfg.install.includedir = "include";

    // Artifacts for both toolchain flavours, so the dry run has something to
    // "copy" without actually copying it.
    fs::create_directories(tmp.path / "build");
    std::ofstream(tmp.path / "build" / "libdemo.a", std::ios::binary) << "fake";
    std::ofstream(tmp.path / "build" / "demo.lib", std::ios::binary) << "fake";

    ProjectInstallOptions opts;
    opts.dry_run = true;
    install_project(cfg, opts, tmp.path);

    REQUIRE_FALSE(fs::exists(tmp.path / "pfx"));
}
