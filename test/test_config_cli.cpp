// 1.5.5: tests for ezmk config show / edit / reset.
#define CATCH_AMALGAMATED_CUSTOM_MAIN
#include "catch2.hpp"
#include "test_helpers.hpp"
#include "test_integration_helpers.hpp"
#include "ezmk/common/cli/cli.hpp"
#include "ezmk/config/config.hpp"
#include "ezmk/common/util.hpp"
#include "toml.hpp"

#include <chrono>
#include <cstdlib>
#include <ctime>
#include <fstream>
#include <regex>
#include <string>
#include <vector>

#ifdef EZMK_WIN
#include <io.h>
#else
#include <sys/stat.h>
#include <unistd.h>
#endif

using namespace ezi;

namespace {

struct RuntimeConfigResetGuard {
    RuntimeConfigResetGuard() { ezmk::config::reset_runtime_config_for_test(); }
    ~RuntimeConfigResetGuard() { ezmk::config::reset_runtime_config_for_test(); }
};

fs::path editor_path_for(const fs::path& dir, const std::string& stem) {
#ifdef EZMK_WIN
    return dir / (stem + ".cmd");
#else
    return dir / stem;
#endif
}

// A working fake editor: records its invocation by appending "#edited" to the
// file whose path it receives as argv[1].
fs::path write_working_editor(const fs::path& dir, const std::string& stem) {
    fs::create_directories(dir);
    fs::path p = editor_path_for(dir, stem);
#ifdef EZMK_WIN
    std::ofstream out(p, std::ios::binary);
    out << "@echo off\r\n"
        << "set \"target=%~1\"\r\n"
        << "echo #edited>>\"%target%\"\r\n"
        << "exit /b 0\r\n";
#else
    std::ofstream out(p, std::ios::binary);
    out << "#!/bin/sh\n"
        << "printf '%s\\n' '#edited' >> \"$1\"\n"
        << "exit 0\n";
    out.close();
    fs::permissions(p, fs::perms::owner_all, fs::perm_options::replace);
#endif
    return p;
}

fs::path write_failing_editor(const fs::path& dir, const std::string& stem) {
    fs::create_directories(dir);
    fs::path p = editor_path_for(dir, stem);
#ifdef EZMK_WIN
    std::ofstream out(p, std::ios::binary);
    out << "@echo off\r\nexit /b 7\r\n";
#else
    std::ofstream out(p, std::ios::binary);
    out << "#!/bin/sh\nexit 7\n";
    out.close();
    fs::permissions(p, fs::perms::owner_all, fs::perm_options::replace);
#endif
    return p;
}

std::string toml_literal(const std::string& value) {
    // Paths from TempDir contain no apostrophes.
    return "'" + value + "'";
}

std::string utc_stamp(std::time_t t) {
    std::tm tm{};
#ifdef EZMK_WIN
    gmtime_s(&tm, &t);
#else
    gmtime_r(&t, &tm);
#endif
    char buf[32];
    std::strftime(buf, sizeof(buf), "%Y%m%d-%H%M%S", &tm);
    return buf;
}

std::vector<fs::path> list_backups(const fs::path& dir) {
    std::vector<fs::path> out;
    if (!fs::exists(dir)) return out;
    for (const auto& e : fs::directory_iterator(dir)) {
        const std::string name = e.path().filename().string();
        if (name.rfind("config.toml.bak.", 0) == 0) out.push_back(e.path());
    }
    return out;
}

fs::path write_show_output(const fs::path& tmp, const std::string& text,
                           const char* name) {
    fs::path p = tmp / name;
    std::ofstream out(p, std::ios::binary);
    out << text;
    return p;
}

} // namespace

// ---------------------------------------------------------------------------
// show: merged effective configuration (unit)
// ---------------------------------------------------------------------------

