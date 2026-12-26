// Unit tests for cli.cpp (argument parsing)
#define CATCH_AMALGAMATED_CUSTOM_MAIN
#include "catch2.hpp"
#include "ezmk/common/cli/cli.hpp"
#include "ezmk/common/i18n/i18n.hpp"
#include "ezmk/config/config.hpp"
#include "ezmk/common/util.hpp"

#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

using namespace ezmk::common::cli;

// ===================================================================
// Helper: build argv from strings
// ===================================================================

struct TestArgs {
    std::vector<std::string> strings;
    std::vector<char*> argv;

    explicit TestArgs(std::initializer_list<std::string> args) {
        // argv[0] is always the program name
        strings.push_back("ezmk");
        for (auto& s : args) {
            strings.push_back(s);
        }
        for (auto& s : strings) {
            argv.push_back(s.data());
        }
    }

    int argc() const { return static_cast<int>(argv.size()); }
    char** argv_data() { return argv.data(); }

    CliArgs parse() { return ezmk::common::cli::parse(argc(), argv_data()); }
};

// ===================================================================
// Help / Version
// ===================================================================

TEST_CASE("cli parse: no arguments → Help", "[cli]") {
    TestArgs ta({});
    // We need to mock argc < 2
    const char* av0 = "ezmk";
    char* av[] = { const_cast<char*>(av0) };
    auto args = ezmk::common::cli::parse(1, av);
    REQUIRE(args.cmd == Command::Help);
}

TEST_CASE("cli parse: explicit --help", "[cli]") {
    auto args = TestArgs({"--help"}).parse();
    REQUIRE(args.cmd == Command::Help);
}

TEST_CASE("cli parse: -h shortcut", "[cli]") {
    auto args = TestArgs({"-h"}).parse();
    REQUIRE(args.cmd == Command::Help);
}

TEST_CASE("cli parse: help subcommand", "[cli]") {
    auto args = TestArgs({"help"}).parse();
    REQUIRE(args.cmd == Command::Help);
}

TEST_CASE("cli parse: --version", "[cli]") {
    auto args = TestArgs({"--version"}).parse();
    REQUIRE(args.cmd == Command::Version);
}

TEST_CASE("cli parse: -V shortcut", "[cli]") {
    auto args = TestArgs({"-V"}).parse();
    REQUIRE(args.cmd == Command::Version);
}

TEST_CASE("cli parse: version subcommand", "[cli]") {
    auto args = TestArgs({"version"}).parse();
    REQUIRE(args.cmd == Command::Version);
}

// ===================================================================
// project new
// ===================================================================

TEST_CASE("cli parse: project new basic", "[cli]") {
    auto args = TestArgs({"project", "new", "myapp"}).parse();
    REQUIRE(args.cmd == Command::ProjectNew);
    REQUIRE(args.project_name == "myapp");
    REQUIRE(args.project_type == "executable");
    REQUIRE(args.disable_git_init == false);
    REQUIRE(args.disable_gitignore == false);
}

TEST_CASE("cli parse: project new with --type static", "[cli]") {
    auto args = TestArgs({"project", "new", "mylib", "--type", "static"}).parse();
    REQUIRE(args.cmd == Command::ProjectNew);
    REQUIRE(args.project_name == "mylib");
    REQUIRE(args.project_type == "static");
}

TEST_CASE("cli parse: project new with --type shared", "[cli]") {
    auto args = TestArgs({"project", "new", "myshared", "--type", "shared"}).parse();
    REQUIRE(args.cmd == Command::ProjectNew);
    REQUIRE(args.project_type == "shared");
}

TEST_CASE("cli parse: project new with --disable-git-init", "[cli]") {
    auto args = TestArgs({"project", "new", "myapp", "--disable-git-init"}).parse();
    REQUIRE(args.cmd == Command::ProjectNew);
    REQUIRE(args.disable_git_init == true);
}

TEST_CASE("cli parse: project new with --disable-gitignore", "[cli]") {
    auto args = TestArgs({"project", "new", "myapp", "--disable-gitignore"}).parse();
    REQUIRE(args.cmd == Command::ProjectNew);
    REQUIRE(args.disable_gitignore == true);
}

TEST_CASE("cli parse: project new with both disable flags", "[cli]") {
    auto args = TestArgs({"project", "new", "myapp",
                          "--disable-git-init", "--disable-gitignore"}).parse();
    REQUIRE(args.disable_git_init == true);
    REQUIRE(args.disable_gitignore == true);
}

// ===================================================================
// project build / run / clean
// ===================================================================

TEST_CASE("cli parse: project build", "[cli]") {
    auto args = TestArgs({"project", "build"}).parse();
    REQUIRE(args.cmd == Command::ProjectBuild);
    REQUIRE(args.build_opts.disable_cache == false);
    REQUIRE(args.build_opts.verbose == false);
}

TEST_CASE("cli parse: project build --disable-cache", "[cli]") {
    auto args = TestArgs({"project", "build", "--disable-cache"}).parse();
    REQUIRE(args.cmd == Command::ProjectBuild);
    REQUIRE(args.build_opts.disable_cache == true);
}

TEST_CASE("cli parse: project build --verbose", "[cli]") {
    auto args = TestArgs({"project", "build", "--verbose"}).parse();
    REQUIRE(args.build_opts.verbose == true);
}

TEST_CASE("cli parse: project build -v", "[cli]") {
    auto args = TestArgs({"project", "build", "-v"}).parse();
    REQUIRE(args.build_opts.verbose == true);
}

TEST_CASE("cli parse: project build with both flags", "[cli]") {
    auto args = TestArgs({"project", "build", "--disable-cache", "-v"}).parse();
    REQUIRE(args.build_opts.disable_cache == true);
    REQUIRE(args.build_opts.verbose == true);
}

TEST_CASE("cli parse: project run", "[cli]") {
    auto args = TestArgs({"project", "run"}).parse();
    REQUIRE(args.cmd == Command::ProjectRun);
}

TEST_CASE("cli parse: project run with flags", "[cli]") {
    auto args = TestArgs({"project", "run", "--disable-cache", "--verbose"}).parse();
    REQUIRE(args.cmd == Command::ProjectRun);
    REQUIRE(args.build_opts.disable_cache == true);
    REQUIRE(args.build_opts.verbose == true);
}

TEST_CASE("cli parse: project clean", "[cli]") {
    auto args = TestArgs({"project", "clean"}).parse();
    REQUIRE(args.cmd == Command::ProjectClean);
}

// 1.2.0-dev.11: project clean previously swallowed unknown options/positionals.
TEST_CASE("cli parse: project clean rejects unknown options and positionals", "[cli][1.2.0-dev.11]") {
    REQUIRE_THROWS_AS(TestArgs({"project", "clean", "--bogus"}).parse(),
                      ezmk::defines::fatal_error);
    REQUIRE_THROWS_AS(TestArgs({"project", "clean", "extra"}).parse(),
                      ezmk::defines::fatal_error);
}

// ===================================================================
// 1.4.2 F-13 / F-14 / F-16
// ===================================================================

// F-13: the clean redirect must parse the workspace flag set, so the
// clean-specific rejection runs instead of a generic "unknown option".
TEST_CASE("cli parse: clean -w accepts workspace flags and rejects extra args (1.4.2 F-13)", "[cli][1.4.2]") {
    // --stop-on-error is parsed, then rejected with the clean-specific error.
    REQUIRE_THROWS_AS(
        TestArgs({"project", "clean", "-w", "--stop-on-error"}).parse(),
        ezmk::defines::fatal_error);
    // Extra positional after `clean -w` is a usage error.
    REQUIRE_THROWS_AS(TestArgs({"project", "clean", "-w", "x"}).parse(),
                      ezmk::defines::fatal_error);
    // -v / -j parse fine (workspace clean accepts them; -v is ignored).
    auto args = TestArgs({"project", "clean", "-w", "-v"}).parse();
    REQUIRE(args.cmd == Command::WorkspaceClean);
    auto args_j = TestArgs({"project", "clean", "-w", "-j", "2"}).parse();
    REQUIRE(args_j.cmd == Command::WorkspaceClean);
    REQUIRE(args_j.workspace_opts->jobs == 2);
    // Without -w, workspace-only flags are rejected as such.
    REQUIRE_THROWS_AS(TestArgs({"project", "clean", "--stop-on-error"}).parse(),
                      ezmk::defines::fatal_error);
    REQUIRE_THROWS_AS(TestArgs({"project", "clean", "-j", "2"}).parse(),
                      ezmk::defines::fatal_error);
    // Plain clean still works.
    REQUIRE(TestArgs({"project", "clean"}).parse().cmd == Command::ProjectClean);
}

// F-14: trailing positionals on install/pack/test are a usage error.
TEST_CASE("cli parse: install/pack/test reject trailing positionals (1.4.2 F-14)", "[cli][1.4.2]") {
    REQUIRE_THROWS_AS(TestArgs({"project", "install", "extra"}).parse(),
                      ezmk::defines::fatal_error);
    REQUIRE_THROWS_AS(TestArgs({"project", "pack", "extra"}).parse(),
                      ezmk::defines::fatal_error);
    REQUIRE_THROWS_AS(TestArgs({"project", "test", "extra"}).parse(),
                      ezmk::defines::fatal_error);
    REQUIRE_THROWS_AS(TestArgs({"project", "test", "--filter", "x", "extra"}).parse(),
                      ezmk::defines::fatal_error);
    // Flag-only forms keep working.
    REQUIRE(TestArgs({"project", "install", "--dry-run"}).parse().cmd ==
            Command::ProjectInstall);
    REQUIRE(TestArgs({"project", "pack", "--format", "zip"}).parse().cmd ==
            Command::ProjectPack);
    REQUIRE(TestArgs({"project", "test", "--filter", "x"}).parse().cmd ==
            Command::ProjectTest);
}

