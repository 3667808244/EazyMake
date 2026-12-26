#include "ezmk/workspace/commands.hpp"
#include "ezmk/common/cli/cli.hpp"
#include "ezmk/workspace/workspace.hpp"
#include "ezmk/workspace/workspace_build.hpp"
#include "ezmk/common/util.hpp"
#include "ezmk/common/i18n/i18n.hpp"

#include <filesystem>
#include <string>
#include <vector>

// 1.3.0-dev.2: load the workspace from the current directory or fail with a
// clear "no workspace found" error (shared by all `ezmk workspace` commands).
static ezmk::workspace::Workspace require_workspace() {
    auto ws = ezmk::workspace::load_from(std::filesystem::current_path());
    if (!ws) {
        ezmk::common::fatal(
            ezmk::common::i18n::fmt(ezmk::common::i18n::I18nKey::workspace_not_found,
                            {{"dir", std::filesystem::current_path().string()}}));
    }
    return *ws;
}

int ezmk::workspace::main(const ezmk::common::cli::CliArgs& args) {
    auto mutable_args = args;
    switch (args.cmd) {
    case ezmk::common::cli::Command::WorkspaceList: return cmd_list(mutable_args);
    case ezmk::common::cli::Command::WorkspaceBuild: return cmd_build(mutable_args);
    case ezmk::common::cli::Command::WorkspaceTest: return cmd_test(mutable_args);
    case ezmk::common::cli::Command::WorkspaceClean: return cmd_clean(mutable_args);
    case ezmk::common::cli::Command::WorkspaceWatch: return cmd_watch(mutable_args);
    case ezmk::common::cli::Command::WorkspaceScan: return cmd_scan(mutable_args);
    default: return 0;
    }
}

// 1.3.0-dev.2: `ezmk workspace` command group
int ezmk::workspace::cmd_list(ezmk::common::cli::CliArgs& args) {
    (void)args;
            ezmk::workspace::list_workspace(require_workspace());
            return 0;
}

int ezmk::workspace::cmd_build(ezmk::common::cli::CliArgs& args) {
            auto ws = require_workspace();
            int rc = ezmk::workspace::run_build(ws, *args.workspace_opts);
            if (rc != 0) return rc;
            return 0;
}

int ezmk::workspace::cmd_test(ezmk::common::cli::CliArgs& args) {
            auto ws = require_workspace();
            int rc = ezmk::workspace::run_test(ws, *args.workspace_opts);
            if (rc != 0) return rc;
            return 0;
}

int ezmk::workspace::cmd_clean(ezmk::common::cli::CliArgs& args) {
            auto ws = require_workspace();
            int rc = ezmk::workspace::run_clean(ws, *args.workspace_opts);
            if (rc != 0) return rc;
            return 0;
}

// 1.4.0-dev.5: workspace watch — member-level watch (long-running).
int ezmk::workspace::cmd_watch(ezmk::common::cli::CliArgs& args) {
            auto ws = require_workspace();
            int rc = ezmk::workspace::run_watch(ws, *args.workspace_opts);
            if (rc != 0) return rc;
            return 0;
}

// 1.4.0-dev.7: workspace scan — adopt an existing directory tree.
// Does NOT require an existing workspace (creating one is the point).
int ezmk::workspace::cmd_scan(ezmk::common::cli::CliArgs& args) {
            int rc = ezmk::workspace::run_scan(*args.workspace_scan_opts);
            if (rc != 0) return rc;
            return 0;
}