TEST_CASE("config show: effective TOML merges global then user (1.5.5)",
          "[config][1.5.5]") {
    TempDir tmp;
    fs::path gdir = tmp.path / "global";
    fs::path udir = tmp.path / "user";
    std::string gs = gdir.string(), us = udir.string();
    EnvGuard gg("EZMK_GLOBAL_CONFIG_DIR", gs.c_str());
    EnvGuard uu("EZMK_USER_CONFIG_DIR", us.c_str());
    EnvGuard ci("EZMK_CI_MODE", "normal");

    const std::string defaults = ezmk::config::render_effective_config_toml();
    auto td = toml::parse_file(write_show_output(tmp.path, defaults, "d.toml").string());
    REQUIRE(td["settings"]["build_dir"].value<std::string>() == "build");
    REQUIRE(td["settings"]["default_jobs"].value<int64_t>() == 0);
    REQUIRE(td["settings"]["editor"].value<std::string>() == "");
    CHECK(td["settings"]["ci_mode"].value<std::string>() == "off"); // env is not file layer
    CHECK(td["base_dir"]["installed_packages"].value<std::string>() == "");

    // 1.5.5: stdout must be stable/diffable in declaration order, not
    // alphabetized by toml::table. Check every emitted key, including the
    // section order.
    CHECK(defaults.rfind("[settings]\n", 0) == 0);
    CHECK(defaults.find("[settings]") < defaults.find("[base_dir]"));
    const std::vector<std::string> settings_order = {
        "natural_language", "color_mode", "color_theme", "log_level",
        "ci_mode", "compiler_output", "linker_output", "cxx", "cc",
        "linker", "use_cache", "network_timeout", "retries", "proxy",
        "install_prefix", "initial_commit", "auto_init_git", "gen_gitignore",
        "gen_readme", "gen_agent_md", "gen_agent_skills",
        "default_project_type", "default_language", "default_project_version",
        "default_compile_flags", "build_dir", "default_jobs", "test_timeout",
        "test_report_dir", "watch_debounce_ms", "watch_ignore", "pack_format",
        "pack_output_dir", "pack_name", "pack_exclude", "default_pkg_scope",
        "auto_install_deps", "scan_skip_dirs", "git_path", "editor", "auto_pack"};
    for (size_t i = 0; i < settings_order.size(); ++i) {
        const std::string token = settings_order[i] + " = ";
        const size_t pos = defaults.find(token);
        REQUIRE(pos != std::string::npos);
        if (i) CHECK(defaults.find(settings_order[i - 1] + " = ") < pos);
    }
    const std::vector<std::string> base_dir_order = {
        "installed_packages", "repo_cache", "examples", "logs"};
    for (size_t i = 0; i < base_dir_order.size(); ++i) {
        const size_t pos = defaults.find(base_dir_order[i] + " = ");
        REQUIRE(pos != std::string::npos);
        if (i) CHECK(defaults.find(base_dir_order[i - 1] + " = ") < pos);
    }

    fs::create_directories(gdir);
    fs::create_directories(udir);
    {
        std::ofstream out(gdir / "config.toml", std::ios::binary);
        out << "[settings]\n"
               "build_dir = \"out-global\"\n"
               "default_jobs = 4\n"
               "\n[base_dir]\n"
               "installed_packages = \"g/pkg\"\n"
               "repo_cache = \"g/repo\"\n";
    }
    {
        std::ofstream out(udir / "config.toml", std::ios::binary);
        out << "[settings]\n"
               "default_jobs = 8\n"
               "\n[base_dir]\n"
               "installed_packages = \"u/pkg\"\n";
    }

    const std::string merged = ezmk::config::render_effective_config_toml();
    auto tm = toml::parse_file(write_show_output(tmp.path, merged, "m.toml").string());
    CHECK(tm["settings"]["build_dir"].value<std::string>() == "out-global");
    CHECK(tm["settings"]["default_jobs"].value<int64_t>() == 8);
    CHECK(tm["settings"]["ci_mode"].value<std::string>() == "off");
    CHECK(fs::path(tm["base_dir"]["installed_packages"].value<std::string>().value()).lexically_normal()
          == (udir / "u/pkg").lexically_normal());
    CHECK(fs::path(tm["base_dir"]["repo_cache"].value<std::string>().value()).lexically_normal()
          == (gdir / "g/repo").lexically_normal());

    const std::string gonly = ezmk::config::render_effective_config_toml(true);
    auto tg = toml::parse_file(write_show_output(tmp.path, gonly, "g.toml").string());
    CHECK(tg["settings"]["default_jobs"].value<int64_t>() == 4);
    CHECK(fs::path(tg["base_dir"]["installed_packages"].value<std::string>().value()).lexically_normal()
          == (gdir / "g/pkg").lexically_normal());
    CHECK(fs::path(tg["base_dir"]["repo_cache"].value<std::string>().value()).lexically_normal()
          == (gdir / "g/repo").lexically_normal());
}

