// Unit tests for config.cpp
#define CATCH_AMALGAMATED_CUSTOM_MAIN
#include "catch2.hpp"
#include "ezmk/common/build/build.hpp"
#include "ezmk/common/cli/cli.hpp"
#include "ezmk/config/config.hpp"
#include "ezmk/pkg/pkg.hpp"
#include "ezmk/repo/repo.hpp"
#include "ezmk/common/util.hpp"

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;

// ===================================================================
// parse_language()
// ===================================================================

TEST_CASE("parse_language: C++ versions", "[config]") {
    using namespace ezmk::config;

    SECTION("C++17 → g++ with -std=c++17") {
        auto info = parse_language("C++17");
        REQUIRE(info.compiler == "g++");
        REQUIRE(info.std_flag == "-std=c++17");
    }

    SECTION("C++20 → g++ with -std=c++20") {
        auto info = parse_language("C++20");
        REQUIRE(info.compiler == "g++");
        REQUIRE(info.std_flag == "-std=c++20");
    }

    SECTION("C++14 → g++ with -std=c++14") {
        auto info = parse_language("C++14");
        REQUIRE(info.compiler == "g++");
        REQUIRE(info.std_flag == "-std=c++14");
    }

    SECTION("C++11 → g++ with -std=c++11") {
        auto info = parse_language("C++11");
        REQUIRE(info.compiler == "g++");
        REQUIRE(info.std_flag == "-std=c++11");
    }

    SECTION("C++23 → g++ with -std=c++23") {
        auto info = parse_language("C++23");
        REQUIRE(info.compiler == "g++");
        REQUIRE(info.std_flag == "-std=c++23");
    }

    SECTION("C++98 → g++ with -std=c++98") {
        auto info = parse_language("C++98");
        REQUIRE(info.compiler == "g++");
        REQUIRE(info.std_flag == "-std=c++98");
    }
}

TEST_CASE("parse_language: C versions", "[config]") {
    using namespace ezmk::config;

    SECTION("C11 → gcc with -std=c11") {
        auto info = parse_language("C11");
        REQUIRE(info.compiler == "gcc");
        REQUIRE(info.std_flag == "-std=c11");
    }

    SECTION("C99 → gcc with -std=c99") {
        auto info = parse_language("C99");
        REQUIRE(info.compiler == "gcc");
        REQUIRE(info.std_flag == "-std=c99");
    }

    SECTION("C17 → gcc with -std=c17") {
        auto info = parse_language("C17");
        REQUIRE(info.compiler == "gcc");
        REQUIRE(info.std_flag == "-std=c17");
    }

    SECTION("C89 → gcc with -std=c89") {
        auto info = parse_language("C89");
        REQUIRE(info.compiler == "gcc");
        REQUIRE(info.std_flag == "-std=c89");
    }
}

TEST_CASE("parse_language: ezmk::defines::LanguageInfo detected_compiler defaults", "[config]") {
    using namespace ezmk::config;

    SECTION("C++ language — detected_compiler is empty by default") {
        auto info = parse_language("C++17");
        REQUIRE(info.detected_compiler.empty());
    }

    SECTION("C language — detected_compiler is empty by default") {
        auto info = parse_language("C11");
        REQUIRE(info.detected_compiler.empty());
    }
}

TEST_CASE("parse_language: invalid inputs", "[config]") {
    using namespace ezmk::config;

    SECTION("Empty string throws") {
        REQUIRE_THROWS_AS(parse_language(""), std::runtime_error);
    }

    SECTION("Garbage string throws") {
        REQUIRE_THROWS_AS(parse_language("Rust2024"), std::runtime_error);
    }

    SECTION("Unknown version throws") {
        REQUIRE_THROWS_AS(parse_language("C++42"), std::runtime_error);
    }

    SECTION("Missing version defaults to C++17 / C11") {
        // 1.1.0-dev.4: C++ without version defaults to C++17
        auto info = parse_language("C++");
        REQUIRE(info.compiler == "g++");
        REQUIRE(info.std_flag == "-std=c++17");
    }
}

// ===================================================================
// 1.3.1: range syntax — ">=C++11" (single-sided) / "C++11..C++17" (range)
// ===================================================================

TEST_CASE("parse_language: range — single-sided >= lower bound", "[config][1.3.1]") {
    using namespace ezmk::config;

    SECTION(">=C++11 → min=11, max=0, effective flag c++11") {
        auto info = parse_language(">=C++11");
        REQUIRE(info.compiler == "g++");
        REQUIRE(info.std_flag == "-std=c++11");
        REQUIRE(info.min_ver == 11);
        REQUIRE(info.max_ver == 0);
        REQUIRE(info.normalized_lang == "CPP11");  // min canonical form
    }

    SECTION(">=CPP11 alias") {
        auto info = parse_language(">=CPP11");
        REQUIRE(info.min_ver == 11);
        REQUIRE(info.max_ver == 0);
        REQUIRE(info.std_flag == "-std=c++11");
    }

    SECTION(">=C → default C11 lower bound") {
        auto info = parse_language(">=C");
        REQUIRE(info.compiler == "gcc");
        REQUIRE(info.std_flag == "-std=c11");
        REQUIRE(info.min_ver == 11);
        REQUIRE(info.max_ver == 0);
    }

    SECTION(">=GNUCPP11 → GNU preserved") {
        auto info = parse_language(">=GNUCPP11");
        REQUIRE(info.std_flag == "-std=gnu++11");
        REQUIRE(info.gnu_extensions);
        REQUIRE(info.min_ver == 11);
        REQUIRE(info.max_ver == 0);
        REQUIRE(info.normalized_lang == "GNUCPP11");
    }
}

TEST_CASE("parse_language: range — double-sided C++11..C++17", "[config][1.3.1]") {
    using namespace ezmk::config;

    SECTION("C++11..C++17 → min=11, max=17, effective flag = min") {
        auto info = parse_language("C++11..C++17");
        REQUIRE(info.compiler == "g++");
        REQUIRE(info.std_flag == "-std=c++11");
        REQUIRE(info.min_ver == 11);
        REQUIRE(info.max_ver == 17);
        REQUIRE(info.normalized_lang == "CPP11");  // min canonical form
    }

    SECTION("C11..C17 → C language range") {
        auto info = parse_language("C11..C17");
        REQUIRE(info.compiler == "gcc");
        REQUIRE(info.std_flag == "-std=c11");
        REQUIRE(info.min_ver == 11);
        REQUIRE(info.max_ver == 17);
    }

    SECTION("upper bound is metadata only — EZMK_LANG/std_flag fixed at min") {
        // 坑 2 + 坑 3 锁定:区间写法的宏值/生效标志与精确写法完全一致,
        // 因此 max 变更不会进入缓存签名(签名只含 std_flag)。
        auto exact = parse_language("C++11");
        auto range = parse_language("C++11..C++17");
        auto single = parse_language(">=C++11");
        REQUIRE(range.std_flag == exact.std_flag);
        REQUIRE(single.std_flag == exact.std_flag);
        REQUIRE(range.normalized_lang == exact.normalized_lang);
        REQUIRE(single.normalized_lang == exact.normalized_lang);
        REQUIRE(range.max_ver == 17);
        REQUIRE(exact.max_ver == 0);
    }

    // 1.5.0: C89/C99 used to be ordered as 2089/2099, rejecting legal ranges.
    SECTION("C89..C11 → C89 is ordered as 1989") {
        auto info = parse_language("C89..C11");
        REQUIRE(info.compiler == "gcc");
        REQUIRE(info.std_flag == "-std=c89");
        REQUIRE(info.min_ver == 89);
        REQUIRE(info.max_ver == 11);
    }
}

TEST_CASE("parse_language: exact values keep min_ver/max_ver semantics", "[config][1.3.1]") {
    using namespace ezmk::config;

    SECTION("C++17 → min=17, max=0") {
        auto info = parse_language("C++17");
        REQUIRE(info.min_ver == 17);
        REQUIRE(info.max_ver == 0);
    }

    SECTION("C++03 → min=3 (numeric comparison)") {
        auto info = parse_language("C++03");
        REQUIRE(info.min_ver == 3);
        REQUIRE(info.max_ver == 0);
        REQUIRE(info.std_flag == "-std=c++03");
    }
}

TEST_CASE("parse_language: invalid range forms rejected", "[config][1.3.1]") {
    using namespace ezmk::config;

    SECTION("C++17..C++11 (max < min) throws") {
        REQUIRE_THROWS_AS(parse_language("C++17..C++11"), std::runtime_error);
    }

    SECTION(">C++11 (unsupported operator) throws") {
        REQUIRE_THROWS_AS(parse_language(">C++11"), std::runtime_error);
    }

    SECTION("C++11+ (unsupported suffix) throws") {
        REQUIRE_THROWS_AS(parse_language("C++11+"), std::runtime_error);
    }

    SECTION("empty range end throws") {
        REQUIRE_THROWS_AS(parse_language("C++11.."), std::runtime_error);
        REQUIRE_THROWS_AS(parse_language("..C++17"), std::runtime_error);
    }

    SECTION(">= combined with .. throws") {
        REQUIRE_THROWS_AS(parse_language(">=C++11..C++17"), std::runtime_error);
    }

    SECTION("bare >= throws") {
        REQUIRE_THROWS_AS(parse_language(">="), std::runtime_error);
    }

    SECTION("mixed family range throws") {
        REQUIRE_THROWS_AS(parse_language("C11..C++17"), std::runtime_error);
    }

    SECTION("unknown version in range end throws") {
        REQUIRE_THROWS_AS(parse_language("C++11..C++42"), std::runtime_error);
    }

    SECTION("error message carries the range text") {
        try {
            parse_language("C++17..C++11");
            FAIL("expected a throw");
        } catch (const std::runtime_error& e) {
            std::string m = e.what();
            REQUIRE(m.find("C++17..C++11") != std::string::npos);
            REQUIRE(m.find("17") != std::string::npos);
            REQUIRE(m.find("11") != std::string::npos);
        }
    }
}

// 1.3.6: the unknown-version message is derived from ver_map — it must list
// EVERY supported version (the old hardcoded string missed 98/03/26).
TEST_CASE("parse_language: unknown version message lists all supported versions", "[config][1.3.6]") {
    using namespace ezmk::config;
    try {
        parse_language("C++42");
        FAIL("expected a throw");
    } catch (const std::runtime_error& e) {
        std::string m = e.what();
        REQUIRE(m.find("unknown language version: '42'") != std::string::npos);
        REQUIRE(m.find("98") != std::string::npos);
        REQUIRE(m.find("03") != std::string::npos);
        REQUIRE(m.find("26") != std::string::npos);
        REQUIRE(m.find("11") != std::string::npos);
    }
}

// ===================================================================
// 1.1.0-dev.4: normalize_lang() tests
// ===================================================================

TEST_CASE("normalize_lang: basic normalization", "[config][1.1.0-dev.4]") {
    using namespace ezmk::config;

    SECTION("c++17 → CPP17") {
        REQUIRE(normalize_lang("c++17") == "C++17");
    }
    SECTION("C++17 → C++17 (unchanged but uppercase)") {
        REQUIRE(normalize_lang("C++17") == "C++17");
    }
    SECTION("cxx17 → CXX17") {
        REQUIRE(normalize_lang("cxx17") == "CXX17");
    }
    SECTION("CXX17 → CXX17") {
        REQUIRE(normalize_lang("CXX17") == "CXX17");
    }
    SECTION("cpp17 → CPP17") {
        REQUIRE(normalize_lang("cpp17") == "CPP17");
    }
    SECTION("c11 → C11") {
        REQUIRE(normalize_lang("c11") == "C11");
    }
    SECTION("c17 → C17") {
        REQUIRE(normalize_lang("c17") == "C17");
    }
    SECTION("c++2b → C++2B") {
        REQUIRE(normalize_lang("c++2b") == "C++2B");
    }
    SECTION("c++20 → C++20") {
        REQUIRE(normalize_lang("c++20") == "C++20");
    }
    SECTION("gnucpp17 → GNUCPP17") {
        REQUIRE(normalize_lang("gnucpp17") == "GNUCPP17");
    }
    SECTION("whitespace trim") {
        REQUIRE(normalize_lang("  C++17  ") == "C++17");
    }
    SECTION("tabs and newlines trim") {
        REQUIRE(normalize_lang("\tC11\r\n") == "C11");
    }
    SECTION("empty input returns empty") {
        REQUIRE(normalize_lang("") == "");
    }
    SECTION("whitespace only returns empty") {
        REQUIRE(normalize_lang("   \t  ") == "");
    }
    SECTION("stdlib: libstdc++ → LIBSTDC++") {
        REQUIRE(normalize_lang("libstdc++") == "LIBSTDC++");
    }
    SECTION("stdlib: libc++ → LIBC++") {
        REQUIRE(normalize_lang("libc++") == "LIBC++");
    }
    SECTION("stdlib: glibcxx → GLIBCXX") {
        REQUIRE(normalize_lang("glibcxx") == "GLIBCXX");
    }
    SECTION("stdlib: llvm → LLVM") {
        REQUIRE(normalize_lang("llvm") == "LLVM");
    }
}

// ===================================================================
// 1.1.0-dev.4: parse_language() extended tests
// ===================================================================

TEST_CASE("parse_language: case-insensitive variants", "[config][1.1.0-dev.4]") {
    using namespace ezmk::config;

    SECTION("c++17") {
        auto info = parse_language("c++17");
        REQUIRE(info.compiler == "g++");
        REQUIRE(info.std_flag == "-std=c++17");
        REQUIRE(info.normalized_lang == "CPP17");
        REQUIRE(info.gnu_extensions == false);
    }
    SECTION("CPP17") {
        auto info = parse_language("CPP17");
        REQUIRE(info.compiler == "g++");
        REQUIRE(info.std_flag == "-std=c++17");
    }
    SECTION("cxx17") {
        auto info = parse_language("cxx17");
        REQUIRE(info.compiler == "g++");
        REQUIRE(info.std_flag == "-std=c++17");
    }
    SECTION("c++20") {
        auto info = parse_language("c++20");
        REQUIRE(info.compiler == "g++");
        REQUIRE(info.std_flag == "-std=c++20");
    }
}

TEST_CASE("parse_language: GNU extension prefix", "[config][1.1.0-dev.4]") {
    using namespace ezmk::config;

    SECTION("GNUCPP17 → -std=gnu++17") {
        auto info = parse_language("GNUCPP17");
        REQUIRE(info.compiler == "g++");
        REQUIRE(info.std_flag == "-std=gnu++17");
        REQUIRE(info.gnu_extensions == true);
    }
    SECTION("GNU11 → -std=gnu11") {
        auto info = parse_language("GNU11");
        REQUIRE(info.compiler == "gcc");
        REQUIRE(info.std_flag == "-std=gnu11");
        REQUIRE(info.gnu_extensions == true);
    }
    SECTION("GNU17 → -std=gnu17") {
        auto info = parse_language("GNU17");
        REQUIRE(info.compiler == "gcc");
        REQUIRE(info.std_flag == "-std=gnu17");
        REQUIRE(info.gnu_extensions == true);
    }
    SECTION("gnucpp17 (lowercase) → -std=gnu++17") {
        auto info = parse_language("gnucpp17");
        REQUIRE(info.compiler == "g++");
        REQUIRE(info.std_flag == "-std=gnu++17");
        REQUIRE(info.gnu_extensions == true);
    }
    SECTION("gnuc++20 → -std=gnu++20") {
        auto info = parse_language("gnuc++20");
        REQUIRE(info.compiler == "g++");
        REQUIRE(info.std_flag == "-std=gnu++20");
        REQUIRE(info.gnu_extensions == true);
    }
    SECTION("CPP17 has gnu_extensions=false") {
        auto info = parse_language("CPP17");
        REQUIRE(info.gnu_extensions == false);
        REQUIRE(info.std_flag == "-std=c++17");
    }
}

TEST_CASE("parse_language: normalized_lang field", "[config][1.1.0-dev.4]") {
    using namespace ezmk::config;

    SECTION("CPP17 from c++17") {
        auto info = parse_language("c++17");
        REQUIRE(info.normalized_lang == "CPP17");
    }
    SECTION("CPP17 from CXX17") {
        auto info = parse_language("CXX17");
        REQUIRE(info.normalized_lang == "CPP17");
    }
    SECTION("GNUCPP17 from gnucpp17") {
        auto info = parse_language("gnucpp17");
        REQUIRE(info.normalized_lang == "GNUCPP17");
    }
    SECTION("C11 from c11") {
        auto info = parse_language("c11");
        REQUIRE(info.normalized_lang == "C11");
    }
    // 1.4.11 Q4-30: a version-less declaration carries the defaulted version.
    SECTION("CPP -> CPP17 (1.4.11)") {
        auto info = parse_language("C++");
        REQUIRE(info.normalized_lang == "CPP17");
        REQUIRE(info.std_flag == "-std=c++17");
    }
    SECTION("C -> C11 (1.4.11)") {
        auto info = parse_language("C");
        REQUIRE(info.normalized_lang == "C11");
    }
}

