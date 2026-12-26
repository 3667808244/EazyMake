#include "ezmk/commands.hpp"
#include "ezmk/common/cli/cli.hpp"
#include "ezmk/config/config.hpp"
#include "ezmk/common/util.hpp"
#include "ezmk/common/i18n/i18n.hpp"
#include "ezmk/lua_rt/lua_api.hpp"
#include "ezmk/project/commands.hpp"
#include "ezmk/pkg/commands.hpp"
#include "ezmk/repo/commands.hpp"
#include "ezmk/workspace/commands.hpp"
#include "ezmk/config/commands.hpp"
#include "ezmk/example/commands.hpp"

#include <cstdlib>
#include <exception>
#include <filesystem>
#include <string>
#include <vector>

#ifdef EZMK_WIN
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shellapi.h>
#endif

namespace fs = std::filesystem;

#ifdef EZMK_WIN
// 1.5.4 Q-09: MinGW hands main() the ANSI (OEM code page) command line, while
// everything downstream treats argv as UTF-8. Rebuild argv from the wide
// command line before any parsing so non-ASCII paths, --config values and
// -D macros are not turned into U+FFFD (or fail to open).
static int rebuild_utf8_argv(std::vector<std::string>& storage,
                             std::vector<char*>& ptrs) {
    int wargc = 0;
    LPWSTR* wargv = CommandLineToArgvW(GetCommandLineW(), &wargc);
    if (!wargv) return 0;
    storage.reserve(static_cast<size_t>(wargc));
    for (int i = 0; i < wargc; ++i)
        storage.push_back(ezmk::common::wide_to_utf8(wargv[i]));
    LocalFree(wargv);
    ptrs.reserve(storage.size());
    for (auto& s : storage) ptrs.push_back(s.data());
    return wargc;
}
#endif

