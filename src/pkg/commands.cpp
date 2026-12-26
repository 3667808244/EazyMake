#include "ezmk/pkg/commands.hpp"
#include "ezmk/common/cli/cli.hpp"
#include "ezmk/pkg/pkg.hpp"
#include "ezmk/common/i18n/i18n.hpp"
#include "ezmk/common/util.hpp"

#include <iostream>
#include <string>
#include <vector>

int ezmk::pkg::main(const ezmk::common::cli::CliArgs& args) {
    auto mutable_args = args;
    switch (args.cmd) {
    case ezmk::common::cli::Command::PkgInstall: return cmd_install(mutable_args);
    case ezmk::common::cli::Command::PkgRemove: return cmd_remove(mutable_args);
    case ezmk::common::cli::Command::PkgSearch: return cmd_search(mutable_args);
    case ezmk::common::cli::Command::PkgInfo: return cmd_info(mutable_args);
    case ezmk::common::cli::Command::PkgList: return cmd_list(mutable_args);
    case ezmk::common::cli::Command::PkgUpdate: return cmd_update(mutable_args);
    default: return 0;
    }
}

int ezmk::pkg::cmd_install(ezmk::common::cli::CliArgs& args) {
            auto& opts = *args.install_opts;
            ezmk::pkg::install(opts.pkg_file, opts.scope, opts.sha256, opts.assume_yes,
                                opts.locked, opts.no_lock, opts.branch);
            return 0;
}

int ezmk::pkg::cmd_remove(ezmk::common::cli::CliArgs& args) {
            auto& opts = *args.query_opts;
            ezmk::pkg::remove(opts.pkg_name, opts.scopes);
            return 0;
}

int ezmk::pkg::cmd_search(ezmk::common::cli::CliArgs& args) {
            auto& opts = *args.query_opts;
            auto results = ezmk::pkg::search(opts.pkg_name, opts.scopes);
            if (results.empty()) {
                ezmk::common::info(ezmk::common::i18n::I18nKey::not_found,
                                 {{"pkg", opts.pkg_name}});
            } else {
                for (auto& p : results) {
                    std::cout << p.string() << "\n";
                }
            }
            return 0;
}

int ezmk::pkg::cmd_info(ezmk::common::cli::CliArgs& args) {
            auto& opts = *args.query_opts;
            ezmk::pkg::info(opts.pkg_name, opts.scopes);
            return 0;
}

int ezmk::pkg::cmd_list(ezmk::common::cli::CliArgs& args) {
            // 0.2.3+ — implementation in Phase 5
            auto& opts = *args.query_opts;
            ezmk::pkg::list(opts.scopes);
            return 0;
}

int ezmk::pkg::cmd_update(ezmk::common::cli::CliArgs& args) {
            auto& opts = *args.query_opts;
            if (opts.update_all) {
                // 1.4.2 F-29: a failed update exits non-zero.
                int rc = ezmk::pkg::update_all(opts.scopes, opts.assume_yes);
                if (rc != 0) return rc;
            } else {
                ezmk::pkg::update(opts.pkg_name, opts.scopes, opts.assume_yes);
            }
            return 0;
}
