#include "ezmk/project/commands.hpp"
#include "ezmk/common/cli/cli.hpp"
#include "ezmk/config/config.hpp"
#include "ezmk/project/project.hpp"
#include "ezmk/common/build/build.hpp"
#include "ezmk/common/build/cache.hpp"
#include "ezmk/common/build/compile_db.hpp"
#include "ezmk/project/export/export.hpp"
#include "ezmk/project/import.hpp"
#include "ezmk/repo/repo.hpp"
#include "ezmk/common/util.hpp"
#include "ezmk/common/i18n/i18n.hpp"
#include "ezmk/common/file_watcher.hpp"
#include "ezmk/workspace/workspace.hpp"

#include <atomic>
#include <cctype>
#include <csignal>
#include <ctime>
#include <exception>
#include <filesystem>
#include <iostream>
#include <string>
#include <thread>
#include <vector>

namespace fs = std::filesystem;

// 0.2.5+: Auto-update repos helper — shared by build/run/watch commands.
static void auto_update_repos(const ezmk::common::cli::BuildOptions& opts) {
    if (opts.auto_update) {
        ezmk::common::info(ezmk::common::i18n::I18nKey::auto_updating_repos);
        ezmk::repo::update("", {ezmk::common::cli::Scope::Project,
                                 ezmk::common::cli::Scope::User,
                                 ezmk::common::cli::Scope::Global});
    }
}

// 1.2.0-dev.7: Locate the project root for commands that require an ezmk.toml
// (upward search, max 5 levels). A missing config is a fatal error with a clear
// message pointing at the search boundary.
static std::filesystem::path require_project_root() {
    auto root = ezmk::common::locate_project_root(std::filesystem::current_path());
    if (!root.has_value()) {
        ezmk::common::fatal(ezmk::common::i18n::get(ezmk::common::i18n::I18nKey::config_not_found_upward));
    }
    return *root;
}

// 1.3.6: shared executable launcher — the "running" message, argument assembly,
// blocking run and stdout/stderr echo used by BOTH `project run` and
// `watch --run` (previously duplicated in two places).
// warn_on_nonzero=false → returns the child's exit code (run semantics);
// warn_on_nonzero=true  → warns on non-zero and returns 0 (watch keeps looping).
static int run_executable(const std::filesystem::path& exe,
                          const std::vector<std::string>& args,
                          bool warn_on_nonzero) {
    ezmk::common::info(ezmk::common::i18n::I18nKey::running,
                     {{"exe", exe.filename().string()}});
    // 1.4.2 F-15: platform-correct argument assembly — the Windows path feeds
    // CreateProcess directly (no shell), so POSIX backslash escaping corrupted
    // every path; quote_cli_arg picks MSVCRT quoting there.
    std::string cmd = ezmk::common::quote_cli_arg(exe.string());
    for (const auto& a : args) {
        cmd += " " + ezmk::common::quote_cli_arg(a);
    }
    auto res = ezmk::common::run_command(cmd);
    if (!res.out.empty()) std::cout << res.out;
    if (!res.err.empty()) std::cerr << res.err;
    if (res.exit_code != 0 && warn_on_nonzero) {
        ezmk::common::warn(ezmk::common::i18n::fmt(
            ezmk::common::i18n::I18nKey::watch_run_exit_nonzero,
            {{"exe", exe.filename().string()},
             {"code", std::to_string(res.exit_code)}}));
        return 0;
    }
    return res.exit_code;
}

// 1.3.0-dev.2: `ezmk build` in a pure workspace container root (has
// ezmk-workspace.toml but no ezmk.toml) — hint at the workspace command
// instead of the generic "config not found" error.
static bool maybe_hint_pure_container() {
    auto proj = ezmk::common::locate_project_root(std::filesystem::current_path());
    if (proj) return false;
    auto ws_root = ezmk::workspace::locate_workspace_root(std::filesystem::current_path());
    if (!ws_root) return false;
    ezmk::common::fatal(ezmk::common::i18n::get(ezmk::common::i18n::I18nKey::workspace_err_pure_container));
    return true;  // unreachable
}

