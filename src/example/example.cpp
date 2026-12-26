// 1.2.3: `ezmk example` — scaffold built-in examples from the embedded table
// (src/example/example_data.cpp, generated at build time from res/examples/).
#include "ezmk/example/example.hpp"
#include "ezmk/common/i18n/i18n.hpp"
#include "ezmk/common/util.hpp"

#include <algorithm>
#include <map>
#include <string>

namespace ezmk::example {

void list_examples() {
    const auto& examples = embedded_examples();
    ezmk::common::info_line(ezmk::common::i18n::get(ezmk::common::i18n::I18nKey::example_list_header));
    for (auto& e : examples) {
        ezmk::common::info_line(ezmk::common::i18n::fmt(ezmk::common::i18n::I18nKey::example_list_item,
                                  {{"name", e.name},
                                   {"description", e.description}}));
    }
}

void create_example(const std::string& name, const fs::path& output_dir) {
    const auto& examples = embedded_examples();
    auto it = std::find_if(examples.begin(), examples.end(),
                           [&](const Example& e) { return name == e.name; });
    if (it == examples.end()) {
        // Build the available list for the error message.
        std::string list;
        for (size_t i = 0; i < examples.size(); ++i) {
            if (i > 0) list += ", ";
            list += examples[i].name;
        }
        ezmk::common::fatal(ezmk::common::i18n::I18nKey::example_not_found,
                    {{"name", name}, {"list", list}});
    }

    fs::path root = output_dir / name;
    if (ezmk::common::file_exists(root)) {
        ezmk::common::fatal(ezmk::common::i18n::I18nKey::example_exists, {{"path", root.string()}});
    }

    ezmk::common::info(ezmk::common::i18n::I18nKey::example_generating, {{"name", name}});

    // Write every embedded file, creating parent directories as needed.
    for (auto& f : it->files) {
        fs::path target = root / f.path;
        if (!ezmk::common::file_write(target, f.content)) {
            ezmk::common::fatal(ezmk::common::i18n::I18nKey::example_err_write_failed,
                        {{"path", target.string()}});
        }
    }

    ezmk::common::info(ezmk::common::i18n::I18nKey::example_created, {{"name", name},
                                                {"path", root.string()}});
}

} // namespace ezmk::example
