#pragma once

#include <string>
#include <vector>
#include <optional>

namespace ezmk::common::cli {

enum class Command {
    ProjectNew,
    ProjectBuild,
    ProjectRun,
    ProjectClean,
    ProjectInstall,  // 1.1.0
    ProjectPack,     // 1.1.0-dev.2
    PkgInstall,
    PkgRemove,
    PkgSearch,
    PkgInfo,
    RepoAdd,
    RepoUpdate,
    RepoRemove,
    RepoList,
    RepoInfo,        // 0.2.5+
    Utils,
    ProjectWatch,    // 0.2.3+
    ProjectTest,     // 1.1.0-dev.6
    ProjectCc,       // 1.2.0
    ProjectExport,   // 1.2.0
    ProjectImport,   // 1.2.0
    PkgList,         // 0.2.3+
    PkgUpdate,       // 0.2.3+
    Example,         // 1.2.3
    WorkspaceList,   // 1.3.0-dev.2
    WorkspaceBuild,  // 1.3.0-dev.2
    WorkspaceTest,   // 1.3.0-dev.2
    WorkspaceClean,  // 1.3.0-dev.2
    WorkspaceWatch,  // 1.4.0-dev.5
    WorkspaceScan,   // 1.4.0-dev.7
    ConfigShow,      // 1.5.5
    ConfigEdit,      // 1.5.5
    ConfigReset,     // 1.5.5
    Version,
    Help,
};

enum class Scope {
    Project,
    User,
    Global,
};

// 1.5.6: help topics. Command::Help plus this field selects the help page.
enum class HelpTopic {
    Default,
    All,
    Project,
    Pkg,
    Repo,
    Workspace,
    Config,
};

struct BuildOptions {
    bool disable_cache = false;
    bool verbose = false;
    int jobs = 0;              // 0.2.3+ (0 = auto-detect via hardware_concurrency)
    bool jobs_explicit = false; // 1.5.0: -j was passed (0 means auto, not "use config")
    std::string profile;        // 0.2.3+ build profile name (debug, release, etc.)
    bool auto_update = false;   // 0.2.5+: auto-update repo indices before build
    bool compile_commands = false;  // 1.1.1: also generate compile_commands.json after build
    bool allow_auto_pack = false;   // 1.5.0-dev.3: set by build/run commands
    bool no_auto_pack = false;      // 1.5.0-dev.3: --no-auto-pack
};

// 1.1.0: project install options
struct ProjectInstallOptions {
    std::string prefix;        // override [install].prefix
    bool dry_run = false;      // --dry-run: show what would be installed
    bool no_headers = false;   // --no-headers: skip header installation
    bool no_data = false;      // --no-data: skip data file installation
    bool verbose = false;      // -v: show each file path
};

// 1.1.0-dev.2: project pack options
struct ProjectPackOptions {
    std::string output_dir;    // --output <dir> (default: ".")
    bool precompiled = false;  // 1.2.5: --precompiled (default: source package)
    bool verbose = false;      // -v: show index.toml snippet
    std::string format = "tar.gz";  // 1.3.5: --format <tar.gz|zip>
    bool output_explicit = false;   // 1.5.0-dev.5: --output was passed
    bool format_explicit = false;   // 1.5.0-dev.5: --format was passed
};

// 1.2.0: project cc options — generate compile_commands.json
struct ProjectCcOptions {
    std::string output;    // -o/--output <path> (default: <proj_root>/compile_commands.json)
    std::string profile;   // --profile <name>
};

// 1.2.0: project export options — generate CMakeLists.txt from ezmk.toml
struct ProjectExportOptions {
    std::string target;    // export target ("cmake" first; make/meson reserved)
    std::string output;    // -o/--output (default: <proj_root>/CMakeLists.txt)
    bool overwrite = false;// --overwrite: replace an existing target file
    std::string profile;   // --profile <name>
    bool resolve = false;  // --resolve: concrete installed dep paths (non-portable)
    bool use_glob = true;  // --glob (default) / --no-glob: explicit source list
};

// 1.2.0: project import options — import an existing project into ezmk.toml
struct ProjectImportOptions {
    std::string from = "cmake";  // --from <format> (only "cmake"; case-insensitive)
    bool overwrite = false;      // --overwrite: replace an existing ezmk.toml
};

// 1.2.3: example command options — `ezmk example` (list / <name> / -o)
struct ExampleOptions {
    bool list = false;        // list mode (no name / explicit `list`)
    bool help = false;        // 1.4.2 F-16: -h/--help
    std::string name;         // example name (generate mode)
    std::string output_dir;   // -o/--output <dir> (default: ".")
};

// 1.3.0-dev.2: workspace command options — `ezmk workspace build/test/clean`
// (also filled for the `-w` redirect on build/test/clean).
struct WorkspaceOptions {
    int jobs = 0;                            // -j/--jobs (0 = auto)
    bool jobs_explicit = false;              // 1.5.0: -j was passed (0 = auto)
    bool stop_on_error = false;              // --stop-on-error (build/test only)
    std::vector<std::string> members;        // --member <name> (repeatable)
    std::string test_report;                 // 1.3.2: --report (test only) — forwarded to members
    bool watch_run = false;                  // 1.4.0-dev.5: --run (watch only) — forwarded to members
};

// 1.4.0-dev.7: `ezmk workspace scan` options — adopt an existing directory
// tree as a workspace (scan for ezmk.toml members, create/update the
// workspace file).
struct WorkspaceScanOptions {
    std::string dir;       // optional positional scan directory (default cwd)
    bool dry_run = false;  // --dry-run: preview only, never write
    bool assume_yes = false;  // -y: skip the merge confirmation prompt
};

struct InstallOptions {
    Scope scope = Scope::Project;
    std::string pkg_file;    // local path or URL
    std::string sha256;      // optional: expected SHA-256 for verification
    bool assume_yes = false; // -y: skip all interactive prompts
    bool locked = false;     // 1.1.0: --locked: install from lockfile only, error on mismatch
    bool no_lock = false;    // 1.1.0: --no-lock: skip lockfile generation
    std::string branch;      // 1.4.1: --branch <ref> for git URL sources
};

struct QueryOptions {
    std::vector<Scope> scopes;
    std::string pkg_name;
    bool update_all = false;       // 0.2.4+: --all flag for pkg update
    bool assume_yes = false;       // 1.4.2 F-29: -y/--yes — skip prompts
};

struct RepoOptions {
    std::vector<Scope> scopes;     // scopes to operate on
    std::string url;               // for add: git URL or local path
    std::string name;              // for add (--name override) / for remove
    std::string branch = "main";   // for add (--branch)
    std::string trust_level = "normal"; // for add (--trust_level; 1.5.2+)
};

// 1.5.5: `ezmk config show/edit/reset` options.  This group only targets
// the standard user or global config file, never the project config.
struct ConfigOptions {
    Scope scope = Scope::User;
    bool editor_explicit = false;
    std::string editor;
    bool no_backup = false;
};

struct CliArgs {
    Command cmd = Command::Help;

