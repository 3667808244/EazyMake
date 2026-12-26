#pragma once

#include "ezmk/common/cli/cli.hpp"

namespace ezmk::repo {

	int main(const ezmk::common::cli::CliArgs &args);

	int cmd_add(ezmk::common::cli::CliArgs &args);
	int cmd_update(ezmk::common::cli::CliArgs &args);
	int cmd_remove(ezmk::common::cli::CliArgs &args);
	int cmd_list(ezmk::common::cli::CliArgs &args);
	int cmd_info(ezmk::common::cli::CliArgs &args);

}  // namespace ezmk::repo
