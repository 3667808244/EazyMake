#include "ezmk/config/commands.hpp"
#include "ezmk/common/cli/cli.hpp"
#include "ezmk/config/config.hpp"
#include "ezmk/common/util.hpp"
#include "ezmk/common/i18n/i18n.hpp"

#include <ctime>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <string>

namespace fs = std::filesystem;

// 1.5.5: ezmk config show/edit/reset helpers --------------------------------

// UTC timestamp for reset backups: YYYYmmdd-HHMMSS.
static std::string config_backup_timestamp() {
    const std::time_t now = std::time(nullptr);
    std::tm utc{};
#ifdef EZMK_WIN
    gmtime_s(&utc, &now);
#else
    gmtime_r(&now, &utc);
#endif
    char buf[32]{};
    if (std::strftime(buf, sizeof(buf), "%Y%m%d-%H%M%S", &utc) == 0)
        return "unknown";
    return std::string(buf);
}

// Copy the existing config to <file>.bak.<UTC timestamp>[-N].  Never
// overwrites an existing backup; returns the path that was written.
static fs::path make_config_backup(const fs::path& file) {
    const std::string base = file.string() + ".bak." + config_backup_timestamp();
    for (int suffix = 0; suffix < 10000; ++suffix) {
        const std::string candidate = suffix == 0
            ? base : base + "-" + std::to_string(suffix);
        std::error_code ec;
        if (fs::exists(candidate, ec)) continue;
        if (ec)
            ezmk::common::fatal(ezmk::common::i18n::I18nKey::config_reset_backup_failed,
                              {{"path", candidate}, {"error", ec.message()}});
        ec.clear();
        if (fs::copy_file(file, candidate, fs::copy_options::none, ec))
            return fs::path(candidate);
        if (ec)
            ezmk::common::fatal(ezmk::common::i18n::I18nKey::config_reset_backup_failed,
                              {{"path", candidate}, {"error", ec.message()}});
    }
    ezmk::common::fatal(ezmk::common::i18n::I18nKey::config_reset_backup_failed,
                      {{"path", base}, {"error", "too many existing backup files"}});
}

int ezmk::config::cmd_edit(ezmk::common::cli::CliArgs& args) {
    const auto& opts = *args.config_opts;
    const bool global = opts.scope == ezmk::common::cli::Scope::Global;
    const fs::path file = global ? ezmk::config::default_global_config_file()
                                 : ezmk::config::default_user_config_file();

    // CI: no editor lookup, no template write, no child process.
    if (ezmk::config::runtime_config().settings.ci_mode != ezmk::config::CiMode::Off) {
        ezmk::common::info(ezmk::common::i18n::I18nKey::config_edit_ci_skip,
                         {{"path", file.string()}});
        return 0;
    }

    if (opts.editor_explicit && opts.editor.empty())
        ezmk::common::fatal(ezmk::common::i18n::I18nKey::config_editor_invalid,
                          {{"editor", opts.editor}});

    std::error_code ec;
    if (!fs::exists(file, ec)) {
        if (ec)
            ezmk::common::fatal(ezmk::common::i18n::I18nKey::config_access_failed,
                              {{"path", file.string()}, {"error", ec.message()}});
        std::string err;
        const bool created = global
            ? ezmk::config::write_default_config_template(file, &err)
            : ezmk::config::generate_default_user_config(&err);
        if (!created) {
            if (err.empty()) err = "could not write the default template";
            ezmk::common::fatal(ezmk::common::i18n::I18nKey::config_edit_create_failed,
                              {{"path", file.string()}, {"error", err}});
        }
        ezmk::common::info(ezmk::common::i18n::I18nKey::config_template_created,
                         {{"path", file.string()}});
    } else if (ec) {
        ezmk::common::fatal(ezmk::common::i18n::I18nKey::config_access_failed,
                          {{"path", file.string()}, {"error", ec.message()}});
    }

    const std::string explicit_editor = opts.editor_explicit ? opts.editor : std::string();
    const auto lookup = ezmk::common::find_config_editor(explicit_editor);
    if (lookup.rejected_whitespace)
        ezmk::common::fatal(ezmk::common::i18n::I18nKey::config_editor_invalid,
                          {{"editor", explicit_editor}});
    if (lookup.command.empty()) {
        std::string tried;
        for (size_t i = 0; i < lookup.tried.size(); ++i) {
            if (i) tried += ", ";
            tried += lookup.tried[i];
        }
        ezmk::common::fatal(ezmk::common::i18n::I18nKey::config_editor_not_found,
                          {{"tried", tried}});
    }

    std::string err;
    const int rc = ezmk::common::run_config_editor(lookup.command, file, &err);
    if (rc != 0) {
        if (!err.empty())
            ezmk::common::error(ezmk::common::i18n::I18nKey::config_editor_launch_failed,
                              {{"editor", lookup.command}, {"error", err}});
        else
            ezmk::common::error(ezmk::common::i18n::I18nKey::config_editor_failed,
                              {{"editor", lookup.command}, {"code", std::to_string(rc)}});
        return rc;
    }
    return 0;
}

