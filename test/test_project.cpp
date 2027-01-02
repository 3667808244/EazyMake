// Unit tests for project.cpp
#define CATCH_AMALGAMATED_CUSTOM_MAIN
#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>

#include "catch2.hpp"
#include "ezmk/common/util.hpp"
#include "ezmk/config/config.hpp"
#include "ezmk/project/project.hpp"

namespace fs = std::filesystem;
using namespace ezmk::project;
using namespace ezmk::config;
using namespace ezmk::common;

// create_project() always creates under fs::current_path() / name.
// We save/restore cwd around tests to isolate them.
struct CwdGuard {
		fs::path original;
		fs::path temp_dir;

		CwdGuard() : original(fs::current_path()) {
			temp_dir = fs::temp_directory_path() /
					   ("ezmk_prj_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
			fs::create_directories(temp_dir);
			fs::current_path(temp_dir);
		}
		~CwdGuard() {
			fs::current_path(original);
			std::error_code ec;
			fs::remove_all(temp_dir, ec);
		}
};

// ===================================================================
// create_project() — basic
// ===================================================================

TEST_CASE("create_project: executable type creates full structure", "[project]") {
	CwdGuard guard;

	REQUIRE_NOTHROW(create_project("exe_prj", "executable"));

	fs::path root = guard.temp_dir / "exe_prj";
	REQUIRE(file_exists(root));
	REQUIRE(file_exists(root / "src/main.cpp"));
	REQUIRE(file_exists(root / "ezmk.toml"));
	REQUIRE(file_exists(root / "README.md"));
	REQUIRE(file_exists(root / ".gitignore"));
	REQUIRE(file_exists(root / "include"));
	REQUIRE(file_exists(root / "src"));
	REQUIRE(file_exists(root / "build"));
	REQUIRE(file_exists(root / ".ezmk/pkg"));
	REQUIRE(file_exists(root / ".ezmk/temp"));
	REQUIRE(file_exists(root / ".ezmk/cache"));
}

TEST_CASE("create_project: sets correct name in ezmk.toml", "[project]") {
	CwdGuard guard;

	create_project("my_cool_app", "executable");

	auto cfg = parse_config(guard.temp_dir / "my_cool_app/ezmk.toml");
	REQUIRE(cfg.project.name == "my_cool_app");
	REQUIRE(cfg.project.type == "executable");
	REQUIRE(cfg.project.version == "0.1.0");
	REQUIRE(cfg.project.language == "C++17");
}

// 1.2.1: static/shared projects get a library skeleton (include/<name>.hpp +
// src/<name>.cpp) and NO main.cpp — a library never links one.
TEST_CASE("create_project: static type generates library skeleton", "[project][1.2.1]") {
	CwdGuard guard;

	create_project("static_lib", "static");

	auto cfg = parse_config(guard.temp_dir / "static_lib/ezmk.toml");
	REQUIRE(cfg.project.type == "static");
	REQUIRE(file_exists(guard.temp_dir / "static_lib/include/static_lib.hpp"));
	REQUIRE(file_exists(guard.temp_dir / "static_lib/src/static_lib.cpp"));
	REQUIRE_FALSE(file_exists(guard.temp_dir / "static_lib/src/main.cpp"));
}

TEST_CASE("create_project: shared type generates library skeleton", "[project][1.2.1]") {
	CwdGuard guard;

	create_project("shared_lib", "shared");

	auto cfg = parse_config(guard.temp_dir / "shared_lib/ezmk.toml");
	REQUIRE(cfg.project.type == "shared");
	REQUIRE(file_exists(guard.temp_dir / "shared_lib/include/shared_lib.hpp"));
	REQUIRE(file_exists(guard.temp_dir / "shared_lib/src/shared_lib.cpp"));
	REQUIRE_FALSE(file_exists(guard.temp_dir / "shared_lib/src/main.cpp"));
}

// 1.2.1: executable keeps the Hello world main.cpp and generates no headers.
TEST_CASE("create_project: executable has main.cpp and no header", "[project][1.2.1]") {
	CwdGuard guard;

	create_project("exe_only", "executable");

	REQUIRE(file_exists(guard.temp_dir / "exe_only/src/main.cpp"));
	REQUIRE_FALSE(file_exists(guard.temp_dir / "exe_only/include/exe_only.hpp"));
	REQUIRE(fs::is_empty(guard.temp_dir / "exe_only/include"));
}

// 1.2.1: utils projects generate no C++ code, only the utils/ directory.
TEST_CASE("create_project: utils type generates no C++ code", "[project][1.2.1]") {
	CwdGuard guard;

	create_project("utils_tool", "utils");

	REQUIRE(fs::is_directory(guard.temp_dir / "utils_tool/utils"));
	REQUIRE_FALSE(file_exists(guard.temp_dir / "utils_tool/src/main.cpp"));
	REQUIRE(fs::is_empty(guard.temp_dir / "utils_tool/src"));
	REQUIRE(fs::is_empty(guard.temp_dir / "utils_tool/include"));
}

// 1.2.1: '-' in the project name is sanitized in the C++ namespace but kept
// in file names.
TEST_CASE("create_project: dashed name keeps file names, sanitizes namespace", "[project][1.2.1]") {
	CwdGuard guard;

	create_project("my-lib", "static");

	fs::path root = guard.temp_dir / "my-lib";
	REQUIRE(file_exists(root / "include/my-lib.hpp"));
	REQUIRE(file_exists(root / "src/my-lib.cpp"));

	auto hpp = file_read(root / "include/my-lib.hpp");
	REQUIRE(hpp.find("namespace my_lib {") != std::string::npos);
	auto cpp = file_read(root / "src/my-lib.cpp");
	REQUIRE(cpp.find("#include \"my-lib.hpp\"") != std::string::npos);
	REQUIRE(cpp.find("namespace my_lib {") != std::string::npos);
}

// ===================================================================
// 1.2.1: library skeleton content
// ===================================================================

TEST_CASE("create_project: library header has pragma once + greeting", "[project][1.2.1]") {
	CwdGuard guard;

	create_project("skeleton", "static");

	auto hpp = file_read(guard.temp_dir / "skeleton/include/skeleton.hpp");
	REQUIRE(hpp.find("#pragma once") != std::string::npos);
	REQUIRE(hpp.find("namespace skeleton {") != std::string::npos);
	REQUIRE(hpp.find("const char* greeting();") != std::string::npos);
	REQUIRE(hpp.find("} // namespace skeleton") != std::string::npos);
}

TEST_CASE("create_project: library impl includes header + greeting impl", "[project][1.2.1]") {
	CwdGuard guard;

	create_project("skeleton", "shared");

	auto cpp = file_read(guard.temp_dir / "skeleton/src/skeleton.cpp");
	REQUIRE(cpp.find("#include \"skeleton.hpp\"") != std::string::npos);
	REQUIRE(cpp.find("namespace skeleton {") != std::string::npos);
	REQUIRE(cpp.find("const char* greeting()") != std::string::npos);
	REQUIRE(cpp.find("Hello from skeleton!") != std::string::npos);
}

// ===================================================================
// 1.2.1: sanitize_namespace()
// ===================================================================

TEST_CASE("sanitize_namespace: replaces - . and space with _", "[project][1.2.1]") {
	REQUIRE(sanitize_namespace("my-lib") == "my_lib");
	REQUIRE(sanitize_namespace("my.lib") == "my_lib");
	REQUIRE(sanitize_namespace("my lib") == "my_lib");
	REQUIRE(sanitize_namespace("my-lib.v2") == "my_lib_v2");
	REQUIRE(sanitize_namespace("plain_name") == "plain_name");
	REQUIRE(sanitize_namespace("a-b.c d") == "a_b_c_d");
}

// ===================================================================
// create_project() — main.cpp content
// ===================================================================

TEST_CASE("create_project: main.cpp has expected content", "[project]") {
	CwdGuard guard;

	create_project("main_test", "executable");

	auto content = file_read(guard.temp_dir / "main_test/src/main.cpp");
	REQUIRE_FALSE(content.empty());
	REQUIRE(content.find("main") != std::string::npos);
	REQUIRE(content.find("iostream") != std::string::npos);
	REQUIRE(content.find("Hello world!") != std::string::npos);
}

// ===================================================================
// create_project() — .gitignore
// ===================================================================

TEST_CASE("create_project: .gitignore created by default", "[project]") {
	CwdGuard guard;

	create_project("gi_default", "executable");

	auto gi = file_read(guard.temp_dir / "gi_default/.gitignore");
	REQUIRE(gi.find("build/") != std::string::npos);
	REQUIRE(gi.find(".ezmk/") != std::string::npos);
	REQUIRE(gi.find("*.o") != std::string::npos);
}

TEST_CASE("create_project: --disable-gitignore skips .gitignore", "[project]") {
	CwdGuard guard;

	create_project("gi_skip", "executable", false, true);

	REQUIRE_FALSE(file_exists(guard.temp_dir / "gi_skip/.gitignore"));
	// Other files still exist
	REQUIRE(file_exists(guard.temp_dir / "gi_skip/ezmk.toml"));
}

// ===================================================================
// create_project() — git init
// ===================================================================

TEST_CASE("create_project: --disable-git-init skips .git", "[project]") {
	CwdGuard guard;

	create_project("git_skip", "executable", true, false);

	REQUIRE_FALSE(file_exists(guard.temp_dir / "git_skip/.git"));
	// .gitignore is still created
	REQUIRE(file_exists(guard.temp_dir / "git_skip/.gitignore"));
}

TEST_CASE("create_project: both disable flags", "[project]") {
	CwdGuard guard;

	create_project("no_both", "executable", true, true);

	REQUIRE_FALSE(file_exists(guard.temp_dir / "no_both/.gitignore"));
	REQUIRE_FALSE(file_exists(guard.temp_dir / "no_both/.git"));
	// Core files still created
	REQUIRE(file_exists(guard.temp_dir / "no_both/ezmk.toml"));
	REQUIRE(file_exists(guard.temp_dir / "no_both/src/main.cpp"));
	REQUIRE(file_exists(guard.temp_dir / "no_both/README.md"));
}

// ===================================================================
// create_project() — default config content
// ===================================================================

TEST_CASE("create_project: compile section defaults", "[project]") {
	CwdGuard guard;

	create_project("def_cfg", "executable");

	auto cfg = parse_config(guard.temp_dir / "def_cfg/ezmk.toml");
	// 1.2.0-dev.3: base flags are warnings-only; debug/release profiles + default_profile embedded
	REQUIRE(cfg.compile.flags.size() == 2);
	REQUIRE(cfg.compile.flags[0] == "-Wall");
	REQUIRE(cfg.compile.flags[1] == "-Wextra");
	REQUIRE(cfg.compile.default_profile == "debug");
	REQUIRE(cfg.compile_profiles.count("debug") == 1);
	REQUIRE(cfg.compile_profiles.count("release") == 1);
	REQUIRE(cfg.compile.include_dirs.size() == 1);
	REQUIRE(cfg.compile.include_dirs[0] == "include");
}

TEST_CASE("create_project: link section defaults are empty", "[project]") {
	CwdGuard guard;

	create_project("link_def", "executable");

	auto cfg = parse_config(guard.temp_dir / "link_def/ezmk.toml");
	REQUIRE(cfg.link.flags.empty());
	REQUIRE(cfg.link.link_dirs.empty());
	REQUIRE(cfg.link.targets.empty());
}

TEST_CASE("create_project: depends section defaults are empty", "[project]") {
	CwdGuard guard;

	create_project("dep_def", "executable");

	auto cfg = parse_config(guard.temp_dir / "dep_def/ezmk.toml");
	REQUIRE(cfg.depends.libs.empty());
}

TEST_CASE("create_project: README.md exists and is empty", "[project]") {
	CwdGuard guard;

	create_project("readme", "executable");

	auto content = file_read(guard.temp_dir / "readme/README.md");
	REQUIRE(content.empty());
}

// ===================================================================
// create_project() — error: directory already exists
// ===================================================================

TEST_CASE("create_project: existing directory throws", "[project]") {
	CwdGuard guard;

	fs::create_directories(guard.temp_dir / "exists_dir");

	REQUIRE_THROWS_AS(create_project("exists_dir", "executable"), ezmk::defines::FatalError);
}

TEST_CASE("create_project: agent skills distribution", "[project][1.5.0-dev.8]") {
	const fs::path repo = fs::current_path();
	CwdGuard guard;
	auto cfg_path = guard.temp_dir / "skills-config.toml";
	std::ofstream(cfg_path) << "[settings]\n"
							   "gen_agent_md = true\n"
							   "gen_agent_skills = \"claude,copilot,agents\"\n"
							   "auto_init_git = false\n";
	std::string p = cfg_path.string();
	const char *av[] = { "ezmk", "--config", p.c_str(), "version" };
	ezmk::config::reset_runtime_config_for_test();
	ezmk::config::load_runtime_config(4, av);

	create_project("skillprj", "executable", true, true);

	auto root = guard.temp_dir / "skillprj";
	const char *names[] = { "ezmk-user-build", "ezmk-user-config", "ezmk-user-pkg", "ezmk-user-test" };
	for (const char *name : names) {
		REQUIRE(fs::exists(root / ".claude" / "skills" / name / "SKILL.md"));
		REQUIRE(fs::exists(root / ".github" / "skills" / name / "SKILL.md"));
		REQUIRE(fs::exists(root / ".agents" / "skills" / name / "SKILL.md"));
		REQUIRE(file_read(root / ".agents" / "skills" / name / "SKILL.md") ==
				file_read(repo / ".agents" / "skills" / name / "SKILL.md"));
	}
	auto agents = file_read(root / "AGENTS.md");
	REQUIRE(agents.find("## Agent skills") != std::string::npos);
	REQUIRE(agents.find("ezmk-user-build") != std::string::npos);
	REQUIRE(agents.find("ezmk-user-test") != std::string::npos);
	REQUIRE(agents.find("How to compile") != std::string::npos);
	REQUIRE(agents.find("Generated under:") != std::string::npos);
	REQUIRE(agents.find(".claude/skills/") != std::string::npos);
	REQUIRE(agents.find(".github/skills/") != std::string::npos);
	REQUIRE(agents.find(".agents/skills/") != std::string::npos);

	ezmk::config::reset_runtime_config_for_test();
}

TEST_CASE("create_project: agent skills profile and AGENTS.md are independent", "[project][1.5.0-dev.8]") {
	CwdGuard guard;
	auto cfg_path = guard.temp_dir / "skills-claude.toml";
	std::ofstream(cfg_path) << "[settings]\n"
							   "gen_agent_md = false\n"
							   "gen_agent_skills = \"claude\"\n"
							   "auto_init_git = false\n";
	std::string p = cfg_path.string();
	const char *av[] = { "ezmk", "--config", p.c_str(), "version" };
	ezmk::config::reset_runtime_config_for_test();
	ezmk::config::load_runtime_config(4, av);

	create_project("skillprj2", "executable", true, true);

	auto root = guard.temp_dir / "skillprj2";
	REQUIRE(fs::exists(root / ".claude" / "skills" / "ezmk-user-build" / "SKILL.md"));
	REQUIRE_FALSE(fs::exists(root / ".github"));
	REQUIRE_FALSE(fs::exists(root / ".agents"));
	REQUIRE_FALSE(fs::exists(root / "AGENTS.md"));

	ezmk::config::reset_runtime_config_for_test();
}

TEST_CASE("create_project: [settings] defaults and toggles", "[project][1.5.0-dev.3]") {
	CwdGuard guard;
	auto cfg_path = guard.temp_dir / "test-config.toml";
	std::ofstream(cfg_path) << "[settings]\n"
							   "gen_readme = false\n"
							   "gen_gitignore = false\n"
							   "gen_agent_md = true\n"
							   "auto_init_git = false\n"
							   "default_project_type = \"static\"\n"
							   "default_project_version = \"2.0.0\"\n"
							   "default_language = \"C++20\"\n"
							   "default_compile_flags = [\"-O3\"]\n";
	std::string p = cfg_path.string();
	const char *av[] = { "ezmk", "--config", p.c_str(), "version" };
	ezmk::config::reset_runtime_config_for_test();
	ezmk::config::load_runtime_config(4, av);

	create_project("cfgprj", "", false, false);

	auto root = guard.temp_dir / "cfgprj";
	REQUIRE_FALSE(fs::exists(root / "README.md"));
	REQUIRE_FALSE(fs::exists(root / ".gitignore"));
	REQUIRE(fs::exists(root / "AGENTS.md"));
	auto toml = file_read(root / "ezmk.toml");
	REQUIRE(toml.find("type = \"static\"") != std::string::npos);
	REQUIRE(toml.find("version = \"2.0.0\"") != std::string::npos);
	REQUIRE(toml.find("language = \"C++20\"") != std::string::npos);
	REQUIRE(toml.find("flags = [\"-O3\"]") != std::string::npos);

	ezmk::config::reset_runtime_config_for_test();
}

// ===================================================================
// 1.99.0-dev.3: custom_files and new generated-by-default files
// ===================================================================
TEST_CASE("create_project: custom_files copies directory contents into the project root", "[project][1.99.0-dev.3]") {
	CwdGuard guard;
	auto tpl = guard.temp_dir / "tpl";
	fs::create_directories(tpl / "src" / "nested");
	fs::create_directories(tpl / "docs" / "empty");
	fs::create_directories(tpl / "config");
	REQUIRE(file_write(tpl / ".clang-format", "BasedOnStyle: LLVM\n"));
	REQUIRE(file_write(tpl / "docs" / "guide.md", "# Guide\n"));
	REQUIRE(file_write(tpl / "src" / "nested" / "helpers.cpp", "int helper() { return 42; }\n"));
	REQUIRE(file_write(tpl / "src" / "custom.txt", "custom in src\n"));
	REQUIRE(file_write(tpl / "config" / "app.ini", "key=value\n"));

	auto cfg_path = guard.temp_dir / "custom-config.toml";
	std::ofstream(cfg_path) << "[settings]\n"
							   "custom_files = \"tpl\"\n"
							   "auto_init_git = false\n";
	std::string p = cfg_path.string();
	const char *av[] = { "ezmk", "--config", p.c_str(), "version" };
	ezmk::config::reset_runtime_config_for_test();
	ezmk::config::load_runtime_config(4, av);

	REQUIRE_NOTHROW(create_project("customprj", "executable", true, true));

	auto root = guard.temp_dir / "customprj";
	// Contents land directly in the project root (not under a tpl/ subdir).
	REQUIRE_FALSE(fs::exists(root / "tpl"));
	REQUIRE(file_read(root / ".clang-format") == "BasedOnStyle: LLVM\n");
	REQUIRE(file_read(root / "docs" / "guide.md") == "# Guide\n");
	REQUIRE(file_read(root / "src" / "nested" / "helpers.cpp") == "int helper() { return 42; }\n");
	REQUIRE(file_read(root / "src" / "custom.txt") == "custom in src\n");
	REQUIRE(file_read(root / "config" / "app.ini") == "key=value\n");
	REQUIRE(fs::is_directory(root / "docs" / "empty"));
	// Built-in files remain untouched.
	REQUIRE(fs::exists(root / "src" / "main.cpp"));
	REQUIRE(parse_config(root / "ezmk.toml").project.name == "customprj");

	ezmk::config::reset_runtime_config_for_test();
}

TEST_CASE("create_project: custom_files conflicts with built-in files are rejected before writing", "[project][1.99.0-dev.3]") {
	CwdGuard guard;
	auto cfg_path = guard.temp_dir / "conflict-config.toml";
	std::ofstream(cfg_path) << "[settings]\n"
							   "custom_files = \"tpl\"\n"
							   "auto_init_git = false\n";
	std::string p = cfg_path.string();
	const char *av[] = { "ezmk", "--config", p.c_str(), "version" };
	ezmk::config::reset_runtime_config_for_test();
	ezmk::config::load_runtime_config(4, av);

	auto expect_rejected = [&](const std::string &name) {
		bool threw = false;
		try {
			create_project(name, "executable", true, true);
		} catch (const ezmk::defines::FatalError &e) {
			threw = true;
			REQUIRE(std::string(e.what()).find("custom_files") != std::string::npos);
		}
		REQUIRE(threw);
		// Validation happens before any directory or file is created.
		REQUIRE_FALSE(fs::exists(guard.temp_dir / name));
	};
	auto tpl = guard.temp_dir / "tpl";
	fs::create_directories(tpl);

	SECTION("file vs built-in ezmk.toml") {
		REQUIRE(file_write(tpl / "ezmk.toml", "custom = true\n"));
		expect_rejected("c_toml");
	}
	SECTION("file vs built-in src/main.cpp") {
		fs::create_directories(tpl / "src");
		REQUIRE(file_write(tpl / "src" / "main.cpp", "int main() { return 0; }\n"));
		expect_rejected("c_main");
	}
	SECTION("file vs built-in README.md") {
		REQUIRE(file_write(tpl / "README.md", "# custom\n"));
		expect_rejected("c_readme");
	}
	SECTION("file vs generated AGENTS.md") {
		REQUIRE(file_write(tpl / "AGENTS.md", "# custom\n"));
		expect_rejected("c_agents");
	}
	SECTION("file vs generated skill file") {
		fs::create_directories(tpl / ".claude" / "skills" / "ezmk-user-build");
		REQUIRE(file_write(tpl / ".claude" / "skills" / "ezmk-user-build" / "SKILL.md", "# custom\n"));
		expect_rejected("c_skill");
	}
	SECTION("directory vs built-in file") {
		fs::create_directories(tpl / "ezmk.toml");
		expect_rejected("c_dir_vs_file");
	}
	SECTION("file vs built-in directory") {
		REQUIRE(file_write(tpl / "src", "not a directory\n"));
		expect_rejected("c_file_vs_dir");
	}

	ezmk::config::reset_runtime_config_for_test();
}

TEST_CASE("create_project: custom_files path must exist and be a directory", "[project][1.99.0-dev.3]") {
	CwdGuard guard;
	auto load_cfg = [&](const std::string &value) {
		auto cfg_path = guard.temp_dir / "badpath-config.toml";
		std::ofstream(cfg_path) << "[settings]\n"
								<< "custom_files = \"" << value << "\"\n"
								<< "auto_init_git = false\n";
		std::string p = cfg_path.string();
		const char *av[] = { "ezmk", "--config", p.c_str(), "version" };
		ezmk::config::reset_runtime_config_for_test();
		ezmk::config::load_runtime_config(4, av);
	};
	auto expect_rejected = [&](const std::string &name, const std::string &msg) {
		bool threw = false;
		try {
			create_project(name, "executable", true, true);
		} catch (const ezmk::defines::FatalError &e) {
			threw = true;
			REQUIRE(std::string(e.what()).find(msg) != std::string::npos);
		}
		REQUIRE(threw);
		REQUIRE_FALSE(fs::exists(guard.temp_dir / name));
	};

	SECTION("missing directory") {
		load_cfg("no-such-tpl");
		expect_rejected("missingprj", "does not exist");
	}
	SECTION("path is a regular file") {
		REQUIRE(file_write(guard.temp_dir / "file-tpl", "x"));
		load_cfg("file-tpl");
		expect_rejected("fileprj", "is not a directory");
	}

	ezmk::config::reset_runtime_config_for_test();
}

TEST_CASE("create_project: dev3 defaults generate AGENTS.md and all agent skills", "[project][1.99.0-dev.3]") {
	CwdGuard guard;
	auto load_cfg = [&](const std::string &settings_extra) {
		auto cfg_path = guard.temp_dir / "defaults-config.toml";
		std::ofstream(cfg_path) << "[settings]\n"
								<< settings_extra
								<< "auto_init_git = false\n";
		std::string p = cfg_path.string();
		const char *av[] = { "ezmk", "--config", p.c_str(), "version" };
		ezmk::config::reset_runtime_config_for_test();
		ezmk::config::load_runtime_config(4, av);
	};
	const char *names[] = { "ezmk-user-build", "ezmk-user-config", "ezmk-user-pkg", "ezmk-user-test" };

	SECTION("unset settings use the new defaults") {
		load_cfg("");
		create_project("defaultsprj", "executable", true, true);
		auto root = guard.temp_dir / "defaultsprj";
		REQUIRE(fs::exists(root / "README.md"));
		REQUIRE(fs::exists(root / "AGENTS.md"));
		for (const char *name : names) {
			REQUIRE(fs::exists(root / ".claude" / "skills" / name / "SKILL.md"));
			REQUIRE(fs::exists(root / ".github" / "skills" / name / "SKILL.md"));
			REQUIRE(fs::exists(root / ".agents" / "skills" / name / "SKILL.md"));
		}
	}
	SECTION("explicit false and empty string disable generation") {
		load_cfg("gen_agent_md = false\ngen_agent_skills = \"\"\n");
		create_project("offprj", "executable", true, true);
		auto root = guard.temp_dir / "offprj";
		REQUIRE_FALSE(fs::exists(root / "AGENTS.md"));
		REQUIRE_FALSE(fs::exists(root / ".claude"));
		REQUIRE_FALSE(fs::exists(root / ".github"));
		REQUIRE_FALSE(fs::exists(root / ".agents"));
	}
	SECTION("explicit bool true keeps all profiles") {
		load_cfg("gen_agent_skills = true\n");
		create_project("boolprj", "executable", true, true);
		auto root = guard.temp_dir / "boolprj";
		REQUIRE(fs::exists(root / ".claude" / "skills" / "ezmk-user-build" / "SKILL.md"));
		REQUIRE(fs::exists(root / ".agents" / "skills" / "ezmk-user-test" / "SKILL.md"));
	}

	ezmk::config::reset_runtime_config_for_test();
}