// ---------------------------------------------------------------------------
// editor resolution (unit)
// ---------------------------------------------------------------------------

TEST_CASE("config editor: explicit command is authoritative (1.5.5)",
          "[util][1.5.5]") {
    RuntimeConfigResetGuard rr;
    TempDir tmp;
    fs::path chosen = write_working_editor(tmp.path / "ed", "chosen");
    fs::path env_ed = write_working_editor(tmp.path / "ed", "from-env");
    std::string env_s = env_ed.string();
    EnvGuard ee("EZMK_EDITOR", env_s.c_str());

    auto l = ezmk::common::find_config_editor(chosen.string());
    REQUIRE_FALSE(l.command.empty());
    CHECK(fs::equivalent(l.command, chosen));
    REQUIRE(l.tried.size() == 1);

    auto invalid = ezmk::common::find_config_editor(chosen.string() + " --wait");
    REQUIRE(invalid.command.empty());
    CHECK(invalid.rejected_whitespace);
    REQUIRE(invalid.tried.size() == 1);
    CHECK(invalid.tried[0] == chosen.string() + " --wait"); // no fallback to env

    auto empty = ezmk::common::find_config_editor("");
    REQUIRE_FALSE(empty.command.empty());
    CHECK(fs::equivalent(empty.command, env_ed));
}