int ezmk::config::cmd_reset(ezmk::common::cli::CliArgs& args) {
    const auto& opts = *args.config_opts;
    const bool global = opts.scope == ezmk::common::cli::Scope::Global;
    const fs::path file = global ? ezmk::config::default_global_config_file()
                                 : ezmk::config::default_user_config_file();
    std::error_code ec;
    const bool existed = fs::exists(file, ec);
    if (ec)
        ezmk::common::fatal(ezmk::common::i18n::I18nKey::config_access_failed,
                          {{"path", file.string()}, {"error", ec.message()}});

    if (!existed) {
        if (global) {
            ezmk::common::info(ezmk::common::i18n::I18nKey::config_reset_nothing,
                             {{"path", file.string()}});
            return 0;
        }
        std::string err;
        if (!ezmk::config::generate_default_user_config(&err)) {
            if (err.empty()) err = "could not write the default template";
            ezmk::common::fatal(ezmk::common::i18n::I18nKey::config_reset_recreate_failed,
                              {{"path", file.string()}, {"error", err}});
        }
        ezmk::common::info(ezmk::common::i18n::I18nKey::config_template_created,
                         {{"path", file.string()}});
        return 0;
    }

    if (!opts.no_backup) {
        const fs::path backup = make_config_backup(file);
        ezmk::common::info(ezmk::common::i18n::I18nKey::config_reset_backed_up,
                         {{"path", backup.string()}});
    }

    ec.clear();
    const bool removed = fs::remove(file, ec);
    if (ec)
        ezmk::common::fatal(ezmk::common::i18n::I18nKey::config_reset_remove_failed,
                          {{"path", file.string()}, {"error", ec.message()}});
    if (!removed) {
        // Missing between exists() and remove(): same as the missing-file case.
        if (global) {
            ezmk::common::info(ezmk::common::i18n::I18nKey::config_reset_nothing,
                             {{"path", file.string()}});
            return 0;
        }
        std::string err;
        if (!ezmk::config::generate_default_user_config(&err)) {
            if (err.empty()) err = "could not write the default template";
            ezmk::common::fatal(ezmk::common::i18n::I18nKey::config_reset_recreate_failed,
                              {{"path", file.string()}, {"error", err}});
        }
        ezmk::common::info(ezmk::common::i18n::I18nKey::config_template_created,
                         {{"path", file.string()}});
        return 0;
    }

    if (global) {
        ezmk::common::info(ezmk::common::i18n::I18nKey::config_reset_global_removed,
                         {{"path", file.string()}});
        return 0;
    }

    std::string err;
    if (!ezmk::config::generate_default_user_config(&err)) {
        if (err.empty()) err = "could not write the default template";
        ezmk::common::fatal(ezmk::common::i18n::I18nKey::config_reset_recreate_failed,
                          {{"path", file.string()}, {"error", err}});
    }
    ezmk::common::info(ezmk::common::i18n::I18nKey::config_reset_recreated,
                     {{"path", file.string()}});
    return 0;
}

int ezmk::config::main(const ezmk::common::cli::CliArgs& args) {
    auto mutable_args = args;
    switch (args.cmd) {
    case ezmk::common::cli::Command::ConfigShow: return cmd_show(mutable_args);
    case ezmk::common::cli::Command::ConfigEdit: return cmd_edit(mutable_args);
    case ezmk::common::cli::Command::ConfigReset: return cmd_reset(mutable_args);
    default: return 0;
    }
}

// 1.5.5: ezmk config show / edit / reset (standard user/global files only).
int ezmk::config::cmd_show(ezmk::common::cli::CliArgs& args) {
            const auto& opts = *args.config_opts;
            const std::string text = ezmk::config::render_effective_config_toml(
                opts.scope == ezmk::common::cli::Scope::Global);
            std::cout << text;
            if (text.empty() || text.back() != '\n') std::cout << '\n';
            return 0;
}