int ezmk::project::main(const ezmk::common::cli::CliArgs& args) {
    auto mutable_args = args;
    switch (args.cmd) {
    case ezmk::common::cli::Command::ProjectNew: return cmd_new(mutable_args);
    case ezmk::common::cli::Command::ProjectBuild: return cmd_build(mutable_args);
    case ezmk::common::cli::Command::ProjectRun: return cmd_run(mutable_args);
    case ezmk::common::cli::Command::ProjectClean: return cmd_clean(mutable_args);
    case ezmk::common::cli::Command::ProjectInstall: return cmd_install(mutable_args);
    case ezmk::common::cli::Command::ProjectPack: return cmd_pack(mutable_args);
    case ezmk::common::cli::Command::ProjectCc: return cmd_cc(mutable_args);
    case ezmk::common::cli::Command::ProjectExport: return cmd_export(mutable_args);
    case ezmk::common::cli::Command::ProjectImport: return cmd_import(mutable_args);
    case ezmk::common::cli::Command::ProjectTest: return cmd_test(mutable_args);
    case ezmk::common::cli::Command::ProjectWatch: return cmd_watch(mutable_args);
    default: return 0;
    }
}

int ezmk::project::cmd_new(ezmk::common::cli::CliArgs& args) {
            // 1.5.0-dev.3: --type wins; otherwise [settings].default_project_type.
            const std::string type =
                args.project_type_explicit
                    ? args.project_type
                    : ezmk::config::runtime_config().settings.default_project_type;
            ezmk::project::create_project(*args.project_name, type,
                                          args.disable_git_init,
                                          args.disable_gitignore);
            return 0;
}

int ezmk::project::cmd_build(ezmk::common::cli::CliArgs& args) {
            maybe_hint_pure_container();   // 1.3.0-dev.2
            auto_update_repos(args.build_opts);
            auto proj_root = require_project_root();
            auto cfg = ezmk::config::parse_config((proj_root / "ezmk.toml").string());
            ezmk::common::build::build_project(cfg, args.build_opts);
            return 0;
}

int ezmk::project::cmd_run(ezmk::common::cli::CliArgs& args) {
            auto_update_repos(args.build_opts);
            auto proj_root = require_project_root();
            auto cfg = ezmk::config::parse_config((proj_root / "ezmk.toml").string());
            auto exe = ezmk::common::build::build_project(cfg, args.build_opts);
            // 1.3.6: shared launcher — forwards positional args (after "--")
            // to the program and returns the child's exit code.
            int rc = run_executable(exe, args.program_args, /*warn_on_nonzero=*/false);
            if (rc != 0) {
                return rc;
            }
            return 0;
}

int ezmk::project::cmd_clean(ezmk::common::cli::CliArgs& args) {
    (void)args;
            // 1.2.0-dev.7: clean operates on the located project root
            // (fall back to CWD when no ezmk.toml — cleaning is safe regardless)
            auto proj_root = ezmk::common::locate_project_root(fs::current_path())
                                .value_or(fs::current_path());
            ezmk::common::build::clear_cache();
            { std::error_code ec; fs::remove_all(proj_root / ".ezmk/temp", ec); }  // best-effort
            ezmk::common::info(ezmk::common::i18n::I18nKey::cleaned);
            return 0;
}

// 1.1.0: project install
int ezmk::project::cmd_install(ezmk::common::cli::CliArgs& args) {
            auto proj_root = require_project_root();
            auto cfg = ezmk::config::parse_config((proj_root / "ezmk.toml").string());
            auto& install_opts = *args.project_install_opts;

            // 1.2.0-dev.11: the install -v flag used to only mark the install
            // step — propagate it to the build phase so `ezmk install -v` shows
            // the compile commands too.
            if (install_opts.verbose) {
                args.build_opts.verbose = true;
            }

            // Build first
            ezmk::common::build::build_project(cfg, args.build_opts);

            // Install
            ezmk::common::build::install_project(cfg, install_opts, proj_root);
            return 0;
}