#ifndef EZMK_WIN
TEST_CASE("config editor: POSIX precedence is EZMK_EDITOR, VISUAL, EDITOR, settings (1.5.5)",
          "[util][config][1.5.5]") {
    RuntimeConfigResetGuard rr;
    TempDir tmp;
    fs::path bin = tmp.path / "bin";
    write_working_editor(bin, "nano"); // candidate must lose to all configured sources
    fs::path from_ezmk = write_working_editor(tmp.path / "ed", "from_ezmk");
    fs::path from_visual = write_working_editor(tmp.path / "ed", "from_visual");
    fs::path from_editor = write_working_editor(tmp.path / "ed", "from_editor");
    fs::path from_settings = write_working_editor(tmp.path / "ed", "from_settings");

    fs::path udir = tmp.path / "user";
    fs::path gdir = tmp.path / "global";
    fs::create_directories(udir);
    {
        std::ofstream out(udir / "config.toml", std::ios::binary);
        out << "[settings]\neditor = " << toml_literal(from_settings.string()) << "\n";
    }
    std::string us = udir.string(), gs = gdir.string(), bs = bin.string();
    EnvGuard gu("EZMK_USER_CONFIG_DIR", us.c_str());
    EnvGuard gg("EZMK_GLOBAL_CONFIG_DIR", gs.c_str());
    EnvGuard path("PATH", bs.c_str());
    EnvGuard clear_e("EZMK_EDITOR", nullptr);
    EnvGuard clear_v("VISUAL", nullptr);
    EnvGuard clear_d("EDITOR", nullptr);
    const char* av[] = {"ezmk", "version"};
    ezmk::config::load_runtime_config(2, av);
    REQUIRE(ezmk::config::runtime_config().settings.editor == from_settings.string());

    std::string es = from_ezmk.string(), vs = from_visual.string(), ds = from_editor.string();
    {
        EnvGuard ee("EZMK_EDITOR", es.c_str());
        EnvGuard vv("VISUAL", vs.c_str());
        EnvGuard dd("EDITOR", ds.c_str());
        auto l = ezmk::common::find_config_editor("");
        REQUIRE(fs::equivalent(l.command, from_ezmk));
    }
    {
        EnvGuard vv("VISUAL", vs.c_str());
        EnvGuard dd("EDITOR", ds.c_str());
        auto l = ezmk::common::find_config_editor("");
        REQUIRE(fs::equivalent(l.command, from_visual));
    }
    {
        EnvGuard dd("EDITOR", ds.c_str());
        auto l = ezmk::common::find_config_editor("");
        REQUIRE(fs::equivalent(l.command, from_editor));
    }
    auto by_settings = ezmk::common::find_config_editor("");
    REQUIRE(fs::equivalent(by_settings.command, from_settings));
}
#else
TEST_CASE("config editor: Windows ignores VISUAL and EDITOR (1.5.5)",
          "[util][config][1.5.5]") {
    RuntimeConfigResetGuard rr;
    TempDir tmp;
    fs::path from_ezmk = write_working_editor(tmp.path / "ed", "from_ezmk");
    fs::path from_visual = write_working_editor(tmp.path / "ed", "from_visual");
    fs::path from_editor = write_working_editor(tmp.path / "ed", "from_editor");
    fs::path from_settings = write_working_editor(tmp.path / "ed", "from_settings");
    fs::path bin = tmp.path / "bin";
    write_working_editor(bin, "edit"); // candidate must lose to settings
    fs::path udir = tmp.path / "user";
    fs::path gdir = tmp.path / "global";
    fs::create_directories(udir);
    {
        std::ofstream out(udir / "config.toml", std::ios::binary);
        out << "[settings]\neditor = " << toml_literal(from_settings.string()) << "\n";
    }
    std::string us = udir.string(), gs = gdir.string(), bs = bin.string();
    EnvGuard gu("EZMK_USER_CONFIG_DIR", us.c_str());
    EnvGuard gg("EZMK_GLOBAL_CONFIG_DIR", gs.c_str());
    EnvGuard path("PATH", bs.c_str());
    EnvGuard clear_e("EZMK_EDITOR", nullptr);
    EnvGuard clear_v("VISUAL", nullptr);
    EnvGuard clear_d("EDITOR", nullptr);
    const char* av[] = {"ezmk", "version"};
    ezmk::config::load_runtime_config(2, av);

    std::string es = from_ezmk.string(), vs = from_visual.string(), ds = from_editor.string();
    {
        EnvGuard ee("EZMK_EDITOR", es.c_str());
        EnvGuard vv("VISUAL", vs.c_str());
        EnvGuard dd("EDITOR", ds.c_str());
        auto l = ezmk::common::find_config_editor("");
        REQUIRE(fs::equivalent(l.command, from_ezmk));
    }
    // EZMK_EDITOR is cleared; VISUAL/EDITOR are set but must be ignored.
    {
        EnvGuard vv("VISUAL", vs.c_str());
        EnvGuard dd("EDITOR", ds.c_str());
        auto l = ezmk::common::find_config_editor("");
        REQUIRE(fs::equivalent(l.command, from_settings));
    }
}
#endif