// F-16: `ezmk example` parses options from index 2 like every other subcommand.
TEST_CASE("cli parse: example option/positional handling (1.4.2 F-16)", "[cli][1.4.2]") {
    // Bare → list, output_dir default ".".
    auto list_default = TestArgs({"example"}).parse();
    REQUIRE(list_default.cmd == Command::Example);
    REQUIRE(list_default.example_opts->list);
    REQUIRE(list_default.example_opts->output_dir == ".");

    // Explicit `list`.
    REQUIRE(TestArgs({"example", "list"}).parse().example_opts->list);
    // `list` with garbage → usage error.
    REQUIRE_THROWS_AS(TestArgs({"example", "list", "garbage"}).parse(),
                      ezmk::defines::fatal_error);

    // -h / --help.
    REQUIRE(TestArgs({"example", "--help"}).parse().example_opts->help);
    REQUIRE(TestArgs({"example", "-h"}).parse().example_opts->help);

    // Option BEFORE the name (the old parser took argv[2] as the name).
    auto before = TestArgs({"example", "-o", "outdir", "hello"}).parse();
    REQUIRE_FALSE(before.example_opts->list);
    REQUIRE(before.example_opts->name == "hello");
    REQUIRE(before.example_opts->output_dir == "outdir");

    // Name before the option still works.
    auto after = TestArgs({"example", "hello", "-o", "outdir"}).parse();
    REQUIRE(after.example_opts->name == "hello");
    REQUIRE(after.example_opts->output_dir == "outdir");

    // Two names → usage error.
    REQUIRE_THROWS_AS(TestArgs({"example", "hello", "world"}).parse(),
                      ezmk::defines::fatal_error);
}

// F-29: `pkg update -y/--yes` must reach the install flow (it used to hardcode
// assume_yes=false, so an update could never run unattended).
TEST_CASE("cli parse: pkg update -y (1.4.2 F-29)", "[cli][1.4.2]") {
    auto with_y = TestArgs({"pkg", "update", "-y", "fmt"}).parse();
    REQUIRE(with_y.cmd == Command::PkgUpdate);
    REQUIRE(with_y.query_opts.has_value());
    REQUIRE(with_y.query_opts->pkg_name == "fmt");
    REQUIRE(with_y.query_opts->assume_yes);

    auto all_y = TestArgs({"pkg", "update", "--all", "--yes"}).parse();
    REQUIRE(all_y.query_opts->update_all);
    REQUIRE(all_y.query_opts->assume_yes);

    // Without -y the flag stays false (interactive prompts remain).
    auto plain = TestArgs({"pkg", "update", "fmt"}).parse();
    REQUIRE_FALSE(plain.query_opts->assume_yes);
}

// ===================================================================
// pkg install
// ===================================================================

TEST_CASE("cli parse: pkg install basic", "[cli]") {
    auto args = TestArgs({"pkg", "install", "./foo.zip"}).parse();
    REQUIRE(args.cmd == Command::PkgInstall);
    REQUIRE(args.install_opts.has_value());
    REQUIRE(args.install_opts->pkg_file == "./foo.zip");
    REQUIRE(args.install_opts->scope == Scope::Project); // default
}

TEST_CASE("cli parse: pkg install -u", "[cli]") {
    auto args = TestArgs({"pkg", "install", "-u", "./foo.zip"}).parse();
    REQUIRE(args.cmd == Command::PkgInstall);
    REQUIRE(args.install_opts->scope == Scope::User);
}

TEST_CASE("cli parse: pkg install -g", "[cli]") {
    auto args = TestArgs({"pkg", "install", "-g", "./foo.zip"}).parse();
    REQUIRE(args.install_opts->scope == Scope::Global);
}

TEST_CASE("cli parse: pkg install --sha256", "[cli]") {
    // 1.2.0-dev.11: --sha256 values are validated (64 hex chars) at parse time.
    std::string valid_sha(64, 'a');
    auto args = TestArgs({"pkg", "install", "./foo.zip",
                          "--sha256", valid_sha}).parse();
    REQUIRE(args.install_opts.has_value());
    REQUIRE(args.install_opts->sha256 == valid_sha);
}

TEST_CASE("cli parse: pkg install rejects malformed --sha256", "[cli][1.2.0-dev.11]") {
    REQUIRE_THROWS_AS(
        TestArgs({"pkg", "install", "./foo.zip", "--sha256", "abc123"}).parse(),
        ezmk::defines::fatal_error
    );
    REQUIRE_THROWS_AS(
        TestArgs({"pkg", "install", "./foo.zip",
                  "--sha256", std::string(64, 'g')}).parse(),
        ezmk::defines::fatal_error
    );
}

TEST_CASE("cli parse: pkg install rejects --locked + --no-lock together", "[cli][1.2.0-dev.11]") {
    REQUIRE_THROWS_AS(
        TestArgs({"pkg", "install", "foo.zip", "--locked", "--no-lock"}).parse(),
        ezmk::defines::fatal_error
    );
}

TEST_CASE("cli parse: pkg install -y", "[cli]") {
    auto args = TestArgs({"pkg", "install", "-y", "./foo.zip"}).parse();
    REQUIRE(args.install_opts->assume_yes == true);
}

TEST_CASE("cli parse: pkg install --yes", "[cli]") {
    auto args = TestArgs({"pkg", "install", "--yes", "./foo.zip"}).parse();
    REQUIRE(args.install_opts->assume_yes == true);
}

TEST_CASE("cli parse: pkg install URL", "[cli]") {
    auto args = TestArgs({"pkg", "install",
                          "https://example.com/packages/foo.zip"}).parse();
    REQUIRE(args.cmd == Command::PkgInstall);
    REQUIRE(args.install_opts->pkg_file == "https://example.com/packages/foo.zip");
}

TEST_CASE("cli parse: pkg install by name (repo search)", "[cli]") {
    auto args = TestArgs({"pkg", "install", "foo"}).parse();
    REQUIRE(args.cmd == Command::PkgInstall);
    REQUIRE(args.install_opts->pkg_file == "foo");
}

// ===================================================================
// pkg remove / search / info
// ===================================================================

TEST_CASE("cli parse: pkg remove", "[cli]") {
    auto args = TestArgs({"pkg", "remove", "foo"}).parse();
    REQUIRE(args.cmd == Command::PkgRemove);
    REQUIRE(args.query_opts.has_value());
    REQUIRE(args.query_opts->pkg_name == "foo");
    REQUIRE(args.query_opts->scopes.size() == 3); // default: -pug
}

TEST_CASE("cli parse: pkg remove -p", "[cli]") {
    auto args = TestArgs({"pkg", "remove", "-p", "foo"}).parse();
    REQUIRE(args.query_opts->scopes.size() == 1);
    REQUIRE(args.query_opts->scopes[0] == Scope::Project);
}

TEST_CASE("cli parse: pkg search", "[cli]") {
    auto args = TestArgs({"pkg", "search", "foo"}).parse();
    REQUIRE(args.cmd == Command::PkgSearch);
    REQUIRE(args.query_opts->pkg_name == "foo");
}

TEST_CASE("cli parse: pkg search -pug", "[cli]") {
    auto args = TestArgs({"pkg", "search", "-pug", "foo"}).parse();
    REQUIRE(args.query_opts->scopes.size() == 3);
}

TEST_CASE("cli parse: pkg search -pu", "[cli]") {
    auto args = TestArgs({"pkg", "search", "-pu", "foo"}).parse();
    REQUIRE(args.query_opts->scopes.size() == 2);
    REQUIRE(args.query_opts->scopes[0] == Scope::Project);
    REQUIRE(args.query_opts->scopes[1] == Scope::User);
}

TEST_CASE("cli parse: pkg info", "[cli]") {
    auto args = TestArgs({"pkg", "info", "foo"}).parse();
    REQUIRE(args.cmd == Command::PkgInfo);
    REQUIRE(args.query_opts->pkg_name == "foo");
}

TEST_CASE("cli parse: pkg info -g", "[cli]") {
    auto args = TestArgs({"pkg", "info", "-g", "foo"}).parse();
    REQUIRE(args.query_opts->scopes.size() == 1);
    REQUIRE(args.query_opts->scopes[0] == Scope::Global);
}

// ===================================================================
// repo add
// ===================================================================

TEST_CASE("cli parse: repo add basic", "[cli]") {
    auto args = TestArgs({"repo", "add",
                          "https://github.com/user/repo.git"}).parse();
    REQUIRE(args.cmd == Command::RepoAdd);
    REQUIRE(args.repo_opts.url == "https://github.com/user/repo.git");
    REQUIRE(args.repo_opts.scopes.size() == 1);
    REQUIRE(args.repo_opts.scopes[0] == Scope::Project); // default
}

TEST_CASE("cli parse: repo add --trust_level (1.5.2)", "[cli][1.5.2]") {
    auto args = TestArgs({"repo", "add", "https://github.com/user/repo.git",
                          "--trust_level", "FULL"}).parse();
    REQUIRE(args.cmd == Command::RepoAdd);
    REQUIRE(args.repo_opts.trust_level == "FULL");
    auto def = TestArgs({"repo", "add", "https://github.com/user/repo.git"}).parse();
    REQUIRE(def.repo_opts.trust_level == "normal");
}

TEST_CASE("cli parse: repo add with --name", "[cli]") {
    auto args = TestArgs({"repo", "add",
                          "https://github.com/user/repo.git",
                          "--name", "myrepo"}).parse();
    REQUIRE(args.repo_opts.name == "myrepo");
}

TEST_CASE("cli parse: repo add with --branch", "[cli]") {
    auto args = TestArgs({"repo", "add",
                          "https://github.com/user/repo.git",
                          "--branch", "stable"}).parse();
    REQUIRE(args.repo_opts.branch == "stable");
}

TEST_CASE("cli parse: repo add -u", "[cli]") {
    auto args = TestArgs({"repo", "add", "-u",
                          "https://github.com/user/repo.git"}).parse();
    REQUIRE(args.repo_opts.scopes[0] == Scope::User);
}

TEST_CASE("cli parse: repo add -g with all options", "[cli]") {
    auto args = TestArgs({"repo", "add", "-g",
                          "https://github.com/user/repo.git",
                          "--name", "global-repo",
                          "--branch", "develop"}).parse();
    REQUIRE(args.repo_opts.scopes[0] == Scope::Global);
    REQUIRE(args.repo_opts.name == "global-repo");
    REQUIRE(args.repo_opts.branch == "develop");
}

TEST_CASE("cli parse: repo add local path", "[cli]") {
    auto args = TestArgs({"repo", "add", "E:/packages/my-repo"}).parse();
    REQUIRE(args.cmd == Command::RepoAdd);
    REQUIRE(args.repo_opts.url == "E:/packages/my-repo");
}

// ===================================================================
// repo remove / update
// ===================================================================

TEST_CASE("cli parse: repo remove", "[cli]") {
    auto args = TestArgs({"repo", "remove", "myrepo"}).parse();
    REQUIRE(args.cmd == Command::RepoRemove);
    REQUIRE(args.repo_opts.name == "myrepo");
    REQUIRE(args.repo_opts.scopes.size() == 3); // default: -pug
}