// 1.4.11 Q4-27: C++98 sorts before C++11 chronologically; the reverse is invalid.
TEST_CASE("parse_language: C++98..C++11 range ordering", "[config][1.4.11]") {
    using namespace ezmk::config;
    auto info = parse_language("C++98..C++11");
    REQUIRE(info.min_ver == 98);
    REQUIRE(info.max_ver == 11);
    REQUIRE_THROWS_AS(parse_language("C++11..C++98"), std::runtime_error);
}

// 1.1.0-dev.4: stdlib parsing helper (uses same write_temp_toml as below)
static fs::path write_temp_toml(const std::string& content) {
    auto tmp = fs::temp_directory_path() / ("ezmk_test_" + std::to_string(
        std::chrono::steady_clock::now().time_since_epoch().count()) + ".toml");
    std::ofstream f(tmp, std::ios::binary);
    f << content;
    f.close();
    return tmp;
}

// 1.4.11 Q4-29: a known boolean key with the wrong type must fail fast.
TEST_CASE("parse_config: wrong-typed boolean field rejected", "[config][1.4.11]") {
    using namespace ezmk::config;
    auto toml = write_temp_toml(R"(
[project]
name = "testapp"
version = "0.1.0"
header_only = "true"
)");
    REQUIRE_THROWS_AS(parse_config(toml), std::runtime_error);
    fs::remove(toml);
}

// 1.5.0: project.name becomes a path segment (build artifact basename +
// install include dir); "../../x" used to write outside the project root.
TEST_CASE("parse_config: project.name must be a safe basename (1.5.0)",
          "[config][1.5.0]") {
    using namespace ezmk::config;
    auto make = [](const std::string& name) {
        return write_temp_toml("[project]\nname = \"" + name +
                               "\"\nversion = \"0.1.0\"\n");
    };

    auto traversal = make("../evil");
    REQUIRE_THROWS_AS(parse_config(traversal), std::runtime_error);
    fs::remove(traversal);

    auto drive = make("C:/evil");
    REQUIRE_THROWS_AS(parse_config(drive), std::runtime_error);
    fs::remove(drive);

    // A space is still a valid basename (no separator).
    auto ok = make("my app");
    auto cfg = parse_config(ok);
    fs::remove(ok);
    REQUIRE(cfg.project.name == "my app");
}

// 1.5.0-dev.12 (A-13/A-24): wrong TOML section/field types and a missing
// project.name must fail at parse time instead of being silently ignored.
TEST_CASE("parse_config: wrong section/field types fail fast (1.5.0-dev.12)",
          "[config][1.5.0-dev.12]") {
    using namespace ezmk::config;

    SECTION("section written as a scalar") {
        auto p = write_temp_toml("test = \"x\"\n");
        REQUIRE_THROWS_AS(parse_config(p), std::runtime_error);
        fs::remove(p);
    }
    SECTION("compile.macros is not a table") {
        auto p = write_temp_toml(
            "[project]\nname = \"x\"\nversion = \"0.1.0\"\n"
            "[compile]\nmacros = [\"A=1\"]\n");
        REQUIRE_THROWS_AS(parse_config(p), std::runtime_error);
        fs::remove(p);
    }
    SECTION("utils.permissions.network is not a boolean") {
        auto p = write_temp_toml(
            "[project]\nname = \"x\"\nversion = \"0.1.0\"\n"
            "[utils]\n[utils.permissions]\nnetwork = \"yes\"\n");
        REQUIRE_THROWS_AS(parse_config(p), std::runtime_error);
        fs::remove(p);
    }
    SECTION("missing project.name") {
        auto p = write_temp_toml("[project]\nversion = \"0.1.0\"\n");
        REQUIRE_THROWS_AS(parse_config(p), std::runtime_error);
        fs::remove(p);
    }
}

// ===================================================================
// 1.1.0-dev.4: stdlib parsing tests
// ===================================================================

TEST_CASE("parse_config: stdlib default and valid values", "[config][1.1.0-dev.4]") {
    using namespace ezmk::config;

    SECTION("stdlib defaults to libstdc++") {
        auto toml = write_temp_toml(R"(
[project]
name = "testapp"
version = "0.1.0"
)");
        auto cfg = parse_config(toml);
        fs::remove(toml);
        REQUIRE(cfg.project.stdlib == "libstdc++");
    }

    SECTION("stdlib = 'libstdc++'") {
        auto toml = write_temp_toml(R"(
[project]
name = "testapp"
version = "0.1.0"
stdlib = "libstdc++"
)");
        auto cfg = parse_config(toml);
        fs::remove(toml);
        REQUIRE(cfg.project.stdlib == "libstdc++");
    }

    SECTION("stdlib = 'libc++'") {
        auto toml = write_temp_toml(R"(
[project]
name = "testapp"
version = "0.1.0"
stdlib = "libc++"
)");
        auto cfg = parse_config(toml);
        fs::remove(toml);
        REQUIRE(cfg.project.stdlib == "libc++");
    }

    SECTION("stdlib = 'glibcxx' → libstdc++") {
        auto toml = write_temp_toml(R"(
[project]
name = "testapp"
version = "0.1.0"
stdlib = "glibcxx"
)");
        auto cfg = parse_config(toml);
        fs::remove(toml);
        REQUIRE(cfg.project.stdlib == "libstdc++");
    }

    SECTION("stdlib = 'gnu' → libstdc++") {
        auto toml = write_temp_toml(R"(
[project]
name = "testapp"
version = "0.1.0"
stdlib = "gnu"
)");
        auto cfg = parse_config(toml);
        fs::remove(toml);
        REQUIRE(cfg.project.stdlib == "libstdc++");
    }

    SECTION("stdlib = 'llvm' → libc++") {
        auto toml = write_temp_toml(R"(
[project]
name = "testapp"
version = "0.1.0"
stdlib = "llvm"
)");
        auto cfg = parse_config(toml);
        fs::remove(toml);
        REQUIRE(cfg.project.stdlib == "libc++");
    }

    SECTION("stdlib case insensitive") {
        auto toml = write_temp_toml(R"(
[project]
name = "testapp"
version = "0.1.0"
stdlib = "LibStdC++"
)");
        auto cfg = parse_config(toml);
        fs::remove(toml);
        REQUIRE(cfg.project.stdlib == "libstdc++");
    }
}

TEST_CASE("parse_config: stdlib invalid throws", "[config][1.1.0-dev.4]") {
    using namespace ezmk::config;

    SECTION("stdlib = 'bogus' throws") {
        auto toml = write_temp_toml(R"(
[project]
name = "testapp"
version = "0.1.0"
stdlib = "bogus"
)");
        REQUIRE_THROWS_AS(parse_config(toml), std::runtime_error);
        fs::remove(toml);
    }
}

// ===================================================================
// parse_config() — full toml parsing
// ===================================================================

TEST_CASE("parse_config: basic project section", "[config]") {
    using namespace ezmk::config;

    auto toml = write_temp_toml(R"(
[project]
name = "testapp"
type = "executable"
version = "0.1.0"
language = "C++17"
)");
    auto cfg = parse_config(toml);
    fs::remove(toml);

    REQUIRE(cfg.project.name == "testapp");
    REQUIRE(cfg.project.type == "executable");
    REQUIRE(cfg.project.version == "0.1.0");
    REQUIRE(cfg.project.language == "C++17");
}

TEST_CASE("parse_config: version is required", "[config]") {
    using namespace ezmk::config;

    auto toml = write_temp_toml(R"(
[project]
name = "testapp"
type = "executable"
)");
    REQUIRE_THROWS_AS(parse_config(toml), std::runtime_error);
    fs::remove(toml);
}

TEST_CASE("parse_config: defaults for missing sections", "[config]") {
    using namespace ezmk::config;

    // Minimal valid config
    auto toml = write_temp_toml(R"(
[project]
name = "minimal"
version = "1.0.0"
)");
    auto cfg = parse_config(toml);
    fs::remove(toml);

    // project defaults
    REQUIRE(cfg.project.name == "minimal");
    REQUIRE(cfg.project.type == "executable");
    REQUIRE(cfg.project.language == "C++17");

    // compile defaults
    REQUIRE(cfg.compile.include_dirs.size() == 1);
    REQUIRE(cfg.compile.include_dirs[0] == "include");
    REQUIRE(cfg.compile.flags.empty());

    // link defaults
    REQUIRE(cfg.link.flags.empty());
    REQUIRE(cfg.link.link_dirs.empty());
    REQUIRE(cfg.link.targets.empty());

    // depends defaults
    REQUIRE(cfg.depends.libs.empty());
}

TEST_CASE("parse_config: compile section with flags and include_dirs", "[config]") {
    using namespace ezmk::config;

    auto toml = write_temp_toml(R"(
[project]
name = "testapp"
version = "0.1.0"

[compile]
flags = ["-Wall", "-Wextra", "-O2"]
include_dirs = ["include", "thirdparty/include"]
)");
    auto cfg = parse_config(toml);
    fs::remove(toml);

    REQUIRE(cfg.compile.flags.size() == 3);
    REQUIRE(cfg.compile.flags[0] == "-Wall");
    REQUIRE(cfg.compile.flags[1] == "-Wextra");
    REQUIRE(cfg.compile.flags[2] == "-O2");

    REQUIRE(cfg.compile.include_dirs.size() == 2);
    REQUIRE(cfg.compile.include_dirs[0] == "include");
    REQUIRE(cfg.compile.include_dirs[1] == "thirdparty/include");
}

TEST_CASE("parse_config: include_dir (singular) fallback", "[config]") {
    using namespace ezmk::config;

    // Old field name "include_dir" should be mapped to include_dirs
    auto toml = write_temp_toml(R"(
[project]
name = "oldstyle"
version = "0.1.0"

[compile]
flags = []
include_dir = ["old_include"]
)");
    auto cfg = parse_config(toml);
    fs::remove(toml);

    REQUIRE(cfg.compile.include_dirs.size() == 1);
    REQUIRE(cfg.compile.include_dirs[0] == "old_include");
}

TEST_CASE("parse_config: link section fully populated", "[config]") {
    using namespace ezmk::config;

    auto toml = write_temp_toml(R"(
[project]
name = "linked"
version = "1.0.0"

[link]
flags = ["-static"]
link_dirs = ["/usr/local/lib"]
targets = ["pthread", "m"]
)");
    auto cfg = parse_config(toml);
    fs::remove(toml);

    REQUIRE(cfg.link.flags.size() == 1);
    REQUIRE(cfg.link.flags[0] == "-static");
    REQUIRE(cfg.link.link_dirs.size() == 1);
    REQUIRE(cfg.link.link_dirs[0] == "/usr/local/lib");
    REQUIRE(cfg.link.targets.size() == 2);
    REQUIRE(cfg.link.targets[0] == "pthread");
    REQUIRE(cfg.link.targets[1] == "m");
}

// 1.5.1: ci_mode values are case-insensitive; jsonl replaces the old json
// spelling and unknown values fail fast.
TEST_CASE("parse_ci_mode: case-insensitive values (1.5.1)", "[config][1.5.1]") {
    using namespace ezmk::config;
    REQUIRE(parse_ci_mode("off") == CiMode::Off);
    REQUIRE(parse_ci_mode("OFF") == CiMode::Off);
    REQUIRE(parse_ci_mode("Normal") == CiMode::Normal);
    REQUIRE(parse_ci_mode("JSONL") == CiMode::Jsonl);
    REQUIRE_THROWS_AS(parse_ci_mode("json"), std::runtime_error);
    REQUIRE_THROWS_AS(parse_ci_mode(""), std::runtime_error);
}

// 1.5.1: legacy [link].system_target remains readable; targets wins when both
// are present (the deprecation warning is emitted once per parse).
TEST_CASE("parse_config: legacy system_target + targets precedence (1.5.1)",
          "[config][1.5.1]") {
    using namespace ezmk::config;

    auto legacy = write_temp_toml(R"(
[project]
name = "legacy"
version = "1.0.0"
[link]
system_target = ["pthread"]
)");
    auto old_cfg = parse_config(legacy);
    fs::remove(legacy);
    REQUIRE(old_cfg.link.targets.size() == 1);
    REQUIRE(old_cfg.link.targets[0] == "pthread");

    auto both = write_temp_toml(R"(
[project]
name = "both"
version = "1.0.0"
[link]
targets = ["a"]
system_target = ["b"]
)");
    auto both_cfg = parse_config(both);
    fs::remove(both);
    REQUIRE(both_cfg.link.targets.size() == 1);
    REQUIRE(both_cfg.link.targets[0] == "a");
}

TEST_CASE("parse_config: depends section", "[config]") {
    using namespace ezmk::config;

    auto toml = write_temp_toml(R"(
[project]
name = "depuser"
version = "0.2.0"

[depends]
lib = ["foo", "bar", "baz"]
)");
    auto cfg = parse_config(toml);
    fs::remove(toml);

    REQUIRE(cfg.depends.libs.size() == 3);
    REQUIRE(cfg.depends.libs[0].name == "foo");
    REQUIRE(cfg.depends.libs[1].name == "bar");
    REQUIRE(cfg.depends.libs[2].name == "baz");
}

TEST_CASE("parse_config: file not found", "[config]") {
    using namespace ezmk::config;

    REQUIRE_THROWS_AS(parse_config("nonexistent_file.toml"), std::runtime_error);
}

TEST_CASE("parse_config: empty compile flags", "[config]") {
    using namespace ezmk::config;

    auto toml = write_temp_toml(R"(
[project]
name = "emptyflags"
version = "0.1.0"

[compile]
flags = []
)");
    auto cfg = parse_config(toml);
    fs::remove(toml);

    REQUIRE(cfg.compile.flags.empty());
    // include_dirs still defaults to ["include"]
    REQUIRE(cfg.compile.include_dirs.size() == 1);
    REQUIRE(cfg.compile.include_dirs[0] == "include");
}

// ===================================================================
// write_default_config() round-trip
// ===================================================================

TEST_CASE("write_default_config: round-trip executable", "[config]") {
    using namespace ezmk::config;

    auto tmp = fs::temp_directory_path() / "ezmk_test_roundtrip.toml";

    write_default_config(tmp, "roundtrip_app", "executable");
    REQUIRE(fs::exists(tmp));

    auto cfg = parse_config(tmp);
    fs::remove(tmp);

    REQUIRE(cfg.project.name == "roundtrip_app");
    REQUIRE(cfg.project.type == "executable");
    REQUIRE(cfg.project.version == "0.1.0");
    REQUIRE(cfg.project.language == "C++17");
    // 1.2.0-dev.3: base flags are warnings-only (no -O*); optimization belongs to profiles
    REQUIRE(cfg.compile.flags.size() == 2);
    REQUIRE(cfg.compile.flags[0] == "-Wall");
    REQUIRE(cfg.compile.flags[1] == "-Wextra");
    REQUIRE(cfg.compile.default_profile == "debug");
    REQUIRE(cfg.compile_profiles.count("debug") == 1);
    REQUIRE(cfg.compile_profiles.count("release") == 1);
    REQUIRE(cfg.compile.include_dirs.size() == 1);
    REQUIRE(cfg.compile.include_dirs[0] == "include");
    REQUIRE(cfg.depends.libs.empty());
}

TEST_CASE("write_default_config: escapes special chars in project name", "[config][1.1.2]") {
    using namespace ezmk::config;

    auto tmp = fs::temp_directory_path() / "ezmk_test_quote.toml";

    // 1.1.2 C5: a name with a quote / newline must still produce parseable TOML
    write_default_config(tmp, "my\"app\n2", "executable");
    REQUIRE(fs::exists(tmp));

    auto cfg = parse_config(tmp);
    fs::remove(tmp);

    REQUIRE(cfg.project.name == "my\"app\n2");
    REQUIRE(cfg.project.type == "executable");
}

TEST_CASE("write_default_config: round-trip static", "[config]") {
    using namespace ezmk::config;

    auto tmp = fs::temp_directory_path() / "ezmk_test_static.toml";

    write_default_config(tmp, "mylib", "static");
    REQUIRE(fs::exists(tmp));

    auto cfg = parse_config(tmp);
    fs::remove(tmp);

    REQUIRE(cfg.project.name == "mylib");
    REQUIRE(cfg.project.type == "static");
}