int ezmk::project::cmd_pack(ezmk::common::cli::CliArgs& args) {
            auto proj_root = require_project_root();
            auto cfg = ezmk::config::parse_config((proj_root / "ezmk.toml").string());

            ezmk::common::build::pack_project(cfg, *args.project_pack_opts, proj_root);
            return 0;
}

// 1.2.0: project cc — formal compile_commands generation command
int ezmk::project::cmd_cc(ezmk::common::cli::CliArgs& args) {
            const auto& opts = *args.project_cc_opts;
            ezmk::common::build::generate_compile_db_entry(opts.output, opts.profile);
            return 0;
}

// 1.2.0: project export cmake — one-shot CMakeLists.txt generation
// 1.4.0-dev.1: + vscode — .vscode/ debug config trio
int ezmk::project::cmd_export(ezmk::common::cli::CliArgs& args) {
            auto proj_root = require_project_root();
            auto cfg = ezmk::config::parse_config((proj_root / "ezmk.toml").string());
            const auto& eo = *args.project_export_opts;
            ezmk::project::exporter::ExportOptions eo2;
            eo2.output = eo.output;
            eo2.overwrite = eo.overwrite;
            eo2.profile = eo.profile;
            eo2.resolve = eo.resolve;
            eo2.use_glob = eo.use_glob;
            if (eo.target == "vscode") {
                ezmk::project::exporter::export_vscode(cfg, proj_root, eo2);
            } else {
                ezmk::project::exporter::export_cmake(cfg, proj_root, eo2);
            }
            return 0;
}

// 1.2.0: project import — import a CMake project into ezmk.toml
int ezmk::project::cmd_import(ezmk::common::cli::CliArgs& args) {
            const auto& io = *args.project_import_opts;
            ezmk::project::import_project(io, std::filesystem::current_path());
            return 0;
}

// 1.1.0-dev.6: project test
int ezmk::project::cmd_test(ezmk::common::cli::CliArgs& args) {
            // 1.2.0-dev.11: removed the dead auto_update_repos(args.build_opts)
            // call — `ezmk test` never fills build_opts, so it always ran with
            // defaults (a no-op).
            auto proj_root = require_project_root();
            auto cfg = ezmk::config::parse_config((proj_root / "ezmk.toml").string());
            ezmk::common::build::run_tests(cfg,
                                    args.test_framework,
                                    args.test_filter,
                                    args.test_verbose,
                                    args.test_profile,
                                    args.test_report);
            return 0;
}