TEST_CASE("cli parse: repo remove -p", "[cli]") {
    auto args = TestArgs({"repo", "remove", "-p", "myrepo"}).parse();
    REQUIRE(args.repo_opts.scopes.size() == 1);
    REQUIRE(args.repo_opts.scopes[0] == Scope::Project);
}

TEST_CASE("cli parse: repo update all", "[cli]") {
    auto args = TestArgs({"repo", "update"}).parse();
    REQUIRE(args.cmd == Command::RepoUpdate);
    REQUIRE(args.repo_opts.name.empty());
    REQUIRE(args.repo_opts.scopes.size() == 3);
}

TEST_CASE("cli parse: repo update by name", "[cli]") {
    auto args = TestArgs({"repo", "update", "myrepo"}).parse();
    REQUIRE(args.repo_opts.name == "myrepo");
}

TEST_CASE("cli parse: repo update -g", "[cli]") {
    auto args = TestArgs({"repo", "update", "-g", "myrepo"}).parse();
    REQUIRE(args.repo_opts.scopes.size() == 1);
    REQUIRE(args.repo_opts.scopes[0] == Scope::Global);
}

// ===================================================================
// repo list
// ===================================================================

TEST_CASE("cli parse: repo list default", "[cli]") {
    auto args = TestArgs({"repo", "list"}).parse();
    REQUIRE(args.cmd == Command::RepoList);
    REQUIRE(args.repo_opts.scopes.size() == 3); // default: -pug
}

TEST_CASE("cli parse: repo list -pu", "[cli]") {
    auto args = TestArgs({"repo", "list", "-pu"}).parse();
    REQUIRE(args.repo_opts.scopes.size() == 2);
    REQUIRE(args.repo_opts.scopes[0] == Scope::Project);
    REQUIRE(args.repo_opts.scopes[1] == Scope::User);
}

TEST_CASE("cli parse: repo list -g", "[cli]") {
    auto args = TestArgs({"repo", "list", "-g"}).parse();
    REQUIRE(args.repo_opts.scopes.size() == 1);
    REQUIRE(args.repo_opts.scopes[0] == Scope::Global);
}

// ===================================================================
// utils
// ===================================================================

TEST_CASE("cli parse: utils basic", "[cli]") {
    auto args = TestArgs({"utils", "cc"}).parse();
    REQUIRE(args.cmd == Command::Utils);
    REQUIRE(args.utils_name == "cc");
    REQUIRE(args.utils_args.empty());
}

TEST_CASE("cli parse: utils with arguments", "[cli]") {
    auto args = TestArgs({"utils", "cc", "-o", "custom.json"}).parse();
    REQUIRE(args.cmd == Command::Utils);
    REQUIRE(args.utils_name == "cc");
    REQUIRE(args.utils_args.size() == 2);
    REQUIRE(args.utils_args[0] == "-o");
    REQUIRE(args.utils_args[1] == "custom.json");
}

TEST_CASE("cli parse: utils with no subcommand throws", "[cli]") {
    // "ezmk utils" without a subcommand should throw (requires a util name)
    REQUIRE_THROWS_AS(
        TestArgs({"utils"}).parse(),
        ezmk::defines::fatal_error
    );
}

// ===================================================================
// unknown commands
// ===================================================================

// 1.4.11 Q4-20: an unknown command is fatal (exit non-zero) instead of
// falling through to help with exit 0.
TEST_CASE("cli parse: unknown command group throws", "[cli][1.4.11]") {
    char arg0[] = "ezmk";
    char arg1[] = "unknown_group";
    char arg2[] = "sub";
    char* av[] = { arg0, arg1, arg2 };
    REQUIRE_THROWS_AS(ezmk::common::cli::parse(3, av), ezmk::defines::fatal_error);
}

// ===================================================================
// print_usage
// ===================================================================

TEST_CASE("print_usage: does not throw", "[cli]") {
    // Redirect stdout to suppress output during test
    std::ostringstream sink;
    auto* old_buf = std::cout.rdbuf(sink.rdbuf());
    REQUIRE_NOTHROW(print_usage());
    std::cout.rdbuf(old_buf);
}

// 1.5.0-pre.1: the three global config switches must be discoverable in --help.
TEST_CASE("print_usage: documents 1.5.0 global options", "[cli][1.5.0]") {
    std::ostringstream out;
    auto* old_buf = std::cout.rdbuf(out.rdbuf());
    print_usage();
    std::cout.rdbuf(old_buf);
    const std::string text = out.str();
    CHECK(text.find("--config <file>") != std::string::npos);
    CHECK(text.find("--no-config") != std::string::npos);
    CHECK(text.find("--lang <tag>") != std::string::npos);
    CHECK(text.find("always / auto / never") != std::string::npos);
    CHECK(text.find("truecolor") == std::string::npos);
}

// ===================================================================
// 1.5.6: short root help, group help topics and full reference
// ===================================================================

static std::string capture_help_text(HelpTopic topic) {
    std::ostringstream out;
    auto* old_buf = std::cout.rdbuf(out.rdbuf());
    try {
        if (topic == HelpTopic::Default) print_usage();
        else if (topic == HelpTopic::All) print_usage_all();
        else print_group_usage(topic);
    } catch (...) {
        std::cout.rdbuf(old_buf);
        throw;
    }
    std::cout.rdbuf(old_buf);
    return out.str();
}

TEST_CASE("cli parse: 1.5.6 help topics and group help forms", "[cli][1.5.6]") {
    auto def = TestArgs({"help"}).parse();
    REQUIRE(def.cmd == Command::Help);
    CHECK(def.help_topic == HelpTopic::Default);

    auto all = TestArgs({"help", "--all"}).parse();
    REQUIRE(all.cmd == Command::Help);
    CHECK(all.help_topic == HelpTopic::All);

    struct GroupCase { const char* name; HelpTopic topic; };
    const GroupCase groups[] = {
        {"project", HelpTopic::Project}, {"pkg", HelpTopic::Pkg},
        {"repo", HelpTopic::Repo}, {"workspace", HelpTopic::Workspace},
        {"config", HelpTopic::Config},
    };
    for (const auto& gc : groups) {
        for (const char* suffix : {"help", "--help", "-h"}) {
            INFO(gc.name << " " << suffix);
            auto a = TestArgs({gc.name, suffix}).parse();
            CHECK(a.cmd == Command::Help);
            CHECK(a.help_topic == gc.topic);
        }
    }

    // Global options are stripped before the group-help detection.
    auto with_global = TestArgs({"--lang", "en", "project", "help"}).parse();
    CHECK(with_global.cmd == Command::Help);
    CHECK(with_global.help_topic == HelpTopic::Project);

    // Other help tails are usage errors, not a silent root help.
    REQUIRE_THROWS_AS(TestArgs({"help", "build"}).parse(), ezmk::defines::fatal_error);
    REQUIRE_THROWS_AS(TestArgs({"help", "--nope"}).parse(), ezmk::defines::fatal_error);
    REQUIRE_THROWS_AS(TestArgs({"help", "--all", "extra"}).parse(), ezmk::defines::fatal_error);
    REQUIRE_THROWS_AS(TestArgs({"project", "help", "extra"}).parse(), ezmk::defines::fatal_error);
    // A subcommand-level --help was not added in this version.
    REQUIRE_THROWS_AS(TestArgs({"project", "build", "--help"}).parse(), ezmk::defines::fatal_error);
}

TEST_CASE("print_usage: 1.5.6 root help is short and keeps global options", "[cli][1.5.6]") {
    ezmk::common::i18n::init("en");
    const std::string text = capture_help_text(HelpTopic::Default);
    CHECK(text.find("Common commands:") != std::string::npos);
    CHECK(text.find("Global commands:") != std::string::npos);
    CHECK(text.find("Command groups:") != std::string::npos);
    CHECK(text.find("Global options:") != std::string::npos);
    for (const char* s : {"ezmk build", "ezmk run", "ezmk clean", "ezmk watch", "ezmk install", "ezmk test"})
        CHECK(text.find(s) != std::string::npos);
    for (const char* s : {"ezmk help", "ezmk version", "project", "pkg", "repo", "workspace", "config"})
        CHECK(text.find(s) != std::string::npos);
    CHECK(text.find("ezmk project help") != std::string::npos);
    CHECK(text.find("ezmk help --all") != std::string::npos);
    CHECK(text.find("--config <file>") != std::string::npos);
    CHECK(text.find("--no-config") != std::string::npos);
    CHECK(text.find("--lang <tag>") != std::string::npos);
    CHECK(text.find("--color=<mode>") != std::string::npos);
    CHECK(text.find("always / auto / never") != std::string::npos);

    // Advanced commands, scope flags and non-global flags belong to group
    // pages / --all, not to the default root page.
    for (const char* s : {"project export", "project new", "pkg install", "workspace scan",
                          "config show", "--disable-cache", "--verbose", "-j, --jobs",
                          "--profile", "--auto-update", "--stop-on-error", "--member",
                          "--sha256"})
        CHECK(text.find(s) == std::string::npos);
    CHECK(text.find("Daily build:") == std::string::npos);
    CHECK(text.find("truecolor") == std::string::npos);

    ezmk::common::i18n::init("zh");
    const std::string zh = capture_help_text(HelpTopic::Default);
    CHECK(zh.find("常用命令:") != std::string::npos);
    CHECK(zh.find("ezmk project help") != std::string::npos);
    CHECK(zh.find("全局选项:") != std::string::npos);
    ezmk::common::i18n::init("zh-TW");
    const std::string tw = capture_help_text(HelpTopic::Default);
    CHECK(tw.find("常用指令:") != std::string::npos);
    ezmk::common::i18n::init("en");
}

