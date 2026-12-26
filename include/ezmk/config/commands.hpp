#pragma once

#include "ezmk/common/cli/cli.hpp"

namespace ezmk::config {

	int main(const ezmk::common::cli::CliArgs &args);

	int cmd_show(ezmk::common::cli::CliArgs &args);
	int cmd_edit(ezmk::common::cli::CliArgs &args);
	int cmd_reset(ezmk::common::cli::CliArgs &args);

}  // namespace ezmk::config