TEST_CASE("config editor: platform candidate order and all-unavailable result (1.5.5)",
          "[util][1.5.5]") {
    RuntimeConfigResetGuard rr;
    TempDir tmp;
    fs::path bin = tmp.path / "bin";
#ifdef EZMK_WIN
    const std::string first = "edit";
    const std::string last = "notepad";
#else
    const std::string first = "nano";
    const std::string last = "emacs";
#endif
    fs::path first_path = write_working_editor(bin, first);
    std::string bs = bin.string();
    EnvGuard path("PATH", bs.c_str());
    EnvGuard clear_e("EZMK_EDITOR", nullptr);
    EnvGuard clear_v("VISUAL", nullptr);
    EnvGuard clear_d("EDITOR", nullptr);

    auto found = ezmk::common::find_config_editor("");
    REQUIRE_FALSE(found.command.empty());
    CHECK(fs::equivalent(found.command, first_path));
    REQUIRE(found.tried.size() == 1);
    CHECK(found.tried[0] == first);

    fs::remove(first_path);
    fs::path empty = tmp.path / "empty";
    fs::create_directories(empty);
    std::string es = empty.string();
    EnvGuard path2("PATH", es.c_str());
    auto none = ezmk::common::find_config_editor("");
    CHECK(none.command.empty());
    CHECK_FALSE(none.rejected_whitespace);
    REQUIRE(none.tried.size() == 7);
    CHECK(none.tried.front() == first);
    CHECK(none.tried.back() == last);
}

// ---------------------------------------------------------------------------
// integration: real binary with isolated config directories
// ---------------------------------------------------------------------------

TEST_CASE("integration: config show writes TOML to stdout without ANSI (1.5.5)",
          "[integration][config][1.5.5]") {
    TempDir tmp;
    fs::path gdir = tmp.path / "global";
    fs::path udir = tmp.path / "user";
    std::string gs = gdir.string(), us = udir.string();
    EnvGuard gg("EZMK_GLOBAL_CONFIG_DIR", gs.c_str());
    EnvGuard uu("EZMK_USER_CONFIG_DIR", us.c_str());
    EnvGuard lang("EZMK_LANG", "en");
    EnvGuard ci("EZMK_CI_MODE", nullptr);

    auto r = run_ezmk("config show", tmp.path);
    REQUIRE(r.exit_code == 0);
    CHECK(r.out.find("[settings]") != std::string::npos);
    CHECK(r.out.find('\x1b') == std::string::npos);
    CHECK(r.out.find("default_jobs = 0") != std::string::npos);
    REQUIRE_FALSE(fs::exists(ezmk::config::default_user_config_file()));
    REQUIRE_FALSE(fs::exists(ezmk::config::default_global_config_file()));

    fs::create_directories(udir);
    {
        std::ofstream out(udir / "config.toml", std::ios::binary);
        out << "[settings]\ndefault_jobs = 8\n";
    }
    auto r2 = run_ezmk("config show", tmp.path);
    REQUIRE(r2.exit_code == 0);
    CHECK(r2.out.find('\x1b') == std::string::npos);
    auto t2 = toml::parse_file(write_show_output(tmp.path, r2.out, "show.toml").string());
    CHECK(t2["settings"]["default_jobs"].value<int64_t>() == 8);
    CHECK(t2["settings"]["build_dir"].value<std::string>() == "build");

    auto r3 = run_ezmk("config show --global", tmp.path);
    REQUIRE(r3.exit_code == 0);
    auto t3 = toml::parse_file(write_show_output(tmp.path, r3.out, "showg.toml").string());
    CHECK(t3["settings"]["default_jobs"].value<int64_t>() == 0);
}

