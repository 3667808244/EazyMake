#pragma once

#include "ezmk/common/cli/cli.hpp"

namespace ezmk::project {

	int main(const ezmk::common::cli::CliArgs &args);

	int cmd_new(ezmk::common::cli::CliArgs &args);
	int cmd_build(ezmk::common::cli::CliArgs &args);
	int cmd_run(ezmk::common::cli::CliArgs &args);
	int cmd_clean(ezmk::common::cli::CliArgs &args);
	int cmd_install(ezmk::common::cli::CliArgs &args);
	int cmd_pack(ezmk::common::cli::CliArgs &args);
	int cmd_cc(ezmk::common::cli::CliArgs &args);
	int cmd_export(ezmk::common::cli::CliArgs &args);
	int cmd_import(ezmk::common::cli::CliArgs &args);
	int cmd_test(ezmk::common::cli::CliArgs &args);
	int cmd_watch(ezmk::common::cli::CliArgs &args);

}  // namespace ezmk::project