TEST_CASE("write_default_config: round-trip shared", "[config]") {
    using namespace ezmk::config;

    auto tmp = fs::temp_directory_path() / "ezmk_test_shared.toml";

    write_default_config(tmp, "myshared", "shared");
    REQUIRE(fs::exists(tmp));

    auto cfg = parse_config(tmp);
    fs::remove(tmp);

    REQUIRE(cfg.project.name == "myshared");
    REQUIRE(cfg.project.type == "shared");
}

// 1.2.1: default template carries a commented-out [test] example — pure TOML
// comments (zero parse impact), fields match TestConfig incl. dev.12 additions,
// and the deprecated [test].flags is deliberately NOT shown.
TEST_CASE("write_default_config: commented [test] example present", "[config][1.2.1]") {
    using namespace ezmk::config;

    auto tmp = fs::temp_directory_path() / "ezmk_test_testsec.toml";

    write_default_config(tmp, "testapp", "executable");
    REQUIRE(fs::exists(tmp));

    std::string raw;
    {
        std::ifstream in(tmp);
        std::stringstream ss;
        ss << in.rdbuf();
        raw = ss.str();
    }

    REQUIRE(raw.find("# [test]") != std::string::npos);
    REQUIRE(raw.find("# framework = \"catch2\"") != std::string::npos);
    REQUIRE(raw.find("# dirs = [\"test\"]") != std::string::npos);
    REQUIRE(raw.find("# default_profile = \"debug\"") != std::string::npos);
    REQUIRE(raw.find("# include_dirs = [\"test/helpers\"]") != std::string::npos);
    REQUIRE(raw.find("# link_targets = [\"pthread\"]") != std::string::npos);
    // Deprecated [test].flags must not appear (2.0.0 removal) — example teaches
    // modern usage only. (Check the commented form: `[compile].flags` legitimately
    // contains an uncommented `flags =`.)
    REQUIRE(raw.find("# flags =") == std::string::npos);

    // Zero parse impact: config still round-trips; the commented lines must not
    // activate anything. dirs carries its built-in default ({"test"}) and the
    // 1.2.0-dev.12 additions stay absent.
    auto cfg = parse_config(tmp);
    fs::remove(tmp);

    REQUIRE(cfg.project.name == "testapp");
    REQUIRE(cfg.test.dirs.size() == 1);
    REQUIRE(cfg.test.dirs[0] == "test");
    // 1.4.2 F-06: the default is normalized too — dispatch compares uppercase
    // names, so a lowercase default made an omitted [test].framework fatal.
    REQUIRE(cfg.test.framework == "CATCH2");
    REQUIRE(cfg.test.default_profile.empty());
    REQUIRE(cfg.test.include_dirs.empty());
    REQUIRE(cfg.test.link_targets.empty());
}

TEST_CASE("write_default_config: commented [test] example also for libraries", "[config][1.2.1]") {
    using namespace ezmk::config;

    auto tmp = fs::temp_directory_path() / "ezmk_test_testsec_static.toml";

    write_default_config(tmp, "mylib", "static");
    REQUIRE(fs::exists(tmp));

    std::string raw;
    {
        std::ifstream in(tmp);
        std::stringstream ss;
        ss << in.rdbuf();
        raw = ss.str();
    }
    fs::remove(tmp);

    REQUIRE(raw.find("# [test]") != std::string::npos);
    REQUIRE(raw.find("# link_targets = [\"pthread\"]") != std::string::npos);
}

// ===================================================================
// 0.2.2+: src_dirs parsing
// ===================================================================

TEST_CASE("parse_config: src_dirs default value", "[config][0.2.2]") {
    using namespace ezmk::config;

    auto toml = write_temp_toml(R"(
[project]
name = "testapp"
version = "0.1.0"
)");
    auto cfg = parse_config(toml);
    fs::remove(toml);

    // Default src_dirs when not specified
    REQUIRE(cfg.compile.src_dirs.size() == 1);
    REQUIRE(cfg.compile.src_dirs[0] == "src");
}

TEST_CASE("parse_config: src_dirs custom value", "[config][0.2.2]") {
    using namespace ezmk::config;

    auto toml = write_temp_toml(R"(
[project]
name = "testapp"
version = "0.1.0"

[compile]
src_dirs = ["app", "lib", "vendor"]
)");
    auto cfg = parse_config(toml);
    fs::remove(toml);

    REQUIRE(cfg.compile.src_dirs.size() == 3);
    REQUIRE(cfg.compile.src_dirs[0] == "app");
    REQUIRE(cfg.compile.src_dirs[1] == "lib");
    REQUIRE(cfg.compile.src_dirs[2] == "vendor");
}

TEST_CASE("parse_config: src_dirs empty array throws", "[config][0.2.2]") {
    using namespace ezmk::config;

    auto toml = write_temp_toml(R"(
[project]
name = "testapp"
version = "0.1.0"

[compile]
src_dirs = []
)");
    REQUIRE_THROWS_AS(parse_config(toml), std::runtime_error);
    fs::remove(toml);
}

// 1.4.10: a trailing "/**" opts a source directory into recursive discovery.
TEST_CASE("parse_config: src_dirs /** recursive marker", "[config][1.4.10]") {
    using namespace ezmk::config;

    auto toml = write_temp_toml(R"(
[project]
name = "testapp"
version = "0.1.0"

[compile]
src_dirs = ["src/**", "lib", "gen/**"]
)");
    auto cfg = parse_config(toml);
    fs::remove(toml);

    REQUIRE(cfg.compile.src_dirs.size() == 3);
    REQUIRE(cfg.compile.src_dirs[0] == "src");
    REQUIRE(cfg.compile.src_dirs[1] == "lib");
    REQUIRE(cfg.compile.src_dirs[2] == "gen");
    REQUIRE(cfg.compile.src_dirs_recursive.size() == 3);
    REQUIRE(cfg.compile.src_dirs_recursive[0] == true);
    REQUIRE(cfg.compile.src_dirs_recursive[1] == false);
    REQUIRE(cfg.compile.src_dirs_recursive[2] == true);
}

// 1.5.3: "**" is only valid as a whole path segment; a malformed pattern is
// rejected at config parse time instead of silently becoming a literal path.
TEST_CASE("parse_config: malformed src_dirs glob is rejected (1.5.3)",
          "[config][1.5.3]") {
    using namespace ezmk::config;

    auto toml = write_temp_toml(R"(
[project]
name = "testapp"
version = "0.1.0"

[compile]
src_dirs = ["src/**x"]
)");
    REQUIRE_THROWS_AS(parse_config(toml), std::runtime_error);
    fs::remove(toml);
}

// 1.4.10: the default src_dirs stays flat.
TEST_CASE("parse_config: src_dirs default has no recursive flags", "[config][1.4.10]") {
    using namespace ezmk::config;

    auto toml = write_temp_toml(R"(
[project]
name = "testapp"
version = "0.1.0"
)");
    auto cfg = parse_config(toml);
    fs::remove(toml);

    REQUIRE(cfg.compile.src_dirs_recursive.size() == 1);
    REQUIRE(cfg.compile.src_dirs_recursive[0] == false);
}

// 1.4.10: [test].dirs accepts the same "/**" marker.
TEST_CASE("parse_config: test.dirs /** recursive marker", "[config][1.4.10]") {
    using namespace ezmk::config;

    auto toml = write_temp_toml(R"(
[project]
name = "testapp"
version = "0.1.0"

[test]
dirs = ["test/**", "extra"]
)");
    auto cfg = parse_config(toml);
    fs::remove(toml);

    REQUIRE(cfg.test.dirs.size() == 2);
    REQUIRE(cfg.test.dirs[0] == "test");
    REQUIRE(cfg.test.dirs[1] == "extra");
    REQUIRE(cfg.test.dirs_recursive.size() == 2);
    REQUIRE(cfg.test.dirs_recursive[0] == true);
    REQUIRE(cfg.test.dirs_recursive[1] == false);
}

// ===================================================================
// 0.2.2+: compile.macros parsing
// ===================================================================

TEST_CASE("parse_config: macros empty value", "[config][0.2.2]") {
    using namespace ezmk::config;

    auto toml = write_temp_toml(R"(
[project]
name = "testapp"
version = "0.1.0"

[compile.macros]
DEBUG = ""
ENABLE_FEATURE = ""
)");
    auto cfg = parse_config(toml);
    fs::remove(toml);

    REQUIRE(cfg.compile.macros.size() == 2);
    REQUIRE(cfg.compile.macros["DEBUG"] == "");
    REQUIRE(cfg.compile.macros["ENABLE_FEATURE"] == "");
}

TEST_CASE("parse_config: macros string value", "[config][0.2.2]") {
    using namespace ezmk::config;

    auto toml = write_temp_toml(R"(
[project]
name = "testapp"
version = "0.1.0"

[compile.macros]
VERSION = "2.0.0"
APP_NAME = "MyApp"
)");
    auto cfg = parse_config(toml);
    fs::remove(toml);

    REQUIRE(cfg.compile.macros.size() == 2);
    REQUIRE(cfg.compile.macros["VERSION"] == "2.0.0");
    REQUIRE(cfg.compile.macros["APP_NAME"] == "MyApp");
}

TEST_CASE("parse_config: macros integer value", "[config][0.2.2]") {
    using namespace ezmk::config;

    auto toml = write_temp_toml(R"(
[project]
name = "testapp"
version = "0.1.0"

[compile.macros]
MAX_SIZE = 4096
BUFFER_SIZE = 1024
)");
    auto cfg = parse_config(toml);
    fs::remove(toml);

    REQUIRE(cfg.compile.macros.size() == 2);
    REQUIRE(cfg.compile.macros["MAX_SIZE"] == "4096");
    REQUIRE(cfg.compile.macros["BUFFER_SIZE"] == "1024");
}

TEST_CASE("parse_config: macros boolean value", "[config][0.2.2]") {
    using namespace ezmk::config;

    auto toml = write_temp_toml(R"(
[project]
name = "testapp"
version = "0.1.0"

[compile.macros]
ENABLED = true
DISABLED = false
)");
    auto cfg = parse_config(toml);
    fs::remove(toml);

    // true → "1", false → skipped
    REQUIRE(cfg.compile.macros.size() == 1);
    REQUIRE(cfg.compile.macros["ENABLED"] == "1");
    // DISABLED=false should not appear
    REQUIRE(cfg.compile.macros.find("DISABLED") == cfg.compile.macros.end());
}

TEST_CASE("parse_config: macros invalid key name throws", "[config][0.2.2]") {
    using namespace ezmk::config;

    // Macro name starting with digit
    auto toml = write_temp_toml(R"(
[project]
name = "testapp"
version = "0.1.0"

[compile.macros]
"123INVALID" = ""
)");
    REQUIRE_THROWS_AS(parse_config(toml), std::runtime_error);
    fs::remove(toml);
}

TEST_CASE("parse_config: macros key with special chars throws", "[config][0.2.2]") {
    using namespace ezmk::config;

    auto toml = write_temp_toml(R"(
[project]
name = "testapp"
version = "0.1.0"

[compile.macros]
"MY-FLAG" = ""
)");
    REQUIRE_THROWS_AS(parse_config(toml), std::runtime_error);
    fs::remove(toml);
}

TEST_CASE("parse_config: macros valid key with underscore", "[config][0.2.2]") {
    using namespace ezmk::config;

    auto toml = write_temp_toml(R"(
[project]
name = "testapp"
version = "0.1.0"

[compile.macros]
MY_MACRO = "value"
_private = ""
)");
    auto cfg = parse_config(toml);
    fs::remove(toml);

    REQUIRE(cfg.compile.macros.size() == 2);
    REQUIRE(cfg.compile.macros["MY_MACRO"] == "value");
    REQUIRE(cfg.compile.macros["_private"] == "");
}

// ===================================================================
// 0.2.2+: depends.want parsing
// ===================================================================

TEST_CASE("parse_config: depends.want array", "[config][0.2.2]") {
    using namespace ezmk::config;

    auto toml = write_temp_toml(R"(
[project]
name = "testapp"
version = "0.1.0"

[depends]
lib = ["fmt"]
want = ["sqlite3", "zlib"]
)");
    auto cfg = parse_config(toml);
    fs::remove(toml);

    REQUIRE(cfg.depends.libs.size() == 1);
    REQUIRE(cfg.depends.libs[0].name == "fmt");
    REQUIRE(cfg.depends.want.size() == 2);
    REQUIRE(cfg.depends.want[0].name == "sqlite3");
    REQUIRE(cfg.depends.want[1].name == "zlib");
}

TEST_CASE("parse_config: want defaults to empty", "[config][0.2.2]") {
    using namespace ezmk::config;

    auto toml = write_temp_toml(R"(
[project]
name = "testapp"
version = "0.1.0"
)");
    auto cfg = parse_config(toml);
    fs::remove(toml);

    REQUIRE(cfg.depends.want.empty());
}

// ===================================================================
// 0.9.6+: depends version constraint parsing
// ===================================================================

TEST_CASE("parse_config: depends with exact version constraint (@)", "[config][0.9.6]") {
    using namespace ezmk::config;
    auto toml = write_temp_toml(R"(
[project]
name = "testapp"
version = "0.1.0"

[depends]
lib = ["fmt@10.2.1"]
)");
    auto cfg = parse_config(toml);
    fs::remove(toml);

    REQUIRE(cfg.depends.libs.size() == 1);
    REQUIRE(cfg.depends.libs[0].name == "fmt");
    REQUIRE(cfg.depends.libs[0].constraint.op == ezmk::defines::VersionConstraint::Exact);
    REQUIRE(cfg.depends.libs[0].constraint.version == "10.2.1");
}

// 1.4.11 Q4-19: the lockfile writes "name@^1.2"; it must parse back.
TEST_CASE("parse_config: depends with lockfile-style @^ constraint",
          "[config][1.4.11]") {
    using namespace ezmk::config;
    auto toml = write_temp_toml(R"(
[project]
name = "testapp"
version = "0.1.0"

[depends]
lib = ["fmt@^1.2"]
)");
    auto cfg = parse_config(toml);
    fs::remove(toml);

    REQUIRE(cfg.depends.libs.size() == 1);
    REQUIRE(cfg.depends.libs[0].name == "fmt");
    REQUIRE(cfg.depends.libs[0].constraint.op == ezmk::defines::VersionConstraint::Compatible);
    REQUIRE(cfg.depends.libs[0].constraint.version == "1.2");
}

TEST_CASE("parse_config: depends with compatible version constraint (^)", "[config][0.9.6]") {
    using namespace ezmk::config;
    auto toml = write_temp_toml(R"(
[project]
name = "testapp"
version = "0.1.0"

[depends]
lib = ["spdlog^1.14.0"]
)");
    auto cfg = parse_config(toml);
    fs::remove(toml);

    REQUIRE(cfg.depends.libs.size() == 1);
    REQUIRE(cfg.depends.libs[0].name == "spdlog");
    REQUIRE(cfg.depends.libs[0].constraint.op == ezmk::defines::VersionConstraint::Compatible);
    REQUIRE(cfg.depends.libs[0].constraint.version == "1.14.0");
}

TEST_CASE("parse_config: depends with approximate version constraint (~)", "[config][0.9.6]") {
    using namespace ezmk::config;
    auto toml = write_temp_toml(R"(
[project]
name = "testapp"
version = "0.1.0"

[depends]
lib = ["nlohmann_json~3.11.0"]
)");
    auto cfg = parse_config(toml);
    fs::remove(toml);

    REQUIRE(cfg.depends.libs.size() == 1);
    REQUIRE(cfg.depends.libs[0].name == "nlohmann_json");
    REQUIRE(cfg.depends.libs[0].constraint.op == ezmk::defines::VersionConstraint::Approx);
    REQUIRE(cfg.depends.libs[0].constraint.version == "3.11.0");
}

TEST_CASE("parse_config: depends with >= constraint", "[config][0.9.6]") {
    using namespace ezmk::config;
    auto toml = write_temp_toml(R"(
[project]
name = "testapp"
version = "0.1.0"

[depends]
lib = ["zlib>=1.2.0"]
)");
    auto cfg = parse_config(toml);
    fs::remove(toml);

    REQUIRE(cfg.depends.libs.size() == 1);
    REQUIRE(cfg.depends.libs[0].name == "zlib");
    REQUIRE(cfg.depends.libs[0].constraint.op == ezmk::defines::VersionConstraint::Gte);
    REQUIRE(cfg.depends.libs[0].constraint.version == "1.2.0");
}