TEST_CASE("integration: config edit creates templates and runs the editor (1.5.5)",
          "[integration][config][1.5.5]") {
    TempDir tmp;
    fs::path gdir = tmp.path / "global";
    fs::path udir = tmp.path / "user";
    std::string gs = gdir.string(), us = udir.string();
    EnvGuard gg("EZMK_GLOBAL_CONFIG_DIR", gs.c_str());
    EnvGuard uu("EZMK_USER_CONFIG_DIR", us.c_str());
    EnvGuard lang("EZMK_LANG", "en");
    EnvGuard ci("EZMK_CI_MODE", nullptr);

    fs::path ed = write_working_editor(tmp.path / "ed", "fake-edit");
    const std::string editor_arg = ezmk::common::quote_cli_arg(ed.string());

    REQUIRE_FALSE(fs::exists(ezmk::config::default_user_config_file()));
    auto r = run_ezmk("config edit --editor " + editor_arg, tmp.path);
    REQUIRE(r.exit_code == 0);
    const fs::path user_file = ezmk::config::default_user_config_file();
    REQUIRE(fs::exists(user_file));
    std::string content = ezmk::common::file_read(user_file);
    CHECK(content.find("# EazyMake user configuration") != std::string::npos);
    CHECK(content.find("#edited") != std::string::npos);

    REQUIRE_FALSE(fs::exists(ezmk::config::default_global_config_file()));
    auto rg = run_ezmk("config edit --global --editor " + editor_arg, tmp.path);
    REQUIRE(rg.exit_code == 0);
    const fs::path global_file = ezmk::config::default_global_config_file();
    REQUIRE(fs::exists(global_file));
    std::string gcontent = ezmk::common::file_read(global_file);
    CHECK(gcontent.find("# EazyMake user configuration") != std::string::npos);
    CHECK(gcontent.find("#edited") != std::string::npos);
}

TEST_CASE("integration: config edit is a no-op in CI mode (1.5.5)",
          "[integration][config][1.5.5]") {
    TempDir tmp;
    fs::path gdir = tmp.path / "global";
    fs::path udir = tmp.path / "user";
    std::string gs = gdir.string(), us = udir.string();
    EnvGuard gg("EZMK_GLOBAL_CONFIG_DIR", gs.c_str());
    EnvGuard uu("EZMK_USER_CONFIG_DIR", us.c_str());
    EnvGuard lang("EZMK_LANG", "en");
    EnvGuard ci("EZMK_CI_MODE", "normal");

    // Even an unresolvable --editor must not be parsed or started in CI mode.
    auto r = run_ezmk("config edit --editor " + ezmk::common::quote_cli_arg((tmp.path / "missing-editor").string()), tmp.path);
    REQUIRE(r.exit_code == 0);
    CHECK_FALSE(fs::exists(ezmk::config::default_user_config_file()));
    CHECK_FALSE(fs::exists(ezmk::config::default_global_config_file()));

    auto rg = run_ezmk("config edit --global --editor not-an-editor-at-all", tmp.path);
    REQUIRE(rg.exit_code == 0);
    CHECK_FALSE(fs::exists(ezmk::config::default_global_config_file()));
}

TEST_CASE("integration: config edit propagates a non-zero editor exit (1.5.5)",
          "[integration][config][1.5.5]") {
    TempDir tmp;
    fs::path gdir = tmp.path / "global";
    fs::path udir = tmp.path / "user";
    std::string gs = gdir.string(), us = udir.string();
    EnvGuard gg("EZMK_GLOBAL_CONFIG_DIR", gs.c_str());
    EnvGuard uu("EZMK_USER_CONFIG_DIR", us.c_str());
    EnvGuard lang("EZMK_LANG", "en");
    EnvGuard ci("EZMK_CI_MODE", nullptr);

    fs::path ed = write_failing_editor(tmp.path / "ed", "failing-edit");
    auto r = run_ezmk("config edit --editor " + ezmk::common::quote_cli_arg(ed.string()), tmp.path);
    CHECK(r.exit_code == 7);
    CHECK(fs::exists(ezmk::config::default_user_config_file()));
    CHECK(r.err.find("7") != std::string::npos);
    CHECK(r.err.find("editor") != std::string::npos);
}

