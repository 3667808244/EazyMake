#include "ezmk/example/commands.hpp"
#include "ezmk/common/cli/cli.hpp"
#include "ezmk/example/example.hpp"
#include "ezmk/common/i18n/i18n.hpp"

#include <iostream>
#include <string>

int ezmk::example::main(const ezmk::common::cli::CliArgs& args) {
    auto mutable_args = args;
    switch (args.cmd) {
    case ezmk::common::cli::Command::Example: return cmd_example(mutable_args);
    default: return 0;
    }
}

int ezmk::example::cmd_example(ezmk::common::cli::CliArgs& args) {
            const auto& opts = args.example_opts.value();
            // 1.4.2 F-16: `ezmk example --help` / `-h` prints usage + the
            // available examples instead of being treated as an example name.
            if (opts.help) {
                std::cout << ezmk::common::i18n::get(ezmk::common::i18n::I18nKey::help_example) << "\n";
                ezmk::example::list_examples();
            } else if (opts.list) {
                ezmk::example::list_examples();
            } else {
                ezmk::example::create_example(opts.name, opts.output_dir);
            }
            return 0;
}
