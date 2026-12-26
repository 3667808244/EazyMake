// 1.3.0-dev.2 — Workspace command execution.
//
// The orchestrator runs `ezmk <action>` in each member as a subprocess
// (cwd = member dir), so each member build/test/clean keeps its own cache,
// Lua state and output. Members self-discover sibling artifacts at build time
// (build.cpp) — the orchestrator itself only needs to order and dispatch.
//
// Execution model (dev.2 §3.3):
//   * layers = Kahn topological layering (dependency layers first)
//   * intra-layer parallelism via ezmk::common::ThreadPool (workers = -j / default_jobs)
//   * --stop-on-error: after the first failure the scheduler stops dispatching
//     (not-yet-started members of the current layer + all later layers become
//     `skipped`); in-flight members run to completion, never killed
//   * summary with succeeded / failed / skipped + non-zero exit on failure

#include "ezmk/workspace/workspace_build.hpp"

#include "ezmk/config/config.hpp"
#include "ezmk/common/i18n/i18n.hpp"
#include "ezmk/common/thread_pool.hpp"
#include "ezmk/common/util.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <csignal>
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <mutex>
#include <set>
#include <sstream>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

namespace ezmk::workspace {
namespace fs = std::filesystem;
using ezmk::common::i18n::I18nKey;

namespace {

// 1.3.0-dev.2: `--member <name>` selection = named members + their dependency
// closure (dev.2 §3.1): the target member and every transitive dependency are
// built in topological order so sibling artifacts are fresh. Unknown member
// → fatal. Returns layers filtered to the selection (empty names = all).
std::vector<std::vector<size_t>> select_layers(
    const workspace::Workspace& ws,
    const std::vector<std::vector<size_t>>& layers,
    const std::vector<std::string>& names) {
    if (names.empty()) return layers;

    // Resolve the named roots.
    std::vector<bool> selected(ws.members.size(), false);
    for (const auto& name : names) {
        auto idx = workspace::resolve_member_ref(ws, name);
        if (!idx) {
            std::string list;
            for (size_t i = 0; i < ws.members.size(); ++i) {
                if (i > 0) list += ", ";
                list += ws.members[i].name;
            }
            ezmk::common::fatal(ezmk::common::i18n::fmt(I18nKey::workspace_err_unknown_member,
                                        {{"name", name}}));
        }
        // 1.5.0: an invalid member never appears in topo_layers, so selecting
        // it produced a 0-task run that exited 0. Fail loudly instead.
        if (!ws.members[*idx].valid) {
            ezmk::common::fatal(ezmk::common::i18n::fmt(I18nKey::workspace_err_member_invalid,
                                  {{"member", ws.members[*idx].name},
                                   {"reason", ws.members[*idx].error}}));
        }
        selected[*idx] = true;
    }

    // Dependency closure over FORWARD edges (i → its deps): BFS from the
    // selected roots collects every transitive dependency, so the closure is
    // built in topological order before the target member.
    std::vector<std::vector<size_t>> fwd(ws.members.size());
    for (size_t i = 0; i < ws.members.size(); ++i) {
        if (!ws.members[i].valid) continue;
        for (const auto& ref : ws.members[i].ws_deps) {
            if (auto dep = workspace::resolve_member_ref(ws, ref)) {
                if (*dep < ws.members.size() && ws.members[*dep].valid) {
                    fwd[i].push_back(*dep);
                }
            }
        }
    }
    std::vector<bool> in = selected;
    std::vector<size_t> stack;
    for (size_t i = 0; i < ws.members.size(); ++i) {
        if (in[i]) stack.push_back(i);
    }
    while (!stack.empty()) {
        size_t cur = stack.back();
        stack.pop_back();
        for (size_t next : fwd[cur]) {
            if (!in[next]) {
                in[next] = true;
                stack.push_back(next);
            }
        }
    }

    // Filter the topo layers to the selection, preserving layer order.
    std::vector<std::vector<size_t>> out;
    for (const auto& layer : layers) {
        std::vector<size_t> filtered;
        for (size_t idx : layer) {
            if (in[idx]) filtered.push_back(idx);
        }
        if (!filtered.empty()) out.push_back(std::move(filtered));
    }
    return out;
}

// Print the captured subprocess output with a per-member prefix.
// Child stdout → parent stdout; child stderr → parent stderr.
void print_prefixed(const std::string& member, const std::string& text,
                    bool to_stderr) {
    if (text.empty()) return;
    std::istringstream ss(text);
    std::string line;
    while (std::getline(ss, line)) {
        // Trim a trailing \r (child \r progress remnants) for clean output.
        if (!line.empty() && line.back() == '\r') line.pop_back();
        std::string prefixed = "[" + member + "] " + line;
        if (to_stderr) {
            std::cerr << prefixed << "\n";
        } else {
            std::cout << prefixed << "\n";
        }
    }
}

// 1.4.0-dev.7: yes/no confirmation for `workspace scan` merges (same pattern
// as pkg.cpp's confirm; -y auto-accepts, interactive [y/N] otherwise).
bool confirm(std::string_view msg, bool assume_yes) {
    // 1.5.1: CI mode denies implicit prompts; -y is explicit and honored.
    if (!assume_yes &&
        config::runtime_config().settings.ci_mode != config::CiMode::Off) {
        ezmk::common::error(ezmk::common::i18n::fmt(ezmk::common::i18n::I18nKey::ci_prompt_denied,
                                    {{"msg", std::string(msg)}}));
        return false;
    }
    if (assume_yes) {
        ezmk::common::info(std::string(msg) + ezmk::common::i18n::get(ezmk::common::i18n::I18nKey::auto_yes));
        return true;
    }
    std::cerr << "[ezmk] " << msg << " [y/N] ";
    std::string line;
    std::getline(std::cin, line);
    return line == "y" || line == "Y" || line == "yes";
}

// True when the member actually has test sources (any configured test dir
// exists and contains a .c/.cc/.cpp/.cxx). Members without tests are skipped
// by `workspace test` — running `ezmk test` on them would fatal on "no test
// source files".
bool member_has_tests(const fs::path& member_dir, const config::EzConfig& cfg) {
    static const std::vector<std::string> kTestSourceExts = {".c", ".cc", ".cpp", ".cxx"};
    for (size_t i = 0; i < cfg.test.dirs.size(); ++i) {
        const std::string& d = cfg.test.dirs[i];
        const bool rec = i < cfg.test.dirs_recursive.size() && cfg.test.dirs_recursive[i];
        // 1.5.4 Q-04: [test].dirs glob entries must be expanded here exactly
        // like collect_test_sources does in build.cpp — otherwise a glob-only
        // member looks test-less and workspace test silently builds+skips it.
        if (ezmk::common::has_glob_meta(d)) {
            auto hits = ezmk::common::expand_glob(member_dir, d);
            for (const auto& hit : hits) {
                if (hit.is_dir) {
                    if (!ezmk::common::list_files(hit.path, kTestSourceExts).empty()) return true;
                    continue;
                }
                std::string ext = hit.path.extension().string();
                if (std::find(kTestSourceExts.begin(), kTestSourceExts.end(), ext) !=
                    kTestSourceExts.end()) {
                    return true;
                }
            }
            continue;
        }
        fs::path dir = d;
        if (dir.is_relative()) dir = member_dir / dir;
        if (!ezmk::common::file_exists(dir)) continue;
        // 1.4.10: a "/**" test dir may hold its sources in subdirectories.
        auto files = rec ? ezmk::common::list_files_recursive(dir, kTestSourceExts)
                         : ezmk::common::list_files(dir, kTestSourceExts);
        if (!files.empty()) return true;
    }
    return false;
}

// 1.3.0-dev.2: run one member's `ezmk <action>` subprocess (cwd = member dir)
// and stream its output prefixed with the member name. Returns true on success.
// The stop-check lives in the caller (task body) so a not-yet-started task
// counts as `skipped`, not `failed`.
// 1.4.0-dev.5: `extra_flags` appends raw flags to the member command (e.g.
// workspace watch's `--run` forwarding to executable members).
bool run_member(const workspace::Member& m, const std::string& action,
                std::mutex& print_mutex, const std::string& test_report = {},
                const std::string& extra_flags = {}) {
    {
        std::lock_guard<std::mutex> lk(print_mutex);
        ezmk::common::info(I18nKey::workspace_member_start,
                   {{"member", m.name}, {"action", action}});
    }

    // 1.4.2 F-15: platform-correct argument quoting (MSVCRT rules on Windows,
    // where run_command goes straight to CreateProcess with no shell).
    std::string cmd = ezmk::common::quote_cli_arg(ezmk_exe_path().string()) + " " + action;
    if (action == "test" && !test_report.empty()) {
        // 1.3.2: forward --report to the member subprocess — each member
        // writes its own report file (default: <member>/.ezmk/test-results/...).
        cmd += " --report " + ezmk::common::quote_cli_arg(test_report);
    }
    if (!extra_flags.empty()) {
        cmd += " " + extra_flags;
    }
    ezmk::common::RunOptions ro;
    ro.cwd = m.path;
    auto res = ezmk::common::run_command(cmd, ro);

    {
        std::lock_guard<std::mutex> lk(print_mutex);
        print_prefixed(m.name, res.out, false);
        print_prefixed(m.name, res.err, true);
    }
    return res.exit_code == 0;
}

// 1.3.0-dev.2: shared build/test dispatcher. `action` is the member
// subcommand ("build" / "test"). Returns the process exit code.
int run_workspace_action(const workspace::Workspace& ws,
                         const std::string& action,
                         const ezmk::common::cli::WorkspaceOptions& opts) {
    int jobs = resolve_jobs(opts.jobs, ws, opts.jobs_explicit);
    // 1.4.6 Q-10: the config value is the default when the CLI flag is absent;
    // an explicit CLI flag wins.
    const bool stop_on_err = opts.stop_on_error || ws.options.stop_on_error;

    // 1.4.11 Q4-39: a workspace test report with an absolute path would make
    // every member write the same file concurrently — require a relative path.
    if (action == "test" && !opts.test_report.empty()) {
        auto colon = opts.test_report.find(':');
        if (colon != std::string::npos) {
            fs::path rp(opts.test_report.substr(colon + 1));
            if (rp.is_absolute()) {
                throw std::runtime_error(
                    ezmk::common::i18n::fmt(I18nKey::workspace_err_report_absolute,
                              {{"report", opts.test_report}}));
            }
        }
    }

    auto layers = workspace::topo_layers(ws);
    auto sel = select_layers(ws, layers, opts.members);

    size_t total = 0;
    for (const auto& l : sel) total += l.size();
    ezmk::common::info(action == "build" ? I18nKey::workspace_build_start
                                 : I18nKey::workspace_test_start,
               {{"count", std::to_string(total)}, {"jobs", std::to_string(jobs)}});

    // Members that failed validation are skipped with a warning (dev.1:
    // "执行时跳过不阻断").
    std::vector<const workspace::Member*> invalid;
    for (const auto& m : ws.members) {
        if (!m.valid) invalid.push_back(&m);
    }

    std::atomic<bool> stop{false};
    std::atomic<int> succeeded{0}, failed{0}, skipped{0};
    std::mutex print_mutex;

    for (const auto& layer : sel) {
        if (stop.load()) {
            // --stop-on-error fired in an earlier layer: whole layer skipped.
            skipped.fetch_add(static_cast<int>(layer.size()));
            continue;
        }
        ezmk::common::ThreadPool pool(static_cast<size_t>(jobs));
        std::vector<std::future<void>> futures;
        futures.reserve(layer.size());
        for (size_t idx : layer) {
            const auto& m = ws.members[idx];
            // Per-member test-availability check (test action only).
            std::string member_action = action;
            if (action == "test") {
                bool has_tests = true;
                try {
                    auto cfg = config::parse_config((m.path / "ezmk.toml").string());
                    has_tests = member_has_tests(m.path, cfg);
                } catch (...) {
                    has_tests = false;
                }
                if (!has_tests) {
                    // 1.4.11 Q4-37: still build it — a tested member may depend
                    // on it; only the test run is skipped.
                    member_action = "build";
                    std::lock_guard<std::mutex> lk(print_mutex);
                    ezmk::common::info(I18nKey::workspace_test_no_tests,
                               {{"member", m.name}});
                }
            }
            const bool testless_build = (member_action != action);
            futures.push_back(pool.submit([&ws, idx, member_action, testless_build,
                                           &stop, &print_mutex,
                                           &succeeded, &failed, &skipped,
                                           &opts, stop_on_err]() {
                // --stop-on-error fired while this task was queued → skipped
                // (never started), not failed.
                if (stop.load()) {
                    skipped.fetch_add(1);
                    return;
                }
                bool ok = run_member(ws.members[idx], member_action, print_mutex,
                                     opts.test_report);
                if (!ok) {
                    failed.fetch_add(1);
                    if (stop_on_err) stop.store(true);
                } else if (testless_build) {
                    // 1.4.11 Q4-37: built only because a tested member may need
                    // it — count it as skipped by the test action.
                    skipped.fetch_add(1);
                } else {
                    succeeded.fetch_add(1);
                }
            }));
        }
        // Await every in-flight member of this layer (never kill a running
        // subprocess — the design's "不 kill 在跑成员").
        for (auto& f : futures) {
            f.get();
        }
    }

    // Warn about invalid members (they are not in any layer).
    for (const auto* m : invalid) {
        ezmk::common::warn(I18nKey::workspace_list_invalid,
                   {{"name", m->name}, {"reason", m->error}});
    }

    ezmk::common::info(I18nKey::workspace_summary,
               {{"action", action},
                {"succeeded", std::to_string(succeeded.load())},
                {"failed", std::to_string(failed.load())},
                {"skipped", std::to_string(skipped.load())}});
    return failed.load() == 0 ? 0 : 1;
}

} // anonymous namespace

// 1.3.0-dev.3: effective parallel-job count for build/test —
// explicit `-j/--jobs` > `[workspace.options].default_jobs` > hardware
// concurrency (1 when the platform reports none). Public for unit tests.
int resolve_jobs(int cli_jobs, const workspace::Workspace& ws,
                 bool jobs_explicit) {
    int jobs = cli_jobs;
    // 1.5.0: only an absent -j falls back to config; explicit -j 0 = auto.
    if (jobs <= 0 && !jobs_explicit) {
        jobs = ws.options.default_jobs;
        // 1.5.0-pre.1 (C-03): honor the global [settings].default_jobs, and
        // clamp exactly like build.cpp — an absurd -j must not spawn 100k
        // threads.
        if (jobs <= 0) jobs = config::runtime_config().settings.default_jobs;
    }
    if (jobs <= 0) {
        jobs = static_cast<int>(std::thread::hardware_concurrency());
        if (jobs <= 0) jobs = 1;
    }
    if (jobs > 1024) jobs = 1024;
    return jobs;
}

fs::path ezmk_exe_path() {
    // Tests (build.sh test / test-all) set EZMK_TEST_BIN to build/ezmk — the
    // value has NO ".exe". CreateProcessA appends .exe only for extension-less
    // module names WITHOUT a path, so a path-qualified bare name fails to
    // spawn — and a stray extension-less build/ezmk file would make it worse.
    // On Windows always prefer the .exe form.
    const char* env = std::getenv("EZMK_TEST_BIN");
    if (env && env[0]) {
        fs::path p(env);
#ifdef EZMK_WIN
        fs::path with_ext(p.string() + EZMK_EXE_SUFFIX);
        if (ezmk::common::file_exists(with_ext)) return with_ext;
#endif
        if (ezmk::common::file_exists(p)) return p;
    }
    // Production: the directory of the running binary.
    fs::path candidate = ezmk::common::get_exe_dir() / ("ezmk" EZMK_EXE_SUFFIX);
    if (ezmk::common::file_exists(candidate)) return candidate;
    return fs::path("ezmk");  // last resort: resolve via PATH
}

void list_workspace(const workspace::Workspace& ws) {
    ezmk::common::info_line(ezmk::common::i18n::fmt(
        I18nKey::workspace_list_header,
        {{"count", std::to_string(ws.members.size())},
         {"root", ws.root.string()}}));
    for (const auto& m : ws.members) {
        if (m.valid) {
            ezmk::common::info_line(ezmk::common::i18n::fmt(
                I18nKey::workspace_list_member,
                {{"name", m.name},
                 {"type", m.type.empty() ? "?" : m.type}}));
            if (!m.ws_deps.empty()) {
                std::string deps;
                for (size_t i = 0; i < m.ws_deps.size(); ++i) {
                    if (i > 0) deps += ", ";
                    deps += m.ws_deps[i];
                }
                ezmk::common::info_line(ezmk::common::i18n::fmt(I18nKey::workspace_list_deps,
                                                {{"deps", deps}}));
            }
        } else {
            ezmk::common::info_line(ezmk::common::i18n::fmt(
                I18nKey::workspace_list_invalid,
                {{"name", m.name}, {"reason", m.error}}));
        }
    }
}

int run_build(const workspace::Workspace& ws, const ezmk::common::cli::WorkspaceOptions& opts) {
    return run_workspace_action(ws, "build", opts);
}

int run_test(const workspace::Workspace& ws, const ezmk::common::cli::WorkspaceOptions& opts) {
    return run_workspace_action(ws, "test", opts);
}

int run_clean(const workspace::Workspace& ws, const ezmk::common::cli::WorkspaceOptions& opts) {
    auto layers = workspace::topo_layers(ws);
    auto sel = select_layers(ws, layers, opts.members);

    size_t total = 0;
    for (const auto& l : sel) total += l.size();
    ezmk::common::info(I18nKey::workspace_clean_start,
               {{"count", std::to_string(total)}});

    int cleaned = 0;
    int failed = 0;
    // Reverse topological order — dependents before their dependencies.
    for (auto it = sel.rbegin(); it != sel.rend(); ++it) {
        for (auto rit = it->rbegin(); rit != it->rend(); ++rit) {
            const auto& m = ws.members[*rit];
            ezmk::common::info(I18nKey::workspace_member_start,
                       {{"member", m.name}, {"action", "clean"}});
            // 1.5.0-pre.1 (C-09): platform-correct quoting.
            std::string cmd = ezmk::common::quote_cli_arg(ezmk_exe_path().string()) + " clean";
            ezmk::common::RunOptions ro;
            ro.cwd = m.path;
            auto res = ezmk::common::run_command(cmd, ro);
            print_prefixed(m.name, res.out, false);
            print_prefixed(m.name, res.err, true);
            if (res.exit_code == 0) {
                ++cleaned;
            } else {
                ++failed;
                ezmk::common::info(I18nKey::workspace_member_fail,
                           {{"member", m.name},
                            {"code", std::to_string(res.exit_code)}});
            }
        }
    }

    ezmk::common::info(I18nKey::workspace_clean_done,
               {{"count", std::to_string(cleaned)}});
    return failed == 0 ? 0 : 1;
}

// 1.4.0-dev.5: `ezmk workspace watch` — start `ezmk watch` in every selected
// member and wait until all member watchers exit (normally via SIGINT, which
// each member watch handles itself — the orchestrator only installs a marker
// handler so it survives to summarize). Members are dispatched in topological
// layer order (dependencies first, so their initial builds finish before
// dependents start watching); within the jobs limit, all selected members'
// watchers run concurrently — watch is a long-lived loop, so unlike build/test
// there is no per-layer barrier (a layer would never "finish").
//
// 坑 1 (dev.5 §3.5): dependent members share the depended-upon member's build
// artifacts — while the depended-upon member rebuilds, a dependent may briefly
// see a half-written sibling artifact. This is inherent to concurrent watch
// (the next rebuild self-heals); documented in cli.md. Members are dispatched
// in topological order to minimize the window (dependencies build first).
int run_watch(const workspace::Workspace& ws, const ezmk::common::cli::WorkspaceOptions& opts) {
    int jobs = resolve_jobs(opts.jobs, ws, opts.jobs_explicit);
    // 1.4.6 Q-10: config default, CLI flag wins.
    const bool stop_on_err = opts.stop_on_error || ws.options.stop_on_error;
    auto layers = workspace::topo_layers(ws);
    auto sel = select_layers(ws, layers, opts.members);

    // Flatten the selected layers into start order (dependencies first) —
    // watch has no per-layer completion barrier, so dispatch is one pool.
    std::vector<size_t> order;
    for (const auto& layer : sel) {
        for (size_t idx : layer) order.push_back(idx);
    }

    size_t total = order.size();
    ezmk::common::info(I18nKey::workspace_watch_start,
               {{"count", std::to_string(total)}, {"jobs", std::to_string(jobs)}});

    // SIGINT: member watchers handle their own SIGINT (they exit cleanly); the
    // orchestrator just waits for all of them. A marker handler prevents the
    // parent from dying before the children finish (mirrors project watch).
    // 1.4.0-dev.5: restore the previous handler after the wait loop (like
    // main.cpp's ProjectWatch) so a reused process (tests) keeps Ctrl+C.
    auto prev_sigint = std::signal(SIGINT, [](int) { /* marker only */ });

    // Members that failed validation are warned at the end (never dispatched).
    std::vector<const workspace::Member*> invalid;
    for (const auto& m : ws.members) {
        if (!m.valid) invalid.push_back(&m);
    }

    std::atomic<bool> stop{false};
    std::atomic<int> failed{0}, skipped{0};
    std::mutex print_mutex;

    // 1.4.2 F-02: one thread per selected member — NOT a fixed-size pool. Watch
    // tasks are long-lived (run_member blocks until the member watcher exits),
    // so with more members than jobs the pool's queue never drained: queued
    // members were never watched, and after Ctrl+C the pool immediately picked
    // up the next queued task and started a fresh watcher (hence "multiple
    // Ctrl+C needed"). Layer order is still honored for START order only:
    // dependencies launch first so their initial builds land before dependents
    // begin watching.
    //
    // `jobs` no longer caps watch concurrency (watch is long-lived by design);
    // it is kept in the start message because the CLI still accepts -j.
    std::vector<std::thread> threads;
    threads.reserve(order.size());
    for (size_t idx : order) {
        // --stop-on-error fired earlier in the start order → skipped (never
        // started), not failed.
        if (stop.load()) {
            skipped.fetch_add(1);
            continue;
        }
        threads.emplace_back([&ws, idx, &stop, &print_mutex,
                              &failed, &opts, stop_on_err]() {
            const auto& m = ws.members[idx];
            // 1.4.0-dev.5: `workspace watch --run` forwards --run to member
            // watchers — but only for executable members (1.3.4 config-time
            // gate: --run on a non-executable member would fatal its watch).
            std::string extra;
            if (opts.watch_run && m.type == "executable") extra = "--run";
            bool ok = run_member(m, "watch", print_mutex, /*test_report=*/{},
                                 extra);
            if (!ok) {
                failed.fetch_add(1);
                if (stop_on_err) stop.store(true);
            }
            // A clean exit (SIGINT) records nothing.
        });
    }
    // Await every member watcher (SIGINT makes each child exit → run_command
    // returns → the thread finishes). Never kill a running subprocess.
    for (auto& t : threads) {
        if (t.joinable()) t.join();
    }

    // Warn about invalid members (they are not in any layer).
    for (const auto* m : invalid) {
        ezmk::common::warn(I18nKey::workspace_list_invalid,
                   {{"name", m->name}, {"reason", m->error}});
    }

    size_t succeeded = total - static_cast<size_t>(failed.load()) -
                       static_cast<size_t>(skipped.load());
    ezmk::common::info(I18nKey::workspace_summary,
               {{"action", "watch"},
                {"succeeded", std::to_string(succeeded)},
                {"failed", std::to_string(failed.load())},
                {"skipped", std::to_string(skipped.load())}});
    // Restore the previous SIGINT handler (see above).
    std::signal(SIGINT, prev_sigint);
    return failed.load() == 0 ? 0 : 1;
}

// 1.4.0-dev.7: `ezmk workspace scan` — adopt an existing directory tree as a
// workspace (dev.7 §3.5). Scan flow:
//   1. start dir = opts.dir (default cwd); must exist and be a directory.
//   2. locate the scan root: an existing workspace root found upward (via
//      locate_workspace_root) is reused — the scan covers the WHOLE root and
//      its file is merged; otherwise the start dir is the root (create).
//   3. scan_projects → member candidates + skipped (nested roots / escapes).
//   4. dispatch: no members → none; new file → create (or dry-run preview);
//      existing file → merge (+added) or no_change, with --dry-run preview
//      and -y/confirm gating the write.
int run_scan(const ezmk::common::cli::WorkspaceScanOptions& opts) {
    // 1. Scan start dir.
    fs::path start = opts.dir.empty() ? fs::current_path() : fs::path(opts.dir);
    std::error_code ec;
    if (!fs::is_directory(start, ec)) {
        ezmk::common::fatal(ezmk::common::i18n::fmt(I18nKey::workspace_err_scan_dir,
                                    {{"dir", start.string()}}));
    }

    // 2. Locate the scan root (existing workspace upward wins).
    fs::path root = start;
    bool existing = false;
    if (auto loc = workspace::locate_workspace_root(start)) {
        root = *loc;
        existing = true;
    }
    std::error_code rcec;
    root = fs::weakly_canonical(root, rcec);  // canonical for display/compare
    if (rcec) root = fs::absolute(root);

    // 3. Scan. 1.5.0-dev.5: global scan_skip_dirs + existing workspace options.
    std::vector<std::string> scan_skip =
        config::runtime_config().settings.scan_skip_dirs;
    if (existing) {
        try {
            if (auto ws = workspace::load_from(root)) {
                scan_skip.insert(scan_skip.end(),
                                 ws->options.scan_skip.begin(),
                                 ws->options.scan_skip.end());
            }
        } catch (...) {
            // Broken workspace file: fall back to the global skip list.
        }
    }
    auto scan = workspace::scan_projects(root, scan_skip);
    for (const auto& [path, reason] : scan.skipped) {
        ezmk::common::info(ezmk::common::i18n::fmt(I18nKey::workspace_scan_skip,
                                   {{"path", path}, {"reason", reason}}));
    }
    if (scan.members.empty()) {
        ezmk::common::info(ezmk::common::i18n::fmt(I18nKey::workspace_scan_none,
                                   {{"dir", root.string()}}));
        return 0;
    }
    auto file = root / "ezmk-workspace.toml";

    // 4a. New workspace file (no ezmk-workspace.toml found upward).
    if (!existing) {
        if (opts.dry_run) {
            ezmk::common::info(ezmk::common::i18n::fmt(
                I18nKey::workspace_scan_would_create,
                {{"file", file.string()},
                 {"count", std::to_string(scan.members.size())}}));
            return 0;
        }
        workspace::write_workspace_file(root, scan.members);
        ezmk::common::info(ezmk::common::i18n::fmt(
            I18nKey::workspace_scan_created,
            {{"file", file.string()},
             {"count", std::to_string(scan.members.size())}}));
        return 0;
    }

    // 4b. Existing workspace file — merge.
    std::vector<std::string> existing_members;
    try {
        existing_members = workspace::read_workspace_members(root);
    } catch (const std::exception& e) {
        ezmk::common::fatal(std::string("workspace scan: ") + e.what());
    }
    auto merged = workspace::merge_members(existing_members, scan.members);

    // Added count — normalized comparison (merge dedupes/collapses dupes, so
    // a plain size difference would undercount).
    size_t added = 0;
    {
        std::set<std::string> have;
        for (const auto& m : existing_members) {
            std::string k = m;
            std::replace(k.begin(), k.end(), '\\', '/');
            while (k.size() > 1 && k.back() == '/') k.pop_back();
            have.insert(std::move(k));
        }
        for (const auto& m : merged) {
            std::string k = m;
            std::replace(k.begin(), k.end(), '\\', '/');
            while (k.size() > 1 && k.back() == '/') k.pop_back();
            if (!have.count(k)) ++added;
        }
    }
    if (added == 0) {
        ezmk::common::info(ezmk::common::i18n::fmt(
            I18nKey::workspace_scan_no_change,
            {{"file", file.string()},
             {"count", std::to_string(merged.size())}}));
        return 0;
    }
    if (opts.dry_run) {
        ezmk::common::info(ezmk::common::i18n::fmt(
            I18nKey::workspace_scan_would_update,
            {{"file", file.string()}, {"added", std::to_string(added)},
             {"count", std::to_string(merged.size())}}));
        return 0;
    }

    // Merge confirmation (same pattern as pkg's confirm; -y auto-accepts).
    if (!confirm(ezmk::common::i18n::fmt(I18nKey::workspace_scan_confirm_update,
                                 {{"file", file.string()},
                                  {"added", std::to_string(added)},
                                  {"count",
                                   std::to_string(existing_members.size())}}),
                 opts.assume_yes)) {
        ezmk::common::info(ezmk::common::i18n::fmt(I18nKey::workspace_scan_aborted,
                                   {{"file", file.string()}}));
        return 0;
    }

    try {
        workspace::update_workspace_file(root, merged);
    } catch (const std::exception& e) {
        ezmk::common::fatal(std::string("workspace scan: ") + e.what());
    }
    ezmk::common::info(ezmk::common::i18n::fmt(
        I18nKey::workspace_scan_updated,
        {{"file", file.string()}, {"count", std::to_string(merged.size())},
         {"added", std::to_string(added)}}));
    return 0;
}

} // namespace ezmk::workspace