TEST_CASE("integration: config reset backs up and recreates the user template (1.5.5)",
          "[integration][config][1.5.5]") {
    TempDir tmp;
    fs::path gdir = tmp.path / "global";
    fs::path udir = tmp.path / "user";
    std::string gs = gdir.string(), us = udir.string();
    EnvGuard gg("EZMK_GLOBAL_CONFIG_DIR", gs.c_str());
    EnvGuard uu("EZMK_USER_CONFIG_DIR", us.c_str());
    EnvGuard lang("EZMK_LANG", "en");
    EnvGuard ci("EZMK_CI_MODE", nullptr);

    fs::create_directories(udir);
    const fs::path cfg = ezmk::config::default_user_config_file();
    const std::string original = "# custom user config\n[settings]\nbuild_dir = \"custom\"\n";
    { std::ofstream out(cfg, std::ios::binary); out << original; }

    auto r = run_ezmk("config reset", tmp.path);
    REQUIRE(r.exit_code == 0);
    auto backups = list_backups(udir);
    REQUIRE(backups.size() == 1);
    CHECK(ezmk::common::file_read(backups[0]) == original);
    const std::string prefix = "config.toml.bak.";
    const std::string bname = backups[0].filename().string();
    REQUIRE(bname.rfind(prefix, 0) == 0);
    const std::string stamp = bname.substr(prefix.size());
    CHECK(std::regex_match(stamp, std::regex("\\d{8}-\\d{6}")));
    REQUIRE(fs::exists(cfg));
    const std::string recreated = ezmk::common::file_read(cfg);
    CHECK(recreated.find("# EazyMake user configuration") != std::string::npos);
    CHECK(recreated.find("build_dir = \"custom\"") == std::string::npos);
#ifndef EZMK_WIN
    const auto perms = fs::status(cfg).permissions();
    CHECK((perms & (fs::perms::group_all | fs::perms::others_all)) == fs::perms::none);
#endif

    { std::ofstream out(cfg, std::ios::binary); out << "# second custom\n"; }
    auto r2 = run_ezmk("config reset --no_backup", tmp.path);
    REQUIRE(r2.exit_code == 0);
    CHECK(ezmk::common::file_read(cfg).find("# EazyMake user configuration") != std::string::npos);
    CHECK(ezmk::common::file_read(cfg) != "# second custom\n");
    CHECK(list_backups(udir).size() == 1);
}

TEST_CASE("integration: config reset never overwrites an existing backup (1.5.5)",
          "[integration][config][1.5.5]") {
    TempDir tmp;
    fs::path gdir = tmp.path / "global";
    fs::path udir = tmp.path / "user";
    std::string gs = gdir.string(), us = udir.string();
    EnvGuard gg("EZMK_GLOBAL_CONFIG_DIR", gs.c_str());
    EnvGuard uu("EZMK_USER_CONFIG_DIR", us.c_str());
    EnvGuard lang("EZMK_LANG", "en");
    EnvGuard ci("EZMK_CI_MODE", nullptr);
    fs::create_directories(udir);
    const fs::path cfg = ezmk::config::default_user_config_file();
    const std::string original = "# collision custom\n";
    { std::ofstream out(cfg, std::ios::binary); out << original; }

    // Pre-create the plain-timestamp backup names around the reset instant so
    // the collision path (-1, -2, ...) must be taken for any second in this window.
    const std::time_t t0 = std::time(nullptr);
    std::vector<fs::path> occupied;
    for (int i = -2; i <= 90; ++i) {
        fs::path candidate = cfg.string() + ".bak." + utc_stamp(t0 + i);
        if (!fs::exists(candidate)) {
            std::ofstream out(candidate, std::ios::binary);
            out << "existing backup " << i;
            occupied.push_back(candidate);
        }
    }
    auto r = run_ezmk("config reset", tmp.path);
    REQUIRE(r.exit_code == 0);
    fs::path found;
    int with_original = 0;
    for (const auto& b : list_backups(udir)) {
        if (ezmk::common::file_read(b) == original) { found = b; ++with_original; }
    }
    REQUIRE(with_original == 1);
    CHECK(std::regex_match(found.filename().string(),
                           std::regex("config\\.toml\\.bak\\.\\d{8}-\\d{6}-\\d+")));
    bool all_intact = true;
    for (const auto& p : occupied) {
        if (ezmk::common::file_read(p).rfind("existing backup ", 0) != 0) all_intact = false;
    }
    CHECK(all_intact);
    CHECK(ezmk::common::file_read(cfg).find("# EazyMake user configuration") != std::string::npos);
}