int ezmk::project::cmd_watch(ezmk::common::cli::CliArgs& args) {
            // 0.2.3+: Watch mode — file monitoring + auto rebuild
            auto_update_repos(args.build_opts);
            auto proj_root = require_project_root();
            auto cfg = ezmk::config::parse_config((proj_root / "ezmk.toml").string());

            // 1.3.4: --run only makes sense for executable projects — reject
            // static/shared/utils at startup (config-time gate, 坑 3).
            if (args.watch_run && cfg.project.type != "executable") {
                ezmk::common::fatal(
                    ezmk::common::i18n::fmt(ezmk::common::i18n::I18nKey::cli_err_run_needs_executable,
                                    {{"type", cfg.project.type}}));
            }

            // SIGINT handler for graceful exit
            static std::atomic<bool> sigint_received{false};
            auto prev_handler = std::signal(SIGINT, [](int) {
                sigint_received = true;
            });

            // 1.3.4: run the freshly-built executable after a SUCCESSFUL
            // rebuild. The blocking run happens on the watcher thread — change
            // detection is naturally paused while the program runs, and watch
            // resumes when it exits (zero process management). Non-zero exit →
            // warn, keep watching (watch is a loop, not a one-shot run).
            auto run_watched_exe = [&](const std::filesystem::path& exe) {
                if (!args.watch_run || exe.empty()) return;
                // 1.3.6: shared launcher — warn_on_nonzero=true keeps watch
                // looping after a non-zero child exit (watch is a loop).
                // 1.4.0-dev.5: pass through `watch --run -- <args>` (empty
                // when no positionals given — behavior unchanged).
                run_executable(exe, args.program_args, /*warn_on_nonzero=*/true);
            };

            // Initial build (unless --no-build-on-start)
            if (!args.watch_no_build_on_start) {
                try {
                    ezmk::common::build::build_project(cfg, args.build_opts);
                    ezmk::common::info(ezmk::common::i18n::I18nKey::watch_started);
                } catch (const std::exception& e) {
                    ezmk::common::error(std::string("initial build failed: ") + e.what());
                    // 1.4.2 F-17: the failure path must not claim success —
                    // watching continues, but without the "Build succeeded." text.
                    ezmk::common::info(ezmk::common::i18n::I18nKey::watch_watching);
                }
            } else {
                ezmk::common::info(ezmk::common::i18n::I18nKey::watch_skip_initial);
            }

            // Collect directories to watch.
            // 1.2.0-dev.11: the profile merge was dead code here — profile
            // merge only changes flags/macros, never src_dirs/include_dirs, so
            // it had no effect on the watch set (and silently ignored unknown
            // profiles). Watch the base config's directories.
            std::vector<std::string> watch_dirs;
            // Use absolute path to ezmk.toml so parent_path() resolves correctly
            watch_dirs.push_back((proj_root / "ezmk.toml").string());
            for (auto& d : cfg.compile.src_dirs) {
                std::filesystem::path dir = d;
                if (dir.is_relative()) dir = proj_root / dir;
                if (std::filesystem::exists(dir)) watch_dirs.push_back(dir.string());
            }
            for (auto& d : cfg.compile.include_dirs) {
                std::filesystem::path dir = d;
                if (dir.is_relative()) dir = proj_root / dir;
                if (std::filesystem::exists(dir)) watch_dirs.push_back(dir.string());
            }

            // 1.5.0-dev.5: [watch].debounce_ms > [settings].watch_debounce_ms.
            int debounce = cfg.watch.debounce_ms > 0
                               ? cfg.watch.debounce_ms
                               : ezmk::config::runtime_config()
                                     .settings.watch_debounce_ms;
            if (debounce <= 0) debounce = 300;  // 1.5.0-dev.6 R-15
            if (debounce < 50) debounce = 50;
            if (debounce > 5000) debounce = 5000;
            // Create file watcher
            auto ezmk_toml_abs = std::filesystem::absolute(proj_root / "ezmk.toml").string();
            ezmk::common::FileWatcher watcher(
                [&](const std::filesystem::path& changed) {
                    auto changed_abs = std::filesystem::absolute(changed).string();

                    // 1.5.0-dev.12 (A-14): only THIS project's ezmk.toml triggers
                    // the full config reload. Any nested file named ezmk.toml
                    // (package sources, examples, subprojects) used to clear the
                    // whole cache and rebuild the world. Windows paths compare
                    // case-insensitively.
                    auto fold_path = [](std::string s) {
#ifdef _WIN32
                        for (char& c : s) {
                            c = static_cast<char>(
                                std::tolower(static_cast<unsigned char>(c)));
                        }
#endif
                        return s;
                    };
                    if (fold_path(changed_abs) == fold_path(ezmk_toml_abs)) {
                        ezmk::common::info(ezmk::common::i18n::I18nKey::watch_config_changed);
                        ezmk::common::build::clear_cache();
                        try {
                            auto new_cfg = ezmk::config::parse_config((proj_root / "ezmk.toml").string());
                            // 1.3.4: capture the exe and run it on success (坑 4: never run on failure).
                            auto exe = ezmk::common::build::build_project(new_cfg, args.build_opts);
                            run_watched_exe(exe);
                            ezmk::common::info(ezmk::common::i18n::I18nKey::watch_started);
                        } catch (const std::exception& e) {
                            ezmk::common::error(std::string("build failed: ") + e.what());
                            // 1.4.2 F-17: watching text, not "Build succeeded.".
                            ezmk::common::info(ezmk::common::i18n::I18nKey::watch_watching);
                        }
                        return;
                    }

                    // Source/header change → incremental build
                    ezmk::common::info(ezmk::common::i18n::I18nKey::watch_detected_change,
                                     {{"path", changed_abs}});
                    try {
                        auto cur_cfg = ezmk::config::parse_config((proj_root / "ezmk.toml").string());
                        // 1.3.4: capture the exe and run it on success (坑 4).
                        auto exe = ezmk::common::build::build_project(cur_cfg, args.build_opts);
                        run_watched_exe(exe);
                        ezmk::common::info(ezmk::common::i18n::I18nKey::watch_started);
                    } catch (const std::exception& e) {
                        ezmk::common::error(std::string("build failed: ") + e.what());
                        // 1.4.2 F-17: watching text, not "Build succeeded.".
                        ezmk::common::info(ezmk::common::i18n::I18nKey::watch_watching);
                    }
                },
                debounce
            );

            // Add directories to watcher
            for (auto& d : watch_dirs) {
                std::filesystem::path dp(d);
                if (dp.filename() == "ezmk.toml") {
                    // Watch the parent directory of ezmk.toml non-recursively
                    watcher.add_directory(dp.parent_path(), /*recursive=*/false);
                } else {
                    watcher.add_directory(dp, /*recursive=*/true);
                }
            }

            // 1.4.2 F-32: never rebuild because of our own outputs. The build
            // tree and the .ezmk/ state dir are ignored wholesale, and
            // object/dep/temp files are ignored by suffix (matters when a
            // src_dir is "." or contains the build tree).
            watcher.add_ignore_prefix(
                ezmk::config::effective_build_dir(cfg, proj_root).string());
            watcher.add_ignore_prefix((proj_root / ".ezmk").string());
            watcher.add_ignore_suffix(".o");
            watcher.add_ignore_suffix(".d");
            watcher.add_ignore_suffix(".tmp");
            // 1.5.0-dev.5: extra [watch].ignore / [settings].watch_ignore prefixes.
            auto add_watch_ignores = [&](const std::vector<std::string>& pats) {
                for (const auto& pat : pats) {
                    if (pat.empty()) continue;
                    fs::path p(pat);
                    if (p.is_relative()) p = proj_root / p;
                    watcher.add_ignore_prefix(p.string());
                }
            };
            add_watch_ignores(cfg.watch.ignore);
            add_watch_ignores(
                ezmk::config::runtime_config().settings.watch_ignore);

            // Run watcher in background thread, main thread waits for SIGINT
            std::atomic<bool> watcher_done{false};
            std::thread watcher_thread([&watcher, &watcher_done]() {
                watcher.run();
                watcher_done.store(true);
            });

            // Wait for SIGINT — or for the watcher to stop on its own.
            // 1.4.2 F-05: a dead platform worker (or a watcher that could not
            // open any directory) previously left this loop spinning forever,
            // so watch looked alive while nothing was being monitored.
            while (!sigint_received && !watcher_done.load()) {
                std::this_thread::sleep_for(std::chrono::milliseconds(200));
            }
            bool watcher_ended_early = !sigint_received && watcher_done.load();

            ezmk::common::info(ezmk::common::i18n::I18nKey::watch_stopping);
            watcher.stop();
            if (watcher_thread.joinable()) watcher_thread.join();

            // Restore previous handler
            std::signal(SIGINT, prev_handler);

            if (watcher_ended_early) {
                // Exit non-zero so `workspace watch` members (and scripts) see
                // the failure instead of counting it as a clean stop.
                ezmk::common::warn(
                    "file watcher stopped unexpectedly; leaving watch mode");
                return 1;
            }
            return 0;
}