int main(int argc, char** argv) {
#ifdef EZMK_WIN
    std::vector<std::string> utf8_argv_storage;
    std::vector<char*> utf8_argv_ptrs;
    const int wargc = rebuild_utf8_argv(utf8_argv_storage, utf8_argv_ptrs);
    if (wargc > 0 && static_cast<size_t>(wargc) == utf8_argv_storage.size()) {
        argc = wargc;
        argv = utf8_argv_ptrs.data();
    }
#endif
    ezmk::common::init_console();

    try {
        // 1.5.0: ezmk::lua_rt::init() raises ezmk::defines::fatal_error on luaL_newstate / self-check
        // failure. It used to run before the try block, so a failed init
        // escaped main() (std::terminate, no cleanup) instead of exiting 1.
        ezmk::lua_rt::init();   // initialize Lua interpreter
        // 1.5.0-dev.1: load the two-level config.toml before CLI parsing so
        // --config / --no-config are honoured by every command.
        // 1.5.0-dev.3: i18n initialization needs the configured/--lang value,
        // so it runs after the config load.
        // 1.5.5: the config group only edits the standard config files.  Check
        // --config/--no-config before load_runtime_config(), which would
        // otherwise fail on a missing file before the parser can reject it.
        const bool config_command = ezmk::common::cli::config_group_invocation(argc, argv);
        if (config_command && ezmk::common::cli::config_group_has_file_override(argc, argv)) {
            ezmk::common::i18n::init();
            ezmk::common::fatal(ezmk::common::i18n::I18nKey::cli_config_no_file_override);
        }
        ezmk::config::load_runtime_config(argc, argv);
        ezmk::common::i18n::init();
        // 1.5.0-dev.11: first run with no config at all writes an all-commented
        // user template. EZMK_NO_AUTO_CONFIG is an escape hatch for scripts/CI;
        // --no-config / --config and existing config files are never touched.
        {
            const auto& rc = ezmk::config::runtime_config();
            if (!config_command &&
                !rc.config_disabled && !rc.explicit_config &&
                rc.global_config_file.empty() && rc.user_config_file.empty() &&
                !std::getenv("EZMK_NO_AUTO_CONFIG")) {
                std::string err;
                if (ezmk::config::generate_default_user_config(&err)) {
                    ezmk::common::info(
                        ezmk::common::i18n::I18nKey::config_default_template_written,
                        {{"path", ezmk::config::default_user_config_file().string()}});
                } else if (!err.empty()) {
                    ezmk::common::warn("could not write default user config: " + err);
                }
            }
        }
        {
            // 1.5.0-dev.3: apply [settings].color_mode; --color (parsed later)
            // still wins.
            const auto& cm =
                ezmk::config::runtime_config().settings.color_mode;
            if (cm == "off") {
                ezmk::common::set_color_mode(ezmk::common::ColorMode::Never);
            } else if (cm == "16colors" || cm == "256colors" ||
                       cm == "truecolor") {
                ezmk::common::set_color_mode(ezmk::common::ColorMode::Always);
            }
        }
        auto args = ezmk::common::cli::parse(argc, argv);

        // 0.9.8+: show shorthand expansion hint in verbose mode
        if (!args.shorthand_expansion.empty()) {
            ezmk::common::info_line(ezmk::common::i18n::fmt(ezmk::common::i18n::I18nKey::shorthand_expansion,
                                                  {{"mapping", args.shorthand_expansion}}));
        }
        int rc = 0;
        switch (args.cmd) {
        case ezmk::common::cli::Command::ProjectNew:
        case ezmk::common::cli::Command::ProjectBuild:
        case ezmk::common::cli::Command::ProjectRun:
        case ezmk::common::cli::Command::ProjectClean:
        case ezmk::common::cli::Command::ProjectInstall:
        case ezmk::common::cli::Command::ProjectPack:
        case ezmk::common::cli::Command::ProjectCc:
        case ezmk::common::cli::Command::ProjectExport:
        case ezmk::common::cli::Command::ProjectImport:
        case ezmk::common::cli::Command::ProjectTest:
        case ezmk::common::cli::Command::ProjectWatch:
            rc = ezmk::project::main(args);
            break;
        case ezmk::common::cli::Command::PkgInstall:
        case ezmk::common::cli::Command::PkgRemove:
        case ezmk::common::cli::Command::PkgSearch:
        case ezmk::common::cli::Command::PkgInfo:
        case ezmk::common::cli::Command::PkgList:
        case ezmk::common::cli::Command::PkgUpdate:
            rc = ezmk::pkg::main(args);
            break;
        case ezmk::common::cli::Command::RepoAdd:
        case ezmk::common::cli::Command::RepoRemove:
        case ezmk::common::cli::Command::RepoUpdate:
        case ezmk::common::cli::Command::RepoList:
        case ezmk::common::cli::Command::RepoInfo:
            rc = ezmk::repo::main(args);
            break;
        case ezmk::common::cli::Command::Example:
            rc = ezmk::example::main(args);
            break;
        case ezmk::common::cli::Command::WorkspaceList:
        case ezmk::common::cli::Command::WorkspaceBuild:
        case ezmk::common::cli::Command::WorkspaceTest:
        case ezmk::common::cli::Command::WorkspaceClean:
        case ezmk::common::cli::Command::WorkspaceWatch:
        case ezmk::common::cli::Command::WorkspaceScan:
            rc = ezmk::workspace::main(args);
            break;
        case ezmk::common::cli::Command::ConfigShow:
        case ezmk::common::cli::Command::ConfigEdit:
        case ezmk::common::cli::Command::ConfigReset:
            rc = ezmk::config::main(args);
            break;
        case ezmk::common::cli::Command::Help: rc = ezmk::cmd_help(args); break;
        case ezmk::common::cli::Command::Version: rc = ezmk::cmd_version(args); break;
        case ezmk::common::cli::Command::Utils: rc = ezmk::cmd_utils(args); break;
        }
        if (rc != 0) return rc;


    } catch (const ezmk::defines::fatal_error&) {
        // fatal() already printed the message; just clean up (best-effort)
        // 1.2.0-dev.7: temp dir lives under the located project root
        { std::error_code ec;
          fs::remove_all(ezmk::common::locate_project_root(fs::current_path())
                             .value_or(fs::current_path()) / ".ezmk/temp", ec); }
        ezmk::lua_rt::shutdown();
        return 1;
    } catch (const std::exception& e) {
        ezmk::common::error_always(e.what());
        // 1.2.0-dev.7: temp dir lives under the located project root
        { std::error_code ec;
          fs::remove_all(ezmk::common::locate_project_root(fs::current_path())
                             .value_or(fs::current_path()) / ".ezmk/temp", ec); }
        ezmk::lua_rt::shutdown();
        return 1;
    }

    ezmk::lua_rt::shutdown();
    return 0;
}
