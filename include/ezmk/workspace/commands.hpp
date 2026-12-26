#pragma once

#include "ezmk/common/cli/cli.hpp"

namespace ezmk::workspace {

	int main(const ezmk::common::cli::CliArgs &args);

	int cmd_list(ezmk::common::cli::CliArgs &args);
	int cmd_build(ezmk::common::cli::CliArgs &args);
	int cmd_test(ezmk::common::cli::CliArgs &args);
	int cmd_clean(ezmk::common::cli::CliArgs &args);
	int cmd_watch(ezmk::common::cli::CliArgs &args);
	int cmd_scan(ezmk::common::cli::CliArgs &args);

}  // namespace ezmk::workspace
