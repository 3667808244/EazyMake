#pragma once

#include "ezmk/common/cli/cli.hpp"

namespace ezmk {

	int cmd_help(const ezmk::common::cli::CliArgs &args);
	int cmd_version(const ezmk::common::cli::CliArgs &args);
	int cmd_utils(const ezmk::common::cli::CliArgs &args);

}  // namespace ezmk
