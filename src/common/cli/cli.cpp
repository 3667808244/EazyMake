#include "ezmk/common/cli/cli.hpp"
#include "ezmk/common/cli/argparse.hpp"
#include "ezmk/config/config.hpp"
#include "ezmk/common/i18n/i18n.hpp"
#include "ezmk/common/util.hpp"

#include <iostream>
#include <iomanip>
#include <cctype>
#include <map>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace ezmk::common::cli
{

    // ===================================================================
    // Shared helpers
    // ===================================================================

    // Scope flags -p / -u / -g are ordinary short options; the generic
    // tokenizer splits "-pug" into "-p -u -g" for free. Collect them from a
    // ParsedOptions in the order they appeared.
    static std::vector<Scope> collect_scopes(const ParsedOptions &p)
    {
        std::vector<Scope> scopes;
        for (const auto &[k, v] : p.options)
        {
            (void)v;
            if (k == "p")
                scopes.push_back(Scope::Project);
            else if (k == "u")
                scopes.push_back(Scope::User);
            else if (k == "g")
                scopes.push_back(Scope::Global);
        }
        return scopes;
    }

    // The three scope option specs, shared by every scoped subcommand.
    static void add_scope_specs(std::vector<OptionSpec> &spec)
    {
        spec.push_back({'p', "", false});
        spec.push_back({'u', "", false});
        spec.push_back({'g', "", false});
    }

    // 0.9.8+: add -v/--verbose as an accepted (ignored) flag to commands
    // that don't otherwise use it, so it doesn't cause "unknown option" errors.
    static void add_verbose_spec(std::vector<OptionSpec> &spec)
    {
        spec.push_back({'v', "verbose", false});
    }

    // Read build-related options (build / run / watch share these).
    static void fill_build_opts(const ParsedOptions &p, BuildOptions &b)
    {
        if (p.has("disable-cache"))
            b.disable_cache = true;
        if (p.has("verbose"))
            b.verbose = true;
        if (auto v = p.value("jobs"))
        {
            int j = 0;
            try
            {
                size_t pos = 0;
                j = std::stoi(*v, &pos);
                if (pos != v->size())
                    ezmk::common::fatal(ezmk::common::i18n::I18nKey::cli_invalid_jobs, {{"val", *v}});
            }
            catch (...)
            {
                ezmk::common::fatal(ezmk::common::i18n::I18nKey::cli_invalid_jobs, {{"val", *v}});
            }
            if (j < 0)
                ezmk::common::fatal(ezmk::common::i18n::I18nKey::cli_jobs_negative);
            b.jobs = j;
            b.jobs_explicit = true;   // 1.5.0: -j 0 must mean auto, not "config wins"
        }
        if (auto v = p.value("profile"))
            b.profile = *v;
        if (p.has("auto-update"))          // 0.2.5+
            b.auto_update = true;
        if (p.has("compile-commands"))     // 1.1.1
            b.compile_commands = true;
        if (p.has("no-auto-pack"))         // 1.5.0-dev.3
            b.no_auto_pack = true;
    }

    // ===================================================================
    // 1.3.0-dev.2: `ezmk workspace` command group helpers
    //   workspace list
    //   workspace build [-j N] [--stop-on-error] [--member <name>...]
    //   workspace test  [-j N] [--stop-on-error] [--member <name>...]
    //   workspace clean [--member <name>...]
    // Declared before parse_project_args so the -w redirect (build/test/clean)
    // can reuse them.
    // ===================================================================

    // Option spec shared by workspace build/test (clean has its own reduced
    // spec — no -j, no --stop-on-error). `-w` is accepted and ignored: the
    // redirect (`ezmk build -w`) re-parses the same argv with this spec, so
    // the -w token must not be an "unknown option".
    static std::vector<OptionSpec> workspace_cmd_spec()
    {
        std::vector<OptionSpec> spec = {
            {'w', "workspace", false},
            {'j', "jobs", true},
            {'\0', "stop-on-error", false},
            {'\0', "member", true},
            {'\0', "report", true},   // 1.3.2: test only — forwarded to members
        };
        // 1.3.3: accept -v/--verbose so the shorthand expansion hint
        // (`ezmk wb -v` → "wb → workspace build") can display — consistent
        // with every other command group (0.9.8 design). Workspace has no
        // per-command verbose semantics; the flag is accepted and ignored.
        add_verbose_spec(spec);
        return spec;
    }

    // 1.3.2: --report is test-only; reject it on workspace build/clean/list.
    static void reject_report_on_non_test(const WorkspaceOptions& w,
                                          std::string_view cmd) {
        if (!w.test_report.empty())
            ezmk::common::fatal(ezmk::common::i18n::fmt(ezmk::common::i18n::I18nKey::cli_report_test_only,
                                        {{"cmd", std::string(cmd)}}));
    }

    // Read workspace-level options from a parsed option set — -j/--jobs
    // (0 = auto), --stop-on-error, repeatable --member.
    static WorkspaceOptions parse_workspace_opts(const ParsedOptions &p)
    {
        WorkspaceOptions w;
        if (auto v = p.value("jobs"))
        {
            int j = 0;
            try
            {
                size_t pos = 0;
                j = std::stoi(*v, &pos);
                if (pos != v->size())
                    ezmk::common::fatal(ezmk::common::i18n::I18nKey::cli_invalid_jobs, {{"val", *v}});
            }
            catch (...)
            {
                ezmk::common::fatal(ezmk::common::i18n::I18nKey::cli_invalid_jobs, {{"val", *v}});
            }
            if (j < 0)
                ezmk::common::fatal(ezmk::common::i18n::I18nKey::cli_jobs_negative);
            w.jobs = j;
            w.jobs_explicit = true;   // 1.5.0: -j 0 = auto
        }
        if (p.has("stop-on-error"))
            w.stop_on_error = true;
        if (auto v = p.value("report")) {
            // 1.3.2: <fmt>[:<path>] — same shape as `ezmk test --report`.
            std::string val = *v;
            auto colon = val.find(':');
            std::string fmt = colon == std::string::npos ? val : val.substr(0, colon);
            if (fmt.empty() ||
                fmt.find_first_of(" \t\r\n") != std::string::npos)
                ezmk::common::fatal(ezmk::common::i18n::I18nKey::cli_err_invalid_report,
                            {{"val", val}});
            w.test_report = std::move(val);
        }
        return w;
    }

    // Collect every --member value in order of appearance
    // (ParsedOptions.options keeps occurrences in order).
    static void fill_members(const ParsedOptions &p, WorkspaceOptions &w)
    {
        for (const auto &[k, v] : p.options)
        {
            if (k == "member")
                w.members.push_back(v);
        }
    }

    // ===================================================================
    // Command-group parsers
    // ===================================================================

    // 1.1.3 Q3: positional 数量校验 helper —— 替换三个 parse_* 中的重复块。
    // 恰好一个 positional（空 → required 报错；>1 → 太多报错）。
    static std::string require_positional(const ParsedOptions &p,
                                          std::string_view cmd,
                                          std::string_view what)
    {
        if (p.positionals.empty())
            ezmk::common::fatal(ezmk::common::i18n::I18nKey::cli_arg_required,
                        {{"cmd", std::string(cmd)},
                         {"what", std::string(what)}});
        if (p.positionals.size() > 1)
            ezmk::common::fatal(ezmk::common::i18n::I18nKey::cli_too_many_args,
                        {{"cmd", std::string(cmd)},
                         {"what", std::string(what)}});
        return p.positionals[0];
    }

    // 至多一个 positional（允许为空，>1 报错）。
    static std::string optional_positional(const ParsedOptions &p,
                                           std::string_view cmd,
                                           std::string_view what)
    {
        if (p.positionals.size() > 1)
            ezmk::common::fatal(ezmk::common::i18n::I18nKey::cli_too_many_args,
                        {{"cmd", std::string(cmd)},
                         {"what", std::string(what)}});
        return p.positionals.empty() ? "" : p.positionals[0];
    }

    // 不允许任何 positional。
    static void reject_positionals(const ParsedOptions &p, std::string_view cmd)
    {
        if (!p.positionals.empty())
            ezmk::common::fatal(ezmk::common::i18n::I18nKey::cli_unexpected_arg,
                        {{"cmd", std::string(cmd)}, {"arg", p.positionals[0]}});
    }

    static CliArgs parse_project_args(int argc, char **argv)
    {
        CliArgs args;
        std::string_view action = argv[2];

        if (action == "new")
        {
            args.cmd = Command::ProjectNew;
            std::vector<OptionSpec> spec = {
                {'\0', "type", true},
                {'\0', "disable-git-init", false},
                {'\0', "disable-gitignore", false},
            };
            auto p = parse_options(argc, argv, 3, spec, "ezmk project new");

            args.project_name = require_positional(
                p, "ezmk project new",
                ezmk::common::i18n::get(ezmk::common::i18n::I18nKey::arg_project_name));

            if (auto t = p.value("type"))
            {
                if (*t != "executable" && *t != "static" && *t != "shared" && *t != "utils")
                    ezmk::common::fatal(ezmk::common::i18n::I18nKey::cli_unknown_project_type, {{"type", *t}});
                args.project_type = *t;
                args.project_type_explicit = true;
            }
            if (p.has("disable-git-init"))
                args.disable_git_init = true;
            if (p.has("disable-gitignore"))
                args.disable_gitignore = true;
            return args;
        }

        if (action == "build" || action == "run" || action == "watch")
        {
            std::vector<OptionSpec> spec = {
                {'v', "verbose", false},
                {'j', "jobs", true},
                {'\0', "disable-cache", false},
                {'\0', "profile", true},
                {'\0', "auto-update", false},    // 0.2.5+
                {'\0', "compile-commands", false}, // 1.1.1
                {'\0', "no-auto-pack", false},   // 1.5.0-dev.3
            };
            std::string cmd_name;
            if (action == "build")
            {
                args.cmd = Command::ProjectBuild;
                cmd_name = "ezmk project build";
                // 1.3.0-dev.2: -w/--workspace redirect → `ezmk workspace build`
                // (not for run/watch — only build/test/clean per the design).
                spec.push_back({'w', "workspace", false});
                spec.push_back({'\0', "stop-on-error", false});
                spec.push_back({'\0', "member", true});
            }
            else if (action == "run")
            {
                args.cmd = Command::ProjectRun;
                cmd_name = "ezmk project run";
            }
            else
            {
                args.cmd = Command::ProjectWatch;
                cmd_name = "ezmk project watch";
                spec.push_back({'\0', "no-build-on-start", false});
                spec.push_back({'r', "run", false});   // 1.3.4: run after each successful rebuild
                // 1.4.0-dev.5: -w/--workspace redirect → `ezmk workspace watch`
                // (watch joined build/test/clean in the redirect family).
                // --stop-on-error / --member are workspace-only (accepted here
                // so `watch -w --member x` parses; rejected without -w below,
                // mirroring the build branch).
                spec.push_back({'w', "workspace", false});
                spec.push_back({'\0', "stop-on-error", false});
                spec.push_back({'\0', "member", true});
            }

            auto p = parse_options(argc, argv, 3, spec, cmd_name);
            fill_build_opts(p, args.build_opts);
            // 1.5.0-dev.3: auto-pack only for explicit build/run, never install.
            args.build_opts.allow_auto_pack = (action == "build" || action == "run");

            if (action == "build" && p.has("workspace"))
            {
                // 1.3.0-dev.2: `ezmk build -w` ≡ `ezmk workspace build`. Re-parse
                // with the authoritative workspace spec so workspace-foreign
                // flags (--profile, --disable-cache, ...) are rejected.
                args.cmd = Command::WorkspaceBuild;
                auto wp = parse_options(argc, argv, 3, workspace_cmd_spec(),
                                        "ezmk workspace build");
                WorkspaceOptions w = parse_workspace_opts(wp);
                fill_members(wp, w);
                reject_positionals(wp, "ezmk workspace build");
                reject_report_on_non_test(w, "ezmk workspace build");
                args.workspace_opts = std::move(w);
                return args;
            }
            if (action == "watch" && p.has("workspace"))
            {
                // 1.4.0-dev.5: `ezmk watch -w` ≡ `ezmk workspace watch`. The
                // workspace watch spec = workspace_cmd_spec + --run (forwarded
                // to member watchers); --no-build-on-start is project-watch-only
                // and rejected here (workspace-foreign).
                args.cmd = Command::WorkspaceWatch;
                // 1.4.2: named ws_watch_spec — a plain `spec` shadowed the
                // project-watch spec declared earlier in this function.
                auto ws_watch_spec = workspace_cmd_spec();
                ws_watch_spec.push_back({'r', "run", false});   // forwarded to members
                auto wp = parse_options(argc, argv, 3, ws_watch_spec,
                                        "ezmk workspace watch");
                WorkspaceOptions w = parse_workspace_opts(wp);
                fill_members(wp, w);
                if (wp.has("run")) w.watch_run = true;
                reject_positionals(wp, "ezmk workspace watch");
                reject_report_on_non_test(w, "ezmk workspace watch");
                args.workspace_opts = std::move(w);
                return args;
            }
            if (action == "build" &&
                (p.has("stop-on-error") || p.has("member")))
            {
                // 1.3.0-dev.2: workspace-only flags without -w are a usage error.
                std::string flag = p.has("stop-on-error") ? "--stop-on-error"
                                                          : "--member";
                ezmk::common::fatal(ezmk::common::i18n::I18nKey::cli_flag_needs_workspace,
                            {{"flag", flag}});
            }
            if (action == "watch" &&
                (p.has("stop-on-error") || p.has("member")))
            {
                // 1.4.0-dev.5: same rule for watch — workspace-only flags
                // without -w are a usage error.
                std::string flag = p.has("stop-on-error") ? "--stop-on-error"
                                                          : "--member";
                ezmk::common::fatal(ezmk::common::i18n::I18nKey::cli_flag_needs_workspace,
                            {{"flag", flag}});
            }

            if (action == "run")
            {
                // Positionals (typically after "--") are passed to the program.
                args.program_args = p.positionals;
            }
            else if (action == "watch")
            {
                if (p.has("no-build-on-start"))
                    args.watch_no_build_on_start = true;
                if (p.has("run"))
                    args.watch_run = true;   // 1.3.4: --run / -r
                // 1.4.0-dev.5: positionals (typically after "--") are passed to
                // the watched executable on each run (--run), like `project run`.
                args.program_args = p.positionals;
            }
            else // build
            {
                reject_positionals(p, "ezmk project build");
            }
            return args;
        }

        if (action == "clean")
        {
            // 1.2.0-dev.11: clean previously accepted any garbage silently
            // (--bogus / positionals) — parse it like every other subcommand.
            args.cmd = Command::ProjectClean;
            // 1.4.2 F-13: the redirect's first pass parses the full workspace
            // spec (mirroring build/test/watch). The old reduced spec accepted
            // only -w/--member, so `clean -w --stop-on-error` / `-j` / `-v`
            // failed with "unknown option" before the redirect below could run —
            // which made the dedicated clean rejection dead code.
            std::vector<OptionSpec> spec = workspace_cmd_spec();
            auto p = parse_options(argc, argv, 3, spec, "ezmk project clean");

            if (p.has("workspace"))
            {
                args.cmd = Command::WorkspaceClean;
                auto wp = parse_options(argc, argv, 3, workspace_cmd_spec(),
                                        "ezmk workspace clean");
                WorkspaceOptions w = parse_workspace_opts(wp);
                fill_members(wp, w);
                reject_positionals(wp, "ezmk workspace clean");
                reject_report_on_non_test(w, "ezmk workspace clean");
                if (w.stop_on_error)
                    ezmk::common::fatal(ezmk::common::i18n::I18nKey::workspace_err_clean_stop_on_error);
                args.workspace_opts = std::move(w);
                return args;
            }
            // Without -w the workspace-only flags are a usage error (the
            // workspace spec above accepted them so the message stays precise).
            if (p.has("member") || p.has("stop-on-error") || p.has("jobs") ||
                p.has("report"))
            {
                std::string flag = p.has("member") ? "--member"
                                   : p.has("stop-on-error") ? "--stop-on-error"
                                   : p.has("jobs") ? "-j/--jobs" : "--report";
                ezmk::common::fatal(ezmk::common::i18n::I18nKey::cli_flag_needs_workspace,
                            {{"flag", flag}});
            }
            reject_positionals(p, "ezmk project clean");
            return args;
        }

        // 1.1.0: project install
        if (action == "install")
        {
            args.cmd = Command::ProjectInstall;
            ProjectInstallOptions opts;
            std::vector<OptionSpec> spec = {
                {'v', "verbose", false},
                {'\0', "prefix", true},
                {'\0', "dry-run", false},
                {'\0', "no-headers", false},
                {'\0', "no-data", false},
            };
            auto p = parse_options(argc, argv, 3, spec, "ezmk project install");
            // 1.4.2 F-14: trailing positionals are a usage error (they used to
            // be silently ignored).
            reject_positionals(p, "ezmk project install");
            if (p.has("verbose"))       opts.verbose = true;
            if (p.has("dry-run"))       opts.dry_run = true;
            if (p.has("no-headers"))    opts.no_headers = true;
            if (p.has("no-data"))       opts.no_data = true;
            if (auto v = p.value("prefix"))
                opts.prefix = *v;
            args.project_install_opts = opts;
            return args;
        }

        // 1.1.0-dev.2: project pack
        if (action == "pack")
        {
            args.cmd = Command::ProjectPack;
            ProjectPackOptions opts;
            std::vector<OptionSpec> spec = {
                {'v', "verbose", false},
                {'\0', "output", true},
                {'\0', "precompiled", false},  // 1.2.5
                {'\0', "format", true},        // 1.3.5: <tar.gz|zip>
            };
            auto p = parse_options(argc, argv, 3, spec, "ezmk project pack");
            // 1.4.2 F-14: trailing positionals are a usage error.
            reject_positionals(p, "ezmk project pack");
            if (p.has("verbose"))     opts.verbose = true;
            if (p.has("precompiled")) opts.precompiled = true;  // 1.2.5
            opts.output_dir = ".";
            if (auto v = p.value("output")) {
                opts.output_dir = *v;
                opts.output_explicit = true;
            }
            if (auto v = p.value("format")) {
                // 1.3.5: tar.gz / zip (case-insensitive); anything else → fatal.
                // 1.4.0-dev.5: `tgz` is an alias for `tar.gz` (normalized here;
                // the archive name stays name-version.tar.gz).
                std::string fmt = *v;
                for (auto& c : fmt) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
                if (fmt == "tgz") fmt = "tar.gz";
                if (fmt != "tar.gz" && fmt != "zip") {
                    ezmk::common::fatal(ezmk::common::i18n::fmt(ezmk::common::i18n::I18nKey::cli_err_invalid_format,
                                                {{"val", *v}}));
                }
                opts.format = std::move(fmt);
                opts.format_explicit = true;
            }
            args.project_pack_opts = opts;
            return args;
        }

        // 1.2.0: project cc — generate compile_commands.json
        if (action == "cc")
        {
            args.cmd = Command::ProjectCc;
            ProjectCcOptions opts;
            std::vector<OptionSpec> spec = {
                {'o', "output", true},
                {'\0', "profile", true},
            };
            auto p = parse_options(argc, argv, 3, spec, "ezmk project cc");
            if (auto v = p.value("output"))
                opts.output = *v;
            if (auto v = p.value("profile"))
                opts.profile = *v;
            reject_positionals(p, "ezmk project cc");
            args.project_cc_opts = opts;
            return args;
        }

        // 1.2.0: project export <target> — generate CMakeLists.txt (cmake first)
        // 1.4.0-dev.1: + vscode — generate .vscode/ launch/tasks/settings
        if (action == "export")
        {
            args.cmd = Command::ProjectExport;
            ProjectExportOptions opts;
            std::vector<OptionSpec> spec = {
                {'o', "output", true},
                {'\0', "overwrite", false},
                {'\0', "profile", true},
                {'\0', "resolve", false},
                {'\0', "glob", false},
                {'\0', "no-glob", false},
            };
            auto p = parse_options(argc, argv, 3, spec, "ezmk project export");
            opts.target = require_positional(
                p, "ezmk project export",
                ezmk::common::i18n::get(ezmk::common::i18n::I18nKey::arg_export_target));
            if (opts.target != "cmake" && opts.target != "vscode")
                ezmk::common::fatal(ezmk::common::i18n::I18nKey::export_unknown_target,
                            {{"target", opts.target}});
            if (auto v = p.value("output"))
                opts.output = *v;
            if (p.has("overwrite"))
                opts.overwrite = true;
            if (auto v = p.value("profile"))
                opts.profile = *v;
            if (p.has("resolve"))
                opts.resolve = true;
            // 1.4.11 Q4-43: --glob was parsed but never applied, and --no-glob
            // silently won when both were given. Reject the conflict.
            if (p.has("glob") && p.has("no-glob")) {
                ezmk::common::fatal(ezmk::common::i18n::I18nKey::cli_err_conflicting_glob);
            }
            if (p.has("glob"))
                opts.use_glob = true;
            else if (p.has("no-glob"))
                opts.use_glob = false;
            // 1.4.0-dev.1: cmake-only flags on the vscode target — explicit
            // refusal beats silently ignoring them (design doc §3.1).
            if (opts.target == "vscode")
            {
                auto refuse = [&](const char* flag) {
                    ezmk::common::fatal(ezmk::common::i18n::I18nKey::export_flag_target_mismatch,
                                {{"flag", flag}, {"target", opts.target}});
                };
                if (!opts.output.empty()) refuse("--output");
                if (opts.resolve)             refuse("--resolve");
                if (p.has("glob"))            refuse("--glob");
                if (p.has("no-glob"))         refuse("--no-glob");
            }
            args.project_export_opts = opts;
            return args;
        }

        // 1.2.0: project import [--from <format>] [--overwrite] — import a
        // CMake project into ezmk.toml (experimental, single-direction snapshot)
        if (action == "import")
        {
            args.cmd = Command::ProjectImport;
            ProjectImportOptions opts;
            std::vector<OptionSpec> spec = {
                {'\0', "from", true},
                {'\0', "overwrite", false},
            };
            auto p = parse_options(argc, argv, 3, spec, "ezmk project import");
            reject_positionals(p, "ezmk project import");
            if (auto v = p.value("from"))
            {
                // 大小写不敏感：--from CMAKE / CMake / cmake 等价
                std::string fmt = *v;
                for (auto& c : fmt)
                    c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
                if (fmt != "cmake")
                    ezmk::common::fatal(ezmk::common::i18n::I18nKey::import_unknown_format,
                                {{"format", *v}});
                opts.from = fmt;
            }
            if (p.has("overwrite"))
                opts.overwrite = true;
            args.project_import_opts = opts;
            return args;
        }

        // 1.1.0-dev.6: project test
        if (action == "test")
        {
            args.cmd = Command::ProjectTest;
            std::vector<OptionSpec> spec = {
                {'f', "framework", true},
                {'\0', "filter", true},
                // 1.2.0-dev.11: -v accepted as an alias for -V (other commands
                // use -v for verbose; -V kept for backward compatibility).
                {'v', "verbose", false},
                {'V', "verbose", false},
                {'\0', "profile", true},   // 1.2.0-dev.12
                {'\0', "report", true},    // 1.3.2: <fmt>[:<path>] machine-readable report
                // 1.3.0-dev.2: -w redirect + workspace-only flags (rejected
                // without -w below).
                {'w', "workspace", false},
                {'j', "jobs", true},
                {'\0', "stop-on-error", false},
                {'\0', "member", true},
            };
            auto p = parse_options(argc, argv, 3, spec, "ezmk project test");
            if (p.has("workspace"))
            {
                args.cmd = Command::WorkspaceTest;
                auto wp = parse_options(argc, argv, 3, workspace_cmd_spec(),
                                        "ezmk workspace test");
                WorkspaceOptions w = parse_workspace_opts(wp);
                fill_members(wp, w);
                reject_positionals(wp, "ezmk workspace test");
                args.workspace_opts = std::move(w);
                return args;
            }
            if (p.has("jobs") || p.has("stop-on-error") || p.has("member"))
            {
                std::string flag = p.has("jobs") ? "-j/--jobs"
                                   : p.has("stop-on-error") ? "--stop-on-error"
                                                            : "--member";
                ezmk::common::fatal(ezmk::common::i18n::I18nKey::cli_flag_needs_workspace,
                            {{"flag", flag}});
            }
            // 1.4.2 F-14: trailing positionals are a usage error.
            reject_positionals(p, "ezmk project test");
            if (auto v = p.value("framework"))
                args.test_framework = *v;
            if (auto v = p.value("filter"))
                args.test_filter = *v;
            if (p.has("verbose"))
                args.test_verbose = true;
            if (auto v = p.value("profile"))
                args.test_profile = *v;
            if (auto v = p.value("report")) {
                // 1.3.2: <fmt>[:<path>] — validate the format segment now;
                // framework-specific support is checked in run_tests.
                std::string val = *v;
                auto colon = val.find(':');
                std::string fmt = colon == std::string::npos ? val : val.substr(0, colon);
                if (fmt.empty() ||
                    fmt.find_first_of(" \t\r\n") != std::string::npos)
                    ezmk::common::fatal(ezmk::common::i18n::I18nKey::cli_err_invalid_report,
                                {{"val", val}});
                args.test_report = std::move(val);
            }
            return args;
        }

        ezmk::common::fatal(ezmk::common::i18n::I18nKey::cli_unknown_subcommand,
                    {{"group", "project"}, {"sub", std::string(action)}});
    }

    static CliArgs parse_pkg_args(int argc, char **argv)
    {
        CliArgs args;
        std::string_view action = argv[2];

        if (action == "install")
        {
            args.cmd = Command::PkgInstall;
            std::vector<OptionSpec> spec = {
                {'\0', "sha256", true},
                {'y', "yes", false},
                {'\0', "locked", false},    // 1.1.0
                {'\0', "no-lock", false},   // 1.1.0
                {'\0', "branch", true},     // 1.4.1: git URL sources
            };
            add_scope_specs(spec);
            add_verbose_spec(spec);
            auto p = parse_options(argc, argv, 3, spec, "ezmk pkg install");

            auto scopes = collect_scopes(p);
            if (scopes.size() > 1)
                ezmk::common::fatal(ezmk::common::i18n::I18nKey::cli_one_scope,
                            {{"cmd", "ezmk pkg install"}});

            InstallOptions opts;
            opts.pkg_file = require_positional(
                p, "ezmk pkg install",
                ezmk::common::i18n::get(ezmk::common::i18n::I18nKey::arg_package_arg));
            // 1.5.0-dev.5: no -p/-u/-g → [settings].default_pkg_scope.
            Scope default_scope = Scope::Project;
            const std::string& configured =
                ezmk::config::runtime_config().settings.default_pkg_scope;
            if (configured == "user") default_scope = Scope::User;
            else if (configured == "global") default_scope = Scope::Global;
            opts.scope = scopes.empty() ? default_scope : scopes[0];
            if (auto s = p.value("sha256")) {
                // 1.2.0-dev.11: validate the hash format up front — a typo'd
                // value used to fail only after a full download+install.
                if (s->size() != 64 ||
                    s->find_first_not_of("0123456789abcdefABCDEF") != std::string::npos) {
                    ezmk::common::fatal(ezmk::common::i18n::I18nKey::cli_invalid_sha256,
                                {{"value", *s}});
                }
                opts.sha256 = *s;
            }
            if (p.has("yes"))
                opts.assume_yes = true;
            // 1.2.0-dev.11: --locked and --no-lock are mutually exclusive.
            if (p.has("locked") && p.has("no-lock")) {
                ezmk::common::fatal(ezmk::common::i18n::I18nKey::cli_conflicting_flags,
                            {{"cmd", "ezmk pkg install"},
                             {"flags", "--locked and --no-lock"}});
            }
            if (p.has("locked"))       // 1.1.0
                opts.locked = true;
            if (p.has("no-lock"))      // 1.1.0
                opts.no_lock = true;
            if (auto b = p.value("branch"))   // 1.4.1: git URL sources
                opts.branch = *b;
            args.install_opts = opts;
            return args;
        }

        if (action == "remove" || action == "search" || action == "info")
        {
            if (action == "remove")
                args.cmd = Command::PkgRemove;
            else if (action == "search")
                args.cmd = Command::PkgSearch;
            else
                args.cmd = Command::PkgInfo;

            std::vector<OptionSpec> spec;
            add_scope_specs(spec);
            add_verbose_spec(spec);
            auto p = parse_options(argc, argv, 3, spec,
                                   "ezmk pkg " + std::string(action));

            QueryOptions opts;
            opts.pkg_name = require_positional(
                p, "ezmk pkg " + std::string(action),
                ezmk::common::i18n::get(ezmk::common::i18n::I18nKey::arg_package_name));
            opts.scopes = collect_scopes(p);
            if (opts.scopes.empty())
                opts.scopes = {Scope::Project, Scope::User, Scope::Global};
            args.query_opts = opts;
            return args;
        }

        if (action == "list")
        {
            args.cmd = Command::PkgList;
            std::vector<OptionSpec> spec;
            add_scope_specs(spec);
            add_verbose_spec(spec);
            auto p = parse_options(argc, argv, 3, spec, "ezmk pkg list");
            if (!p.positionals.empty())
                ezmk::common::fatal(ezmk::common::i18n::I18nKey::cli_takes_no_args, {{"cmd", "ezmk pkg list"}});

            QueryOptions opts;
            opts.scopes = collect_scopes(p);
            if (opts.scopes.empty())
                opts.scopes = {Scope::Project, Scope::User, Scope::Global};
            args.query_opts = opts;
            return args;
        }

        if (action == "update")
        {
            args.cmd = Command::PkgUpdate;
            std::vector<OptionSpec> spec = {
                {'\0', "all", false},
                // 1.4.2 F-29: -y/--yes — pkg update used to hardcode
                // assume_yes=false, so an update could never run unattended.
                {'y', "yes", false},
            };
            add_scope_specs(spec);
            add_verbose_spec(spec);
            auto p = parse_options(argc, argv, 3, spec, "ezmk pkg update");

            QueryOptions opts;
            opts.update_all = p.has("all");
            opts.assume_yes = p.has("yes");
            std::string pkg_name = optional_positional(
                p, "ezmk pkg update",
                ezmk::common::i18n::get(ezmk::common::i18n::I18nKey::arg_package_name));
            if (opts.update_all)
            {
                if (!pkg_name.empty())
                    ezmk::common::warn(ezmk::common::i18n::fmt(ezmk::common::i18n::I18nKey::cli_all_ignores_name,
                                               {{"name", pkg_name}}));
                opts.pkg_name.clear();
            }
            else if (pkg_name.empty())
            {
                ezmk::common::fatal(ezmk::common::i18n::I18nKey::cli_update_needs_name_or_all);
            }
            else
            {
                opts.pkg_name = pkg_name;
            }
            opts.scopes = collect_scopes(p);
            if (opts.scopes.empty())
                opts.scopes = {Scope::Project, Scope::User, Scope::Global};
            args.query_opts = opts;
            return args;
        }

        ezmk::common::fatal(ezmk::common::i18n::I18nKey::cli_unknown_subcommand,
                    {{"group", "pkg"}, {"sub", std::string(action)}});
    }

    static CliArgs parse_repo_args(int argc, char **argv)
    {
        CliArgs args;
        std::string_view action = argv[2];

        if (action == "add")
        {
            args.cmd = Command::RepoAdd;
            std::vector<OptionSpec> spec = {
                {'\0', "name", true},
                {'\0', "branch", true},
                {'\0', "trust_level", true},
            };
            add_scope_specs(spec);
            add_verbose_spec(spec);
            auto p = parse_options(argc, argv, 3, spec, "ezmk repo add");

            auto scopes = collect_scopes(p);
            if (scopes.size() > 1)
                ezmk::common::fatal(ezmk::common::i18n::I18nKey::cli_one_scope, {{"cmd", "ezmk repo add"}});

            RepoOptions opts;
            opts.url = require_positional(
                p, "ezmk repo add",
                ezmk::common::i18n::get(ezmk::common::i18n::I18nKey::arg_repo_url));
            opts.scopes = scopes.empty() ? std::vector<Scope>{Scope::Project} : scopes;
            if (auto n = p.value("name"))
                opts.name = *n;
            if (auto b = p.value("branch"))
                opts.branch = *b;
            if (auto t = p.value("trust_level"))
                opts.trust_level = *t;
            args.repo_opts = std::move(opts);
            return args;
        }

        if (action == "remove" || action == "update")
        {
            bool is_remove = (action == "remove");
            args.cmd = is_remove ? Command::RepoRemove : Command::RepoUpdate;

            std::vector<OptionSpec> spec;
            add_scope_specs(spec);
            add_verbose_spec(spec);
            auto p = parse_options(argc, argv, 3, spec,
                                   "ezmk repo " + std::string(action));

            std::string name = optional_positional(
                p, "ezmk repo " + std::string(action),
                ezmk::common::i18n::get(ezmk::common::i18n::I18nKey::arg_repo_name));
            if (is_remove && name.empty())
                ezmk::common::fatal(ezmk::common::i18n::I18nKey::cli_arg_required,
                            {{"cmd", "ezmk repo remove"},
                             {"what", ezmk::common::i18n::get(ezmk::common::i18n::I18nKey::arg_repo_name)}});

            RepoOptions opts;
            opts.name = name;
            opts.scopes = collect_scopes(p);
            if (opts.scopes.empty())
                opts.scopes = {Scope::Project, Scope::User, Scope::Global};
            args.repo_opts = std::move(opts);
            return args;
        }

        if (action == "list")
        {
            args.cmd = Command::RepoList;
            std::vector<OptionSpec> spec;
            add_scope_specs(spec);
            add_verbose_spec(spec);
            auto p = parse_options(argc, argv, 3, spec, "ezmk repo list");
            if (!p.positionals.empty())
                ezmk::common::fatal(ezmk::common::i18n::I18nKey::cli_takes_no_args, {{"cmd", "ezmk repo list"}});

            RepoOptions opts;
            opts.scopes = collect_scopes(p);
            if (opts.scopes.empty())
                opts.scopes = {Scope::Project, Scope::User, Scope::Global};
            args.repo_opts = std::move(opts);
            return args;
        }

        if (action == "info")     // 0.2.5+
        {
            args.cmd = Command::RepoInfo;
            std::vector<OptionSpec> spec;
            add_scope_specs(spec);
            add_verbose_spec(spec);
            auto p = parse_options(argc, argv, 3, spec, "ezmk repo info");

            RepoOptions opts;
            opts.name = require_positional(
                p, "ezmk repo info",
                ezmk::common::i18n::get(ezmk::common::i18n::I18nKey::arg_repo_name));
            opts.scopes = collect_scopes(p);
            if (opts.scopes.empty())
                opts.scopes = {Scope::Project, Scope::User, Scope::Global};
            args.repo_opts = std::move(opts);
            return args;
        }

        ezmk::common::fatal(ezmk::common::i18n::I18nKey::cli_unknown_subcommand,
                    {{"group", "repo"}, {"sub", std::string(action)}});
    }

    static CliArgs parse_utils_args(int argc, char **argv)
    {
        CliArgs args;
        args.cmd = Command::Utils;
        args.utils_name = (argc >= 3) ? argv[2] : "";
        // Everything after the tool name is passed to the tool verbatim.
        // A single leading "--" separator is consumed so callers can write
        // `ezmk utils fmt -- --help` to forward flags that would otherwise
        // look like ezmk options.
        bool dropped_separator = false;
        for (int i = 3; i < argc; ++i)
        {
            if (!dropped_separator && std::string(argv[i]) == "--")
            {
                dropped_separator = true;
                continue;
            }
            args.utils_args.push_back(argv[i]);
        }
        return args;
    }

    // ===================================================================
    // 1.3.0-dev.2: `ezmk workspace` command group parser
    // ===================================================================

    static CliArgs parse_workspace_args(int argc, char **argv)
    {
        CliArgs args;
        std::string_view action = argv[2];

        if (action == "list")
        {
            args.cmd = Command::WorkspaceList;
            // 1.3.3: accept -v/--verbose (accepted + ignored) so the shorthand
            // expansion hint (`ezmk wl -v` → "wl → workspace list") displays.
            std::vector<OptionSpec> spec;
            add_verbose_spec(spec);
            auto p = parse_options(argc, argv, 3, spec, "ezmk workspace list");
            reject_positionals(p, "ezmk workspace list");
            return args;
        }

        if (action == "build" || action == "test" || action == "clean" ||
            action == "watch")
        {
            std::string cmd_name = "ezmk workspace " + std::string(action);
            if (action == "build")
                args.cmd = Command::WorkspaceBuild;
            else if (action == "test")
                args.cmd = Command::WorkspaceTest;
            else if (action == "watch")
                args.cmd = Command::WorkspaceWatch;
            else
                args.cmd = Command::WorkspaceClean;

            // 1.4.0-dev.5: watch reuses the shared spec (already has -j /
            // --member) plus -r/--run (forwarded to member watchers).
            auto spec = workspace_cmd_spec();
            if (action == "watch")
                spec.push_back({'r', "run", false});

            auto p = parse_options(argc, argv, 3, spec, cmd_name);
            WorkspaceOptions w = parse_workspace_opts(p);
            fill_members(p, w);
            reject_positionals(p, cmd_name);

            // 1.3.0-dev.2: clean is a plain batch operation — no dependency
            // semantics, so --stop-on-error is rejected explicitly.
            if (action == "clean" && w.stop_on_error)
                ezmk::common::fatal(ezmk::common::i18n::I18nKey::workspace_err_clean_stop_on_error);
            // 1.3.2: --report is test-only.
            if (action != "test")
                reject_report_on_non_test(w, cmd_name);
            // 1.4.0-dev.5: --run is watch-only.
            if (p.has("run"))
                w.watch_run = true;

            args.workspace_opts = std::move(w);
            return args;
        }

        // 1.4.0-dev.7: `ezmk workspace scan [<dir>] [--dry-run] [-y]` —
        // scan a directory tree for ezmk projects and create/update
        // ezmk-workspace.toml. Not a `-w` redirect target; accepts at most
        // one positional (the scan directory, default cwd).
        if (action == "scan")
        {
            args.cmd = Command::WorkspaceScan;
            WorkspaceScanOptions opts;
            std::vector<OptionSpec> spec = {
                {'\0', "dry-run", false},
                {'y', "yes", false},
            };
            add_verbose_spec(spec);
            auto p = parse_options(argc, argv, 3, spec, "ezmk workspace scan");
            if (p.has("dry-run")) opts.dry_run = true;
            if (p.has("yes")) opts.assume_yes = true;
            if (p.positionals.size() > 1) {
                ezmk::common::fatal(ezmk::common::i18n::fmt(
                    ezmk::common::i18n::I18nKey::cli_too_many_args,
                    {{"cmd", "ezmk workspace scan"}, {"what", "<dir>"}}));
            }
            if (!p.positionals.empty()) opts.dir = p.positionals[0];
            args.workspace_scan_opts = std::move(opts);
            return args;
        }

        ezmk::common::fatal(ezmk::common::i18n::I18nKey::cli_unknown_subcommand,
                    {{"group", "workspace"}, {"sub", std::string(action)}});
    }

    // 1.2.3: `ezmk example` — list built-in examples or scaffold one:
    //   ezmk example                    → list
    //   ezmk example list               → list
    //   ezmk example <name> [-o <dir>]  → scaffold ./<name>/ (or <dir>/<name>/)
    // 1.4.2 F-16: parse from index 2 like every other subcommand. The old code
    // took argv[2] as the name unconditionally, so `--help` (as a name), an
    // option placed before the name (`-o dir name`), and `list garbage` all
    // misbehaved.
    static CliArgs parse_example_args(int argc, char **argv)
    {
        CliArgs args;
        args.cmd = Command::Example;

        std::vector<OptionSpec> spec = {
            {'o', "output", true},
            {'h', "help", false},
        };
        // 1.4.2 F-16: `ezmk example` is the only single-level command group —
        // argv[2] is already an option or the example name, so parsing starts at
        // index 2 (every other command has a two-word prefix at argv[1..2]).
        auto p = parse_options(argc, argv, 2, spec, "ezmk example");

        ExampleOptions opts;
        if (p.has("help"))
        {
            opts.help = true;
            args.example_opts = std::move(opts);
            return args;
        }

        // 1.5.0-dev.2: -o wins; otherwise the configured examples base
        // ([base_dir].examples, user overrides global) or "." (default).
        opts.output_dir = ".";
        if (auto o = p.value("output")) {
            opts.output_dir = *o;
        } else if (auto ex = ezmk::config::effective_examples()) {
            opts.output_dir = ex->string();
        }

        if (p.positionals.empty())
        {
            opts.list = true;                       // `ezmk example` → list
        }
        else if (p.positionals[0] == "list")
        {
            if (p.positionals.size() > 1)
                ezmk::common::fatal(ezmk::common::i18n::I18nKey::cli_unexpected_arg,
                            {{"cmd", "ezmk example"}, {"arg", p.positionals[1]}});
            opts.list = true;
        }
        else
        {
            opts.name = p.positionals[0];
            if (p.positionals.size() > 1)
                ezmk::common::fatal(ezmk::common::i18n::I18nKey::cli_unexpected_arg,
                            {{"cmd", "ezmk example"}, {"arg", p.positionals[1]}});
        }
        args.example_opts = std::move(opts);
        return args;
    }

    // 1.5.5: `ezmk config show|edit|reset`.  This is a two-word command
    // group whose only scope flags are --user (default) and --global.
    static CliArgs parse_config_args(int argc, char **argv)
    {
        CliArgs args;
        std::string_view action = argv[2];
        std::vector<OptionSpec> spec = {
            {'\0', "user", false},
            {'\0', "global", false},
        };
        std::string cmd_name;
        if (action == "show") {
            args.cmd = Command::ConfigShow;
            cmd_name = "ezmk config show";
        } else if (action == "edit") {
            args.cmd = Command::ConfigEdit;
            cmd_name = "ezmk config edit";
            spec.push_back({'\0', "editor", true});
        } else if (action == "reset") {
            args.cmd = Command::ConfigReset;
            cmd_name = "ezmk config reset";
            spec.push_back({'\0', "no_backup", false});
        } else {
            ezmk::common::fatal(ezmk::common::i18n::I18nKey::cli_unknown_subcommand,
                        {{"group", "config"}, {"sub", std::string(action)}});
        }
        auto p = parse_options(argc, argv, 3, spec, cmd_name);
        ConfigOptions opts;
        if (p.has("user") && p.has("global"))
            ezmk::common::fatal(ezmk::common::i18n::I18nKey::cli_config_scope_conflict,
                        {{"cmd", cmd_name}});
        if (p.has("global")) opts.scope = Scope::Global;
        if (action == "edit") {
            if (auto e = p.value("editor")) {
                opts.editor = *e;
                opts.editor_explicit = true;
            }
        }
        if (action == "reset" && p.has("no_backup"))
            opts.no_backup = true;
        reject_positionals(p, cmd_name);
        args.config_opts = std::move(opts);
        return args;
    }

    // True when the first non-global token is the 'config' command group.
    // Used both for dispatch and (in main) to suppress the automatic user
    // config template generation before `config reset/edit` runs.
    static bool config_group_invocation(const std::vector<std::string>& toks)
    {
        for (size_t i = 1; i < toks.size(); ++i) {
            const std::string& t = toks[i];
            if (t == "--") return false;
            if (t == "--config" || t == "--lang") {
                ++i; // option value
                continue;
            }
            if (t.rfind("--config=", 0) == 0 || t.rfind("--lang=", 0) == 0 ||
                t == "--no-config" || t == "--verbose" || t == "-v")
                continue;
            if (!t.empty() && t[0] == '-') continue; // unknown global option
            return t == "config";
        }
        return false;
    }

    // 1.5.5: the config group ignores --config/--no-config: only the
    // standard user/global paths are valid targets.
    static bool config_group_has_file_override(const std::vector<std::string>& toks)
    {
        if (!config_group_invocation(toks)) return false;
        for (size_t i = 1; i < toks.size(); ++i) {
            const std::string& t = toks[i];
            if (t == "--") break;
            if (t == "--lang") { ++i; continue; }
            if (t == "--config" || t == "--no-config" ||
                t.rfind("--config=", 0) == 0)
                return true;
        }
        return false;
    }

    // 1.5.5: raw-argv scans for main() before load_runtime_config().  They
    // deliberately ignore --color (without validating it or printing errors):
    // this runs before i18n is initialised and before the real parser reports
    // malformed global arguments.
    static std::vector<std::string> raw_config_group_tokens(int argc, char** argv)
    {
        std::vector<std::string> toks;
        toks.reserve(argc > 0 ? static_cast<size_t>(argc) : 0);
        for (int i = 0; i < argc; ++i) toks.emplace_back(argv[i]);
        std::vector<std::string> out;
        if (!toks.empty()) out.push_back(toks[0]);
        bool passthrough = false;
        for (size_t i = 1; i < toks.size(); ++i) {
            const std::string& t = toks[i];
            if (passthrough) { out.push_back(t); continue; }
            if (t == "--") { passthrough = true; out.push_back(t); continue; }
            if (t == "--color") { if (i + 1 < toks.size()) ++i; continue; }
            if (t.rfind("--color=", 0) == 0) continue;
            out.push_back(t);
        }
        return out;
    }

    bool config_group_invocation(int argc, char** argv)
    {
        return config_group_invocation(raw_config_group_tokens(argc, argv));
    }

    bool config_group_has_file_override(int argc, char** argv)
    {
        return config_group_has_file_override(raw_config_group_tokens(argc, argv));
    }

    // ===================================================================
    // Main parse entry point
    // ===================================================================

    // 0.2.6+: parse a --color value (case-insensitive). Aborts (fatal) on an
    // unrecognized mode. `always/enable`, `auto/default`, `never/disable`.
    static ezmk::common::ColorMode parse_color_mode(const std::string &raw)
    {
        std::string v;
        v.reserve(raw.size());
        for (char c : raw)
            v.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
        if (v == "always" || v == "enable" || v == "on" ||
            v == "16colors" || v == "256colors" || v == "truecolor")
            return ezmk::common::ColorMode::Always;
        if (v == "never" || v == "disable" || v == "off")
            return ezmk::common::ColorMode::Never;
        if (v == "auto" || v == "default")
            return ezmk::common::ColorMode::Auto;
        ezmk::common::fatal(ezmk::common::i18n::I18nKey::cli_invalid_color, {{"val", raw}});
    }

    // 0.2.6+: consume the global --color=<mode> / --color <mode> option from the
    // token list wherever it appears (before "--"), applying it via
    // ezmk::common::set_color_mode so per-command parsers never see it. Tokens after a
    // "--" separator are left untouched (they belong to utils / project run).
    static void strip_color_option(std::vector<std::string> &toks)
    {
        std::vector<std::string> out;
        out.reserve(toks.size());
        bool applied = false;
        bool passthrough = false;
        ezmk::common::ColorMode mode = ezmk::common::ColorMode::Auto;

        if (!toks.empty())
            out.push_back(toks[0]); // program name

        for (size_t i = 1; i < toks.size(); ++i)
        {
            const std::string &t = toks[i];
            if (passthrough)
            {
                out.push_back(t);
                continue;
            }
            if (t == "--")
            {
                passthrough = true;
                out.push_back(t);
                continue;
            }
            if (t == "--color")
            {
                if (i + 1 >= toks.size())
                    ezmk::common::fatal(ezmk::common::i18n::I18nKey::cli_invalid_color, {{"val", ""}});
                mode = parse_color_mode(toks[++i]);
                applied = true;
                continue;
            }
            if (t.rfind("--color=", 0) == 0)
            {
                mode = parse_color_mode(t.substr(8));
                applied = true;
                continue;
            }
            out.push_back(t);
        }

        toks.swap(out);
        if (applied)
            ezmk::common::set_color_mode(mode);
    }

    // 1.5.0-dev.1: consume the global --config / --no-config options (before
    // "--") so command parsers never see them. load_runtime_config() already
    // read them in main(); this only keeps CLI parsing clean.
    static void strip_config_options(std::vector<std::string>& toks) {
        std::vector<std::string> out;
        out.reserve(toks.size());
        bool passthrough = false;
        if (!toks.empty()) out.push_back(toks[0]);
        for (size_t i = 1; i < toks.size(); ++i) {
            const std::string& t = toks[i];
            if (passthrough) { out.push_back(t); continue; }
            if (t == "--") { passthrough = true; out.push_back(t); continue; }
            if (t == "--no-config") continue;
            if (t == "--config") {
                if (i + 1 >= toks.size())
                    ezmk::common::fatal(ezmk::common::i18n::fmt(
                        ezmk::common::i18n::I18nKey::cli_option_requires_value,
                        {{"option", "--config"}}));
                ++i;
                continue;
            }
            if (t.rfind("--config=", 0) == 0) {
                if (t.size() == 9)
                    ezmk::common::fatal(ezmk::common::i18n::fmt(
                        ezmk::common::i18n::I18nKey::cli_option_requires_value,
                        {{"option", "--config"}}));
                continue;
            }
            if (t == "--lang") {
                if (i + 1 >= toks.size())
                    ezmk::common::fatal(ezmk::common::i18n::fmt(
                        ezmk::common::i18n::I18nKey::cli_option_requires_value,
                        {{"option", "--lang"}}));
                ++i;
                continue;
            }
            if (t.rfind("--lang=", 0) == 0) {
                if (t.size() == 7)
                    ezmk::common::fatal(ezmk::common::i18n::fmt(
                        ezmk::common::i18n::I18nKey::cli_option_requires_value,
                        {{"option", "--lang"}}));
                continue;
            }
            out.push_back(t);
        }
        toks.swap(out);
    }

    CliArgs parse(int argc, char **argv)
    {
        CliArgs args;

        // 0.2.6+: consume the global --color option first (wherever it appears),
        // so command-specific parsers below never see it. Backing storage kept
        // alive for the whole function (parse_*_args read from argv).
        std::vector<std::string> toks;
        toks.reserve(argc);
        for (int i = 0; i < argc; ++i)
            // 1.1.3 C5: 依赖 C 字符串语义：std::string(argv[i]) 在首个 NUL 处截断。
            // OS 不会传入含嵌入 NUL 的 argv，故此处无需额外防御（已知限制，不是待办项）。
        toks.emplace_back(argv[i]);
        strip_color_option(toks);
        if (config_group_invocation(toks) && config_group_has_file_override(toks))
            ezmk::common::fatal(ezmk::common::i18n::I18nKey::cli_config_no_file_override);
        strip_config_options(toks);

        if (toks.size() < 2)
        {
            args.cmd = Command::Help;
            return args;
        }

        // 0.9.8+: pre-scan for --verbose/-v before shorthand expansion,
        // so we can record the expansion hint when verbose mode is active.
        // Stop at "--" (end-of-options marker — what follows is positional args).
        bool any_verbose = false;
        for (int i = 1; i < argc; ++i) {
            std::string_view a(argv[i]);
            if (a == "--") break;
            if (a == "-v" || a == "--verbose") {
                any_verbose = true;
                break;
            }
        }

        // 0.2.6+: top-level command shorthands. Expand toks[1] into its full
        // group[/action] form BEFORE any further parsing, so downstream logic
        // and error messages all see the canonical command names. Aliases only
        // apply at the command position (e.g. `ezmk project pn` is NOT an alias
        // and correctly reports an unknown project subcommand).
        static const std::map<std::string_view,
                               std::pair<const char *, const char *>>
            kAliases = {
                // 1.1.0-pre.1: top-level aliases (natural language commands)
                {"build",  {"project", "build"}},
                {"run",    {"project", "run"}},
                {"clean",  {"project", "clean"}},
                {"watch",  {"project", "watch"}},
                {"install",{"project", "install"}},
                {"test",   {"project", "test"}},
                {"pack",   {"project", "pack"}},
                // 0.2.6+: two-letter shorthands
                {"pn", {"project", "new"}},   {"pb", {"project", "build"}},
                {"pr", {"project", "run"}},   {"pc", {"project", "clean"}},
                {"pi", {"project", "install"}}, {"pp", {"project", "pack"}},
                {"pw", {"project", "watch"}},
                {"pt", {"project", "test"}},       // 1.1.0-dev.6
                {"ki", {"pkg", "install"}},
                {"kr", {"pkg", "remove"}},    {"ks", {"pkg", "search"}},
                {"kn", {"pkg", "info"}},      {"kl", {"pkg", "list"}},
                {"ku", {"pkg", "update"}},    {"ra", {"repo", "add"}},
                {"rr", {"repo", "remove"}},   {"rl", {"repo", "list"}},
                {"ru", {"repo", "update"}},   {"ri", {"repo", "info"}},
                // 1.3.3: workspace two-letter shorthands (组首字母 + 子命令首字母)
                {"wl", {"workspace", "list"}},  {"wb", {"workspace", "build"}},
                {"wt", {"workspace", "test"}},  {"wc", {"workspace", "clean"}},
                {"ww", {"workspace", "watch"}}, // 1.4.0-dev.5
                {"ws", {"workspace", "scan"}},  // 1.4.0-dev.7
                {"u", {"utils", nullptr}},    {"h", {"help", nullptr}},
                {"v", {"version", nullptr}},
            };

        if (auto it = kAliases.find(std::string_view(toks[1])); it != kAliases.end())
        {
            // 0.9.8+: record expansion for --verbose display
            if (any_verbose) {
                std::string alias(toks[1]);
                std::string full = it->second.first;
                if (it->second.second)
                    full += std::string(" ") + it->second.second;
                args.shorthand_expansion = alias + " → " + full;
            }

            std::vector<std::string> expanded;
            expanded.emplace_back(toks[0]);
            expanded.emplace_back(it->second.first);
            if (it->second.second)
                expanded.emplace_back(it->second.second);
            for (size_t i = 2; i < toks.size(); ++i)
                expanded.emplace_back(toks[i]);
            toks = std::move(expanded);
        }

        // Rebuild a char** view over toks for the existing argc/argv parsers.
        std::vector<char *> argv_buf;
        argv_buf.reserve(toks.size());
        for (auto &s : toks)
            argv_buf.push_back(const_cast<char *>(s.c_str()));
        argc = static_cast<int>(argv_buf.size());
        argv = argv_buf.data();

        std::string_view arg1 = argv[1];
        if (arg1 == "help" || arg1 == "--help" || arg1 == "-h")
        {
            args.cmd = Command::Help;
            if (argc == 2)
                return args;
            // 1.5.6: only --all is accepted after the root help command.
            if (argc == 3 && std::string_view(argv[2]) == "--all")
            {
                args.help_topic = HelpTopic::All;
                return args;
            }
            ezmk::common::fatal(ezmk::common::i18n::I18nKey::cli_help_invalid_args);
        }
        if (arg1 == "version" || arg1 == "--version" || arg1 == "-V")
        {
            args.cmd = Command::Version;
            return args;
        }

        // 1.5.6: canonical per-group help entry: ezmk <group> help.
        // --help / -h in the same position are accepted equivalents.
        HelpTopic group_help_topic = HelpTopic::Default;
        if (arg1 == "project") group_help_topic = HelpTopic::Project;
        else if (arg1 == "pkg") group_help_topic = HelpTopic::Pkg;
        else if (arg1 == "repo") group_help_topic = HelpTopic::Repo;
        else if (arg1 == "workspace") group_help_topic = HelpTopic::Workspace;
        else if (arg1 == "config") group_help_topic = HelpTopic::Config;

        if (group_help_topic != HelpTopic::Default && argc >= 3)
        {
            std::string_view arg2 = argv[2];
            if (arg2 == "help" || arg2 == "--help" || arg2 == "-h")
            {
                if (argc != 3)
                    ezmk::common::fatal(ezmk::common::i18n::I18nKey::cli_help_invalid_args);
                args.cmd = Command::Help;
                args.help_topic = group_help_topic;
                return args;
            }
        }

        if (argc < 3)
        {
            // 1.2.3: `ezmk example` (no subcommand) means `example list`.
            if (arg1 == "example") {
                auto result = parse_example_args(argc, argv);
                result.shorthand_expansion = std::move(args.shorthand_expansion);
                return result;
            }
            if (group_help_topic != HelpTopic::Default)
                ezmk::common::fatal(ezmk::common::i18n::I18nKey::cli_group_requires_subcommand,
                            {{"group", std::string(arg1)}});
            ezmk::common::fatal(ezmk::common::i18n::I18nKey::cli_requires_subcommand,
                        {{"group", std::string(arg1)}});
        }

        std::string_view group = argv[1];

        if (group == "project") {
            auto result = parse_project_args(argc, argv);
            result.shorthand_expansion = std::move(args.shorthand_expansion);
            return result;
        }
        if (group == "pkg") {
            auto result = parse_pkg_args(argc, argv);
            result.shorthand_expansion = std::move(args.shorthand_expansion);
            return result;
        }
        if (group == "repo") {
            auto result = parse_repo_args(argc, argv);
            result.shorthand_expansion = std::move(args.shorthand_expansion);
            return result;
        }
        if (group == "utils") {
            auto result = parse_utils_args(argc, argv);
            result.shorthand_expansion = std::move(args.shorthand_expansion);
            return result;
        }
        if (group == "example") {
            auto result = parse_example_args(argc, argv);
            result.shorthand_expansion = std::move(args.shorthand_expansion);
            return result;
        }
        if (group == "config") {
            auto result = parse_config_args(argc, argv);
            result.shorthand_expansion = std::move(args.shorthand_expansion);
            return result;
        }
        if (group == "workspace") {   // 1.3.0-dev.2
            auto result = parse_workspace_args(argc, argv);
            result.shorthand_expansion = std::move(args.shorthand_expansion);
            return result;
        }

        // 0.9.4+: suggest closest matching command. 1.4.11 Q4-20: the fatal at
        // the end of this branch reports the unknown command and exits non-zero.
        {
            std::vector<std::string> cmds = {
                "project", "pkg", "repo", "utils", "example", "workspace", "config",
                "help", "version"
            };
            auto matches = ezmk::common::closest_match(std::string(group), cmds, 2);
            if (!matches.empty()) {
                std::string suggestion = matches[0];
                for (size_t i = 1; i < matches.size() && i < 3; ++i)
                    suggestion += ", " + matches[i];
                ezmk::common::error(ezmk::common::i18n::I18nKey::cli_did_you_mean,
                            {{"suggestion", suggestion}});
            }
            std::string avail;
            for (size_t i = 0; i < cmds.size(); ++i) {
                if (i > 0) avail += ", ";
                avail += cmds[i];
            }
            ezmk::common::error(ezmk::common::i18n::I18nKey::cli_available_commands,
                        {{"commands", avail}});
        }
        // 1.4.11 Q4-20: an unknown command is an error — exit non-zero instead
        // of printing usage and returning 0.
        ezmk::common::fatal(ezmk::common::i18n::I18nKey::cli_unknown_command,
                    {{"cmd", std::string(group)}});
        return args;  // unreachable (fatal throws)
    }

    void print_usage_all()
    {
        using namespace ezmk::common::i18n;

        // Render one command row: a literal usage string left-padded to a fixed
        // column, followed by the localized description. Long usage strings
        // (e.g. workspace rows) overflow the column — keep a single space so
        // the description never glues to the usage (1.4.0-pre.1 i18n 收口).
        auto row = [](const std::string &usage, I18nKey desc) {
            std::cout << "  " << std::left << std::setw(52) << usage;
            if (usage.size() >= 52) std::cout << " ";
            std::cout << get(desc) << "\n";
        };
        // Render an indented continuation line (e.g. full command form).
        auto sub = [](const std::string &text) {
            std::cout << "       " << text << "\n";
        };

        std::cout << get(I18nKey::cli_usage_header) << "\n\n"
                  << get(I18nKey::cli_usage_usage) << ":\n\n";
        std::cout << "  " << get(I18nKey::help_group_hint) << "\n\n";

        // ── §1: Daily build commands ──────────────────────────────
        std::cout << get(I18nKey::help_section_daily) << "\n";
        row("ezmk build    [flags]", I18nKey::help_project_build);
        sub(get(I18nKey::help_full_form) + ": ezmk project build");
        row("ezmk run      [flags] [-- args]", I18nKey::help_project_run);
        sub(get(I18nKey::help_full_form) + ": ezmk project run");
        row("ezmk clean", I18nKey::help_project_clean);
        sub(get(I18nKey::help_full_form) + ": ezmk project clean");
        row("ezmk watch    [flags]", I18nKey::help_project_watch);
        sub(get(I18nKey::help_full_form) + ": ezmk project watch");
        row("ezmk install  [flags]", I18nKey::help_project_install);
        sub(get(I18nKey::help_full_form) + ": ezmk project install");
        row("ezmk test     [flags]", I18nKey::help_project_test);
        sub(get(I18nKey::help_full_form) + ": ezmk project test");
        std::cout << "\n";

        // ── §2: Project init ─────────────────────────────────────
        std::cout << get(I18nKey::help_section_init) << "\n";
        row("ezmk project new  <name> [--type <t>]", I18nKey::help_project_new);
        row("ezmk project pack [--output <dir>] [--precompiled]", I18nKey::help_project_pack);
        row("ezmk project cc   [-o <path>] [--profile <p>]", I18nKey::help_project_cc);
        row("ezmk project export <cmake|vscode> [flags]", I18nKey::help_project_export);
        row("ezmk project import [--from <fmt>] [--overwrite]", I18nKey::help_project_import);
        std::cout << "\n";

        // ── §3: Package & repo management (advanced) ──────────────
        std::cout << get(I18nKey::help_section_advanced) << "\n";
        row("ezmk pkg install  [flags] <pkg>", I18nKey::help_pkg_install);
        row("ezmk pkg remove   [-p|-u|-g] <pkg>", I18nKey::help_pkg_remove);
        row("ezmk pkg search   [-p|-u|-g] <pkg>", I18nKey::help_pkg_search);
        row("ezmk pkg info     [-p|-u|-g] <pkg>", I18nKey::help_pkg_info);
        row("ezmk pkg list     [-p|-u|-g]", I18nKey::help_pkg_list);
        row("ezmk pkg update   [-p|-u|-g] [--all] [<pkg>]", I18nKey::help_pkg_update);
        std::cout << "\n";
        row("ezmk repo add     [flags] <url_or_path>", I18nKey::help_repo_add);
        row("ezmk repo remove  [-p|-u|-g] <name>", I18nKey::help_repo_remove);
        row("ezmk repo update  [-p|-u|-g] [<name>]", I18nKey::help_repo_update);
        row("ezmk repo list    [-p|-u|-g]", I18nKey::help_repo_list);
        row("ezmk repo info    [-p|-u|-g] <name>", I18nKey::help_repo_info);
        std::cout << "\n";

        // ── §4: Other ────────────────────────────────────────────
        std::cout << get(I18nKey::help_section_other) << "\n";
        row("ezmk example [<name>] [-o <dir>]", I18nKey::help_example);
        row("ezmk utils   <name> [-- args]", I18nKey::help_utils);
        row("ezmk help", I18nKey::help_help);
        row("ezmk version", I18nKey::help_version);
        std::cout << "\n";

        // ── §4.2: Configuration (1.5.5) ───────────────────────────
        std::cout << get(I18nKey::help_section_config) << "\n";
        row("ezmk config show  [--user|--global]", I18nKey::help_config_show);
        row("ezmk config edit  [--user|--global] [--editor=<command>]", I18nKey::help_config_edit);
        row("ezmk config reset [--user|--global] [--no_backup]", I18nKey::help_config_reset);
        std::cout << "\n";

        // ── §4.5: Workspace (1.3.0-dev.2) ─────────────────────────
        std::cout << get(I18nKey::help_section_workspace) << "\n";
        row("ezmk workspace list", I18nKey::help_workspace_list);
        row("ezmk workspace build [-j N] [--stop-on-error] [--member <n>]", I18nKey::help_workspace_build);
        row("ezmk workspace test  [-j N] [--stop-on-error] [--member <n>]", I18nKey::help_workspace_test);
        row("ezmk workspace watch [-j N] [--stop-on-error] [--member <n>] [-r]", I18nKey::help_workspace_watch);
        row("ezmk workspace clean [--member <n>]", I18nKey::help_workspace_clean);
        row("ezmk workspace scan [<dir>] [--dry-run] [-y]", I18nKey::help_workspace_scan);  // 1.4.0-dev.7
        sub(get(I18nKey::help_full_form) + ": " + get(I18nKey::help_workspace_redirect));  // 1.4.0-pre.1: i18n 化
        std::cout << "\n";

        // ── §5: Common options ────────────────────────────────────
        std::cout << get(I18nKey::help_section_options) << "\n";
        std::cout << get(I18nKey::cli_usage_scopes) << "\n";
        row("-p", I18nKey::help_scope_project);
        row("-u", I18nKey::help_scope_user);
        row("-g", I18nKey::help_scope_global);
        std::cout << "  " << get(I18nKey::help_scope_combined) << "\n\n";

        row("--disable-cache", I18nKey::help_flag_disable_cache);
        row("--verbose, -v", I18nKey::help_flag_verbose);
        row("-j, --jobs <N>", I18nKey::help_flag_jobs);
        row("--profile <name>", I18nKey::help_flag_profile);
        row("--auto-update", I18nKey::help_flag_auto_update);
        row("-w, --workspace", I18nKey::help_flag_workspace);   // 1.3.0-dev.2
        row("--stop-on-error", I18nKey::help_flag_stop_on_error);   // 1.3.0-dev.2
        row("--member <name>", I18nKey::help_flag_member);     // 1.3.0-dev.2
        row("--sha256 <hash>", I18nKey::help_flag_sha256);
        row("-y, --yes", I18nKey::help_flag_yes);
        // 1.5.0-pre.1: global config / language switches must be discoverable.
        row("--config <file>", I18nKey::help_flag_config);
        row("--no-config", I18nKey::help_flag_no_config);
        row("--lang <tag>", I18nKey::help_flag_lang);
        row("--color=<mode>", I18nKey::help_flag_color);
        std::cout << "\n";

        // GNU-style option syntax note.
        std::cout << get(I18nKey::help_option_syntax_title) << "\n"
                  << "  " << get(I18nKey::help_option_syntax_long) << "\n"
                  << "  " << get(I18nKey::help_option_syntax_short) << "\n"
                  << "  " << get(I18nKey::help_option_syntax_dashdash) << "\n";

        // See also: offline manual pages (1.4.3, M-08).
        std::cout << "  " << get(I18nKey::help_see_also_man) << "\n";
    }

    // -----------------------------------------------------------------
    // 1.5.6: default root help is intentionally short. The complete old
    // reference remains in print_usage_all(); command groups have their
    // own pages via print_group_usage().
    // -----------------------------------------------------------------
    void print_usage()
    {
        using namespace ezmk::common::i18n;

        auto row = [](const std::string &usage, I18nKey desc) {
            std::cout << "  " << std::left << std::setw(32) << usage;
            if (usage.size() >= 32) std::cout << " ";
            std::cout << get(desc) << "\n";
        };

        std::cout << get(I18nKey::cli_usage_header) << "\n\n"
                  << get(I18nKey::cli_usage_usage) << ":\n\n";

        std::cout << get(I18nKey::help_section_common) << "\n";
        row("ezmk build    [flags]", I18nKey::help_project_build);
        row("ezmk run      [flags] [-- args]", I18nKey::help_project_run);
        row("ezmk clean", I18nKey::help_project_clean);
        row("ezmk watch    [flags]", I18nKey::help_project_watch);
        row("ezmk install  [flags]", I18nKey::help_project_install);
        row("ezmk test     [flags]", I18nKey::help_project_test);
        std::cout << "\n";

        std::cout << get(I18nKey::help_section_global_commands) << "\n";
        row("ezmk help [--all]", I18nKey::help_help);
        row("ezmk version", I18nKey::help_version);
        std::cout << "\n";

        std::cout << get(I18nKey::help_section_groups) << "\n";
        row("project", I18nKey::help_group_project);
        row("pkg", I18nKey::help_group_pkg);
        row("repo", I18nKey::help_group_repo);
        row("workspace", I18nKey::help_group_workspace);
        row("config", I18nKey::help_group_config);
        std::cout << "  " << get(I18nKey::help_group_hint) << "\n\n";

        std::cout << get(I18nKey::help_section_global_options) << "\n";
        row("--config <file>", I18nKey::help_short_flag_config);
        row("--no-config", I18nKey::help_short_flag_no_config);
        row("--lang <tag>", I18nKey::help_short_flag_lang);
        row("--color=<mode>", I18nKey::help_short_flag_color);
        std::cout << "\n  " << get(I18nKey::help_all_hint) << "\n";
        std::cout << "  " << get(I18nKey::help_see_also_man) << "\n";
    }

    void print_group_usage(HelpTopic topic)
    {
        using namespace ezmk::common::i18n;

        auto row = [](const std::string &usage, I18nKey desc) {
            std::cout << "  " << std::left << std::setw(52) << usage;
            if (usage.size() >= 52) std::cout << " ";
            std::cout << get(desc) << "\n";
        };

        const char* group = nullptr;
        I18nKey summary = I18nKey::help_group_project;
        switch (topic) {
        case HelpTopic::Project: group = "project"; summary = I18nKey::help_group_project; break;
        case HelpTopic::Pkg: group = "pkg"; summary = I18nKey::help_group_pkg; break;
        case HelpTopic::Repo: group = "repo"; summary = I18nKey::help_group_repo; break;
        case HelpTopic::Workspace: group = "workspace"; summary = I18nKey::help_group_workspace; break;
        case HelpTopic::Config: group = "config"; summary = I18nKey::help_group_config; break;
        default: return;
        }

        std::cout << "ezmk " << group << "\n" << get(summary) << "\n\n"
                  << get(I18nKey::cli_usage_usage) << ": ezmk " << group << " <command> [options]\n\n";

        switch (topic) {
        case HelpTopic::Project:
            std::cout << get(I18nKey::help_section_daily) << "\n";
            row("ezmk project build [flags]", I18nKey::help_project_build);
            row("ezmk project run [flags] [-- args]", I18nKey::help_project_run);
            row("ezmk project clean", I18nKey::help_project_clean);
            row("ezmk project watch [flags]", I18nKey::help_project_watch);
            row("ezmk project install [flags]", I18nKey::help_project_install);
            row("ezmk project test [flags]", I18nKey::help_project_test);
            std::cout << "  " << get(I18nKey::help_project_shortcuts) << "\n\n";
            std::cout << get(I18nKey::help_section_init) << "\n";
            row("ezmk project new <name> [--type <t>]", I18nKey::help_project_new);
            row("ezmk project pack [--output <dir>] [--precompiled]", I18nKey::help_project_pack);
            row("ezmk project cc [-o <path>] [--profile <p>]", I18nKey::help_project_cc);
            row("ezmk project export <cmake|vscode> [flags]", I18nKey::help_project_export);
            row("ezmk project import [--from <fmt>] [--overwrite]", I18nKey::help_project_import);
            std::cout << "\n" << get(I18nKey::help_section_group_options) << "\n";
            row("--disable-cache", I18nKey::help_flag_disable_cache);
            row("--verbose, -v", I18nKey::help_flag_verbose);
            row("-j, --jobs <N>", I18nKey::help_flag_jobs);
            row("--profile <name>", I18nKey::help_flag_profile);
            row("--auto-update", I18nKey::help_flag_auto_update);
            row("-w, --workspace", I18nKey::help_flag_workspace);
            break;

        case HelpTopic::Pkg:
            row("ezmk pkg install  [flags] <pkg>", I18nKey::help_pkg_install);
            row("ezmk pkg remove   [-p|-u|-g] <pkg>", I18nKey::help_pkg_remove);
            row("ezmk pkg search   [-p|-u|-g] <pkg>", I18nKey::help_pkg_search);
            row("ezmk pkg info     [-p|-u|-g] <pkg>", I18nKey::help_pkg_info);
            row("ezmk pkg list     [-p|-u|-g]", I18nKey::help_pkg_list);
            row("ezmk pkg update   [-p|-u|-g] [--all] [<pkg>]", I18nKey::help_pkg_update);
            std::cout << "\n" << get(I18nKey::cli_usage_scopes) << "\n";
            row("-p", I18nKey::help_scope_project);
            row("-u", I18nKey::help_scope_user);
            row("-g", I18nKey::help_scope_global);
            std::cout << "  " << get(I18nKey::help_scope_combined) << "\n\n";
            std::cout << get(I18nKey::help_section_group_options) << "\n";
            row("--sha256 <hash>", I18nKey::help_flag_sha256);
            row("-y, --yes", I18nKey::help_flag_yes);
            break;

        case HelpTopic::Repo:
            row("ezmk repo add     [flags] <url_or_path>", I18nKey::help_repo_add);
            row("ezmk repo remove  [-p|-u|-g] <name>", I18nKey::help_repo_remove);
            row("ezmk repo update  [-p|-u|-g] [<name>]", I18nKey::help_repo_update);
            row("ezmk repo list    [-p|-u|-g]", I18nKey::help_repo_list);
            row("ezmk repo info    [-p|-u|-g] <name>", I18nKey::help_repo_info);
            std::cout << "\n" << get(I18nKey::cli_usage_scopes) << "\n";
            row("-p", I18nKey::help_scope_project);
            row("-u", I18nKey::help_scope_user);
            row("-g", I18nKey::help_scope_global);
            std::cout << "  " << get(I18nKey::help_scope_combined) << "\n";
            break;

        case HelpTopic::Workspace:
            std::cout << get(I18nKey::help_section_workspace) << "\n";
            row("ezmk workspace list", I18nKey::help_workspace_list);
            row("ezmk workspace build [-j N] [--stop-on-error] [--member <n>]", I18nKey::help_workspace_build);
            row("ezmk workspace test  [-j N] [--stop-on-error] [--member <n>]", I18nKey::help_workspace_test);
            row("ezmk workspace watch [-j N] [--stop-on-error] [--member <n>] [-r]", I18nKey::help_workspace_watch);
            row("ezmk workspace clean [--member <n>]", I18nKey::help_workspace_clean);
            row("ezmk workspace scan [<dir>] [--dry-run] [-y]", I18nKey::help_workspace_scan);
            std::cout << "  " << get(I18nKey::help_workspace_redirect) << "\n\n";
            std::cout << get(I18nKey::help_section_group_options) << "\n";
            row("-j, --jobs <N>", I18nKey::help_flag_jobs);
            row("--stop-on-error", I18nKey::help_flag_stop_on_error);
            row("--member <name>", I18nKey::help_flag_member);
            row("--verbose, -v", I18nKey::help_flag_verbose);
            break;

        case HelpTopic::Config:
            std::cout << get(I18nKey::help_section_config) << "\n";
            row("ezmk config show  [--user|--global]", I18nKey::help_config_show);
            row("ezmk config edit  [--user|--global] [--editor=<command>]", I18nKey::help_config_edit);
            row("ezmk config reset [--user|--global] [--no_backup]", I18nKey::help_config_reset);
            break;

        default:
            return;
        }

        std::cout << "\n  " << get(I18nKey::help_all_hint) << "\n";
        std::cout << "  " << get(I18nKey::help_see_also_man) << "\n";
    }

} // namespace ezmk::common::cli
