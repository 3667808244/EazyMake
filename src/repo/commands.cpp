#include "ezmk/repo/commands.hpp"
#include "ezmk/common/cli/cli.hpp"
#include "ezmk/repo/repo.hpp"

int ezmk::repo::main(const ezmk::common::cli::CliArgs& args) {
    auto mutable_args = args;
    switch (args.cmd) {
    case ezmk::common::cli::Command::RepoAdd: return cmd_add(mutable_args);
    case ezmk::common::cli::Command::RepoRemove: return cmd_remove(mutable_args);
    case ezmk::common::cli::Command::RepoUpdate: return cmd_update(mutable_args);
    case ezmk::common::cli::Command::RepoList: return cmd_list(mutable_args);
    case ezmk::common::cli::Command::RepoInfo: return cmd_info(mutable_args);
    default: return 0;
    }
}

int ezmk::repo::cmd_add(ezmk::common::cli::CliArgs& args) {
            ezmk::repo::add(args.repo_opts);
            return 0;

}

int ezmk::repo::cmd_remove(ezmk::common::cli::CliArgs& args) {
            ezmk::repo::remove(args.repo_opts.name, args.repo_opts.scopes);
            return 0;

}

int ezmk::repo::cmd_update(ezmk::common::cli::CliArgs& args) {
            ezmk::repo::update(args.repo_opts.name, args.repo_opts.scopes);
            return 0;

}

int ezmk::repo::cmd_list(ezmk::common::cli::CliArgs& args) {
            ezmk::repo::list(args.repo_opts.scopes);
            return 0;

}

int ezmk::repo::cmd_info(ezmk::common::cli::CliArgs& args) {
            ezmk::repo::info(args.repo_opts.name, args.repo_opts.scopes);
            return 0;

}