    // 1.5.6: which help page to render (only meaningful for Command::Help)
    HelpTopic help_topic = HelpTopic::Default;

    // Only valid for ProjectNew
    std::optional<std::string> project_name;
    std::string project_type = "executable";   // --type flag
    bool project_type_explicit = false;        // 1.5.0-dev.3: --type was passed
    bool disable_git_init = false;             // --disable-git-init
    bool disable_gitignore = false;            // --disable-gitignore

    // Only valid for ProjectBuild / ProjectRun
    BuildOptions build_opts;

    // Only valid for ProjectInstall (1.1.0)
    std::optional<ProjectInstallOptions> project_install_opts;

    // Only valid for ProjectPack (1.1.0-dev.2)
    std::optional<ProjectPackOptions> project_pack_opts;

    // Only valid for ProjectCc (1.2.0)
    std::optional<ProjectCcOptions> project_cc_opts;

    // Only valid for ProjectExport (1.2.0)
    std::optional<ProjectExportOptions> project_export_opts;

    // Only valid for ProjectImport (1.2.0)
    std::optional<ProjectImportOptions> project_import_opts;

    // Only valid for Example (1.2.3)
    std::optional<ExampleOptions> example_opts;

    // Only valid for Workspace* commands (1.3.0-dev.2)
    std::optional<WorkspaceOptions> workspace_opts;

    // Only valid for WorkspaceScan (1.4.0-dev.7)
    std::optional<WorkspaceScanOptions> workspace_scan_opts;

    // Only valid for ConfigShow / ConfigEdit / ConfigReset (1.5.5)
    std::optional<ConfigOptions> config_opts;

    // Only valid for PkgInstall
    std::optional<InstallOptions> install_opts;

    // Only valid for PkgRemove / PkgSearch / PkgInfo
    std::optional<QueryOptions> query_opts;

    // Only valid for RepoAdd / RepoRemove / RepoUpdate / RepoList / RepoInfo
    RepoOptions repo_opts;

    // Only valid for Utils
    std::string utils_name;
    std::vector<std::string> utils_args;

    // 0.2.5+: Positional args after "--" for `project run` (passed to the program)
    std::vector<std::string> program_args;

    // 0.2.3+: Watch mode flags
    bool watch_no_build_on_start = false;   // --no-build-on-start
    bool watch_run = false;                 // 1.3.4: --run / -r — run the executable after each successful rebuild

    // 1.1.0-dev.6: Test options
    std::string test_framework;     // --framework override (empty = use config)
    std::string test_filter;        // --filter pattern
    bool test_verbose = false;      // --verbose
    std::string test_profile;       // 1.2.0-dev.12: --profile override (empty = use [test].default_profile)
    std::string test_report;        // 1.3.2: --report <fmt>[:<path>] — machine-readable test report

    // 0.9.8+: Shorthand expansion hint (e.g. "ri → repo info").
    // Non-empty only when a shorthand alias was expanded AND --verbose was passed.
    std::string shorthand_expansion;
};

CliArgs parse(int argc, char** argv);
void print_usage();
// 1.5.6: explicit complete reference and per-command-group help pages.
void print_usage_all();
void print_group_usage(HelpTopic topic);

// 1.5.5: lightweight command-group scans used by main() before the runtime
// config is loaded (to reject --config/--no-config for this group and to skip
// the automatic template generation). They never print diagnostics.
bool config_group_invocation(int argc, char** argv);
bool config_group_has_file_override(int argc, char** argv);

} // namespace ezmk::common::cli