TEST_CASE("parse_config: depends with > constraint", "[config][0.9.6]") {
    using namespace ezmk::config;
    auto toml = write_temp_toml(R"(
[project]
name = "testapp"
version = "0.1.0"

[depends]
lib = ["boost>1.80.0"]
)");
    auto cfg = parse_config(toml);
    fs::remove(toml);

    REQUIRE(cfg.depends.libs.size() == 1);
    REQUIRE(cfg.depends.libs[0].name == "boost");
    REQUIRE(cfg.depends.libs[0].constraint.op == ezmk::defines::VersionConstraint::Gt);
    REQUIRE(cfg.depends.libs[0].constraint.version == "1.80.0");
}

TEST_CASE("parse_config: depends mixed old and new format", "[config][0.9.6]") {
    using namespace ezmk::config;
    auto toml = write_temp_toml(R"(
[project]
name = "testapp"
version = "0.1.0"

[depends]
lib = ["foo", "bar@1.0.0", "baz^2.0"]
)");
    auto cfg = parse_config(toml);
    fs::remove(toml);

    REQUIRE(cfg.depends.libs.size() == 3);
    // foo — no constraint
    REQUIRE(cfg.depends.libs[0].name == "foo");
    REQUIRE(cfg.depends.libs[0].constraint.op == ezmk::defines::VersionConstraint::None);
    // bar — exact
    REQUIRE(cfg.depends.libs[1].name == "bar");
    REQUIRE(cfg.depends.libs[1].constraint.op == ezmk::defines::VersionConstraint::Exact);
    REQUIRE(cfg.depends.libs[1].constraint.version == "1.0.0");
    // baz — compatible
    REQUIRE(cfg.depends.libs[2].name == "baz");
    REQUIRE(cfg.depends.libs[2].constraint.op == ezmk::defines::VersionConstraint::Compatible);
    REQUIRE(cfg.depends.libs[2].constraint.version == "2.0");
}

TEST_CASE("parse_config: depends with whitespace around operator", "[config][0.9.6]") {
    using namespace ezmk::config;
    auto toml = write_temp_toml(R"(
[project]
name = "testapp"
version = "0.1.0"

[depends]
lib = ["pkg @ 3.0", "lib ^ 1.2", "dep>= 4.5"]
)");
    auto cfg = parse_config(toml);
    fs::remove(toml);

    REQUIRE(cfg.depends.libs.size() == 3);
    REQUIRE(cfg.depends.libs[0].name == "pkg");
    REQUIRE(cfg.depends.libs[0].constraint.op == ezmk::defines::VersionConstraint::Exact);
    REQUIRE(cfg.depends.libs[0].constraint.version == "3.0");
    REQUIRE(cfg.depends.libs[1].name == "lib");
    REQUIRE(cfg.depends.libs[1].constraint.op == ezmk::defines::VersionConstraint::Compatible);
    REQUIRE(cfg.depends.libs[1].constraint.version == "1.2");
    REQUIRE(cfg.depends.libs[2].name == "dep");
    REQUIRE(cfg.depends.libs[2].constraint.op == ezmk::defines::VersionConstraint::Gte);
    REQUIRE(cfg.depends.libs[2].constraint.version == "4.5");
}

TEST_CASE("parse_config: depends want with version constraints", "[config][0.9.6]") {
    using namespace ezmk::config;
    auto toml = write_temp_toml(R"(
[project]
name = "testapp"
version = "0.1.0"

[depends]
lib = ["fmt@10.0.0"]
want = ["sqlite3", "yaml-cpp~0.8"]
)");
    auto cfg = parse_config(toml);
    fs::remove(toml);

    REQUIRE(cfg.depends.libs.size() == 1);
    REQUIRE(cfg.depends.libs[0].constraint.op == ezmk::defines::VersionConstraint::Exact);
    REQUIRE(cfg.depends.want.size() == 2);
    REQUIRE(cfg.depends.want[0].name == "sqlite3");
    REQUIRE(cfg.depends.want[0].constraint.op == ezmk::defines::VersionConstraint::None);
    REQUIRE(cfg.depends.want[1].name == "yaml-cpp");
    REQUIRE(cfg.depends.want[1].constraint.op == ezmk::defines::VersionConstraint::Approx);
}

TEST_CASE("parse_config: depends with operator but missing version throws", "[config][0.9.6]") {
    using namespace ezmk::config;
    auto toml = write_temp_toml(R"(
[project]
name = "testapp"
version = "0.1.0"

[depends]
lib = ["pkg@"]
)");
    REQUIRE_THROWS_AS(parse_config(toml), std::runtime_error);
    fs::remove(toml);
}

TEST_CASE("parse_config: depends with empty entry throws", "[config][0.9.6]") {
    using namespace ezmk::config;
    auto toml = write_temp_toml(R"(
[project]
name = "testapp"
version = "0.1.0"

[depends]
lib = [""]
)");
    REQUIRE_THROWS_AS(parse_config(toml), std::runtime_error);
    fs::remove(toml);
}

TEST_CASE("parse_config: depends with spaces only entry throws", "[config][0.9.6]") {
    using namespace ezmk::config;
    auto toml = write_temp_toml(R"(
[project]
name = "testapp"
version = "0.1.0"

[depends]
lib = ["   "]
)");
    REQUIRE_THROWS_AS(parse_config(toml), std::runtime_error);
    fs::remove(toml);
}

// ===================================================================
// 0.2.2+: compile.ezmk_macros parsing
// ===================================================================

TEST_CASE("parse_config: ezmk_macros defaults to true", "[config][0.2.2]") {
    using namespace ezmk::config;

    auto toml = write_temp_toml(R"(
[project]
name = "testapp"
version = "0.1.0"
)");
    auto cfg = parse_config(toml);
    fs::remove(toml);

    REQUIRE(cfg.compile.ezmk_macros == true);
}

TEST_CASE("parse_config: ezmk_macros set to false", "[config][0.2.2]") {
    using namespace ezmk::config;

    auto toml = write_temp_toml(R"(
[project]
name = "testapp"
version = "0.1.0"

[compile]
ezmk_macros = false
)");
    auto cfg = parse_config(toml);
    fs::remove(toml);

    REQUIRE(cfg.compile.ezmk_macros == false);
}

TEST_CASE("parse_config: ezmk_macros non-boolean throws", "[config][0.2.2]") {
    using namespace ezmk::config;

    auto toml = write_temp_toml(R"(
[project]
name = "testapp"
version = "0.1.0"

[compile]
ezmk_macros = "yes"
)");
    REQUIRE_THROWS_AS(parse_config(toml), std::runtime_error);
    fs::remove(toml);
}

// ===================================================================
// 0.2.2+: msvc_flags parsing (0.2.1+ field still works)
// ===================================================================

TEST_CASE("parse_config: msvc_flags in compile section", "[config][0.2.2]") {
    using namespace ezmk::config;

    auto toml = write_temp_toml(R"(
[project]
name = "testapp"
version = "0.1.0"

[compile]
flags = ["-Wall"]
msvc_flags = ["/utf-8", "/MD"]
)");
    auto cfg = parse_config(toml);
    fs::remove(toml);

    REQUIRE(cfg.compile.msvc_flags.size() == 2);
    REQUIRE(cfg.compile.msvc_flags[0] == "/utf-8");
    REQUIRE(cfg.compile.msvc_flags[1] == "/MD");
}

TEST_CASE("parse_config: compile_commands set to true (1.1.1)", "[config][1.1.1]") {
    using namespace ezmk::config;

    auto toml = write_temp_toml(R"(
[project]
name = "testapp"
version = "0.1.0"

[compile]
flags = ["-Wall"]
compile_commands = true
)");
    auto cfg = parse_config(toml);
    fs::remove(toml);

    REQUIRE(cfg.compile.compile_commands == true);
}

TEST_CASE("parse_config: compile_commands defaults to false (1.1.1)", "[config][1.1.1]") {
    using namespace ezmk::config;

    auto toml = write_temp_toml(R"(
[project]
name = "testapp"
version = "0.1.0"

[compile]
flags = ["-Wall"]
)");
    auto cfg = parse_config(toml);
    fs::remove(toml);

    REQUIRE(cfg.compile.compile_commands == false);
}

// ===================================================================
// 0.2.3+: [compile.profile.<name>] parsing
// ===================================================================

TEST_CASE("parse_config: compile profile basic parsing", "[config][0.2.3]") {
    using namespace ezmk::config;

    auto toml = write_temp_toml(R"(
[project]
name = "testapp"
version = "0.1.0"

[compile.profile.debug]
flags = ["-g", "-O0"]
msvc_flags = ["/Zi", "/Od"]
)");
    auto cfg = parse_config(toml);
    fs::remove(toml);

    REQUIRE(cfg.compile_profiles.size() == 1);
    REQUIRE(cfg.compile_profiles.count("debug") == 1);
    auto& debug = cfg.compile_profiles["debug"];
    REQUIRE(debug.flags.size() == 2);
    REQUIRE(debug.flags[0] == "-g");
    REQUIRE(debug.flags[1] == "-O0");
    REQUIRE(debug.msvc_flags.size() == 2);
    REQUIRE(debug.msvc_flags[0] == "/Zi");
    REQUIRE(debug.msvc_flags[1] == "/Od");
}

TEST_CASE("parse_config: multiple compile profiles", "[config][0.2.3]") {
    using namespace ezmk::config;

    auto toml = write_temp_toml(R"(
[project]
name = "testapp"
version = "0.1.0"

[compile.profile.debug]
flags = ["-g", "-O0"]

[compile.profile.release]
flags = ["-O3", "-DNDEBUG"]
)");
    auto cfg = parse_config(toml);
    fs::remove(toml);

    REQUIRE(cfg.compile_profiles.size() == 2);
    REQUIRE(cfg.compile_profiles.count("debug") == 1);
    REQUIRE(cfg.compile_profiles.count("release") == 1);
    REQUIRE(cfg.compile_profiles["debug"].flags.size() == 2);
    REQUIRE(cfg.compile_profiles["release"].flags.size() == 2);
}

TEST_CASE("parse_config: compile profile with macros", "[config][0.2.3]") {
    using namespace ezmk::config;

    auto toml = write_temp_toml(R"(
[project]
name = "testapp"
version = "0.1.0"

[compile.profile.debug]
flags = ["-g"]

[compile.profile.debug.macros]
DEBUG = ""
LOG_LEVEL = "2"
)");
    auto cfg = parse_config(toml);
    fs::remove(toml);

    REQUIRE(cfg.compile_profiles.count("debug") == 1);
    auto& debug = cfg.compile_profiles["debug"];
    REQUIRE(debug.macros.size() == 2);
    REQUIRE(debug.macros["DEBUG"] == "");
    REQUIRE(debug.macros["LOG_LEVEL"] == "2");
}

// 1.2.0-dev.3: [compile].default_profile — default profile when no --profile given
TEST_CASE("parse_config: [compile].default_profile parsing", "[config][1.2.0-dev.3]") {
    using namespace ezmk::config;

    SECTION("valid profile name is parsed") {
        auto toml = write_temp_toml(R"(
[project]
name = "testapp"
version = "0.1.0"

[compile]
default_profile = "release"

[compile.profile.release]
flags = ["-O2"]
)");
        auto cfg = parse_config(toml);
        fs::remove(toml);
        REQUIRE(cfg.compile.default_profile == "release");
    }

    // 1.2.0-dev.11: a default_profile referencing an undefined profile is
    // rejected at parse time.
    SECTION("undefined profile name throws") {
        auto toml = write_temp_toml(R"(
[project]
name = "testapp"
version = "0.1.0"

[compile]
default_profile = "relese"
)");
        REQUIRE_THROWS_AS(parse_config(toml), std::runtime_error);
        fs::remove(toml);
    }

    SECTION("absent field defaults to empty") {
        auto toml = write_temp_toml(R"(
[project]
name = "testapp"
version = "0.1.0"
)");
        auto cfg = parse_config(toml);
        fs::remove(toml);
        REQUIRE(cfg.compile.default_profile.empty());
    }

    SECTION("round-trip: empty default_profile stays empty") {
        auto toml = write_temp_toml(R"(
[project]
name = "testapp"
version = "0.1.0"

[compile]
flags = ["-Wall"]
)");
        auto cfg = parse_config(toml);
        fs::remove(toml);
        REQUIRE(cfg.compile.default_profile.empty());
        REQUIRE(cfg.compile.flags.size() == 1);
        REQUIRE(cfg.compile.flags[0] == "-Wall");
    }
}

TEST_CASE("parse_config: compile profile name must be alphanumeric", "[config][0.2.3]") {
    using namespace ezmk::config;

    // Profile name with special characters should be rejected
    auto toml = write_temp_toml(R"(
[project]
name = "testapp"
version = "0.1.0"

[compile.profile."my profile"]
flags = ["-g"]
)");
    // The toml parser handles quoted keys differently. Let's test with a malformed name.
    // Actually, toml++ will accept quoted keys. We test invalid pattern names.
    fs::remove(toml);

    // Test with name containing spaces (via explicit TOML quoting)
    auto toml2 = write_temp_toml(R"(
[project]
name = "testapp"
version = "0.1.0"

[compile.profile."bad name"]
flags = ["-g"]
)");
    REQUIRE_THROWS_AS(parse_config(toml2), std::runtime_error);
    fs::remove(toml2);
}

TEST_CASE("parse_config: compile profile empty name rejected", "[config][0.2.3]") {
    using namespace ezmk::config;

    auto toml = write_temp_toml(R"(
[project]
name = "testapp"
version = "0.1.0"

[compile.profile.""]
flags = ["-g"]
)");
    REQUIRE_THROWS_AS(parse_config(toml), std::runtime_error);
    fs::remove(toml);
}

TEST_CASE("parse_config: compile profile with underscore and hyphen ok", "[config][0.2.3]") {
    using namespace ezmk::config;

    auto toml = write_temp_toml(R"(
[project]
name = "testapp"
version = "0.1.0"

[compile.profile.debug-fast]
flags = ["-g", "-O2"]

[compile.profile.release_safe]
flags = ["-O3", "-D_FORTIFY_SOURCE=2"]
)");
    auto cfg = parse_config(toml);
    fs::remove(toml);

    REQUIRE(cfg.compile_profiles.size() == 2);
    REQUIRE(cfg.compile_profiles.count("debug-fast") == 1);
    REQUIRE(cfg.compile_profiles.count("release_safe") == 1);
}

// ===================================================================
// 0.2.3+: [link.profile.<name>] parsing
// ===================================================================

TEST_CASE("parse_config: link profile basic parsing", "[config][0.2.3]") {
    using namespace ezmk::config;

    auto toml = write_temp_toml(R"(
[project]
name = "testapp"
version = "0.1.0"

[link.profile.release]
flags = ["-s", "--strip-all"]
msvc_flags = ["/OPT:REF"]
)");
    auto cfg = parse_config(toml);
    fs::remove(toml);

    REQUIRE(cfg.link_profiles.size() == 1);
    REQUIRE(cfg.link_profiles.count("release") == 1);
    auto& rel = cfg.link_profiles["release"];
    REQUIRE(rel.flags.size() == 2);
    REQUIRE(rel.flags[0] == "-s");
    REQUIRE(rel.flags[1] == "--strip-all");
    REQUIRE(rel.msvc_flags.size() == 1);
    REQUIRE(rel.msvc_flags[0] == "/OPT:REF");
}

TEST_CASE("parse_config: link profile empty allowed", "[config][0.2.3]") {
    using namespace ezmk::config;

    auto toml = write_temp_toml(R"(
[project]
name = "testapp"
version = "0.1.0"

[link.profile.minimal]
)");
    auto cfg = parse_config(toml);
    fs::remove(toml);

    REQUIRE(cfg.link_profiles.count("minimal") == 1);
    REQUIRE(cfg.link_profiles["minimal"].flags.empty());
}

// ===================================================================
// 0.2.3+: [hooks] section parsing
// ===================================================================

TEST_CASE("parse_config: hooks section with all fields", "[config][0.2.3]") {
    using namespace ezmk::config;

    auto toml = write_temp_toml(R"(
[project]
name = "testapp"
version = "0.1.0"

[hooks]
pre_build = "scripts/pre.lua"
post_build = "scripts/post.lua"
on_failure = "scripts/fail.lua"
)");
    auto cfg = parse_config(toml);
    fs::remove(toml);

    REQUIRE(cfg.hooks.pre_build == "scripts/pre.lua");
    REQUIRE(cfg.hooks.post_build == "scripts/post.lua");
    REQUIRE(cfg.hooks.on_failure == "scripts/fail.lua");
}

TEST_CASE("parse_config: hooks section partial", "[config][0.2.3]") {
    using namespace ezmk::config;

    auto toml = write_temp_toml(R"(
[project]
name = "testapp"
version = "0.1.0"

[hooks]
post_build = "scripts/notify.lua"
)");
    auto cfg = parse_config(toml);
    fs::remove(toml);

    REQUIRE(cfg.hooks.pre_build.empty());
    REQUIRE(cfg.hooks.post_build == "scripts/notify.lua");
    REQUIRE(cfg.hooks.on_failure.empty());
}

