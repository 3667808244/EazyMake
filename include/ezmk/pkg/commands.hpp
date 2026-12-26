#pragma once

#include "ezmk/common/cli/cli.hpp"

namespace ezmk::pkg {

	int main(const ezmk::common::cli::CliArgs &args);

	int cmd_install(ezmk::common::cli::CliArgs &args);
	int cmd_remove(ezmk::common::cli::CliArgs &args);
	int cmd_search(ezmk::common::cli::CliArgs &args);
	int cmd_info(ezmk::common::cli::CliArgs &args);
	int cmd_list(ezmk::common::cli::CliArgs &args);
	int cmd_update(ezmk::common::cli::CliArgs &args);

}  // namespace ezmk::pkg