TEST_CASE("print_group_usage: 1.5.6 every group lists all its commands", "[cli][1.5.6]") {
    ezmk::common::i18n::init("en");
    struct GroupPage { HelpTopic topic; const char* name; std::vector<const char*> cmds; };
    const GroupPage pages[] = {
        {HelpTopic::Project, "project", {"new", "build", "run", "clean", "install", "pack", "watch", "test", "cc", "export", "import"}},
        {HelpTopic::Pkg, "pkg", {"install", "remove", "search", "info", "list", "update"}},
        {HelpTopic::Repo, "repo", {"add", "remove", "update", "list", "info"}},
        {HelpTopic::Workspace, "workspace", {"list", "build", "test", "watch", "clean", "scan"}},
        {HelpTopic::Config, "config", {"show", "edit", "reset"}},
    };
    for (const auto& page : pages) {
        INFO("group=" << page.name);
        const std::string text = capture_help_text(page.topic);
        CHECK(text.find(std::string("ezmk ") + page.name) != std::string::npos);
        for (const char* cmd : page.cmds)
            CHECK(text.find(std::string("ezmk ") + page.name + " " + cmd) != std::string::npos);
        CHECK(text.find("ezmk help --all") != std::string::npos);
        CHECK(text.find("man ezmk") != std::string::npos);
        CHECK(text.find("ezmk help\n") == std::string::npos);
    }
    const auto p = capture_help_text(HelpTopic::Project);
    CHECK(p.find("Shortcuts:") != std::string::npos);
    CHECK(p.find("-w, --workspace") != std::string::npos);
    const auto w = capture_help_text(HelpTopic::Workspace);
    CHECK(w.find("--stop-on-error") != std::string::npos);
    CHECK(w.find("--member <name>") != std::string::npos);
    CHECK(w.find("-w") != std::string::npos);
    const auto pk = capture_help_text(HelpTopic::Pkg);
    CHECK(pk.find("Project scope") != std::string::npos);
    CHECK(pk.find("--sha256 <hash>") != std::string::npos);
    const auto cf = capture_help_text(HelpTopic::Config);
    CHECK(cf.find("--user|--global") != std::string::npos);
    CHECK(cf.find("--editor=<command>") != std::string::npos);
    CHECK(cf.find("--no_backup") != std::string::npos);
}

TEST_CASE("print_usage_all: 1.5.6 complete reference retains the old help", "[cli][1.5.6]") {
    ezmk::common::i18n::init("en");
    const std::string text = capture_help_text(HelpTopic::All);
    for (const char* s : {"project new", "project export", "project import", "pkg update",
                          "repo info", "workspace scan", "config reset", "example",
                          "utils", "Common options:", "Option syntax:", "truecolor", "man ezmk"})
        CHECK(text.find(s) != std::string::npos);
    CHECK(text.find("--disable-cache") != std::string::npos);
    CHECK(text.find("--stop-on-error") != std::string::npos);
    CHECK(text.find("--color=<mode>") != std::string::npos);
}

TEST_CASE("print_group_usage: 1.5.6 localized group pages", "[cli][1.5.6]") {
    ezmk::common::i18n::init("zh");
    CHECK(capture_help_text(HelpTopic::Project).find("项目与构建命令") != std::string::npos);
    CHECK(capture_help_text(HelpTopic::Pkg).find("包管理") != std::string::npos);
    ezmk::common::i18n::init("zh-TW");
    CHECK(capture_help_text(HelpTopic::Workspace).find("工作區管理") != std::string::npos);
    CHECK(capture_help_text(HelpTopic::Config).find("使用者與全域設定") != std::string::npos);
    ezmk::common::i18n::init("en");
}

// ===================================================================
// Edge cases
// ===================================================================

TEST_CASE("cli parse: project new with --type missing value should throw", "[cli]") {
    // --type requires a value; if missing, fatal() throws ezmk::defines::fatal_error
    REQUIRE_THROWS_AS(
        TestArgs({"project", "new", "myapp", "--type"}).parse(),
        ezmk::defines::fatal_error
    );
}

TEST_CASE("cli parse: pkg install with no file should throw", "[cli]") {
    REQUIRE_THROWS_AS(
        TestArgs({"pkg", "install"}).parse(),
        ezmk::defines::fatal_error
    );
}

TEST_CASE("cli parse: project new with no name should throw", "[cli]") {
    REQUIRE_THROWS_AS(
        TestArgs({"project", "new"}).parse(),
        ezmk::defines::fatal_error
    );
}

TEST_CASE("cli parse: pkg remove with no name should throw", "[cli]") {
    REQUIRE_THROWS_AS(
        TestArgs({"pkg", "remove"}).parse(),
        ezmk::defines::fatal_error
    );
}

TEST_CASE("cli parse: repo add with no URL should throw", "[cli]") {
    REQUIRE_THROWS_AS(
        TestArgs({"repo", "add"}).parse(),
        ezmk::defines::fatal_error
    );
}

TEST_CASE("cli parse: repo remove with no name should throw", "[cli]") {
    REQUIRE_THROWS_AS(
        TestArgs({"repo", "remove"}).parse(),
        ezmk::defines::fatal_error
    );
}

// ===================================================================
// 0.2.5 — GNU option syntax (argparse layer)
// ===================================================================

TEST_CASE("cli parse: long option --flag=value equals --flag value", "[cli][gnu]") {
    auto a = TestArgs({"project", "build", "--profile=debug"}).parse();
    auto b = TestArgs({"project", "build", "--profile", "debug"}).parse();
    REQUIRE(a.build_opts.profile == "debug");
    REQUIRE(b.build_opts.profile == "debug");
}

TEST_CASE("cli parse: short option attached value -j4 equals -j 4", "[cli][gnu]") {
    auto a = TestArgs({"project", "build", "-j4"}).parse();
    auto b = TestArgs({"project", "build", "-j", "4"}).parse();
    REQUIRE(a.build_opts.jobs == 4);
    REQUIRE(b.build_opts.jobs == 4);
}

TEST_CASE("cli parse: --jobs=8 long attached value", "[cli][gnu]") {
    auto a = TestArgs({"project", "build", "--jobs=8"}).parse();
    REQUIRE(a.build_opts.jobs == 8);
}

TEST_CASE("cli parse: grouped scope flags -pug split", "[cli][gnu]") {
    auto args = TestArgs({"pkg", "search", "-pug", "foo"}).parse();
    REQUIRE(args.query_opts->scopes.size() == 3);
    REQUIRE(args.query_opts->scopes[0] == Scope::Project);
    REQUIRE(args.query_opts->scopes[1] == Scope::User);
    REQUIRE(args.query_opts->scopes[2] == Scope::Global);
}

TEST_CASE("cli parse: grouped short with trailing value -vj4", "[cli][gnu]") {
    auto args = TestArgs({"project", "build", "-vj4"}).parse();
    REQUIRE(args.build_opts.verbose == true);
    REQUIRE(args.build_opts.jobs == 4);
}

TEST_CASE("cli parse: options and positionals interleave", "[cli][gnu]") {
    auto a = TestArgs({"pkg", "install", "-g", "foo.zip"}).parse();
    auto b = TestArgs({"pkg", "install", "foo.zip", "-g"}).parse();
    REQUIRE(a.install_opts->pkg_file == "foo.zip");
    REQUIRE(a.install_opts->scope == Scope::Global);
    REQUIRE(b.install_opts->pkg_file == "foo.zip");
    REQUIRE(b.install_opts->scope == Scope::Global);
}

TEST_CASE("cli parse: -- forwards args to utils tool", "[cli][gnu]") {
    auto args = TestArgs({"utils", "fmt", "--", "--help"}).parse();
    REQUIRE(args.cmd == Command::Utils);
    REQUIRE(args.utils_name == "fmt");
    REQUIRE(args.utils_args.size() == 1);
    REQUIRE(args.utils_args[0] == "--help");
}

TEST_CASE("cli parse: -- forwards args to project run", "[cli][gnu]") {
    auto args = TestArgs({"project", "run", "--", "--verbose", "input.txt"}).parse();
    REQUIRE(args.cmd == Command::ProjectRun);
    REQUIRE(args.program_args.size() == 2);
    REQUIRE(args.program_args[0] == "--verbose");
    REQUIRE(args.program_args[1] == "input.txt");
}

TEST_CASE("cli parse: lone dash is a positional", "[cli][gnu]") {
    auto args = TestArgs({"pkg", "install", "-"}).parse();
    REQUIRE(args.install_opts->pkg_file == "-");
}

TEST_CASE("cli parse: unknown long option throws", "[cli][gnu]") {
    REQUIRE_THROWS_AS(
        TestArgs({"project", "build", "--nonsense"}).parse(),
        ezmk::defines::fatal_error
    );
}

TEST_CASE("cli parse: unknown short option in group throws", "[cli][gnu]") {
    REQUIRE_THROWS_AS(
        TestArgs({"project", "build", "-xj4"}).parse(),
        ezmk::defines::fatal_error
    );
}

TEST_CASE("cli parse: missing value for long option throws", "[cli][gnu]") {
    REQUIRE_THROWS_AS(
        TestArgs({"project", "build", "--profile"}).parse(),
        ezmk::defines::fatal_error
    );
}

TEST_CASE("cli parse: pkg install rejects combined scope flags", "[cli][gnu]") {
    REQUIRE_THROWS_AS(
        TestArgs({"pkg", "install", "-pu", "foo.zip"}).parse(),
        ezmk::defines::fatal_error
    );
}

TEST_CASE("cli parse: value beginning with dash via = form", "[cli][gnu]") {
    auto args = TestArgs({"project", "cc", "--output=-custom.json"}).parse();
    REQUIRE(args.project_cc_opts->output == "-custom.json");
}

TEST_CASE("cli parse: invalid -j value throws", "[cli][gnu]") {
    REQUIRE_THROWS_AS(
        TestArgs({"project", "build", "-jabc"}).parse(),
        ezmk::defines::fatal_error
    );
}

// ===================================================================
// 0.2.5 — repo info CLI
// ===================================================================

TEST_CASE("cli parse: repo info basic", "[cli][gnu]") {
    auto args = TestArgs({"repo", "info", "myrepo"}).parse();
    REQUIRE(args.cmd == Command::RepoInfo);
    REQUIRE(args.repo_opts.name == "myrepo");
    REQUIRE(args.repo_opts.scopes.size() == 3); // default: -pug
}

TEST_CASE("cli parse: repo info -p", "[cli][gnu]") {
    auto args = TestArgs({"repo", "info", "-p", "myrepo"}).parse();
    REQUIRE(args.repo_opts.scopes.size() == 1);
    REQUIRE(args.repo_opts.scopes[0] == Scope::Project);
}

TEST_CASE("cli parse: repo info -g", "[cli][gnu]") {
    auto args = TestArgs({"repo", "info", "-g", "myrepo"}).parse();
    REQUIRE(args.repo_opts.scopes.size() == 1);
    REQUIRE(args.repo_opts.scopes[0] == Scope::Global);
}

TEST_CASE("cli parse: repo info with no name throws", "[cli][gnu]") {
    REQUIRE_THROWS_AS(
        TestArgs({"repo", "info"}).parse(),
        ezmk::defines::fatal_error
    );
}

