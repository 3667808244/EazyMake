#include "ezmk/commands.hpp"
#include "ezmk/common/cli/cli.hpp"
#include "ezmk/common/i18n/i18n.hpp"
#include "ezmk/common/util.hpp"
#include "ezmk/common/build/compile_db.hpp"
#include "ezmk/lua_rt/lua_api.hpp"
#include "ezmk/common/skills/skill_data.hpp"
#include "ezmk/version.hpp"
#include "ezmk/logo.gen.h"

#include <iostream>
#include <string>
#include <vector>

// 1.1.1: Built-in `cc` tool — generates compile_commands.json via the C++
// compile_db generator (drift-free). Intercepts `ezmk utils cc` before the
// Lua script lookup; the Lua cc.lua is no longer executed.
// 1.2.0: `ezmk utils cc` is deprecated — emits a warning, then redirects to
// the shared project-cc entry. The tool stays functional until 2.0.0.
static int run_builtin_cc(const std::vector<std::string>& utils_args) {
    ezmk::common::warn(ezmk::common::i18n::I18nKey::utils_cc_deprecated);

    std::string output_path;
    std::string profile;
    bool show_help = false;

    for (size_t i = 0; i < utils_args.size(); ++i) {
        const auto& a = utils_args[i];
        if (a == "-h" || a == "--help") {
            show_help = true;
        } else if (a == "-o" || a == "--output") {
            if (i + 1 >= utils_args.size()) {
                ezmk::common::fatal(std::string("option '") + a +
                                  "' for 'ezmk utils cc' requires a value");
            }
            output_path = utils_args[++i];
        } else if (a.rfind("--output=", 0) == 0) {
            output_path = a.substr(9);
        } else if (a == "--profile") {
            if (i + 1 >= utils_args.size()) {
                ezmk::common::fatal(std::string("option '") + a +
                                  "' for 'ezmk utils cc' requires a value");
            }
            profile = utils_args[++i];
        } else if (a.rfind("--profile=", 0) == 0) {
            profile = a.substr(10);
        } else {
            ezmk::common::fatal(std::string("unknown option for 'ezmk utils cc': ") + a);
        }
    }

    if (show_help) {
        std::cout << ezmk::common::i18n::get(ezmk::common::i18n::I18nKey::cc_help) << "\n";
        return 0;
    }

    ezmk::common::build::generate_compile_db_entry(output_path, profile);
    return 0;
}

int ezmk::cmd_help(const ezmk::common::cli::CliArgs& args) {
            // 1.5.6: root help is short by default; --all keeps the full
            // reference and per-group help pages stay logo-free.
            if (args.help_topic == ezmk::common::cli::HelpTopic::Default) {
                // 0.9.6+: Show ASCII logo (with color when available)
                if (ezmk::EZMK_LOGO[0] != '\0') {
                    bool use_color = ezmk::common::supports_color();
                    if (use_color) {
                        std::cout << "\033[36m" << ezmk::EZMK_LOGO << "\033[0m\n";
                    } else {
                        std::cout << ezmk::EZMK_LOGO << "\n";
                    }
                    // Show version below logo
                    std::cout << ezmk::common::i18n::fmt(ezmk::common::i18n::I18nKey::version_output,
                                                 {{"version", EZMK_VERSION}}) << "\n\n";
                }
                ezmk::common::cli::print_usage();
            } else if (args.help_topic == ezmk::common::cli::HelpTopic::All) {
                ezmk::common::cli::print_usage_all();
            } else {
                ezmk::common::cli::print_group_usage(args.help_topic);
            }
            return 0;
}

int ezmk::cmd_version(const ezmk::common::cli::CliArgs& args) {
    (void)args;
            std::cout << ezmk::common::i18n::fmt(ezmk::common::i18n::I18nKey::version_output,
                                         {{"version", EZMK_VERSION}}) << std::endl;
            return 0;

}

int ezmk::cmd_utils(const ezmk::common::cli::CliArgs& args) {
            // 1.1.1: intercept `cc` — served by the built-in C++ generator
            // (drift-free compile_commands.json). Other tools keep the Lua path.
            if (args.utils_name == "cc") {
                int rc = run_builtin_cc(args.utils_args);
                if (rc != 0) return rc;
                return 0;
            }
            // Search for the Lua script across project/user/global scopes
            auto script_path = ezmk::common::find_utils_script(args.utils_name);
            if (script_path.empty()) {
                ezmk::common::fatal(ezmk::common::i18n::I18nKey::utils_not_found,
                                  {{"name", args.utils_name}});
            }
            int rc = ezmk::lua_rt::run_script(ezmk::lua_rt::state(), script_path,
                                           args.utils_args);
            if (rc != 0) return rc;
            return 0;
}