TEST_CASE("integration: config reset missing paths and global-only delete (1.5.5)",
          "[integration][config][1.5.5]") {
    TempDir tmp;
    fs::path gdir = tmp.path / "global";
    fs::path udir = tmp.path / "user";
    std::string gs = gdir.string(), us = udir.string();
    EnvGuard gg("EZMK_GLOBAL_CONFIG_DIR", gs.c_str());
    EnvGuard uu("EZMK_USER_CONFIG_DIR", us.c_str());
    EnvGuard lang("EZMK_LANG", "en");
    EnvGuard ci("EZMK_CI_MODE", nullptr);

    // Missing global: info + exit 0, no file is created.
    auto rg0 = run_ezmk("config reset --global", tmp.path);
    REQUIRE(rg0.exit_code == 0);
    CHECK_FALSE(fs::exists(ezmk::config::default_global_config_file()));
    CHECK(rg0.err.find("nothing to reset") != std::string::npos);
    CHECK_FALSE(fs::exists(ezmk::config::default_user_config_file()));

    // Missing user: create the user template directly (no backup).
    auto r0 = run_ezmk("config reset", tmp.path);
    REQUIRE(r0.exit_code == 0);
    const fs::path cfg = ezmk::config::default_user_config_file();
    REQUIRE(fs::exists(cfg));
    CHECK(ezmk::common::file_read(cfg).find("# EazyMake user configuration") != std::string::npos);
    CHECK(list_backups(udir).empty());

    // Existing global: back up and remove; never rebuild a global template.
    fs::create_directories(gdir);
    const fs::path gcfg = ezmk::config::default_global_config_file();
    { std::ofstream out(gcfg, std::ios::binary); out << "# custom global\n"; }
    auto rg = run_ezmk("config reset --global", tmp.path);
    REQUIRE(rg.exit_code == 0);
    CHECK_FALSE(fs::exists(gcfg));
    auto gb = list_backups(gdir);
    REQUIRE(gb.size() == 1);
    CHECK(ezmk::common::file_read(gb[0]) == "# custom global\n");
}

#ifndef EZMK_WIN
TEST_CASE("integration: config reset leaves the file intact when backup fails (1.5.5)",
          "[integration][config][1.5.5]") {
    if (::geteuid() == 0) return; // root bypasses directory write permissions
    TempDir tmp;
    fs::path gdir = tmp.path / "global";
    fs::path udir = tmp.path / "user";
    std::string gs = gdir.string(), us = udir.string();
    EnvGuard gg("EZMK_GLOBAL_CONFIG_DIR", gs.c_str());
    EnvGuard uu("EZMK_USER_CONFIG_DIR", us.c_str());
    EnvGuard lang("EZMK_LANG", "en");
    EnvGuard ci("EZMK_CI_MODE", nullptr);
    fs::create_directories(udir);
    const fs::path cfg = ezmk::config::default_user_config_file();
    const std::string original = "# keep me on backup failure\n";
    { std::ofstream out(cfg, std::ios::binary); out << original; }
    fs::permissions(udir, fs::perms::owner_read | fs::perms::owner_exec,
                    fs::perm_options::replace);
    auto r = run_ezmk("config reset", tmp.path);
    fs::permissions(udir, fs::perms::owner_all, fs::perm_options::replace);
    CHECK(r.exit_code != 0);
    CHECK(fs::exists(cfg));
    CHECK(ezmk::common::file_read(cfg) == original);
}
#endif