// ===================================================================
// 0.2.5 — --auto-update flag
// ===================================================================

TEST_CASE("cli parse: project build --auto-update", "[cli][gnu]") {
    auto args = TestArgs({"project", "build", "--auto-update"}).parse();
    REQUIRE(args.cmd == Command::ProjectBuild);
    REQUIRE(args.build_opts.auto_update == true);
}

TEST_CASE("cli parse: project build without --auto-update defaults false", "[cli][gnu]") {
    auto args = TestArgs({"project", "build"}).parse();
    REQUIRE(args.build_opts.auto_update == false);
}

// ===================================================================
// 0.2.6 — command shorthands (aliases)
// ===================================================================

TEST_CASE("cli parse: project aliases expand", "[cli][0.2.6][alias]") {
    REQUIRE(TestArgs({"pn", "myapp"}).parse().cmd == Command::ProjectNew);
    REQUIRE(TestArgs({"pn", "myapp"}).parse().project_name.value() == "myapp");
    REQUIRE(TestArgs({"pb"}).parse().cmd == Command::ProjectBuild);
    REQUIRE(TestArgs({"pr"}).parse().cmd == Command::ProjectRun);
    REQUIRE(TestArgs({"pc"}).parse().cmd == Command::ProjectClean);
    REQUIRE(TestArgs({"pw"}).parse().cmd == Command::ProjectWatch);
}

TEST_CASE("cli parse: pkg aliases expand", "[cli][0.2.6][alias]") {
    REQUIRE(TestArgs({"ki", "foo.zip"}).parse().cmd == Command::PkgInstall);
    REQUIRE(TestArgs({"kr", "foo"}).parse().cmd == Command::PkgRemove);
    REQUIRE(TestArgs({"ks", "foo"}).parse().cmd == Command::PkgSearch);
    REQUIRE(TestArgs({"kn", "foo"}).parse().cmd == Command::PkgInfo);
    REQUIRE(TestArgs({"kl"}).parse().cmd == Command::PkgList);
    REQUIRE(TestArgs({"ku", "foo"}).parse().cmd == Command::PkgUpdate);
}

TEST_CASE("cli parse: repo aliases expand", "[cli][0.2.6][alias]") {
    REQUIRE(TestArgs({"ra", "http://x/y.git"}).parse().cmd == Command::RepoAdd);
    REQUIRE(TestArgs({"rr", "foo"}).parse().cmd == Command::RepoRemove);
    REQUIRE(TestArgs({"rl"}).parse().cmd == Command::RepoList);
    REQUIRE(TestArgs({"ru"}).parse().cmd == Command::RepoUpdate);
    REQUIRE(TestArgs({"ri", "foo"}).parse().cmd == Command::RepoInfo);
}

TEST_CASE("cli parse: single-letter aliases u/h/v", "[cli][0.2.6][alias]") {
    auto u = TestArgs({"u", "fmt"}).parse();
    REQUIRE(u.cmd == Command::Utils);
    REQUIRE(u.utils_name == "fmt");
    REQUIRE(TestArgs({"h"}).parse().cmd == Command::Help);
    REQUIRE(TestArgs({"v"}).parse().cmd == Command::Version);
}

TEST_CASE("cli parse: alias preserves flags and positionals", "[cli][0.2.6][alias]") {
    auto args = TestArgs({"ki", "-g", "foo.zip"}).parse();
    REQUIRE(args.cmd == Command::PkgInstall);
    REQUIRE(args.install_opts->pkg_file == "foo.zip");
    REQUIRE(args.install_opts->scope == Scope::Global);
}

TEST_CASE("cli parse: alias with missing arg still errors", "[cli][0.2.6][alias]") {
    // `pn` expands to `project new`, which requires a project name.
    REQUIRE_THROWS_AS(TestArgs({"pn"}).parse(), ezmk::defines::fatal_error);
}

TEST_CASE("cli parse: alias only applies at command position", "[cli][0.2.6][alias]") {
    // `project pn` is NOT an alias — pn is an unknown project subcommand.
    REQUIRE_THROWS_AS(TestArgs({"project", "pn"}).parse(), ezmk::defines::fatal_error);
}

// ===================================================================
// 1.3.3 — workspace two-letter shorthands (wl/wb/wt/wc)
// ===================================================================

TEST_CASE("cli parse: workspace aliases expand (1.3.3)", "[cli][1.3.3][alias]") {
    REQUIRE(TestArgs({"wl"}).parse().cmd == Command::WorkspaceList);
    REQUIRE(TestArgs({"wb"}).parse().cmd == Command::WorkspaceBuild);
    REQUIRE(TestArgs({"wt"}).parse().cmd == Command::WorkspaceTest);
    REQUIRE(TestArgs({"wc"}).parse().cmd == Command::WorkspaceClean);
}

TEST_CASE("cli parse: workspace alias preserves flags (1.3.3)", "[cli][1.3.3][alias]") {
    // `wt -w` ≡ `workspace test -w` (the -w token is accepted+ignored by the
    // workspace spec); `wb --member x -j 2` forwards member/jobs options.
    auto args = TestArgs({"wt", "-w", "--report", "junit"}).parse();
    REQUIRE(args.cmd == Command::WorkspaceTest);
    REQUIRE(args.workspace_opts.has_value());
    REQUIRE(args.workspace_opts->test_report == "junit");

    auto b = TestArgs({"wb", "--member", "libs/a", "-j", "2"}).parse();
    REQUIRE(b.cmd == Command::WorkspaceBuild);
    REQUIRE(b.workspace_opts.has_value());
    REQUIRE(b.workspace_opts->members.size() == 1);
    REQUIRE(b.workspace_opts->members[0] == "libs/a");
    REQUIRE(b.workspace_opts->jobs == 2);
}

TEST_CASE("cli parse: workspace alias only at command position (1.3.3)", "[cli][1.3.3][alias]") {
    // `workspace wb` is NOT an alias — wb is an unknown workspace subcommand.
    REQUIRE_THROWS_AS(TestArgs({"workspace", "wb"}).parse(), ezmk::defines::fatal_error);
    REQUIRE_THROWS_AS(TestArgs({"workspace", "wl"}).parse(), ezmk::defines::fatal_error);
}

TEST_CASE("cli parse: --verbose records workspace alias expansion (1.3.3)", "[cli][1.3.3][alias]") {
    auto args = TestArgs({"wb", "-v"}).parse();
    REQUIRE(args.cmd == Command::WorkspaceBuild);
    REQUIRE(args.shorthand_expansion == "wb → workspace build");
    auto l = TestArgs({"wl", "--verbose"}).parse();
    REQUIRE(l.cmd == Command::WorkspaceList);
    REQUIRE(l.shorthand_expansion == "wl → workspace list");
}

// ===================================================================
// 0.2.6 — --color=<mode> global option
// ===================================================================

namespace {
// Restore color mode to Auto after each color test to avoid cross-test leakage.
struct ColorModeGuard {
    ~ColorModeGuard() { ezmk::common::set_color_mode(ezmk::common::ColorMode::Auto); }
};
}

TEST_CASE("cli parse: --color=<mode> sets color mode", "[cli][0.2.6][color]") {
    ColorModeGuard g;
    TestArgs({"--color=always", "help"}).parse();
    REQUIRE(ezmk::common::get_color_mode() == ezmk::common::ColorMode::Always);
    TestArgs({"--color=never", "help"}).parse();
    REQUIRE(ezmk::common::get_color_mode() == ezmk::common::ColorMode::Never);
    TestArgs({"--color=auto", "help"}).parse();
    REQUIRE(ezmk::common::get_color_mode() == ezmk::common::ColorMode::Auto);
}

TEST_CASE("cli parse: --color aliases enable/disable/default", "[cli][0.2.6][color]") {
    ColorModeGuard g;
    TestArgs({"--color=enable", "help"}).parse();
    REQUIRE(ezmk::common::get_color_mode() == ezmk::common::ColorMode::Always);
    TestArgs({"--color=disable", "help"}).parse();
    REQUIRE(ezmk::common::get_color_mode() == ezmk::common::ColorMode::Never);
    TestArgs({"--color=default", "help"}).parse();
    REQUIRE(ezmk::common::get_color_mode() == ezmk::common::ColorMode::Auto);
}

TEST_CASE("cli parse: --color is case-insensitive", "[cli][0.2.6][color]") {
    ColorModeGuard g;
    TestArgs({"--color=ALWAYS", "help"}).parse();
    REQUIRE(ezmk::common::get_color_mode() == ezmk::common::ColorMode::Always);
}

TEST_CASE("cli parse: --color <mode> separate value form", "[cli][0.2.6][color]") {
    ColorModeGuard g;
    TestArgs({"--color", "never", "help"}).parse();
    REQUIRE(ezmk::common::get_color_mode() == ezmk::common::ColorMode::Never);
}

TEST_CASE("cli parse: invalid --color value throws", "[cli][0.2.6][color]") {
    ColorModeGuard g;
    REQUIRE_THROWS_AS(TestArgs({"--color=bogus", "help"}).parse(), ezmk::defines::fatal_error);
}


TEST_CASE("cli parse: --color accepts config aliases",
          "[cli][1.5.0-dev.3][color]") {
    ColorModeGuard g;
    TestArgs({"--color=off", "help"}).parse();
    REQUIRE(ezmk::common::get_color_mode() == ezmk::common::ColorMode::Never);
    TestArgs({"--color=on", "help"}).parse();
    REQUIRE(ezmk::common::get_color_mode() == ezmk::common::ColorMode::Always);
    TestArgs({"--color=16colors", "help"}).parse();
    REQUIRE(ezmk::common::get_color_mode() == ezmk::common::ColorMode::Always);
    TestArgs({"--color=256colors", "help"}).parse();
    REQUIRE(ezmk::common::get_color_mode() == ezmk::common::ColorMode::Always);
    TestArgs({"--color=truecolor", "help"}).parse();
    REQUIRE(ezmk::common::get_color_mode() == ezmk::common::ColorMode::Always);
}

TEST_CASE("cli parse: --no-auto-pack and --lang are consumed",
          "[cli][1.5.0-dev.3]") {
    auto build = TestArgs({"build", "--no-auto-pack"}).parse();
    REQUIRE(build.cmd == Command::ProjectBuild);
    REQUIRE(build.build_opts.no_auto_pack);
    REQUIRE(build.build_opts.allow_auto_pack);
    auto lang = TestArgs({"--lang", "zh", "version"}).parse();
    REQUIRE(lang.cmd == Command::Version);
    auto lang_eq = TestArgs({"--lang=ja", "version"}).parse();
    REQUIRE(lang_eq.cmd == Command::Version);
}