TEST_CASE("parse_config: no hooks section defaults to empty", "[config][0.2.3]") {
    using namespace ezmk::config;

    auto toml = write_temp_toml(R"(
[project]
name = "testapp"
version = "0.1.0"
)");
    auto cfg = parse_config(toml);
    fs::remove(toml);

    REQUIRE(cfg.hooks.pre_build.empty());
    REQUIRE(cfg.hooks.post_build.empty());
    REQUIRE(cfg.hooks.on_failure.empty());
}

// ===================================================================
// 1.2.0-dev.3: write_default_config embeds debug/release profiles + default_profile
// (supersedes 0.2.3 "no profile or hooks sections": the default template now
// ships compile profiles, but still no link profiles and no hooks)
// ===================================================================

TEST_CASE("write_default_config: built-in profiles + default_profile", "[config][1.2.0-dev.3]") {
    using namespace ezmk::config;

    auto tmp = fs::temp_directory_path() / "ezmk_test_nodefaults.toml";
    write_default_config(tmp, "testapp", "executable");
    REQUIRE(fs::exists(tmp));

    auto cfg = parse_config(tmp);
    fs::remove(tmp);

    // Template embeds debug/release compile profiles + default_profile = "debug";
    // base flags are warnings-only (no -O*); still no link profiles or hooks.
    REQUIRE(cfg.compile.default_profile == "debug");
    REQUIRE(cfg.compile.flags == std::vector<std::string>{"-Wall", "-Wextra"});
    REQUIRE(cfg.compile_profiles.size() == 2);
    REQUIRE(cfg.compile_profiles.count("debug") == 1);
    REQUIRE(cfg.compile_profiles.count("release") == 1);
    REQUIRE(cfg.compile_profiles["debug"].flags ==
            std::vector<std::string>{"-g", "-O0"});
    REQUIRE(cfg.compile_profiles["debug"].msvc_flags ==
            std::vector<std::string>{"/Zi", "/Od"});
    REQUIRE(cfg.compile_profiles["release"].flags ==
            std::vector<std::string>{"-O2", "-DNDEBUG"});
    REQUIRE(cfg.compile_profiles["release"].msvc_flags ==
            std::vector<std::string>{"/O2", "/DNDEBUG"});
    // 1.4.9: the generated release profile opts into object export.
    REQUIRE(cfg.compile_profiles["release"].export_objs == true);
    REQUIRE(cfg.compile_profiles["release"].export_objs_path.empty());
    REQUIRE(cfg.compile_profiles["debug"].export_objs == false);
    REQUIRE(cfg.link_profiles.empty());
    REQUIRE(cfg.hooks.pre_build.empty());
    REQUIRE(cfg.hooks.post_build.empty());
    REQUIRE(cfg.hooks.on_failure.empty());
}

// 1.4.9: shared "CLI > default" profile resolver — the single source of truth
// for apply_profile / project export / run_tests, and therefore for the
// profile build hooks observe.
TEST_CASE("config: resolve_profile_name precedence", "[config][1.4.9]") {
    using namespace ezmk::config;

    SECTION("explicit CLI profile wins over the default") {
        REQUIRE(resolve_profile_name("release", "debug") == "release");
    }
    SECTION("empty CLI falls back to the given default") {
        REQUIRE(resolve_profile_name("", "debug") == "debug");
    }
    SECTION("empty when neither is set") {
        REQUIRE(resolve_profile_name("", "").empty());
    }
}

// 1.4.9: [compile.profile.<name>].export_objs — boolean or archive path.
TEST_CASE("parse_config: profile export_objs", "[config][1.4.9]") {
    using namespace ezmk::config;

    auto parse_profile = [](const std::string& line) {
        auto toml = write_temp_toml(
            "[project]\nname = \"t\"\ntype = \"executable\"\n"
            "version = \"0.1.0\"\nlanguage = \"C++17\"\n\n"
            "[compile.profile.rel]\n" + line + "\n");
        return parse_config(toml);
    };

    SECTION("true enables the default archive") {
        auto cfg = parse_profile("export_objs = true");
        REQUIRE(cfg.compile_profiles.count("rel") == 1);
        REQUIRE(cfg.compile_profiles["rel"].export_objs == true);
        REQUIRE(cfg.compile_profiles["rel"].export_objs_path.empty());
    }
    SECTION("string sets an explicit archive path") {
        auto cfg = parse_profile("export_objs = \"dist/objs.tar.gz\"");
        REQUIRE(cfg.compile_profiles["rel"].export_objs == true);
        REQUIRE(cfg.compile_profiles["rel"].export_objs_path == "dist/objs.tar.gz");
    }
    SECTION(".zip / .tgz / case-insensitive suffixes are accepted") {
        REQUIRE(parse_profile("export_objs = \"a.zip\"").compile_profiles["rel"].export_objs);
        REQUIRE(parse_profile("export_objs = \"a.tgz\"").compile_profiles["rel"].export_objs);
        REQUIRE(parse_profile("export_objs = \"A.TAR.GZ\"").compile_profiles["rel"].export_objs);
    }
    SECTION("false and empty string disable") {
        REQUIRE(parse_profile("export_objs = false").compile_profiles["rel"].export_objs == false);
        auto cfg = parse_profile("export_objs = \"\"");
        REQUIRE(cfg.compile_profiles["rel"].export_objs == false);
        REQUIRE(cfg.compile_profiles["rel"].export_objs_path.empty());
    }
    SECTION("unsupported extension is rejected") {
        REQUIRE_THROWS(parse_profile("export_objs = \"objs.7z\""));
    }
    SECTION("non-boolean non-string is rejected") {
        REQUIRE_THROWS(parse_profile("export_objs = 5"));
    }
}

// 1.1.3 C2: install prefix `~` expansion must be bounded — only `~/`, `~\` or a
// bare `~` expand; `"~abc"` must not be truncated to `"c"`.
TEST_CASE("parse_config: install prefix ~ expansion is bounded", "[config][1.1.3]") {
    using namespace ezmk::config;

    SECTION("bare ~ expands to home dir") {
        auto toml = write_temp_toml(R"(
[project]
name = "t"
version = "0.1.0"

[install]
prefix = "~"
)");
        auto cfg = parse_config(toml);
        fs::remove(toml);
        REQUIRE(cfg.install.prefix == ezmk::common::get_home_dir().string());
    }

    SECTION("~/x expands to home/x") {
        auto toml = write_temp_toml(R"(
[project]
name = "t"
version = "0.1.0"

[install]
prefix = "~/x"
)");
        auto cfg = parse_config(toml);
        fs::remove(toml);
        REQUIRE(cfg.install.prefix == (ezmk::common::get_home_dir() / "x").string());
    }

    SECTION("~abc is left as-is, not truncated") {
        auto toml = write_temp_toml(R"(
[project]
name = "t"
version = "0.1.0"

[install]
prefix = "~abc"
)");
        auto cfg = parse_config(toml);
        fs::remove(toml);
        REQUIRE(cfg.install.prefix == "~abc");
    }

    SECTION("~\\x expands to home/x (Windows separator)") {
        auto toml = write_temp_toml(R"(
[project]
name = "t"
version = "0.1.0"

[install]
prefix = "~\\x"
)");
        auto cfg = parse_config(toml);
        fs::remove(toml);
        REQUIRE(cfg.install.prefix == (ezmk::common::get_home_dir() / "x").string());
    }
}

// 1.1.3 Q1: .ezmk/links.json parsed via nlohmann/json — malformed JSON errors
// cleanly as runtime_error (not a raw parse_error), and standard escapes /
// Unicode are now handled (the old hand-written parser didn't).
TEST_CASE("load_links_json: parses valid links", "[config][1.1.3]") {
    auto tmp = fs::temp_directory_path() / "ezmk_links_q1";
    fs::create_directories(tmp / ".ezmk");
    std::ofstream(tmp / ".ezmk/links.json")
        << R"({"libs": "vendor/libs", "util": "tools"})";
    auto links = ezmk::config::load_links_json(tmp);
    fs::remove_all(tmp);
    REQUIRE(links.size() == 2);
    REQUIRE(links["libs"] == "vendor/libs");
    REQUIRE(links["util"] == "tools");
}

TEST_CASE("load_links_json: handles escapes and unicode", "[config][1.1.3]") {
    auto tmp = fs::temp_directory_path() / "ezmk_links_uni";
    fs::create_directories(tmp / ".ezmk");
    std::ofstream(tmp / ".ezmk/links.json")
        << R"({"esc": "a\"b\\c", "uni": "中文"})";
    auto links = ezmk::config::load_links_json(tmp);
    fs::remove_all(tmp);
    REQUIRE(links.size() == 2);
    REQUIRE(links["esc"] == "a\"b\\c");
    REQUIRE(links["uni"] == "中文");
}

TEST_CASE("load_links_json: malformed JSON throws runtime_error", "[config][1.1.3]") {
    auto tmp = fs::temp_directory_path() / "ezmk_links_bad";
    fs::create_directories(tmp / ".ezmk");
    std::ofstream(tmp / ".ezmk/links.json") << "{ not valid json ]";
    REQUIRE_THROWS_AS(ezmk::config::load_links_json(tmp), std::runtime_error);
    fs::remove_all(tmp);
}

TEST_CASE("load_links_json: non-object JSON throws runtime_error", "[config][1.1.3]") {
    auto tmp = fs::temp_directory_path() / "ezmk_links_arr";
    fs::create_directories(tmp / ".ezmk");
    std::ofstream(tmp / ".ezmk/links.json") << "[1,2,3]";
    REQUIRE_THROWS_AS(ezmk::config::load_links_json(tmp), std::runtime_error);
    fs::remove_all(tmp);
}

TEST_CASE("load_links_json: absolute path value rejected", "[config][1.1.3]") {
    auto tmp = fs::temp_directory_path() / "ezmk_links_abs";
    fs::create_directories(tmp / ".ezmk");
    std::ofstream(tmp / ".ezmk/links.json") << R"({"bad": "/etc/passwd"})";
    REQUIRE_THROWS_AS(ezmk::config::load_links_json(tmp), std::runtime_error);
    fs::remove_all(tmp);
}

// 1.4.11 Q4-28: chained resolution + cycle detection.
TEST_CASE("resolve_link_path: chains and cycles", "[config][1.4.11]") {
    using ezmk::config::resolve_link_path;
    std::map<std::string, std::string> links = {
        {"a", "@link:b/sub"},
        {"b", "real/dir"},
        {"self", "@link:self"},
    };
    auto p = resolve_link_path("a", "", links, 10);
    REQUIRE(p.generic_string().find("real/dir/sub") != std::string::npos);
    auto q = resolve_link_path("b", "x", links, 10);
    REQUIRE(q.generic_string().find("real/dir/x") != std::string::npos);
    REQUIRE_THROWS_AS(resolve_link_path("self", "", links, 10), std::runtime_error);

    std::map<std::string, std::string> deep = {
        {"x1", "@link:x2"}, {"x2", "@link:x3"}, {"x3", "end"}};
    REQUIRE_THROWS_AS(resolve_link_path("x1", "", deep, 1), std::runtime_error);
}

// ===================================================================
// 1.2.0-dev.12: [test] — default_profile / include_dirs / link_targets
// ===================================================================

TEST_CASE("parse_config: [test] new fields parsed", "[config][1.2.0-dev.12]") {
    using namespace ezmk::config;

    auto toml = write_temp_toml(R"(
[project]
name = "testapp"
version = "0.1.0"

[compile.profile.release]
flags = ["-O2"]

[test]
dirs = ["test"]
framework = "catch2"
default_profile = "release"
include_dirs = ["test/helpers", "misc"]
link_targets = ["pthread"]
)");
    auto cfg = parse_config(toml);
    fs::remove(toml);

    REQUIRE(cfg.test.dirs.size() == 1);
    REQUIRE(cfg.test.dirs[0] == "test");
    REQUIRE(cfg.test.framework == "CATCH2");
    REQUIRE(cfg.test.default_profile == "release");
    REQUIRE(cfg.test.include_dirs.size() == 2);
    REQUIRE(cfg.test.include_dirs[0] == "test/helpers");
    REQUIRE(cfg.test.include_dirs[1] == "misc");
    REQUIRE(cfg.test.link_targets.size() == 1);
    REQUIRE(cfg.test.link_targets[0] == "pthread");
}

TEST_CASE("parse_config: [test].framework defaults to normalized CATCH2 (1.4.2 F-06)", "[config][1.4.2]") {
    using namespace ezmk::config;

    // No [test] section at all.
    auto toml1 = write_temp_toml(R"(
[project]
name = "testapp"
version = "0.1.0"
)");
    auto cfg1 = parse_config(toml1);
    fs::remove(toml1);
    REQUIRE(cfg1.test.framework == "CATCH2");

    // [test] without the framework key.
    auto toml2 = write_temp_toml(R"(
[project]
name = "testapp"
version = "0.1.0"

[test]
dirs = ["test"]
)");
    auto cfg2 = parse_config(toml2);
    fs::remove(toml2);
    REQUIRE(cfg2.test.framework == "CATCH2");
}

TEST_CASE("parse_config: [test] defaults stay empty/absent", "[config][1.2.0-dev.12]") {
    using namespace ezmk::config;

    auto toml = write_temp_toml(R"(
[project]
name = "testapp"
version = "0.1.0"

[test]
dirs = ["test"]
)");
    auto cfg = parse_config(toml);
    fs::remove(toml);

    REQUIRE(cfg.test.default_profile.empty());
    REQUIRE(cfg.test.include_dirs.empty());
    REQUIRE(cfg.test.link_targets.empty());
}

// ===================================================================
// 1.2.0-dev.11: config validation — fail fast instead of silent skipping
// ===================================================================

TEST_CASE("parse_config: non-string array element throws", "[config][1.2.0-dev.11]") {
    using namespace ezmk::config;
    auto toml = write_temp_toml(R"(
[project]
name = "testapp"
version = "0.1.0"

[compile]
flags = ["-Wall", 42]
)");
    try {
        parse_config(toml);
        FAIL("expected a throw");
    } catch (const std::runtime_error& e) {
        // The error names the offending field.
        REQUIRE(std::string(e.what()).find("compile.flags") != std::string::npos);
    }
    fs::remove(toml);
}

TEST_CASE("parse_config: malformed version constraint throws", "[config][1.2.0-dev.11]") {
    using namespace ezmk::config;
    // non-numeric version
    auto toml1 = write_temp_toml(R"(
[project]
name = "testapp"
version = "0.1.0"

[depends]
lib = ["pkg@not-a-version"]
)");
    REQUIRE_THROWS_AS(parse_config(toml1), std::runtime_error);
    fs::remove(toml1);
    // constraint with no package name
    auto toml2 = write_temp_toml(R"(
[project]
name = "testapp"
version = "0.1.0"

[depends]
lib = [">=1.0"]
)");
    REQUIRE_THROWS_AS(parse_config(toml2), std::runtime_error);
    fs::remove(toml2);
}

// 1.2.0-dev.11: the constraint delimiter is the EARLIEST operator — "pkg@1.0^2"
// must delimit at "@" (then reject the malformed version "^2"), not mis-parse
// into a package named "pkg@1.0".
TEST_CASE("parse_config: compound constraint delimited at first op (dev.11)", "[config][1.2.0-dev.11]") {
    using namespace ezmk::config;
    auto toml = write_temp_toml(R"(
[project]
name = "testapp"
version = "0.1.0"

[depends]
lib = ["pkg@1.0^2"]
)");
    REQUIRE_THROWS_AS(parse_config(toml), std::runtime_error);
    fs::remove(toml);
}

TEST_CASE("parse_config: negative source_date_epoch throws", "[config][1.2.0-dev.11]") {
    using namespace ezmk::config;
    auto toml = write_temp_toml(R"(
[project]
name = "testapp"
version = "0.1.0"

[compile]
deterministic = true
source_date_epoch = -5
)");
    REQUIRE_THROWS_AS(parse_config(toml), std::runtime_error);
    fs::remove(toml);
}

TEST_CASE("parse_config: [test].flags still parsed (deprecated)", "[config][1.2.0-dev.12]") {
    using namespace ezmk::config;

    auto toml = write_temp_toml(R"(
[project]
name = "testapp"
version = "0.1.0"

[test]
dirs = ["test"]
flags = ["-DTESTING"]
)");
    auto cfg = parse_config(toml);
    fs::remove(toml);

    REQUIRE(cfg.test.flags.size() == 1);
    REQUIRE(cfg.test.flags[0] == "-DTESTING");
}