TEST_CASE("cli parse: --color mid-subcommand is stripped, rest parses", "[cli][0.2.6][color]") {
    ColorModeGuard g;
    auto args = TestArgs({"pkg", "install", "--color=never", "foo.zip"}).parse();
    REQUIRE(args.cmd == Command::PkgInstall);
    REQUIRE(args.install_opts->pkg_file == "foo.zip");
    REQUIRE(ezmk::common::get_color_mode() == ezmk::common::ColorMode::Never);
}

// 1.5.0-dev.1: --config / --no-config are consumed before command parsing.
TEST_CASE("cli parse: --no-config and --config are consumed",
          "[cli][1.5.0-dev.1]") {
    auto no_cfg = TestArgs({"--no-config", "version"}).parse();
    REQUIRE(no_cfg.cmd == Command::Version);
    auto cfg = TestArgs({"--config", "x.toml", "version"}).parse();
    REQUIRE(cfg.cmd == Command::Version);
    auto eq = TestArgs({"--config=x.toml", "version"}).parse();
    REQUIRE(eq.cmd == Command::Version);
}

TEST_CASE("cli parse: --color after -- is NOT consumed (utils passthrough)", "[cli][0.2.6][color]") {
    ColorModeGuard g;
    ezmk::common::set_color_mode(ezmk::common::ColorMode::Auto);
    auto args = TestArgs({"utils", "fmt", "--", "--color=never"}).parse();
    REQUIRE(args.cmd == Command::Utils);
    REQUIRE(args.utils_args.size() == 1);
    REQUIRE(args.utils_args[0] == "--color=never");
    // Color mode untouched because the token was after "--".
    REQUIRE(ezmk::common::get_color_mode() == ezmk::common::ColorMode::Auto);
}

TEST_CASE("cli parse: project run --auto-update", "[cli][gnu]") {
    auto args = TestArgs({"project", "run", "--auto-update"}).parse();
    REQUIRE(args.cmd == Command::ProjectRun);
    REQUIRE(args.build_opts.auto_update == true);
}

TEST_CASE("cli parse: project watch --auto-update", "[cli][gnu]") {
    auto args = TestArgs({"project", "watch", "--auto-update"}).parse();
    REQUIRE(args.cmd == Command::ProjectWatch);
    REQUIRE(args.build_opts.auto_update == true);
}

// ===================================================================
// 1.2.0 — project cc (generate compile_commands.json)
// ===================================================================

TEST_CASE("cli parse: project cc basic", "[cli][1.2.0]") {
    auto args = TestArgs({"project", "cc"}).parse();
    REQUIRE(args.cmd == Command::ProjectCc);
    REQUIRE(args.project_cc_opts.has_value());
    REQUIRE(args.project_cc_opts->output.empty());
    REQUIRE(args.project_cc_opts->profile.empty());
}

TEST_CASE("cli parse: project cc -o custom.json", "[cli][1.2.0]") {
    auto args = TestArgs({"project", "cc", "-o", "custom.json"}).parse();
    REQUIRE(args.cmd == Command::ProjectCc);
    REQUIRE(args.project_cc_opts->output == "custom.json");
}

TEST_CASE("cli parse: project cc --output custom.json", "[cli][1.2.0]") {
    auto args = TestArgs({"project", "cc", "--output", "custom.json"}).parse();
    REQUIRE(args.cmd == Command::ProjectCc);
    REQUIRE(args.project_cc_opts->output == "custom.json");
}

TEST_CASE("cli parse: project cc --output=custom.json", "[cli][1.2.0][gnu]") {
    auto args = TestArgs({"project", "cc", "--output=custom.json"}).parse();
    REQUIRE(args.cmd == Command::ProjectCc);
    REQUIRE(args.project_cc_opts->output == "custom.json");
}

TEST_CASE("cli parse: project cc --profile debug", "[cli][1.2.0]") {
    auto args = TestArgs({"project", "cc", "--profile", "debug"}).parse();
    REQUIRE(args.cmd == Command::ProjectCc);
    REQUIRE(args.project_cc_opts->profile == "debug");
}

TEST_CASE("cli parse: project cc --profile=debug", "[cli][1.2.0][gnu]") {
    auto args = TestArgs({"project", "cc", "--profile=debug"}).parse();
    REQUIRE(args.cmd == Command::ProjectCc);
    REQUIRE(args.project_cc_opts->profile == "debug");
}

TEST_CASE("cli parse: project cc rejects positionals", "[cli][1.2.0]") {
    REQUIRE_THROWS_AS(
        TestArgs({"project", "cc", "foo.json"}).parse(),
        ezmk::defines::fatal_error
    );
}

TEST_CASE("cli parse: project cc missing -o value throws", "[cli][1.2.0][gnu]") {
    REQUIRE_THROWS_AS(
        TestArgs({"project", "cc", "-o"}).parse(),
        ezmk::defines::fatal_error
    );
}

// ===================================================================
// 1.2.0 — project export <target>
// ===================================================================

TEST_CASE("cli parse: project export cmake basic", "[cli][1.2.0]") {
    auto args = TestArgs({"project", "export", "cmake"}).parse();
    REQUIRE(args.cmd == Command::ProjectExport);
    REQUIRE(args.project_export_opts.has_value());
    REQUIRE(args.project_export_opts->target == "cmake");
    REQUIRE(args.project_export_opts->output.empty());
    REQUIRE(args.project_export_opts->overwrite == false);
    REQUIRE(args.project_export_opts->use_glob == true);
}

TEST_CASE("cli parse: project export cmake flags", "[cli][1.2.0]") {
    auto args = TestArgs({"project", "export", "cmake",
                          "-o", "build/CMakeLists.txt",
                          "--overwrite", "--resolve", "--no-glob",
                          "--profile", "debug"}).parse();
    REQUIRE(args.cmd == Command::ProjectExport);
    auto& o = *args.project_export_opts;
    REQUIRE(o.target == "cmake");
    REQUIRE(o.output == "build/CMakeLists.txt");
    REQUIRE(o.overwrite == true);
    REQUIRE(o.resolve == true);
    REQUIRE(o.use_glob == false);
    REQUIRE(o.profile == "debug");
}

TEST_CASE("cli parse: project export --glob explicit", "[cli][1.2.0]") {
    auto args = TestArgs({"project", "export", "cmake", "--glob"}).parse();
    REQUIRE(args.project_export_opts->use_glob == true);
}

TEST_CASE("cli parse: project export unknown target throws", "[cli][1.2.0]") {
    REQUIRE_THROWS_AS(
        TestArgs({"project", "export", "make"}).parse(),
        ezmk::defines::fatal_error
    );
}

TEST_CASE("cli parse: project export with no target throws", "[cli][1.2.0]") {
    REQUIRE_THROWS_AS(
        TestArgs({"project", "export"}).parse(),
        ezmk::defines::fatal_error
    );
}

// 1.4.0-dev.1 — project export vscode (debug config trio)
TEST_CASE("cli parse: project export vscode basic", "[cli][1.4.0-dev.1]") {
    auto args = TestArgs({"project", "export", "vscode"}).parse();
    REQUIRE(args.cmd == Command::ProjectExport);
    REQUIRE(args.project_export_opts.has_value());
    REQUIRE(args.project_export_opts->target == "vscode");
    REQUIRE(args.project_export_opts->overwrite == false);
    REQUIRE(args.project_export_opts->profile.empty());
}

TEST_CASE("cli parse: project export vscode --overwrite --profile", "[cli][1.4.0-dev.1]") {
    auto args = TestArgs({"project", "export", "vscode",
                          "--overwrite", "--profile", "debug"}).parse();
    REQUIRE(args.cmd == Command::ProjectExport);
    auto& o = *args.project_export_opts;
    REQUIRE(o.target == "vscode");
    REQUIRE(o.overwrite == true);
    REQUIRE(o.profile == "debug");
}

TEST_CASE("cli parse: project export vscode --profile=release", "[cli][1.4.0-dev.1]") {
    auto args = TestArgs({"project", "export", "vscode", "--profile=release"}).parse();
    REQUIRE(args.project_export_opts->target == "vscode");
    REQUIRE(args.project_export_opts->profile == "release");
}

TEST_CASE("cli parse: project export vscode rejects cmake-only flags", "[cli][1.4.0-dev.1]") {
    REQUIRE_THROWS_AS(
        TestArgs({"project", "export", "vscode", "--resolve"}).parse(),
        ezmk::defines::fatal_error
    );
    REQUIRE_THROWS_AS(
        TestArgs({"project", "export", "vscode", "-o", "out.json"}).parse(),
        ezmk::defines::fatal_error
    );
    REQUIRE_THROWS_AS(
        TestArgs({"project", "export", "vscode", "--no-glob"}).parse(),
        ezmk::defines::fatal_error
    );
}

TEST_CASE("cli parse: project export unknown target still throws", "[cli][1.4.0-dev.1]") {
    REQUIRE_THROWS_AS(
        TestArgs({"project", "export", "make"}).parse(),
        ezmk::defines::fatal_error
    );
}

// ===================================================================
// 1.2.0-dev.12 — project test options
// ===================================================================

TEST_CASE("cli parse: project test --profile debug", "[cli][1.2.0-dev.12]") {
    auto args = TestArgs({"project", "test", "--profile", "debug"}).parse();
    REQUIRE(args.cmd == Command::ProjectTest);
    REQUIRE(args.test_profile == "debug");
}

TEST_CASE("cli parse: project test --profile=debug", "[cli][1.2.0-dev.12]") {
    auto args = TestArgs({"project", "test", "--profile=release"}).parse();
    REQUIRE(args.cmd == Command::ProjectTest);
    REQUIRE(args.test_profile == "release");
}

TEST_CASE("cli parse: project test without --profile keeps empty", "[cli][1.2.0-dev.12]") {
    auto args = TestArgs({"project", "test", "--framework", "ezmk"}).parse();
    REQUIRE(args.cmd == Command::ProjectTest);
    REQUIRE(args.test_profile.empty());
}

// 1.2.0-dev.11: -v is accepted as an alias for -V (verbose) on project test.
TEST_CASE("cli parse: project test -v is verbose alias", "[cli][1.2.0-dev.11]") {
    auto args = TestArgs({"project", "test", "-v"}).parse();
    REQUIRE(args.cmd == Command::ProjectTest);
    REQUIRE(args.test_verbose == true);
    auto args2 = TestArgs({"project", "test", "-V"}).parse();
    REQUIRE(args2.test_verbose == true);
}

TEST_CASE("cli parse: project test missing --profile value throws", "[cli][1.2.0-dev.12]") {
    REQUIRE_THROWS_AS(
        TestArgs({"project", "test", "--profile"}).parse(),
        ezmk::defines::fatal_error
    );
}

// ===================================================================
// 1.3.2 — project test --report
// ===================================================================

TEST_CASE("cli parse: project test --report junit", "[cli][1.3.2]") {
    auto args = TestArgs({"project", "test", "--report", "junit"}).parse();
    REQUIRE(args.cmd == Command::ProjectTest);
    REQUIRE(args.test_report == "junit");
}

TEST_CASE("cli parse: project test --report junit:custom path", "[cli][1.3.2]") {
    auto args = TestArgs({"project", "test", "--report", "junit:out/custom.xml"}).parse();
    REQUIRE(args.cmd == Command::ProjectTest);
    REQUIRE(args.test_report == "junit:out/custom.xml");
}

TEST_CASE("cli parse: project test --report empty format throws", "[cli][1.3.2]") {
    // ":out.xml" has an empty format segment; whitespace-only is invalid too.
    REQUIRE_THROWS_AS(
        TestArgs({"project", "test", "--report", ":out.xml"}).parse(),
        ezmk::defines::fatal_error);
    REQUIRE_THROWS_AS(
        TestArgs({"project", "test", "--report", " "}).parse(),
        ezmk::defines::fatal_error);
}

TEST_CASE("cli parse: project test -w --report → WorkspaceTest passthrough", "[cli][1.3.2]") {
    auto args = TestArgs({"project", "test", "-w", "--report", "junit"}).parse();
    REQUIRE(args.cmd == Command::WorkspaceTest);
    REQUIRE(args.workspace_opts.has_value());
    REQUIRE(args.workspace_opts->test_report == "junit");
}

TEST_CASE("cli parse: workspace test --report junit", "[cli][1.3.2]") {
    auto args = TestArgs({"workspace", "test", "--report", "junit"}).parse();
    REQUIRE(args.cmd == Command::WorkspaceTest);
    REQUIRE(args.workspace_opts.has_value());
    REQUIRE(args.workspace_opts->test_report == "junit");
}

TEST_CASE("cli parse: --report rejected on non-test workspace commands", "[cli][1.3.2]") {
    REQUIRE_THROWS_AS(
        TestArgs({"workspace", "build", "--report", "junit"}).parse(),
        ezmk::defines::fatal_error);
    REQUIRE_THROWS_AS(
        TestArgs({"workspace", "clean", "--report", "junit"}).parse(),
        ezmk::defines::fatal_error);
    REQUIRE_THROWS_AS(
        TestArgs({"project", "build", "-w", "--report", "junit"}).parse(),
        ezmk::defines::fatal_error);
    REQUIRE_THROWS_AS(
        TestArgs({"project", "clean", "-w", "--report", "junit"}).parse(),
        ezmk::defines::fatal_error);
}

// ===================================================================
// 1.3.4 — project watch --run / -r
// ===================================================================

TEST_CASE("cli parse: project watch --run / -r", "[cli][1.3.4]") {
    auto a = TestArgs({"watch", "--run"}).parse();
    REQUIRE(a.cmd == Command::ProjectWatch);
    REQUIRE(a.watch_run == true);

    auto b = TestArgs({"project", "watch", "-r"}).parse();
    REQUIRE(b.cmd == Command::ProjectWatch);
    REQUIRE(b.watch_run == true);

    // Default: no --run → flag stays off (behavior unchanged).
    auto c = TestArgs({"watch"}).parse();
    REQUIRE(c.cmd == Command::ProjectWatch);
    REQUIRE(c.watch_run == false);

    // Orthogonal to --no-build-on-start.
    auto d = TestArgs({"watch", "--no-build-on-start", "--run"}).parse();
    REQUIRE(d.watch_no_build_on_start == true);
    REQUIRE(d.watch_run == true);
}

// ===================================================================
// 1.4.0-dev.5 — project watch --run -- <args> (positional pass-through)
// ===================================================================

TEST_CASE("cli parse: project watch forwards args after --", "[cli][1.4.0-dev.5]") {
    // `watch --run -- <args>` → program_args (like project run).
    auto a = TestArgs({"watch", "--run", "--", "--verbose", "input.txt"}).parse();
    REQUIRE(a.cmd == Command::ProjectWatch);
    REQUIRE(a.watch_run == true);
    REQUIRE(a.program_args.size() == 2);
    REQUIRE(a.program_args[0] == "--verbose");
    REQUIRE(a.program_args[1] == "input.txt");

    // Positionals without explicit -- are also captured (unlike before,
    // watch no longer rejects them — parse_options treats non-option tokens
    // as positionals, so `watch --run foo` ≡ `watch --run -- foo`).
    auto b = TestArgs({"project", "watch", "--run", "foo"}).parse();
    REQUIRE(b.cmd == Command::ProjectWatch);
    REQUIRE(b.watch_run == true);
    REQUIRE(b.program_args.size() == 1);
    REQUIRE(b.program_args[0] == "foo");

    // No positionals → empty (behavior unchanged).
    auto c = TestArgs({"watch", "--run"}).parse();
    REQUIRE(c.program_args.empty());
}

// ===================================================================
// 1.3.5 — project pack --format <tar.gz|zip>
// ===================================================================

TEST_CASE("cli parse: project pack --format", "[cli][1.3.5]") {
    // Default: tar.gz (unchanged behavior).
    auto d = TestArgs({"project", "pack"}).parse();
    REQUIRE(d.cmd == Command::ProjectPack);
    REQUIRE(d.project_pack_opts.has_value());
    REQUIRE(d.project_pack_opts->format == "tar.gz");

    auto z = TestArgs({"project", "pack", "--format", "zip"}).parse();
    REQUIRE(z.project_pack_opts->format == "zip");

    auto up = TestArgs({"project", "pack", "--format", "ZIP"}).parse();
    REQUIRE(up.project_pack_opts->format == "zip");  // case-insensitive

    auto t = TestArgs({"project", "pack", "--format", "tar.gz"}).parse();
    REQUIRE(t.project_pack_opts->format == "tar.gz");

    // 1.4.0-dev.5: `tgz` is a case-insensitive alias for `tar.gz` (normalized
    // at parse time; the archive name stays name-version.tar.gz).
    auto tg = TestArgs({"project", "pack", "--format", "tgz"}).parse();
    REQUIRE(tg.project_pack_opts->format == "tar.gz");
    auto tg_up = TestArgs({"project", "pack", "--format", "TGZ"}).parse();
    REQUIRE(tg_up.project_pack_opts->format == "tar.gz");
    auto tg_mix = TestArgs({"project", "pack", "--format", "Tgz"}).parse();
    REQUIRE(tg_mix.project_pack_opts->format == "tar.gz");

    // Invalid formats are still rejected at parse time.
    REQUIRE_THROWS_AS(
        TestArgs({"project", "pack", "--format", "deb"}).parse(),
        ezmk::defines::fatal_error);
    REQUIRE_THROWS_AS(
        TestArgs({"project", "pack", "--format", "7z"}).parse(),
        ezmk::defines::fatal_error);
}

// ===================================================================
// 1.4.0-dev.5 — workspace watch
// ===================================================================

TEST_CASE("cli parse: workspace watch", "[cli][1.4.0-dev.5]") {
    auto args = TestArgs({"workspace", "watch"}).parse();
    REQUIRE(args.cmd == Command::WorkspaceWatch);
    REQUIRE(args.workspace_opts.has_value());
    REQUIRE(args.workspace_opts->watch_run == false);
    REQUIRE(args.workspace_opts->members.empty());
}

TEST_CASE("cli parse: workspace watch flags", "[cli][1.4.0-dev.5]") {
    // -j / --member / --run / --stop-on-error are accepted.
    auto args = TestArgs({"workspace", "watch", "-j", "2", "--member", "tool-a",
                          "--run"}).parse();
    REQUIRE(args.cmd == Command::WorkspaceWatch);
    REQUIRE(args.workspace_opts.has_value());
    REQUIRE(args.workspace_opts->jobs == 2);
    REQUIRE(args.workspace_opts->members.size() == 1);
    REQUIRE(args.workspace_opts->members[0] == "tool-a");
    REQUIRE(args.workspace_opts->watch_run == true);
    REQUIRE(args.workspace_opts->stop_on_error == false);  // not passed

    // --stop-on-error is accepted (and forwarded to the scheduler).
    auto s = TestArgs({"workspace", "watch", "--stop-on-error"}).parse();
    REQUIRE(s.cmd == Command::WorkspaceWatch);
    REQUIRE(s.workspace_opts->stop_on_error == true);

    // -r shorthand ≡ --run.
    auto b = TestArgs({"workspace", "watch", "-r"}).parse();
    REQUIRE(b.cmd == Command::WorkspaceWatch);
    REQUIRE(b.workspace_opts->watch_run == true);

    // Positionals are rejected.
    REQUIRE_THROWS_AS(
        TestArgs({"workspace", "watch", "extra"}).parse(), ezmk::defines::fatal_error);
}

TEST_CASE("cli parse: watch -w redirects to workspace watch (1.4.0-dev.5)", "[cli][1.4.0-dev.5]") {
    // `ezmk watch -w` ≡ `ezmk workspace watch`.
    auto args = TestArgs({"watch", "-w"}).parse();
    REQUIRE(args.cmd == Command::WorkspaceWatch);
    REQUIRE(args.workspace_opts.has_value());

    auto b = TestArgs({"watch", "-w", "--run", "--member", "libs/x"}).parse();
    REQUIRE(b.cmd == Command::WorkspaceWatch);
    REQUIRE(b.workspace_opts->watch_run == true);
    REQUIRE(b.workspace_opts->members.size() == 1);

    // project-watch-only flags stay project-scoped (no -w → ProjectWatch).
    auto c = TestArgs({"watch", "--no-build-on-start"}).parse();
    REQUIRE(c.cmd == Command::ProjectWatch);

    // --no-build-on-start is workspace-foreign → rejected under -w.
    REQUIRE_THROWS_AS(
        TestArgs({"watch", "-w", "--no-build-on-start"}).parse(),
        ezmk::defines::fatal_error);
}