// ===================================================================
// 1.5.0-dev.1: two-level runtime configuration
// ===================================================================
namespace {

struct EnvScope {
    std::string name;
    bool had = false;
    std::string old;
    EnvScope(std::string n, const std::string& value) : name(std::move(n)) {
        const char* cur = std::getenv(name.c_str());
        if (cur) { had = true; old = cur; }
        set_value(value.c_str());
    }
    ~EnvScope() { set_value(had ? old.c_str() : nullptr); }
    void set_value(const char* v) {
#ifdef _WIN32
        _putenv_s(name.c_str(), v ? v : "");
#else
        if (v) setenv(name.c_str(), v, 1);
        else unsetenv(name.c_str());
#endif
    }
};

fs::path make_runtime_cfg_root(const char* tag) {
    auto p = fs::temp_directory_path() /
             (std::string("ezmk_rtcfg_") + tag + "_" +
              std::to_string(std::chrono::steady_clock::now()
                                 .time_since_epoch().count()));
    fs::remove_all(p);
    fs::create_directories(p);
    return p;
}

void write_runtime_cfg(const fs::path& dir, const std::string& content) {
    fs::create_directories(dir);
    std::ofstream(dir / "config.toml", std::ios::binary) << content;
}

} // namespace

TEST_CASE("runtime config: defaults match pre-1.5.0 behavior",
          "[config][1.5.0-dev.1]") {
    ezmk::config::reset_runtime_config_for_test();
    const auto& rc = ezmk::config::runtime_config();
    REQUIRE_FALSE(rc.loaded);
    REQUIRE(rc.settings.build_dir == "build");
    REQUIRE(rc.settings.default_jobs == 0);
    REQUIRE(rc.settings.test_timeout == 30);
    REQUIRE(rc.settings.test_report_dir == ".ezmk/test-results");
    REQUIRE(rc.settings.watch_debounce_ms == 300);
    REQUIRE(rc.settings.log_level == "info");
    REQUIRE(rc.settings.color_mode == "auto");
    REQUIRE(rc.settings.default_pkg_scope == "project");
    REQUIRE(rc.settings.auto_install_deps == true);
    REQUIRE(rc.settings.pack_format == "tar.gz");
    REQUIRE(rc.settings.git_path == "git");
    REQUIRE(rc.settings.default_project_type == "executable");
    REQUIRE(rc.settings.default_language == "C++17");
    REQUIRE(rc.settings.default_compile_flags.size() == 2);
    REQUIRE(rc.settings.default_compile_flags[0] == "-Wall");
    REQUIRE(rc.settings.default_compile_flags[1] == "-Wextra");
}

TEST_CASE("runtime config: global < user merge and base_dir scoping",
          "[config][1.5.0-dev.1]") {
    auto root = make_runtime_cfg_root("merge");
    auto gdir = root / "global";
    auto udir = root / "user";
    write_runtime_cfg(gdir, R"(
[base_dir]
installed_packages = "g/pkg"
repo_cache = "g/repo"

[settings]
build_dir = "out"
default_jobs = 4
log_level = "warn"
)");
    write_runtime_cfg(udir, R"(
[base_dir]
installed_packages = "u/pkg"

[settings]
default_jobs = 8
)");
    EnvScope g("EZMK_GLOBAL_CONFIG_DIR", gdir.string());
    EnvScope u("EZMK_USER_CONFIG_DIR", udir.string());
    ezmk::config::reset_runtime_config_for_test();
    const char* av[] = {"ezmk", "version"};
    ezmk::config::load_runtime_config(2, av);
    const auto& rc = ezmk::config::runtime_config();
    REQUIRE(rc.loaded);
    REQUIRE(rc.global_dirs.installed_packages.has_value());
    REQUIRE(*rc.global_dirs.installed_packages ==
            (gdir / "g/pkg").lexically_normal());
    REQUIRE(rc.user_dirs.installed_packages.has_value());
    REQUIRE(*rc.user_dirs.installed_packages ==
            (udir / "u/pkg").lexically_normal());
    REQUIRE(rc.settings.build_dir == "out");     // user omits -> global remains
    REQUIRE(rc.settings.default_jobs == 8);      // user overrides global
    REQUIRE(rc.settings.log_level == "warn");    // user omits -> global remains
    REQUIRE(rc.settings.test_timeout == 30);     // neither -> default
    ezmk::config::reset_runtime_config_for_test();
    fs::remove_all(root);
}

// 1.5.4 Q-08: a user [settings] table that does not mention ci_mode used to
// reset an inherited global ci_mode to "off" (parse_settings_table defaulted
// the text to "off" before reading).
TEST_CASE("runtime config: user settings without ci_mode keep global ci_mode (1.5.4)",
          "[config][1.5.4]") {
    auto root = make_runtime_cfg_root("cimode");
    auto gdir = root / "global";
    auto udir = root / "user";
    write_runtime_cfg(gdir, "[settings]\nci_mode = \"normal\"\n");
    write_runtime_cfg(udir, "[settings]\ncolor_mode = \"off\"\n");
    EnvScope g("EZMK_GLOBAL_CONFIG_DIR", gdir.string());
    EnvScope u("EZMK_USER_CONFIG_DIR", udir.string());
    ezmk::config::reset_runtime_config_for_test();
    const char* av[] = {"ezmk", "version"};
    ezmk::config::load_runtime_config(2, av);
    const auto& rc = ezmk::config::runtime_config();
    REQUIRE(rc.settings.color_mode == "off");             // user override applied
    REQUIRE(rc.settings.ci_mode == ezmk::config::CiMode::Normal);  // global inherited
    ezmk::config::reset_runtime_config_for_test();
    fs::remove_all(root);
}

TEST_CASE("runtime config: --no-config ignores both levels",
          "[config][1.5.0-dev.1]") {
    auto root = make_runtime_cfg_root("noconfig");
    auto gdir = root / "global";
    write_runtime_cfg(gdir, "[settings]\nbuild_dir = \"out\"\n");
    EnvScope g("EZMK_GLOBAL_CONFIG_DIR", gdir.string());
    ezmk::config::reset_runtime_config_for_test();
    const char* av[] = {"ezmk", "--no-config", "version"};
    ezmk::config::load_runtime_config(3, av);
    const auto& rc = ezmk::config::runtime_config();
    REQUIRE(rc.loaded);
    REQUIRE(rc.global_config_file.empty());
    REQUIRE(rc.settings.build_dir == "build");
    ezmk::config::reset_runtime_config_for_test();
    fs::remove_all(root);
}

TEST_CASE("runtime config: --config replaces the user-level file",
          "[config][1.5.0-dev.1]") {
    auto root = make_runtime_cfg_root("explicit");
    auto udir = root / "user";
    auto explicit_file = root / "explicit.toml";
    write_runtime_cfg(udir, "[settings]\nbuild_dir = \"user\"\n");
    std::ofstream(explicit_file) << "[settings]\nbuild_dir = \"explicit\"\n";
    EnvScope u("EZMK_USER_CONFIG_DIR", udir.string());
    ezmk::config::reset_runtime_config_for_test();
    std::string p = explicit_file.string();
    const char* av[] = {"ezmk", "--config", p.c_str(), "version"};
    ezmk::config::load_runtime_config(4, av);
    const auto& rc = ezmk::config::runtime_config();
    REQUIRE(rc.settings.build_dir == "explicit");
    REQUIRE(rc.user_config_file == explicit_file);
    ezmk::config::reset_runtime_config_for_test();
    fs::remove_all(root);
}

TEST_CASE("runtime config: --config and --no-config conflict",
          "[config][1.5.0-dev.1]") {
    ezmk::config::reset_runtime_config_for_test();
    const char* av[] = {"ezmk", "--config", "x.toml", "--no-config", "version"};
    REQUIRE_THROWS_AS(ezmk::config::load_runtime_config(5, av),
                      std::runtime_error);
    ezmk::config::reset_runtime_config_for_test();
}

TEST_CASE("runtime config: absolute settings.build_dir is rejected",
          "[config][1.5.0-pre.1]") {
    auto root = make_runtime_cfg_root("absbuild");
    auto udir = root / "user";
    write_runtime_cfg(udir, "[settings]\nbuild_dir = \"" +
                                 fs::temp_directory_path().generic_string() +
                                 "/ezmk-shared\"\n");
    EnvScope u("EZMK_USER_CONFIG_DIR", udir.string());
    ezmk::config::reset_runtime_config_for_test();
    const char* av[] = {"ezmk", "version"};
    REQUIRE_THROWS_AS(ezmk::config::load_runtime_config(2, av),
                      std::runtime_error);
    ezmk::config::reset_runtime_config_for_test();
    fs::remove_all(root);
}

TEST_CASE("runtime config: pack_format is case-insensitive and normalizes tgz",
          "[config][1.5.0-pre.1]") {
    auto root = make_runtime_cfg_root("packfmt");
    auto udir = root / "user";
    EnvScope u("EZMK_USER_CONFIG_DIR", udir.string());

    write_runtime_cfg(udir, "[settings]\npack_format = \"ZIP\"\n");
    ezmk::config::reset_runtime_config_for_test();
    const char* av[] = {"ezmk", "version"};
    ezmk::config::load_runtime_config(2, av);
    REQUIRE(ezmk::config::runtime_config().settings.pack_format == "zip");

    write_runtime_cfg(udir, "[settings]\npack_format = \"TGZ\"\n");
    ezmk::config::reset_runtime_config_for_test();
    ezmk::config::load_runtime_config(2, av);
    REQUIRE(ezmk::config::runtime_config().settings.pack_format == "tar.gz");

    write_runtime_cfg(udir, "[settings]\npack_format = \"rar\"\n");
    ezmk::config::reset_runtime_config_for_test();
    REQUIRE_THROWS_AS(ezmk::config::load_runtime_config(2, av),
                      std::runtime_error);
    ezmk::config::reset_runtime_config_for_test();
    fs::remove_all(root);
}

TEST_CASE("runtime config: empty base_dir values are treated as unset",
          "[config][1.5.0-pre.1]") {
    auto root = make_runtime_cfg_root("emptybase");
    auto udir = root / "user";
    write_runtime_cfg(udir, "[base_dir]\nlogs = \"\"\nexamples = \"\"\n");
    EnvScope u("EZMK_USER_CONFIG_DIR", udir.string());
    ezmk::config::reset_runtime_config_for_test();
    const char* av[] = {"ezmk", "version"};
    ezmk::config::load_runtime_config(2, av);
    const auto& rc = ezmk::config::runtime_config();
    REQUIRE_FALSE(rc.user_dirs.logs.has_value());
    REQUIRE_FALSE(rc.user_dirs.examples.has_value());
    ezmk::config::reset_runtime_config_for_test();
    fs::remove_all(root);
}

TEST_CASE("config: project.build_dir must be a string",
          "[config][1.5.0-pre.1]") {
    auto root = make_runtime_cfg_root("projbuildbad");
    fs::create_directories(root);
    auto toml = root / "ezmk.toml";
    std::ofstream(toml)
        << "[project]\nname = \"p\"\nversion = \"0.1.0\"\n"
        << "build_dir = 123\n";
    REQUIRE_THROWS_AS(ezmk::config::parse_config(toml), std::runtime_error);
    fs::remove_all(root);
}

TEST_CASE("runtime config: unknown keys and bad types are rejected",
          "[config][1.5.0-dev.1]") {
    auto root = make_runtime_cfg_root("bad");
    auto udir = root / "user";
    EnvScope u("EZMK_USER_CONFIG_DIR", udir.string());

    SECTION("unknown settings key") {
        write_runtime_cfg(udir, "[settings]\nnope = 1\n");
        ezmk::config::reset_runtime_config_for_test();
        const char* av[] = {"ezmk", "version"};
        REQUIRE_THROWS_AS(ezmk::config::load_runtime_config(2, av),
                          std::runtime_error);
    }
    SECTION("wrong scalar type") {
        write_runtime_cfg(udir, "[settings]\ndefault_jobs = \"four\"\n");
        ezmk::config::reset_runtime_config_for_test();
        const char* av[] = {"ezmk", "version"};
        REQUIRE_THROWS_AS(ezmk::config::load_runtime_config(2, av),
                          std::runtime_error);
    }
    SECTION("invalid enum") {
        write_runtime_cfg(udir, "[settings]\ncolor_mode = \"rainbow\"\n");
        ezmk::config::reset_runtime_config_for_test();
        const char* av[] = {"ezmk", "version"};
        REQUIRE_THROWS_AS(ezmk::config::load_runtime_config(2, av),
                          std::runtime_error);
    }
    SECTION("unknown top-level key") {
        write_runtime_cfg(udir, "nope = 1\n");
        ezmk::config::reset_runtime_config_for_test();
        const char* av[] = {"ezmk", "version"};
        REQUIRE_THROWS_AS(ezmk::config::load_runtime_config(2, av),
                          std::runtime_error);
    }
    ezmk::config::reset_runtime_config_for_test();
    fs::remove_all(root);
}

TEST_CASE("runtime config: initial_commit accepts bool or string",
          "[config][1.5.0-dev.1]") {
    auto root = make_runtime_cfg_root("commit");
    auto udir = root / "user";
    EnvScope u("EZMK_USER_CONFIG_DIR", udir.string());

    SECTION("true") {
        write_runtime_cfg(udir, "[settings]\ninitial_commit = true\n");
        ezmk::config::reset_runtime_config_for_test();
        const char* av[] = {"ezmk", "version"};
        ezmk::config::load_runtime_config(2, av);
        const auto& rc = ezmk::config::runtime_config();
        REQUIRE(rc.settings.initial_commit_enabled);
        REQUIRE(rc.settings.initial_commit_message.empty());
    }
    SECTION("string message") {
        write_runtime_cfg(udir,
                          "[settings]\ninitial_commit = \"chore: init\"\n");
        ezmk::config::reset_runtime_config_for_test();
        const char* av[] = {"ezmk", "version"};
        ezmk::config::load_runtime_config(2, av);
        const auto& rc = ezmk::config::runtime_config();
        REQUIRE(rc.settings.initial_commit_enabled);
        REQUIRE(rc.settings.initial_commit_message == "chore: init");
    }
    ezmk::config::reset_runtime_config_for_test();
    fs::remove_all(root);
}

TEST_CASE("runtime config: gen_agent_skills accepts bool or string",
          "[config][1.5.0-dev.8]") {
    auto root = make_runtime_cfg_root("agentskills");
    auto udir = root / "user";
    EnvScope u("EZMK_USER_CONFIG_DIR", udir.string());

    auto load_user = [&](const std::string& text) {
        write_runtime_cfg(udir, text);
        ezmk::config::reset_runtime_config_for_test();
        const char* av[] = {"ezmk", "version"};
        ezmk::config::load_runtime_config(2, av);
        return ezmk::config::runtime_config().settings.gen_agent_skills;
    };

    SECTION("default is off") {
        REQUIRE(load_user("[settings]\n").empty());
    }
    SECTION("bool true enables all profiles") {
        REQUIRE(load_user("[settings]\ngen_agent_skills = true\n") ==
                "claude,copilot,agents");
    }
    SECTION("bool false disables") {
        REQUIRE(load_user("[settings]\ngen_agent_skills = false\n").empty());
    }
    SECTION("aliases and case are normalized") {
        REQUIRE(load_user("[settings]\ngen_agent_skills = "
                          "\"Claude-Code, GitHub, Codex\"\n") ==
                "claude,copilot,agents");
    }
    SECTION("comma list preserves canonical order") {
        REQUIRE(load_user("[settings]\ngen_agent_skills = "
                          "\"agents,claude\"\n") == "claude,agents");
    }
    SECTION("empty string disables") {
        REQUIRE(load_user("[settings]\ngen_agent_skills = \"\"\n").empty());
    }
    SECTION("unknown token fails") {
        write_runtime_cfg(udir,
            "[settings]\ngen_agent_skills = \"claude,unknown\"\n");
        ezmk::config::reset_runtime_config_for_test();
        const char* av[] = {"ezmk", "version"};
        REQUIRE_THROWS_AS(ezmk::config::load_runtime_config(2, av),
                          std::runtime_error);
    }
    SECTION("integer fails") {
        write_runtime_cfg(udir, "[settings]\ngen_agent_skills = 3\n");
        ezmk::config::reset_runtime_config_for_test();
        const char* av[] = {"ezmk", "version"};
        REQUIRE_THROWS_AS(ezmk::config::load_runtime_config(2, av),
                          std::runtime_error);
    }

    ezmk::config::reset_runtime_config_for_test();
    fs::remove_all(root);
}

TEST_CASE("runtime config: gen_agent_skills user overrides global",
          "[config][1.5.0-dev.8]") {
    auto root = make_runtime_cfg_root("agentskillsmerge");
    auto gdir = root / "global";
    auto udir = root / "user";
    write_runtime_cfg(gdir, "[settings]\ngen_agent_skills = true\n");
    write_runtime_cfg(udir,
        "[settings]\ngen_agent_skills = \"claude\"\n");
    EnvScope g("EZMK_GLOBAL_CONFIG_DIR", gdir.string());
    EnvScope u("EZMK_USER_CONFIG_DIR", udir.string());
    ezmk::config::reset_runtime_config_for_test();
    const char* av[] = {"ezmk", "version"};
    ezmk::config::load_runtime_config(2, av);
    REQUIRE(ezmk::config::runtime_config().settings.gen_agent_skills ==
            "claude");
    ezmk::config::reset_runtime_config_for_test();
    fs::remove_all(root);
}

TEST_CASE("runtime config: compiler/linker output enums",
          "[config][1.5.0-dev.9]") {
    auto root = make_runtime_cfg_root("outputpolicy");
    auto udir = root / "user";
    EnvScope u("EZMK_USER_CONFIG_DIR", udir.string());

    auto load = [&](const std::string& text) {
        write_runtime_cfg(udir, text);
        ezmk::config::reset_runtime_config_for_test();
        const char* av[] = {"ezmk", "version"};
        ezmk::config::load_runtime_config(2, av);
        return &ezmk::config::runtime_config().settings;
    };

    SECTION("defaults are error") {
        const auto* st = load("[settings]\n");
        REQUIRE(st->compiler_output == "error");
        REQUIRE(st->linker_output == "error");
    }
    SECTION("values are independent") {
        const auto* st = load(
            "[settings]\ncompiler_output = \"always\"\n"
            "linker_output = \"warning\"\n");
        REQUIRE(st->compiler_output == "always");
        REQUIRE(st->linker_output == "warning");
    }
    SECTION("invalid compiler_output") {
        write_runtime_cfg(udir,
            "[settings]\ncompiler_output = \"sometimes\"\n");
        ezmk::config::reset_runtime_config_for_test();
        const char* av[] = {"ezmk", "version"};
        REQUIRE_THROWS_AS(ezmk::config::load_runtime_config(2, av),
                          std::runtime_error);
    }
    SECTION("invalid linker_output") {
        write_runtime_cfg(udir,
            "[settings]\nlinker_output = \"sometimes\"\n");
        ezmk::config::reset_runtime_config_for_test();
        const char* av[] = {"ezmk", "version"};
        REQUIRE_THROWS_AS(ezmk::config::load_runtime_config(2, av),
                          std::runtime_error);
    }

    ezmk::config::reset_runtime_config_for_test();
    fs::remove_all(root);
}

TEST_CASE("runtime config: dev10 tool/cache/network/install keys",
          "[config][1.5.0-dev.10]") {
    auto root = make_runtime_cfg_root("dev10cfg");
    auto udir = root / "user";
    EnvScope u("EZMK_USER_CONFIG_DIR", udir.string());

    auto load = [&](const std::string& text) {
        write_runtime_cfg(udir, text);
        ezmk::config::reset_runtime_config_for_test();
        const char* av[] = {"ezmk", "version"};
        ezmk::config::load_runtime_config(2, av);
        return &ezmk::config::runtime_config().settings;
    };

    SECTION("defaults") {
        const auto* st = load("[settings]\n");
        REQUIRE(st->cxx.empty());
        REQUIRE(st->cc.empty());
        REQUIRE(st->linker.empty());
        REQUIRE(st->use_cache);
        REQUIRE(st->network_timeout == 0);
        REQUIRE(st->retries == 0);
        REQUIRE(st->proxy.empty());
        REQUIRE(st->install_prefix.empty());
    }
    SECTION("all values") {
        const auto* st = load(
            "[settings]\n"
            "cxx = \"/opt/cxx\"\ncc = \"/opt/cc\"\n"
            "linker = \"/opt/ld\"\nuse_cache = false\n"
            "network_timeout = 45\nretries = 2\n"
            "proxy = \"https://proxy.example:8080\"\n"
            "install_prefix = \"~/opt\"\n");
        REQUIRE(st->cxx == "/opt/cxx");
        REQUIRE(st->cc == "/opt/cc");
        REQUIRE(st->linker == "/opt/ld");
        REQUIRE_FALSE(st->use_cache);
        REQUIRE(st->network_timeout == 45);
        REQUIRE(st->retries == 2);
        REQUIRE(st->proxy == "https://proxy.example:8080");
        REQUIRE(st->install_prefix == "~/opt");
    }
    SECTION("timeout out of range") {
        write_runtime_cfg(udir,
            "[settings]\nnetwork_timeout = 3601\n");
        ezmk::config::reset_runtime_config_for_test();
        const char* av[] = {"ezmk", "version"};
        REQUIRE_THROWS_AS(ezmk::config::load_runtime_config(2, av),
                          std::runtime_error);
    }
    SECTION("retries out of range") {
        write_runtime_cfg(udir, "[settings]\nretries = 11\n");
        ezmk::config::reset_runtime_config_for_test();
        const char* av[] = {"ezmk", "version"};
        REQUIRE_THROWS_AS(ezmk::config::load_runtime_config(2, av),
                          std::runtime_error);
    }
    SECTION("bad proxy scheme") {
        write_runtime_cfg(udir,
            "[settings]\nproxy = \"socks5://host:1080\"\n");
        ezmk::config::reset_runtime_config_for_test();
        const char* av[] = {"ezmk", "version"};
        REQUIRE_THROWS_AS(ezmk::config::load_runtime_config(2, av),
                          std::runtime_error);
    }

    ezmk::config::reset_runtime_config_for_test();
    fs::remove_all(root);
}

// ===================================================================
// 1.5.0-dev.2: path and tool resolution
// ===================================================================

TEST_CASE("runtime config: base_dir resolves relative paths and ~",
          "[config][1.5.0-dev.2]") {
    auto root = make_runtime_cfg_root("basedir");
    auto gdir = root / "global";
    write_runtime_cfg(gdir, R"(
[base_dir]
installed_packages = "rel/pkg"
repo_cache = "~/repo-cache"
)");
    EnvScope g("EZMK_GLOBAL_CONFIG_DIR", gdir.string());
    ezmk::config::reset_runtime_config_for_test();
    const char* av[] = {"ezmk", "version"};
    ezmk::config::load_runtime_config(2, av);
    const auto& rc = ezmk::config::runtime_config();
    REQUIRE(rc.global_dirs.installed_packages.has_value());
    REQUIRE(*rc.global_dirs.installed_packages ==
            (gdir / "rel/pkg").lexically_normal());
    REQUIRE(rc.global_dirs.repo_cache.has_value());
    REQUIRE(*rc.global_dirs.repo_cache ==
            (ezmk::common::get_home_dir() / "repo-cache").lexically_normal());
    ezmk::config::reset_runtime_config_for_test();
    fs::remove_all(root);
}

TEST_CASE("effective_build_dir: project > global > default",
          "[config][1.5.0-dev.2]") {
    auto root = make_runtime_cfg_root("builddir");
    auto gdir = root / "global";
    write_runtime_cfg(gdir, "[settings]\nbuild_dir = \"out\"\n");
    EnvScope g("EZMK_GLOBAL_CONFIG_DIR", gdir.string());
    ezmk::config::reset_runtime_config_for_test();
    const char* av[] = {"ezmk", "version"};
    ezmk::config::load_runtime_config(2, av);

    ezmk::config::EzConfig cfg;
    auto proj = root / "proj";
    REQUIRE(ezmk::config::effective_build_dir(cfg, proj) ==
            (proj / "out").lexically_normal());
    cfg.project.build_dir = "build2";
    REQUIRE(ezmk::config::effective_build_dir(cfg, proj) ==
            (proj / "build2").lexically_normal());
    cfg.project.build_dir = (root / "abs_build").string();
    REQUIRE(ezmk::config::effective_build_dir(cfg, proj) ==
            (root / "abs_build").lexically_normal());

    ezmk::config::reset_runtime_config_for_test();
    fs::remove_all(root);
}

TEST_CASE("effective_build_dir_for: reads [project].build_dir",
          "[config][1.5.0-dev.2]") {
    auto root = make_runtime_cfg_root("builddirfor");
    auto proj = root / "proj";
    fs::create_directories(proj);
    std::ofstream(proj / "ezmk.toml")
        << "[project]\nname = \"p\"\nversion = \"0.1.0\"\n"
           "build_dir = \"custom\"\n";
    ezmk::config::reset_runtime_config_for_test();
    REQUIRE(ezmk::config::effective_build_dir_for(proj) ==
            (proj / "custom").lexically_normal());
    ezmk::config::reset_runtime_config_for_test();
    fs::remove_all(root);
}

TEST_CASE("effective_examples/logs: user overrides global",
          "[config][1.5.0-dev.2]") {
    auto root = make_runtime_cfg_root("exlog");
    auto gdir = root / "global";
    auto udir = root / "user";
    std::string g_examples = (root / "g/examples").generic_string();
    std::string g_logs = (root / "g/logs").generic_string();
    std::string u_examples = (root / "u/examples").generic_string();
    write_runtime_cfg(gdir, "[base_dir]\nexamples = \"" + g_examples +
                                "\"\nlogs = \"" + g_logs + "\"\n");
    write_runtime_cfg(udir, "[base_dir]\nexamples = \"" + u_examples + "\"\n");
    EnvScope g("EZMK_GLOBAL_CONFIG_DIR", gdir.string());
    EnvScope u("EZMK_USER_CONFIG_DIR", udir.string());
    ezmk::config::reset_runtime_config_for_test();
    const char* av[] = {"ezmk", "version"};
    ezmk::config::load_runtime_config(2, av);

    REQUIRE(ezmk::config::effective_examples().has_value());
    REQUIRE(*ezmk::config::effective_examples() ==
            (root / "u/examples").lexically_normal());
    REQUIRE(ezmk::config::effective_logs().has_value());
    REQUIRE(*ezmk::config::effective_logs() ==
            (root / "g/logs").lexically_normal());

    ezmk::config::reset_runtime_config_for_test();
    fs::remove_all(root);
}

TEST_CASE("runtime config: package and repo dirs honor [base_dir]",
          "[config][1.5.0-dev.2]") {
    auto root = make_runtime_cfg_root("pkgrepo");
    auto gdir = root / "global";
    auto udir = root / "user";
    std::string g_pkgs = (root / "g/pkgs").generic_string();
    std::string g_repos = (root / "g/repos").generic_string();
    std::string u_pkgs = (root / "u/pkgs").generic_string();
    std::string u_repos = (root / "u/repos").generic_string();
    write_runtime_cfg(gdir, "[base_dir]\ninstalled_packages = \"" + g_pkgs +
                                "\"\nrepo_cache = \"" + g_repos + "\"\n");
    write_runtime_cfg(udir, "[base_dir]\ninstalled_packages = \"" + u_pkgs +
                                "\"\nrepo_cache = \"" + u_repos + "\"\n");
    EnvScope g("EZMK_GLOBAL_CONFIG_DIR", gdir.string());
    EnvScope u("EZMK_USER_CONFIG_DIR", udir.string());
    ezmk::config::reset_runtime_config_for_test();
    const char* av[] = {"ezmk", "version"};
    ezmk::config::load_runtime_config(2, av);

    using ezmk::common::cli::Scope;
    REQUIRE(ezmk::pkg::pkg_install_dir(Scope::Global) ==
            (root / "g/pkgs").lexically_normal());
    REQUIRE(ezmk::pkg::pkg_install_dir(Scope::User) ==
            (root / "u/pkgs").lexically_normal());
    REQUIRE(ezmk::repo::repo_list_path(Scope::Global).parent_path() ==
            (root / "g/repos").lexically_normal());
    REQUIRE(ezmk::repo::repo_list_path(Scope::User).parent_path() ==
            (root / "u/repos").lexically_normal());

    ezmk::config::reset_runtime_config_for_test();
    fs::remove_all(root);
}

TEST_CASE("runtime config: git_path and editor are honored",
          "[config][1.5.0-dev.2]") {
    auto root = make_runtime_cfg_root("tools");
    auto udir = root / "user";
    write_runtime_cfg(udir, R"(
[settings]
git_path = "C:/tools/git.exe"
editor = "my-editor"
)");
    EnvScope u("EZMK_USER_CONFIG_DIR", udir.string());
    ezmk::config::reset_runtime_config_for_test();
    const char* av[] = {"ezmk", "version"};
    ezmk::config::load_runtime_config(2, av);

    REQUIRE(ezmk::common::git_executable() == "C:/tools/git.exe");

    EnvScope e("EDITOR", "");
    EnvScope v("VISUAL", "");
    REQUIRE(ezmk::common::find_editor() == "my-editor");

    ezmk::config::reset_runtime_config_for_test();
    fs::remove_all(root);
}

// ===================================================================
// 1.5.0-dev.3: project-new defaults and --lang
// ===================================================================

TEST_CASE("runtime config: --lang override is recorded",
          "[config][1.5.0-dev.3]") {
    ezmk::config::reset_runtime_config_for_test();
    const char* av[] = {"ezmk", "--lang", "zh", "version"};
    ezmk::config::load_runtime_config(4, av);
    REQUIRE(ezmk::config::runtime_config().language_override == "zh");

    ezmk::config::reset_runtime_config_for_test();
    const char* av2[] = {"ezmk", "--lang=ja", "version"};
    ezmk::config::load_runtime_config(3, av2);
    REQUIRE(ezmk::config::runtime_config().language_override == "ja");
    ezmk::config::reset_runtime_config_for_test();
}

TEST_CASE("runtime config: project-new defaults validate",
          "[config][1.5.0-dev.3]") {
    auto root = make_runtime_cfg_root("newdefaults");
    EnvScope u("EZMK_USER_CONFIG_DIR", root.string());

    SECTION("empty version") {
        write_runtime_cfg(root, "[settings]\ndefault_project_version = \"\"\n");
        ezmk::config::reset_runtime_config_for_test();
        const char* av[] = {"ezmk", "version"};
        REQUIRE_THROWS_AS(ezmk::config::load_runtime_config(2, av),
                          std::runtime_error);
    }
    SECTION("unknown language") {
        write_runtime_cfg(root, "[settings]\ndefault_language = \"not-a-language\"\n");
        ezmk::config::reset_runtime_config_for_test();
        const char* av[] = {"ezmk", "version"};
        REQUIRE_THROWS_AS(ezmk::config::load_runtime_config(2, av),
                          std::runtime_error);
    }
    SECTION("unknown color theme") {
        write_runtime_cfg(root, "[settings]\ncolor_theme = \"neon\"\n");
        ezmk::config::reset_runtime_config_for_test();
        const char* av[] = {"ezmk", "version"};
        REQUIRE_THROWS_AS(ezmk::config::load_runtime_config(2, av),
                          std::runtime_error);
    }
    ezmk::config::reset_runtime_config_for_test();
    fs::remove_all(root);
}

TEST_CASE("write_default_config: [settings] project-new defaults",
          "[config][1.5.0-dev.3]") {
    auto root = make_runtime_cfg_root("newcfg");
    auto cfg = root / "user.toml";
    std::ofstream(cfg) << "[settings]\n"
                          "default_project_version = \"1.2.3\"\n"
                          "default_language = \"C++20\"\n"
                          "default_compile_flags = [\"-O2\", \"-DFOO\"]\n";
    std::string p = cfg.string();
    const char* av[] = {"ezmk", "--config", p.c_str(), "version"};
    ezmk::config::reset_runtime_config_for_test();
    ezmk::config::load_runtime_config(4, av);

    auto out = root / "out.toml";
    ezmk::config::write_default_config(out, "p", "executable");
    auto content = ezmk::common::file_read(out);
    REQUIRE(content.find("version = \"1.2.3\"") != std::string::npos);
    REQUIRE(content.find("language = \"C++20\"") != std::string::npos);
    REQUIRE(content.find("flags = [\"-O2\", \"-DFOO\"]") != std::string::npos);

    ezmk::config::reset_runtime_config_for_test();
    fs::remove_all(root);
}

// ===================================================================
// 1.5.0-dev.4: log_level filtering + file logging
// ===================================================================
namespace {
struct CerrCapture {
    std::ostringstream ss;
    std::streambuf* old;
    CerrCapture() : old(std::cerr.rdbuf(ss.rdbuf())) {}
    ~CerrCapture() { std::cerr.rdbuf(old); }
    std::string str() const { return ss.str(); }
};
} // namespace