TEST_CASE("cli parse: workspace watch alias ww (1.4.0-dev.5)", "[cli][1.4.0-dev.5][alias]") {
    auto args = TestArgs({"ww", "--run"}).parse();
    REQUIRE(args.cmd == Command::WorkspaceWatch);
    REQUIRE(args.workspace_opts.has_value());
    REQUIRE(args.workspace_opts->watch_run == true);

    // Positionals after -- are rejected (member-level pass-through only).
    REQUIRE_THROWS_AS(
        TestArgs({"workspace", "watch", "--", "arg"}).parse(), ezmk::defines::fatal_error);
}

// 1.4.0-dev.7 — workspace scan
TEST_CASE("cli parse: workspace scan defaults", "[cli][1.4.0-dev.7]") {
    auto args = TestArgs({"workspace", "scan"}).parse();
    REQUIRE(args.cmd == Command::WorkspaceScan);
    REQUIRE(args.workspace_scan_opts.has_value());
    REQUIRE(args.workspace_scan_opts->dir.empty());       // default = cwd
    REQUIRE(args.workspace_scan_opts->dry_run == false);
    REQUIRE(args.workspace_scan_opts->assume_yes == false);
}

TEST_CASE("cli parse: workspace scan dir + flags", "[cli][1.4.0-dev.7]") {
    auto args = TestArgs({"workspace", "scan", "sub/dir", "--dry-run", "-y"}).parse();
    REQUIRE(args.cmd == Command::WorkspaceScan);
    REQUIRE(args.workspace_scan_opts->dir == "sub/dir");
    REQUIRE(args.workspace_scan_opts->dry_run == true);
    REQUIRE(args.workspace_scan_opts->assume_yes == true);

    // flag spelling variants
    auto b = TestArgs({"workspace", "scan", "--yes"}).parse();
    REQUIRE(b.workspace_scan_opts->assume_yes == true);
    auto c = TestArgs({"workspace", "scan", "--dry-run"}).parse();
    REQUIRE(c.workspace_scan_opts->dry_run == true);
}

TEST_CASE("cli parse: workspace scan alias ws (1.4.0-dev.7)", "[cli][1.4.0-dev.7][alias]") {
    auto args = TestArgs({"ws", "--dry-run"}).parse();
    REQUIRE(args.cmd == Command::WorkspaceScan);
    REQUIRE(args.workspace_scan_opts->dry_run == true);

    auto v = TestArgs({"ws", "-v"}).parse();
    REQUIRE(v.cmd == Command::WorkspaceScan);
    REQUIRE(v.shorthand_expansion == "ws → workspace scan");

    // command-position restriction unchanged: `workspace ws` is unknown.
    REQUIRE_THROWS_AS(TestArgs({"workspace", "ws"}).parse(), ezmk::defines::fatal_error);
}

TEST_CASE("cli parse: workspace scan rejects bad input", "[cli][1.4.0-dev.7]") {
    // more than one positional (scan dir)
    REQUIRE_THROWS_AS(TestArgs({"workspace", "scan", "a", "b"}).parse(),
                      ezmk::defines::fatal_error);
    // unknown flag
    REQUIRE_THROWS_AS(TestArgs({"workspace", "scan", "--bogus"}).parse(),
                      ezmk::defines::fatal_error);
    // -w is not a scan option (scan is not a redirect target)
    REQUIRE_THROWS_AS(TestArgs({"workspace", "scan", "-w"}).parse(),
                      ezmk::defines::fatal_error);
}

TEST_CASE("cli: pkg install default scope from settings",
          "[cli][1.5.0-dev.5]") {
    namespace fs = std::filesystem;
    auto tmp = fs::temp_directory_path() / "ezmk_cli_scope.toml";
    { std::ofstream(tmp) << "[settings]\ndefault_pkg_scope = \"user\"\n"; }
    std::string p = tmp.string();
    const char* av[] = {"ezmk", "--config", p.c_str(), "version"};
    ezmk::config::reset_runtime_config_for_test();
    ezmk::config::load_runtime_config(4, av);

    auto a = TestArgs({"pkg", "install", "foo.zip"}).parse();
    REQUIRE(a.cmd == Command::PkgInstall);
    REQUIRE(a.install_opts.has_value());
    REQUIRE(a.install_opts->scope == Scope::User);

    ezmk::config::reset_runtime_config_for_test();
    fs::remove(tmp);
}

// 1.5.5: config group CLI matrix.
TEST_CASE("cli parse: config group subcommands and scopes (1.5.5)",
          "[cli][1.5.5]") {
    auto show = TestArgs({"config", "show"}).parse();
    REQUIRE(show.cmd == Command::ConfigShow);
    REQUIRE(show.config_opts.has_value());
    CHECK(show.config_opts->scope == Scope::User);
    CHECK_FALSE(show.config_opts->editor_explicit);
    CHECK(show.config_opts->editor.empty());
    CHECK_FALSE(show.config_opts->no_backup);

    auto show_g = TestArgs({"config", "show", "--global"}).parse();
    REQUIRE(show_g.cmd == Command::ConfigShow);
    REQUIRE(show_g.config_opts->scope == Scope::Global);
    auto show_u = TestArgs({"config", "show", "--user"}).parse();
    REQUIRE(show_u.config_opts->scope == Scope::User);

    auto edit = TestArgs({"config", "edit", "--global", "--editor=code --wait"}).parse();
    REQUIRE(edit.cmd == Command::ConfigEdit);
    REQUIRE(edit.config_opts.has_value());
    CHECK(edit.config_opts->scope == Scope::Global);
    CHECK(edit.config_opts->editor_explicit);
    CHECK(edit.config_opts->editor == "code --wait");   // never split into argv
    CHECK_FALSE(edit.config_opts->no_backup);
    auto edit2 = TestArgs({"config", "edit", "--editor", "my editor.exe"}).parse();
    CHECK(edit2.config_opts->editor_explicit);
    CHECK(edit2.config_opts->editor == "my editor.exe");

    auto reset = TestArgs({"config", "reset", "--no_backup"}).parse();
    REQUIRE(reset.cmd == Command::ConfigReset);
    REQUIRE(reset.config_opts.has_value());
    CHECK(reset.config_opts->scope == Scope::User);
    CHECK(reset.config_opts->no_backup);
    auto reset_g = TestArgs({"config", "reset", "--global", "--no_backup"}).parse();
    CHECK(reset_g.config_opts->scope == Scope::Global);
    CHECK(reset_g.config_opts->no_backup);

    // Scope flags are mutually exclusive for every subcommand.
    REQUIRE_THROWS_AS(TestArgs({"config", "show", "--user", "--global"}).parse(), ezmk::defines::fatal_error);
    REQUIRE_THROWS_AS(TestArgs({"config", "edit", "--global", "--user"}).parse(), ezmk::defines::fatal_error);
    REQUIRE_THROWS_AS(TestArgs({"config", "reset", "--user", "--global"}).parse(), ezmk::defines::fatal_error);

    // Subcommand-specific flags and unknown / missing / extra values.
    REQUIRE_THROWS_AS(TestArgs({"config"}).parse(), ezmk::defines::fatal_error);
    REQUIRE_THROWS_AS(TestArgs({"config", "frobnicate"}).parse(), ezmk::defines::fatal_error);
    REQUIRE_THROWS_AS(TestArgs({"config", "show", "--editor=nano"}).parse(), ezmk::defines::fatal_error);
    REQUIRE_THROWS_AS(TestArgs({"config", "show", "--no_backup"}).parse(), ezmk::defines::fatal_error);
    REQUIRE_THROWS_AS(TestArgs({"config", "edit", "--no_backup"}).parse(), ezmk::defines::fatal_error);
    REQUIRE_THROWS_AS(TestArgs({"config", "reset", "--editor=nano"}).parse(), ezmk::defines::fatal_error);
    REQUIRE_THROWS_AS(TestArgs({"config", "edit", "--editor"}).parse(), ezmk::defines::fatal_error);
    REQUIRE_THROWS_AS(TestArgs({"config", "show", "extra"}).parse(), ezmk::defines::fatal_error);
    REQUIRE_THROWS_AS(TestArgs({"config", "edit", "extra"}).parse(), ezmk::defines::fatal_error);
    REQUIRE_THROWS_AS(TestArgs({"config", "reset", "extra"}).parse(), ezmk::defines::fatal_error);

    // The config group edits only the standard user/global paths, never --config.
    REQUIRE_THROWS_AS(TestArgs({"--config", "x.toml", "config", "show"}).parse(), ezmk::defines::fatal_error);
    REQUIRE_THROWS_AS(TestArgs({"config", "show", "--config", "x.toml"}).parse(), ezmk::defines::fatal_error);
    REQUIRE_THROWS_AS(TestArgs({"--no-config", "config", "reset"}).parse(), ezmk::defines::fatal_error);
    REQUIRE_THROWS_AS(TestArgs({"config", "edit", "--config=x.toml"}).parse(), ezmk::defines::fatal_error);
}

TEST_CASE("cli: config group pre-load scans skip global options (1.5.5)",
          "[cli][1.5.5]") {
    auto a = TestArgs({"config", "show"});
    CHECK(config_group_invocation(a.argc(), a.argv_data()));
    CHECK_FALSE(config_group_has_file_override(a.argc(), a.argv_data()));

    auto b = TestArgs({"--color", "always", "config", "edit"});
    CHECK(config_group_invocation(b.argc(), b.argv_data()));
    CHECK_FALSE(config_group_has_file_override(b.argc(), b.argv_data()));

    auto c = TestArgs({"--color=never", "config", "reset", "--config", "x.toml"});
    CHECK(config_group_invocation(c.argc(), c.argv_data()));
    CHECK(config_group_has_file_override(c.argc(), c.argv_data()));

    auto d = TestArgs({"project", "config"});
    CHECK_FALSE(config_group_invocation(d.argc(), d.argv_data()));

    auto e = TestArgs({"--config", "x.toml", "version"});
    CHECK_FALSE(config_group_invocation(e.argc(), e.argv_data()));
    CHECK_FALSE(config_group_has_file_override(e.argc(), e.argv_data()));

    auto f = TestArgs({"config", "show", "--", "--config"});
    CHECK(config_group_invocation(f.argc(), f.argv_data()));
    CHECK_FALSE(config_group_has_file_override(f.argc(), f.argv_data()));
}