TEST_CASE("logging: log_level filters stderr", "[config][1.5.0-dev.4]") {
    auto root = make_runtime_cfg_root("logfilter");
    write_runtime_cfg(root, "[settings]\nlog_level = \"warn\"\n");
    EnvScope u("EZMK_USER_CONFIG_DIR", root.string());
    ezmk::config::reset_runtime_config_for_test();
    ezmk::common::reset_log_file_for_test();
    const char* av[] = {"ezmk", "version"};
    ezmk::config::load_runtime_config(2, av);

    std::string text;
    {
        CerrCapture cap;
        ezmk::common::info("hidden-info");
        ezmk::common::warn("shown-warn");
        ezmk::common::error("shown-error");
        text = cap.str();
    }
    REQUIRE(text.find("hidden-info") == std::string::npos);
    REQUIRE(text.find("shown-warn") != std::string::npos);
    REQUIRE(text.find("shown-error") != std::string::npos);

    ezmk::config::reset_runtime_config_for_test();
    ezmk::common::reset_log_file_for_test();
    fs::remove_all(root);
}

TEST_CASE("logging: off keeps only fatal; info_line stays visible",
          "[config][1.5.0-dev.4]") {
    auto root = make_runtime_cfg_root("logoff");
    write_runtime_cfg(root, "[settings]\nlog_level = \"off\"\n");
    EnvScope u("EZMK_USER_CONFIG_DIR", root.string());
    ezmk::config::reset_runtime_config_for_test();
    ezmk::common::reset_log_file_for_test();
    const char* av[] = {"ezmk", "version"};
    ezmk::config::load_runtime_config(2, av);

    std::string text;
    {
        CerrCapture cap;
        ezmk::common::info("hidden-info");
        ezmk::common::warn("hidden-warn");
        ezmk::common::error("hidden-error");
        ezmk::common::info_line("data-line");
        REQUIRE_THROWS_AS(ezmk::common::fatal("boom-fatal"), ezmk::defines::fatal_error);
        text = cap.str();
    }
    REQUIRE(text.find("hidden-info") == std::string::npos);
    REQUIRE(text.find("hidden-warn") == std::string::npos);
    REQUIRE(text.find("hidden-error") == std::string::npos);
    REQUIRE(text.find("data-line") != std::string::npos);
    REQUIRE(text.find("boom-fatal") != std::string::npos);

    ezmk::config::reset_runtime_config_for_test();
    ezmk::common::reset_log_file_for_test();
    fs::remove_all(root);
}

TEST_CASE("logging: file log appends to ezmk.log",
          "[config][1.5.0-dev.4]") {
    auto root = make_runtime_cfg_root("logfile");
    auto logs = root / "logs";
    std::string cfg = "[settings]\nlog_level = \"info\"\n"
                      "[base_dir]\nlogs = \"" +
                      logs.generic_string() + "\"\n";
    write_runtime_cfg(root, cfg);
    EnvScope u("EZMK_USER_CONFIG_DIR", root.string());
    ezmk::config::reset_runtime_config_for_test();
    ezmk::common::reset_log_file_for_test();
    const char* av[] = {"ezmk", "version"};
    ezmk::config::load_runtime_config(2, av);

    {
        CerrCapture cap;
        ezmk::common::info("file-info-line");
        ezmk::common::warn("file-warn-line");
    }
    auto file = logs / "ezmk.log";
    REQUIRE(fs::exists(file));
    auto content = ezmk::common::file_read(file);
    REQUIRE(content.find("file-info-line") != std::string::npos);
    REQUIRE(content.find("[INFO]") != std::string::npos);
    REQUIRE(content.find("file-warn-line") != std::string::npos);
    REQUIRE(content.find("[WARN]") != std::string::npos);

    // Re-open in append mode: old lines must survive.
    ezmk::common::reset_log_file_for_test();
    { CerrCapture cap; ezmk::common::info("file-second-line"); }
    auto content2 = ezmk::common::file_read(file);
    REQUIRE(content2.find("file-info-line") != std::string::npos);
    REQUIRE(content2.find("file-second-line") != std::string::npos);

    ezmk::config::reset_runtime_config_for_test();
    ezmk::common::reset_log_file_for_test();
    fs::remove_all(root);
}

TEST_CASE("logging: unwritable log dir degrades to stderr",
          "[config][1.5.0-dev.4]") {
    auto root = make_runtime_cfg_root("logfail");
    auto blocker = root / "blocker";
    std::ofstream(blocker) << "x";
    auto logs = blocker / "sub";
    std::string cfg = "[settings]\nlog_level = \"info\"\n"
                      "[base_dir]\nlogs = \"" +
                      logs.generic_string() + "\"\n";
    write_runtime_cfg(root, cfg);
    EnvScope u("EZMK_USER_CONFIG_DIR", root.string());
    ezmk::config::reset_runtime_config_for_test();
    ezmk::common::reset_log_file_for_test();
    const char* av[] = {"ezmk", "version"};
    ezmk::config::load_runtime_config(2, av);

    std::string text;
    {
        CerrCapture cap;
        ezmk::common::warn("still-visible");
        text = cap.str();
    }
    REQUIRE(text.find("cannot create log directory") != std::string::npos);
    REQUIRE(text.find("still-visible") != std::string::npos);

    ezmk::config::reset_runtime_config_for_test();
    ezmk::common::reset_log_file_for_test();
    fs::remove_all(root);
}

TEST_CASE("logging: debug level shows debug lines",
          "[config][1.5.0-dev.4]") {
    auto root = make_runtime_cfg_root("logdebug");
    write_runtime_cfg(root, "[settings]\nlog_level = \"debug\"\n");
    EnvScope u("EZMK_USER_CONFIG_DIR", root.string());
    ezmk::config::reset_runtime_config_for_test();
    ezmk::common::reset_log_file_for_test();
    const char* av[] = {"ezmk", "version"};
    ezmk::config::load_runtime_config(2, av);

    std::string text;
    {
        CerrCapture cap;
        ezmk::common::debug("debug-line");
        text = cap.str();
    }
    REQUIRE(text.find("debug-line") != std::string::npos);

    ezmk::config::reset_runtime_config_for_test();
    ezmk::common::reset_log_file_for_test();
    fs::remove_all(root);
}

// ===================================================================
// 1.5.0-dev.5: runtime defaults
// ===================================================================

TEST_CASE("config: dev.5 runtime defaults parse", "[config][1.5.0-dev.5]") {
    auto root = make_runtime_cfg_root("dev5cfg");
    auto toml = root / "ezmk.toml";
    std::ofstream(toml) << R"(
[project]
name = "p"
version = "0.1.0"
output_name = "pbin"

[compile]
jobs = 3

[test]
timeout = 0
report_dir = "reports"

[watch]
debounce_ms = 500
ignore = ["tmp", "logs"]

[pack]
format = "zip"
output_dir = "dist"
name = "bundle"
exclude = ["docs", ".md"]

[pkg]
auto_install = false
)";
    auto cfg = ezmk::config::parse_config(toml);
    REQUIRE(cfg.project.output_name == "pbin");
    REQUIRE(ezmk::config::project_output_name(cfg) == "pbin");
    REQUIRE(cfg.compile.jobs == 3);
    REQUIRE(cfg.test.timeout == 0);
    REQUIRE(cfg.test.report_dir == "reports");
    REQUIRE(cfg.watch.debounce_ms == 500);
    REQUIRE(cfg.watch.ignore.size() == 2);
    REQUIRE(cfg.watch.ignore[0] == "tmp");
    REQUIRE(cfg.watch.ignore[1] == "logs");
    REQUIRE(cfg.pack.format == "zip");
    REQUIRE(cfg.pack.output_dir == "dist");
    REQUIRE(cfg.pack.name == "bundle");
    REQUIRE(cfg.pack.exclude.size() == 2);
    REQUIRE(cfg.pack.exclude[0] == "docs");
    REQUIRE(cfg.pack.exclude[1] == ".md");
    REQUIRE(cfg.pkg.has_auto_install);
    REQUIRE_FALSE(cfg.pkg.auto_install);

    ezmk::config::EzConfig defaults;
    defaults.project.name = "plain";
    REQUIRE(ezmk::config::project_output_name(defaults) == "plain");

    fs::remove_all(root);
}

TEST_CASE("config: dev.5 bounds are validated", "[config][1.5.0-dev.5]") {
    auto root = make_runtime_cfg_root("dev5bad");
    auto toml = root / "ezmk.toml";

    auto expect_throw = [&](const std::string& body) {
        std::ofstream(toml) << "[project]\nname = \"p\"\nversion = \"0.1.0\"\n"
                            << body;
        REQUIRE_THROWS_AS(ezmk::config::parse_config(toml),
                          std::runtime_error);
    };
    expect_throw("[compile]\njobs = 1025\n");
    expect_throw("[test]\ntimeout = -1\n");
    expect_throw("[watch]\ndebounce_ms = 10\n");
    expect_throw("[pack]\nformat = \"7z\"\n");

    fs::remove_all(root);
}

// ===================================================================
// 1.5.0-dev.6: review fixes (R-02 / R-05 / R-06 / R-07 / R-08 / R-11)
// ===================================================================

TEST_CASE("runtime config: explicit --config missing is fatal",
          "[config][1.5.0-dev.6]") {
    ezmk::config::reset_runtime_config_for_test();
    auto missing = fs::temp_directory_path() / "ezmk_review_missing.toml";
    fs::remove(missing);
    std::string p = missing.string();
    const char* av[] = {"ezmk", "--config", p.c_str(), "version"};
    REQUIRE_THROWS_AS(ezmk::config::load_runtime_config(4, av),
                      std::runtime_error);
    ezmk::config::reset_runtime_config_for_test();
}

TEST_CASE("config: output_name and pack.name must be safe basenames",
          "[config][1.5.0-dev.6]") {
    auto root = make_runtime_cfg_root("reviewbasename");
    auto toml = root / "ezmk.toml";
    auto expect_throw = [&](const std::string& body) {
        std::ofstream(toml) << "[project]\nname = \"p\"\nversion = \"0.1.0\"\n"
                            << body;
        REQUIRE_THROWS_AS(ezmk::config::parse_config(toml),
                          std::runtime_error);
    };
    expect_throw("output_name = \"../x\"\n");
    expect_throw("output_name = \"a/b\"\n");
    expect_throw("[pack]\nname = \"../x\"\n");
    expect_throw("[pack]\nname = \"a/b\"\n");
    fs::remove_all(root);
}

TEST_CASE("logging: debug config logs the loaded files",
          "[config][1.5.0-dev.6]") {
    auto root = make_runtime_cfg_root("reviewdebugload");
    auto logs = root / "logs";
    std::string cfg = "[settings]\nlog_level = \"debug\"\n"
                      "[base_dir]\nlogs = \"" +
                      logs.generic_string() + "\"\n";
    write_runtime_cfg(root, cfg);
    EnvScope g("EZMK_GLOBAL_CONFIG_DIR", (root / "no-global").string());
    EnvScope u("EZMK_USER_CONFIG_DIR", root.string());
    ezmk::config::reset_runtime_config_for_test();
    ezmk::common::reset_log_file_for_test();
    const char* av[] = {"ezmk", "version"};
    ezmk::config::load_runtime_config(2, av);

    auto file = logs / "ezmk.log";
    REQUIRE(fs::exists(file));
    auto content = ezmk::common::file_read(file);
    REQUIRE(content.find("loaded config") != std::string::npos);

    ezmk::config::reset_runtime_config_for_test();
    ezmk::common::reset_log_file_for_test();
    fs::remove_all(root);
}

TEST_CASE("logging: error_always ignores log_level=off",
          "[config][1.5.0-dev.6]") {
    auto root = make_runtime_cfg_root("reviewalways");
    write_runtime_cfg(root, "[settings]\nlog_level = \"off\"\n");
    EnvScope g("EZMK_GLOBAL_CONFIG_DIR", (root / "no-global").string());
    EnvScope u("EZMK_USER_CONFIG_DIR", root.string());
    ezmk::config::reset_runtime_config_for_test();
    ezmk::common::reset_log_file_for_test();
    const char* av[] = {"ezmk", "version"};
    ezmk::config::load_runtime_config(2, av);

    std::string text;
    {
        CerrCapture cap;
        ezmk::common::error_always("always-visible");
        text = cap.str();
    }
    REQUIRE(text.find("always-visible") != std::string::npos);

    ezmk::config::reset_runtime_config_for_test();
    ezmk::common::reset_log_file_for_test();
    fs::remove_all(root);
}

TEST_CASE("config: new keys reject wrong types",
          "[config][1.5.0-dev.6]") {
    auto root = make_runtime_cfg_root("reviewtypes");
    auto toml = root / "ezmk.toml";
    auto expect_throw = [&](const std::string& body) {
        std::ofstream(toml) << "[project]\nname = \"p\"\nversion = \"0.1.0\"\n"
                            << body;
        REQUIRE_THROWS_AS(ezmk::config::parse_config(toml),
                          std::runtime_error);
    };
    expect_throw("[compile]\njobs = \"x\"\n");
    expect_throw("[test]\ntimeout = \"x\"\n");
    expect_throw("[test]\nreport_dir = 1\n");
    expect_throw("[watch]\ndebounce_ms = \"x\"\n");
    expect_throw("[pack]\nformat = 1\n");
    expect_throw("[pack]\noutput_dir = 1\n");
    expect_throw("[pack]\nname = 1\n");
    fs::remove_all(root);
}

TEST_CASE("config: global defaults use the same bounds as project keys",
          "[config][1.5.0-dev.6]") {
    auto root = make_runtime_cfg_root("reviewbounds");
    auto toml = root / "config.toml";
    auto expect_throw = [&](const std::string& body) {
        std::ofstream(toml) << "[settings]\n" << body;
        EnvScope g("EZMK_GLOBAL_CONFIG_DIR", (root / "no-global").string());
        EnvScope u("EZMK_USER_CONFIG_DIR", root.string());
        ezmk::config::reset_runtime_config_for_test();
        const char* av[] = {"ezmk", "version"};
        REQUIRE_THROWS_AS(ezmk::config::load_runtime_config(2, av),
                          std::runtime_error);
    };
    expect_throw("default_jobs = 2048\n");
    expect_throw("watch_debounce_ms = 6000\n");
    expect_throw("watch_debounce_ms = 10\n");
    ezmk::config::reset_runtime_config_for_test();
    fs::remove_all(root);
}

TEST_CASE("pack: configured name never deletes an existing source dir",
          "[config][1.5.0-dev.6]") {
    auto root = make_runtime_cfg_root("reviewpackstage");
    fs::create_directories(root / "src");
    std::ofstream(root / "src" / "app.cpp") << "int f(){return 1;}\n";
    std::ofstream(root / "ezmk.toml")
        << "[project]\nname = \"p\"\ntype = \"static\"\n"
           "version = \"0.1.0\"\n[pack]\nname = \"src\"\n";
    auto cfg = ezmk::config::parse_config(root / "ezmk.toml");
    ezmk::common::cli::ProjectPackOptions opts;
    opts.output_dir = root.string();
    opts.output_explicit = true;
    ezmk::common::build::pack_project(cfg, opts, root);

    REQUIRE(fs::exists(root / "src" / "app.cpp"));
    REQUIRE(fs::exists(root / "src.tar.gz"));
    fs::remove_all(root);
}








// 1.5.0-dev.11: first-run default user config template
TEST_CASE("default user config template is generated once",
          "[config][1.5.0-dev.11]") {
    auto root = make_runtime_cfg_root("defaulttemplate");
    auto udir = root / "user";
    EnvScope u("EZMK_USER_CONFIG_DIR", udir.string());
    EnvScope g("EZMK_GLOBAL_CONFIG_DIR", (root / "global").string());
    fs::remove_all(udir);

    const fs::path file = ezmk::config::default_user_config_file();
    REQUIRE_FALSE(fs::exists(file));

    std::string err;
    REQUIRE(ezmk::config::generate_default_user_config(&err));
    REQUIRE(err.empty());
    REQUIRE(fs::exists(file));

    const std::string content = ezmk::common::file_read(file);
    REQUIRE(content.find("# EazyMake user configuration") != std::string::npos);
    REQUIRE(content.find("\ncxx =") == std::string::npos);
    REQUIRE(content.find("\n# cxx =") != std::string::npos);
    REQUIRE(content.find("[settings]") != std::string::npos);
    REQUIRE(content.find("[base_dir]") != std::string::npos);

    // Second call must not overwrite or fail.
    REQUIRE_FALSE(ezmk::config::generate_default_user_config(&err));

    ezmk::config::reset_runtime_config_for_test();
    const char* av[] = {"ezmk", "version"};
    ezmk::config::load_runtime_config(2, av);
    REQUIRE(ezmk::config::runtime_config().settings.use_cache);
    REQUIRE(ezmk::config::runtime_config().settings.network_timeout == 0);

    ezmk::config::reset_runtime_config_for_test();
    fs::remove_all(root);
}
