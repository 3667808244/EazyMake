#include "ezmk/lua_rt/lua_api.hpp"
#include "ezmk/config/config.hpp"
#include "ezmk/common/util.hpp"
#include "ezmk/common/i18n/i18n.hpp"
#include "ezmk/common/build/build.hpp"

#include "lua.h"
#include "lualib.h"
#include "lauxlib.h"
#include "nlohmann_json.hpp"

#include <cassert>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <iostream>
#include <optional>
#include <regex>
#include <set>
#include <sstream>
#include <string>

#if defined(_WIN32)
#include <io.h>
#define EZMK_ISATTY(fd) _isatty(fd)
#define EZMK_FILENO(f) _fileno(f)
#else
#include <unistd.h>
#define EZMK_ISATTY(fd) isatty(fd)
#define EZMK_FILENO(f) fileno(f)
#endif

namespace ezmk::lua_rt {

// ===================================================================
// Global state
//
// THREAD SAFETY: These globals are accessed only from the main thread
// during sequential script execution. No concurrent Lua API calls are
// supported. If parallel script execution is introduced in the future,
// protect these with a mutex.
// ===================================================================

static lua_State* g_lua_state = nullptr;
static fs::path   g_project_root; // set by register_api
static fs::path   g_current_script_pkg_root; // set by run_script: root of the pkg owning the current script

// 0.2.5+ — permission state for the currently running utils / install-hook
// script. Set by run_script (utils) and run_install_hook_script (package code
// running during install, 1.2.0-dev.11). Build hooks (the project's own code,
// run_hook_script) deliberately stay out of the context — they run with the
// user's own authority.
static std::optional<config::UtilsPermissions> g_current_perms; // nullopt → legacy unrestricted
static bool g_in_script_context = false;   // true while a utils/install-hook script drives the API
static bool g_perms_warned = false;        // one deprecation warning per session
static bool g_noninteractive = false;      // set by -y / detected no-TTY
static std::set<std::string> g_ask_allow;  // session cache: "cat:target" → allowed
static std::set<std::string> g_ask_deny;   // session cache: "cat:target" → denied

// ===================================================================
// 1.4.2 F-01 / F-19: Lua error-message safety + sandbox execution budget
// ===================================================================

// F-01: read the message of the Lua error object at `idx` WITHOUT assuming it
// is a string. The pre-1.4.2 code did `std::string err = lua_tostring(L, -1);`
// — lua_tostring returns NULL for non-string error objects (error(),
// error({...}), assert(false, {}) …) and std::string(NULL) is UB (SIGSEGV), so
// any build/install hook or third-party utils script could crash ezmk.
// Strings AND numbers convert safely via lua_tolstring (numbers are converted
// in place; no metamethod runs, nothing is pushed), so error(42) keeps its
// message. Everything else (nil, boolean, table, …) degrades to a stable
// placeholder. Stack shape is unchanged — callers keep their pop counts.
static std::string error_message(lua_State* lua_state, int idx) {
    if (lua_isstring(lua_state, idx) || lua_isnumber(lua_state, idx)) {
        size_t len = 0;
        const char* s = lua_tolstring(lua_state, idx, &len);
        if (s) return std::string(s, len);
    }
    return "unknown Lua error";
}

// F-19: sandbox execution budget. Sandboxed scripts (utils / build / install
// hooks) previously had no lua_sethook, so a runaway loop (`while true do end`)
// hung ezmk forever. The count hook below fires every kInstructionBudget VM
// instructions and aborts the script with a Lua error.
static constexpr int INSTRUCTION_BUDGET = 100000000;   // ~1e8 instructions per SCRIPT
// 1.5.0-pre.1 (D-01): the hook must account for ALL coroutines. A per-thread
// hook let a script create a new coroutine before each budget hit (each one
// inherited the hook but restarted its count), so total CPU was unbounded.
// A shared counter is decremented per hook tick; coroutines therefore draw
// from the same 1e8-instruction pool.
static constexpr int INSTRUCTION_HOOK_INTERVAL = 1000000;
static uint64_t g_instruction_budget_remaining = 0;
static bool g_instruction_budget_active = false;
static constexpr int RUN_COMMAND_TIMEOUT_SEC = 300;      // per-command timeout for ezmk.run / run_capture
static constexpr int JSON_MAX_DEPTH = 200;              // json_encode nesting cap
// Initial Lua-stack slots reserved at init() (see init() for why): must stay
// comfortably above kJsonMaxDepth * (slots per level + margin) so the json
// converters never force a mid-recursion stack reallocation.
static constexpr int LUA_STACK_SLOTS = 4096;

// 1.5.0-dev.12 (A-01): per-script resource budgets beyond the instruction
// count. The instruction hook cannot see a single huge C-level allocation
// (`string.rep("x", 1e9)`) or wall-clock time spent inside a C function or a
// child process. The allocator enforces a memory ceiling (Lua turns a NULL
// return into LUA_ERRMEM) and the hook checks an absolute deadline; ezmk.run /
// run_capture additionally shrink their own timeout to the remaining budget.
static constexpr size_t LUA_MEMORY_BUDGET_BYTES = size_t(512) * 1024 * 1024; // 512 MiB
static constexpr int SCRIPT_WALL_CLOCK_BUDGET_SEC = 900;  // 15 minutes per script
static size_t g_lua_mem_used = 0;      // bytes currently held by Lua
static size_t g_lua_mem_limit = 0;     // 0 = unlimited (outside a sandboxed script)
static bool g_lua_mem_limit_hit = false;
static bool g_wall_clock_active = false;
static std::chrono::steady_clock::time_point g_script_deadline;

// 1.5.0-dev.12 (A-01): allocator that tracks Lua's live bytes and refuses
// allocations past the per-script ceiling. Lua requires an allocator to return
// NULL (never raise); NULL becomes LUA_ERRMEM in the script.
static void* lua_bounded_alloc(void* /*ud*/, void* ptr, size_t osize,
                               size_t nsize) {
    const size_t old_size = ptr ? osize : 0;
    if (nsize == 0) {
        std::free(ptr);
        if (old_size > g_lua_mem_used) g_lua_mem_used = 0;
        else g_lua_mem_used -= old_size;
        return nullptr;
    }
    if (g_lua_mem_limit != 0 && nsize > old_size) {
        const size_t extra = nsize - old_size;
        if (g_lua_mem_used > g_lua_mem_limit ||
            extra > g_lua_mem_limit - g_lua_mem_used) {
            g_lua_mem_limit_hit = true;
            return nullptr;
        }
    }
    void* np = std::realloc(ptr, nsize);
    if (!np) return nullptr;
    if (old_size > g_lua_mem_used) g_lua_mem_used = 0;
    else g_lua_mem_used -= old_size;
    g_lua_mem_used += nsize;
    return np;
}

static void instruction_budget_hook(lua_State* lua_state, lua_Debug*) {
    if (!g_instruction_budget_active) return;
    // 1.5.0-dev.12 (A-01): a failed allocation normally raises LUA_ERRMEM by
    // itself; if a C function ignored the failure, fail on the next tick.
    // 1.5.4 Q-06: NEVER disarm the hook here. A script can call pcall() around
    // the runaway loop, catch the budget error and keep running: with the hook
    // removed the rest of the script had no checkpoints and hung forever. The
    // budget stays exhausted (remaining == 0 / mem_limit_hit / deadline past),
    // so the still-installed hook raises again on the next interval until the
    // script's error reaches run_script's lua_pcall and the guard is destroyed.
    if (g_lua_mem_limit_hit) {
        g_instruction_budget_remaining = 0;
        luaL_error(lua_state, "script exceeded the memory budget (%d MiB)",
                   static_cast<int>(LUA_MEMORY_BUDGET_BYTES >> 20));
    }
    if (g_wall_clock_active &&
        std::chrono::steady_clock::now() >= g_script_deadline) {
        g_instruction_budget_remaining = 0;
        luaL_error(lua_state, "script exceeded the wall-clock budget (%d s)",
                   SCRIPT_WALL_CLOCK_BUDGET_SEC);
    }
    if (g_instruction_budget_remaining <= INSTRUCTION_HOOK_INTERVAL) {
        g_instruction_budget_remaining = 0;
        luaL_error(lua_state, "script exceeded the instruction budget (%d)", INSTRUCTION_BUDGET);
    }
    g_instruction_budget_remaining -= INSTRUCTION_HOOK_INTERVAL;
}

// 1.5.0-dev.12 (A-01): seconds left for a child process, capped by the
// per-command timeout. 0 means the script budget is already exhausted.
static int script_remaining_seconds(int cap_seconds) {
    if (!g_wall_clock_active) return cap_seconds;
    const auto now = std::chrono::steady_clock::now();
    if (now >= g_script_deadline) return 0;
    const auto remaining = std::chrono::duration_cast<std::chrono::seconds>(
        g_script_deadline - now).count();
    if (remaining <= 0) return 0;
    return (remaining < cap_seconds) ? static_cast<int>(remaining) : cap_seconds;
}

// RAII: arm the count hook for one script execution and always disarm on scope
// exit (success, Lua error, or early return) so the budget can never leak into
// a later script running on the same state.
struct InstructionBudgetGuard {
    lua_State* lua_state;
    explicit InstructionBudgetGuard(lua_State* s) : lua_state(s) {
        g_instruction_budget_remaining = INSTRUCTION_BUDGET;
        g_instruction_budget_active = true;
        g_wall_clock_active = true;
        g_script_deadline = std::chrono::steady_clock::now() +
                            std::chrono::seconds(SCRIPT_WALL_CLOCK_BUDGET_SEC);
        g_lua_mem_limit = LUA_MEMORY_BUDGET_BYTES;
        g_lua_mem_limit_hit = false;
        if (lua_state) lua_sethook(lua_state, instruction_budget_hook, LUA_MASKCOUNT,
                           INSTRUCTION_HOOK_INTERVAL);
    }
    ~InstructionBudgetGuard() {
        g_instruction_budget_active = false;
        g_instruction_budget_remaining = 0;
        g_wall_clock_active = false;
        g_lua_mem_limit = 0;
        g_lua_mem_limit_hit = false;
        if (lua_state) lua_sethook(lua_state, nullptr, 0, 0);
    }
};

// ===================================================================
// 0.2.5+ Utils permission model (pure checks + ask resolver)
// ===================================================================

namespace {

// Normalize a filesystem path to an absolute, lexically-normal generic string
// for stable prefix / equality comparisons. Any trailing '/' is stripped so a
// directory entry like "src/" compares cleanly against "src/main.cpp".
// 1.2.0-dev.11: weakly_canonical first so symlinks/junctions (Windows) inside
// the project pointing outside are resolved — a link cannot bypass path_within
// checks or the write hard limit. Non-existent paths resolve their existing
// prefix (weakly_canonical semantics).
std::string norm_path(const fs::path& p) {
    std::error_code ec;
    auto canon = fs::weakly_canonical(p, ec);
    std::string s = (ec ? fs::absolute(p) : canon).lexically_normal().generic_string();
    while (s.size() > 1 && s.back() == '/') s.pop_back();
    return s;
}

// 1.5.0-pre.1 (D-02): Windows filesystems are case-insensitive, so a deny
// entry must not be bypassed by writing SECRETS instead of secrets.
std::string fold_path(std::string s) {
#ifdef EZMK_WIN
    for (auto& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
#endif
    return s;
}

// Does `child` equal `parent` or live under it? Both are normalized strings.
bool path_within(const std::string& child_in, const std::string& parent_in) {
    const std::string child = fold_path(child_in);
    const std::string parent = fold_path(parent_in);
    if (child == parent) return true;
    if (child.size() > parent.size() &&
        child.compare(0, parent.size(), parent) == 0) {
        // Ensure a directory boundary so "/a/bc" is not "within" "/a/b".
        return child[parent.size()] == '/';
    }
    return false;
}

// Match a resolved absolute path against a permission list entry.
// An entry is a path pattern relative to project_root (or absolute). A trailing
// "/" or a directory entry matches everything beneath it; a file entry matches
// exactly. A trailing "*" (or glob-ish token) is treated as a prefix match.
bool path_matches_entry(const std::string& target_abs,
                        const std::string& entry,
                        const fs::path& project_root,
                        bool anchor_relative = true) {
    if (entry.empty()) return false;

    // Glob-style entries (contain * or ?) → match against the last path segment
    // as well as the full string, so patterns like "**/.ssh/" or "*.key" work.
    if (entry.find('*') != std::string::npos || entry.find('?') != std::string::npos) {
        // 1.4.11 Q4-23: a RELATIVE glob is anchored at the project root, so a
        // pattern like "src/*" cannot match an absolute path outside the project
        // (the regex below searches the whole absolute path).
        fs::path glob_entry(entry);
        // 1.5.0: anchoring is correct for ALLOW entries, but fail-open for
        // DENY ones — `read = ["/"], read_deny = ["*.key"]` used to allow a
        // key file outside the project because the deny glob returned false.
        if (anchor_relative && !glob_entry.is_absolute() &&
            !path_within(target_abs, norm_path(project_root))) {
            return false;
        }
        // Build a regex from a simple glob: ** → .*, * → [^/]*, ? → single char.
        std::string rx;
        for (size_t i = 0; i < entry.size(); ++i) {
            char c = entry[i];
            if (c == '*') {
                if (i + 1 < entry.size() && entry[i + 1] == '*') {
                    rx += ".*";
                    ++i;
                } else {
                    rx += "[^/]*";
                }
            } else if (c == '?') {
                rx += ".";
            } else if (std::strchr(".^$+()[]{}|\\", c)) {
                rx += '\\';
                rx += c;
            } else {
                rx += c;
            }
        }
        try {
#ifdef EZMK_WIN
            std::regex re(rx, std::regex::icase);
#else
            std::regex re(rx);
#endif
            // Match against the whole path and against any suffix boundary.
            if (std::regex_search(target_abs, re)) return true;
        } catch (...) {
            // Malformed pattern → treat as no match rather than throwing.
        }
        return false;
    }

    // Non-glob: resolve entry relative to the project root, then prefix-match.
    fs::path ep = entry;
    std::string entry_abs = ep.is_absolute()
        ? norm_path(ep)
        : norm_path(project_root / ep);
    return path_within(target_abs, entry_abs);
}

// Match a command's first token against a run permission entry.
bool cmd_matches_entry(const std::string& cmd_token, const std::string& entry) {
    if (entry.empty()) return false;
    // Trailing "*" → prefix match (e.g. "git*" matches "git", "git.exe").
    const std::string lhs = fold_path(cmd_token);
    if (entry.size() >= 1 && entry.back() == '*') {
        const std::string prefix = fold_path(entry.substr(0, entry.size() - 1));
        return lhs.compare(0, prefix.size(), prefix) == 0;
    }
    // Exact match, or full-path basename equivalence.
    const std::string rhs = fold_path(entry);
    if (lhs == rhs) return true;
    // Full path entry vs bare token, or vice versa: compare basenames only when
    // the entry itself looks like a plain command name.
    if (entry.find('/') == std::string::npos &&
        entry.find('\\') == std::string::npos) {
        fs::path p = cmd_token;
        if (fold_path(p.filename().generic_string()) == rhs) return true;
    }
    return false;
}

// Extract the executable token from a command line (first whitespace- or
// quote-delimited word).
std::string first_token(std::string_view cmd) {
    size_t i = 0;
    while (i < cmd.size() && std::isspace((unsigned char)cmd[i])) ++i;
    if (i < cmd.size() && (cmd[i] == '"' || cmd[i] == '\'')) {
        char q = cmd[i++];
        size_t start = i;
        while (i < cmd.size() && cmd[i] != q) ++i;
        return std::string(cmd.substr(start, i - start));
    }
    size_t start = i;
    while (i < cmd.size() && !std::isspace((unsigned char)cmd[i])) ++i;
    return std::string(cmd.substr(start, i - start));
}

} // anonymous namespace

PermResult check_read_permission(const fs::path& path,
                                 const std::optional<config::UtilsPermissions>& perms,
                                 const fs::path& project_root,
                                 const fs::path& pkg_root) {
    if (!perms) return PermResult::Allow; // legacy: unrestricted

    std::string target = norm_path(path);

    // deny wins over everything.
    for (const auto& d : perms->read_deny) {
        if (path_matches_entry(target, d, project_root,
                               /*anchor_relative=*/false)) return PermResult::Deny;
    }
    // allow list.
    for (const auto& a : perms->read) {
        if (path_matches_entry(target, a, project_root)) return PermResult::Allow;
    }
    // Implicit allow for the project config and the tool's own package dir,
    // unless read_deny already caught them above.
    std::string cfg_toml = norm_path(project_root / "ezmk.toml");
    if (target == cfg_toml) return PermResult::Allow;
    if (!pkg_root.empty() && path_within(target, norm_path(pkg_root)))
        return PermResult::Allow;

    return PermResult::Ask;
}

PermResult check_write_permission(const fs::path& path,
                                  const std::optional<config::UtilsPermissions>& perms,
                                  const fs::path& project_root) {
    if (!perms) return PermResult::Allow; // legacy: unrestricted (hard limit still applies in caller)

    std::string target = norm_path(path);

    for (const auto& d : perms->write_deny) {
        if (path_matches_entry(target, d, project_root,
                               /*anchor_relative=*/false)) return PermResult::Deny;
    }
    for (const auto& a : perms->write) {
        if (path_matches_entry(target, a, project_root)) return PermResult::Allow;
    }
    return PermResult::Ask;
}

PermResult check_run_permission(std::string_view cmd,
                                const std::optional<config::UtilsPermissions>& perms) {
    if (!perms) return PermResult::Allow; // legacy: unrestricted

    // 1.4.11 Q4-02: on POSIX the command is handed to /bin/sh, so an allow-list
    // of ["git"] must not pass "git ; rm -rf ~". Refuse shell constructs that
    // cannot be audited (expansion / redirection / subshell), and require EVERY
    // command segment's first token to be permitted (deny > ask > allow).
    static const char* k_dangerous = "$><(){}";
    if (cmd.find_first_of(k_dangerous) != std::string_view::npos ||
        cmd.find('\x60') != std::string_view::npos ||
        cmd.find('\n') != std::string_view::npos ||
        cmd.find('\r') != std::string_view::npos) {
        return PermResult::Deny;
    }

    PermResult worst = PermResult::Allow;
    bool any = false;
    auto consider = [&](std::string_view seg) {
        std::string tok = first_token(seg);
        if (tok.empty()) return;
#ifndef EZMK_WIN
        // 1.5.0-pre.1 (D-03): /bin/sh removes quotes and backslashes, so
        // r''m / \\rm execute rm but do not match a deny entry literally.
        // When permissions are active, refuse such executable tokens.
        if (tok.find_first_of("'\"\\") != std::string::npos) {
            worst = PermResult::Deny;
            return;
        }
#endif
        any = true;
        for (const auto& d : perms->run_deny) {
            if (cmd_matches_entry(tok, d)) {
                worst = PermResult::Deny;
                return;
            }
        }
        bool allowed = false;
        for (const auto& a : perms->run) {
            if (cmd_matches_entry(tok, a)) {
                allowed = true;
                break;
            }
        }
        if (!allowed && worst == PermResult::Allow) worst = PermResult::Ask;
    };
    size_t start = 0;
    for (size_t i = 0; i < cmd.size(); ++i) {
        char c = cmd[i];
        if (c == ';' || c == '|' || c == '&') {
            consider(cmd.substr(start, i - start));
            start = i + 1;
        }
    }
    consider(cmd.substr(start));
    if (!any) return PermResult::Deny;
    return worst;
}

void set_noninteractive(bool value) { g_noninteractive = value; }

void clear_ask_cache() {
    g_ask_allow.clear();
    g_ask_deny.clear();
}

bool resolve_ask(PermCategory cat, std::string_view target) {
    const char* cat_str = (cat == PermCategory::Read)  ? "READ"
                        : (cat == PermCategory::Write) ? "WRITE"
                                                       : "RUN";
    std::string key = std::string(cat_str) + ":" + std::string(target);

    // Session cache: an earlier "always allow / always deny" decision.
    if (g_ask_allow.count(key)) return true;
    if (g_ask_deny.count(key))  return false;

    // Non-interactive (no TTY, -y, or CI mode): fail safe → deny, and report.
    bool tty = EZMK_ISATTY(EZMK_FILENO(stdin)) != 0;
    const bool ci_mode =
        config::runtime_config().settings.ci_mode != config::CiMode::Off;
    if (g_noninteractive || !tty || ci_mode) {
        ezmk::common::warn(std::string("permission denied (non-interactive): ") +
                   cat_str + " " + std::string(target));
        return false;
    }

    // Interactive prompt.
    std::cout << "[ezmk] utils " << cat_str << " access request:\n"
              << "  " << target << "\n"
              << "This target is neither allowed nor denied by the package permissions.\n"
              << "Allow? [y]es / [n]o / [a]lways / [d]eny-always: " << std::flush;
    std::string line;
    if (!std::getline(std::cin, line)) {
        return false; // EOF → deny
    }
    char c = line.empty() ? 'n' : (char)std::tolower((unsigned char)line[0]);
    switch (c) {
        case 'y': return true;
        case 'a': g_ask_allow.insert(key); return true;
        case 'd': g_ask_deny.insert(key);  return false;
        case 'n':
        default:  return false;
    }
}

void init() {
    if (g_lua_state) return;

    g_lua_state = luaL_newstate();
    if (!g_lua_state) {
        ezmk::common::fatal(ezmk::common::i18n::I18nKey::LuaInitFailed);
    }
    // 1.5.0-dev.12 (A-01): route every subsequent Lua allocation through the
    // tracking/bounded allocator. The state itself was created by the default
    // allocator; Lua keeps the block sizes, so realloc/free stay compatible.
    g_lua_mem_used = 0;
    g_lua_mem_limit = 0;
    g_lua_mem_limit_hit = false;
    lua_setallocf(g_lua_state, lua_bounded_alloc, nullptr);

    // 1.4.2 F-19: pre-grow the Lua stack. The json <-> Lua converters
    // (lua_to_json / json_to_lua) recurse in C++ while pushing one or two
    // stack slots per nesting level; if that recursion ever forces Lua's
    // stack to REALLOCATE mid-recursion (initial stack is only 40 slots),
    // the process heap gets corrupted (crash at ≥ ~36 nesting levels).
    // Pre-growing far beyond any depth the converters can reach (they are
    // capped at kJsonMaxDepth below) makes the conversion never trigger a
    // stack reallocation, so deep nesting degrades to a clean Lua error
    // instead of heap corruption.
    lua_checkstack(g_lua_state, LUA_STACK_SLOTS);

    // Open the safe subset of standard libraries.
    // linit.c has been modified to exclude io and os for security.
    luaL_openlibs(g_lua_state);

    // Verify Lua is working
    if (luaL_dostring(g_lua_state, "return 50407")) {
        std::string err = error_message(g_lua_state, -1);
        lua_pop(g_lua_state, 1);
        ezmk::common::fatal("lua init failed: " + err);
    }
    lua_pop(g_lua_state, 1);

    // Register the ezmk API with current directory as default project root
    register_api(g_lua_state, fs::current_path());
}

void shutdown() {
    if (g_lua_state) {
        lua_close(g_lua_state);
        g_lua_state = nullptr;
    }
}

lua_State* state() {
    return g_lua_state;
}

// ===================================================================
// Helper: type-check a Lua argument and produce a descriptive error
// ===================================================================

static void check_arg_count(lua_State* lua_state, int expected) {
    int n = lua_gettop(lua_state);
    if (n != expected) {
        luaL_error(lua_state, "expected %d argument(s), got %d", expected, n);
    }
}

// ===================================================================
// Helper: read ezmk.toml config (cached after first read)
// ===================================================================

static std::unique_ptr<config::EzConfig> g_cached_config;
static bool g_config_loaded = false;

static config::EzConfig* get_config() {
    if (g_config_loaded) return g_cached_config.get();
    g_config_loaded = true;

    auto cfg_path = g_project_root / "ezmk.toml";
    if (!ezmk::common::file_exists(cfg_path)) return nullptr;

    try {
        g_cached_config = std::make_unique<config::EzConfig>(config::parse_config(cfg_path));
        return g_cached_config.get();
    } catch (const std::exception& e) {
        ezmk::common::warn(std::string("failed to parse ezmk.toml: ") + e.what());
        return nullptr;
    } catch (...) {
        ezmk::common::warn("failed to parse ezmk.toml — unknown error");
        return nullptr;
    }
}

// ===================================================================
// Helper: push a std::vector<std::string> as a Lua array (1-indexed)
// ===================================================================

static void push_string_array(lua_State* lua_state, const std::vector<std::string>& v) {
    lua_createtable(lua_state, (int)v.size(), 0);
    for (size_t i = 0; i < v.size(); ++i) {
        lua_pushstring(lua_state, v[i].c_str());
        lua_rawseti(lua_state, -2, (int)i + 1);
    }
}

static void push_path_array(lua_State* lua_state, const std::vector<fs::path>& v) {
    lua_createtable(lua_state, (int)v.size(), 0);
    for (size_t i = 0; i < v.size(); ++i) {
        lua_pushstring(lua_state, v[i].generic_string().c_str());
        lua_rawseti(lua_state, -2, (int)i + 1);
    }
}

// ===================================================================
// 3.1 Project info (read-only)
// ===================================================================

static int ezmk_project_root(lua_State* lua_state) {
    check_arg_count(lua_state, 0);
    lua_pushstring(lua_state, g_project_root.generic_string().c_str());
    return 1;
}

static int ezmk_project_name(lua_State* lua_state) {
    check_arg_count(lua_state, 0);
    auto* cfg = get_config();
    if (!cfg) lua_pushnil(lua_state);
    else      lua_pushstring(lua_state, cfg->project.name.c_str());
    return 1;
}

static int ezmk_project_type(lua_State* lua_state) {
    check_arg_count(lua_state, 0);
    auto* cfg = get_config();
    if (!cfg) lua_pushnil(lua_state);
    else      lua_pushstring(lua_state, cfg->project.type.c_str());
    return 1;
}

static int ezmk_project_config(lua_State* lua_state) {
    check_arg_count(lua_state, 0);
    lua_pushstring(lua_state, (g_project_root / "ezmk.toml").generic_string().c_str());
    return 1;
}

static int ezmk_build_dir(lua_State* lua_state) {
    check_arg_count(lua_state, 0);
    fs::path dir;
    if (auto* cfg = get_config()) {
        dir = config::effective_build_dir(*cfg, g_project_root);
    } else {
        dir = config::effective_build_dir_for(g_project_root);
    }
    lua_pushstring(lua_state, dir.generic_string().c_str());
    return 1;
}

// ===================================================================
// 3.2 Compile options (read-only)
// ===================================================================

static int ezmk_compile_flags(lua_State* lua_state) {
    check_arg_count(lua_state, 0);
    auto* cfg = get_config();
    if (!cfg) { lua_newtable(lua_state); return 1; }
    push_string_array(lua_state, cfg->compile.flags);
    return 1;
}

static int ezmk_include_dirs(lua_State* lua_state) {
    check_arg_count(lua_state, 0);
    auto* cfg = get_config();
    if (!cfg) { lua_newtable(lua_state); return 1; }
    std::vector<std::string> abs_dirs;
    for (auto& d : cfg->compile.include_dirs) {
        fs::path p = d;
        if (p.is_absolute()) abs_dirs.push_back(p.generic_string());
        else                 abs_dirs.push_back((g_project_root / p).generic_string());
    }
    push_string_array(lua_state, abs_dirs);
    return 1;
}

static int ezmk_link_flags(lua_State* lua_state) {
    check_arg_count(lua_state, 0);
    auto* cfg = get_config();
    if (!cfg) { lua_newtable(lua_state); return 1; }
    push_string_array(lua_state, cfg->link.flags);
    return 1;
}

static int ezmk_link_dirs(lua_State* lua_state) {
    check_arg_count(lua_state, 0);
    auto* cfg = get_config();
    if (!cfg) { lua_newtable(lua_state); return 1; }
    std::vector<std::string> abs_dirs;
    for (auto& d : cfg->link.link_dirs) {
        fs::path p = d;
        if (p.is_absolute()) abs_dirs.push_back(p.generic_string());
        else                 abs_dirs.push_back((g_project_root / p).generic_string());
    }
    push_string_array(lua_state, abs_dirs);
    return 1;
}

// ===================================================================
// 3.3 Filesystem
// ===================================================================

static int ezmk_list_sources(lua_State* lua_state) {
    check_arg_count(lua_state, 0);

    // 0.2.3+: Read src_dirs from ezmk.toml instead of hardcoding "src/"
    // 1.4.10: honor the per-entry "/**" recursion flag (index-aligned).
    std::vector<std::string> src_dirs = {"src"}; // default
    std::vector<bool> recursive;
    auto* cfg = get_config();
    if (cfg && !cfg->compile.src_dirs.empty()) {
        src_dirs = cfg->compile.src_dirs;
        recursive = cfg->compile.src_dirs_recursive;
    }

    std::vector<fs::path> result;
    std::set<std::string> seen;        // flat: filename dedup (0.2.3+)
    std::set<std::string> seen_paths;  // 1.4.10: project-root-relative path dedup
    for (size_t i = 0; i < src_dirs.size(); ++i) {
        const std::string& d = src_dirs[i];
        const bool rec = i < recursive.size() && recursive[i];
        fs::path dir = g_project_root / d;
        if (!ezmk::common::file_exists(dir)) continue;
        auto files = rec ? ezmk::common::list_files_recursive(dir, {".c", ".cpp", ".cxx", ".cc"})
                         : ezmk::common::list_files(dir, {".c", ".cpp", ".cxx", ".cc"});
        for (auto& f : files) {
            if (rec) {
                // 1.4.10: recursive entries dedup by project-root-relative path,
                // so same-named files in different subdirectories are all listed.
                std::error_code ec;
                fs::path rel = fs::relative(f, g_project_root, ec);
                std::string key = ec ? f.lexically_normal().string() : rel.generic_string();
                if (!seen_paths.insert(key).second) continue;
            } else if (!seen.insert(f.filename().string()).second) {
                continue;
            }
            fs::path abs = fs::absolute(f);
            // 1.4.2 F-18: list_sources must honour the same read policy as
            // file_read — a denied source is filtered out (no ask is
            // popped; targets that are neither allowed nor denied keep
            // being listed, content access stays gated at file_read).
            if (g_in_script_context && g_current_perms) {
                fs::path abs_norm(norm_path(abs));
                if (check_read_permission(abs_norm, g_current_perms,
                                          g_project_root,
                                          g_current_script_pkg_root)
                    == PermResult::Deny) {
                    continue;
                }
            }
            result.push_back(abs);
        }
    }
    push_path_array(lua_state, result);
    return 1;
}

// Resolve a possibly-relative path to an absolute one rooted at project_root
static fs::path resolve_path(const fs::path& p) {
    if (p.is_absolute()) return p;
    return g_project_root / p;
}

// 0.2.5+ — one-time deprecation warning when a script uses a controlled API
// without declaring [utils.permissions].
static void warn_perms_undeclared() {
    if (g_perms_warned) return;
    g_perms_warned = true;
    ezmk::common::warn(ezmk::common::i18n::I18nKey::LuaPermissionsUndeclared);
}

// Resolve a PermResult to a final allow/deny decision, prompting on Ask.
// `target` is used for the ask prompt and cache key.
static bool permit(PermResult r, PermCategory cat, const std::string& target) {
    switch (r) {
        case PermResult::Allow: return true;
        case PermResult::Deny:  return false;
        case PermResult::Ask:   return resolve_ask(cat, target);
    }
    return false;
}

static int ezmk_file_exists(lua_State* lua_state) {
    check_arg_count(lua_state, 1);
    const char* path = luaL_checkstring(lua_state, 1);
    fs::path resolved = resolve_path(path);

    // 1.4.2 F-18: an existence probe must honour the same read policy as
    // file_read — a denied path answers false even when it exists. No ask is
    // popped for probes: a target that is neither allowed nor denied (Ask)
    // keeps the raw existence answer; content access is still gated at
    // file_read.
    if (g_in_script_context && g_current_perms) {
        fs::path abs(norm_path(resolved));
        if (check_read_permission(abs, g_current_perms, g_project_root,
                                  g_current_script_pkg_root) == PermResult::Deny) {
            lua_pushboolean(lua_state, 0);
            return 1;
        }
    }

    lua_pushboolean(lua_state, ezmk::common::file_exists(resolved) ? 1 : 0);
    return 1;
}

static int ezmk_file_read(lua_State* lua_state) {
    check_arg_count(lua_state, 1);
    const char* path = luaL_checkstring(lua_state, 1);
    auto resolved = resolve_path(path);

    // 0.2.5+ permission check.
    if (g_in_script_context) {
        if (!g_current_perms) {
            warn_perms_undeclared();
        } else {
            // 1.2.0-dev.11: symlink-aware normalization (weakly_canonical via
            // norm_path) — a link must not bypass the permission match.
            fs::path abs(norm_path(resolved));
            PermResult r = check_read_permission(abs, g_current_perms,
                                                 g_project_root,
                                                 g_current_script_pkg_root);
            if (!permit(r, PermCategory::Read, abs.generic_string())) {
                lua_pushnil(lua_state);
                lua_pushstring(lua_state, (std::string("permission denied: read access to ") +
                                   abs.generic_string()).c_str());
                return 2;
            }
        }
    }

    if (!ezmk::common::file_exists(resolved)) {
        lua_pushnil(lua_state);
        lua_pushstring(lua_state, "file not found");
        return 2;
    }
    std::string content = ezmk::common::file_read(resolved);
    // 1.4.11 Q4-21: pushlstring preserves embedded NUL bytes; pushstring
    // truncates at the first NUL.
    lua_pushlstring(lua_state, content.data(), content.size());
    return 1;
}

static int ezmk_file_write(lua_State* lua_state) {
    check_arg_count(lua_state, 2);
    const char* path    = luaL_checkstring(lua_state, 1);
    size_t content_len  = 0;
    // 1.5.0-pre.1 (D-04): preserve embedded NUL bytes (file_read already does).
    const char* content = luaL_checklstring(lua_state, 2, &content_len);

    fs::path resolved = resolve_path(path);

    // Security: reject writes outside the project root.
    // 1.1.2 S3: 用 norm_path()（lexically_normal）+ path_within()（目录边界检查）
    // 替代裸字符串前缀比较——前缀比较允许 `../` 逃逸（<root>/../evil 以 <root>
    // 开头）与 <root>X 边界误判。权限层（下方 g_current_perms 分支）已用同样的
    // norm_path + check_write_permission；此处是最后一个不依赖权限模型的硬限制。
    std::string abs_dest  = norm_path(resolved);
    std::string abs_root  = norm_path(g_project_root);
    std::string abs_temp  = norm_path(g_project_root / ".ezmk/temp");
    std::string abs_cache = norm_path(g_project_root / ".ezmk/cache");

    bool inside_project = path_within(abs_dest, abs_root);
    bool inside_temp    = path_within(abs_dest, abs_temp);
    bool inside_cache   = path_within(abs_dest, abs_cache);

    if (!inside_project && !inside_temp && !inside_cache) {
        lua_pushboolean(lua_state, 0);
        lua_pushstring(lua_state, "access denied: write outside project root");
        return 2;
    }

    // 0.2.5+ permission check (after the hard "outside project root" limit).
    if (g_in_script_context) {
        if (!g_current_perms) {
            warn_perms_undeclared();
        } else {
            // 1.2.0-dev.11: symlink-aware normalization (weakly_canonical).
            fs::path abs(norm_path(resolved));
            PermResult r = check_write_permission(abs, g_current_perms, g_project_root);
            if (!permit(r, PermCategory::Write, abs.generic_string())) {
                lua_pushboolean(lua_state, 0);
                lua_pushstring(lua_state, (std::string("permission denied: write access to ") +
                                   abs.generic_string()).c_str());
                return 2;
            }
        }
    }

    // Ensure parent directory exists
    ezmk::common::create_directories(resolved.parent_path());

    bool ok = ezmk::common::file_write(resolved,
                               std::string_view(content, content_len));
    lua_pushboolean(lua_state, ok ? 1 : 0);
    if (!ok) lua_pushstring(lua_state, "write failed");
    else     lua_pushnil(lua_state);
    return 2;
}

// ===================================================================
// 3.4 Process execution
// ===================================================================

static int ezmk_run(lua_State* lua_state) {
    check_arg_count(lua_state, 1);
    const char* cmd = luaL_checkstring(lua_state, 1);

    // 0.2.5+ permission check.
    if (g_in_script_context) {
        if (!g_current_perms) {
            warn_perms_undeclared();
        } else {
            std::string tok = first_token(cmd);
            PermResult r = check_run_permission(cmd, g_current_perms);
            // 1.5.0: prompt/cache on the FULL command. The permission check is
            // per-segment, but the ask cache was keyed by the first token, so
            // "always allow" for `git status` also covered
            // `git ...; curl http://x | sh`.
            if (!permit(r, PermCategory::Run, std::string(cmd))) {
                lua_createtable(lua_state, 0, 3);
                lua_pushinteger(lua_state, -1);
                lua_setfield(lua_state, -2, "exit_code");
                lua_pushstring(lua_state, "");
                lua_setfield(lua_state, -2, "stdout");
                lua_pushstring(lua_state, (std::string("permission denied: '") + tok + "'").c_str());
                lua_setfield(lua_state, -2, "stderr");
                return 1;
            }
        }
    }

    // 1.4.2 F-19: subprocesses are bounded by a default timeout so a hung
    // child (or a script that keeps spawning work) cannot hang ezmk forever.
    // 1.5.0-dev.12 (A-01): the timeout can never exceed the script's remaining
    // wall-clock budget.
    const int timeout = script_remaining_seconds(RUN_COMMAND_TIMEOUT_SEC);
    if (timeout <= 0) {
        lua_createtable(lua_state, 0, 3);
        lua_pushinteger(lua_state, -1);
        lua_setfield(lua_state, -2, "exit_code");
        lua_pushstring(lua_state, "");
        lua_setfield(lua_state, -2, "stdout");
        lua_pushstring(lua_state, "script wall-clock budget exhausted");
        lua_setfield(lua_state, -2, "stderr");
        return 1;
    }
    auto res = ezmk::common::run_command(cmd, timeout);

    lua_createtable(lua_state, 0, 3);
    lua_pushinteger(lua_state, res.exit_code);
    lua_setfield(lua_state, -2, "exit_code");
    lua_pushlstring(lua_state, res.out.data(), res.out.size());
    lua_setfield(lua_state, -2, "stdout");
    lua_pushlstring(lua_state, res.err.data(), res.err.size());
    lua_setfield(lua_state, -2, "stderr");
    return 1;
}

static int ezmk_run_capture(lua_State* lua_state) {
    check_arg_count(lua_state, 1);
    const char* cmd = luaL_checkstring(lua_state, 1);

    // 0.2.5+ permission check.
    if (g_in_script_context) {
        if (!g_current_perms) {
            warn_perms_undeclared();
        } else {
            std::string tok = first_token(cmd);
            PermResult r = check_run_permission(cmd, g_current_perms);
            // 1.5.0: prompt/cache on the FULL command. The permission check is
            // per-segment, but the ask cache was keyed by the first token, so
            // "always allow" for `git status` also covered
            // `git ...; curl http://x | sh`.
            if (!permit(r, PermCategory::Run, std::string(cmd))) {
                luaL_error(lua_state, "permission denied: '%s'", tok.c_str());
            }
        }
    }

    // 1.4.2 F-19: bounded like ezmk.run — see above.
    // 1.5.0-dev.12 (A-01/A-02): use the remaining script budget, and prepare
    // the error message BEFORE raising it. luaL_error/lua_error is a longjmp —
    // any C++ object still alive (here: the captured stdout/stderr strings,
    // potentially large) would skip its destructor.
    const int timeout = script_remaining_seconds(RUN_COMMAND_TIMEOUT_SEC);
    if (timeout <= 0) {
        lua_pushliteral(lua_state, "script wall-clock budget exhausted");
        return lua_error(lua_state);
    }
    auto res = ezmk::common::run_command(cmd, timeout);
    if (res.exit_code != 0) {
        lua_pushfstring(lua_state, "command failed (exit %d): %s", res.exit_code,
                        res.err.c_str());
        std::string().swap(res.out);
        std::string().swap(res.err);
        return lua_error(lua_state);
    }
    lua_pushlstring(lua_state, res.out.data(), res.out.size());
    return 1;
}

// ===================================================================
// 3.5 Logging
// ===================================================================

static int ezmk_info(lua_State* lua_state) {
    check_arg_count(lua_state, 1);
    const char* msg = luaL_checkstring(lua_state, 1);
    ezmk::common::info(msg);
    return 0;
}

static int ezmk_warn(lua_State* lua_state) {
    check_arg_count(lua_state, 1);
    const char* msg = luaL_checkstring(lua_state, 1);
    ezmk::common::warn(msg);
    return 0;
}

static int ezmk_error(lua_State* lua_state) {
    check_arg_count(lua_state, 1);
    const char* msg = luaL_checkstring(lua_state, 1);
    ezmk::common::error(msg);
    return 0;
}

// ===================================================================
// 3.6 Path tools
// ===================================================================

static int ezmk_pkg_dir(lua_State* lua_state) {
    check_arg_count(lua_state, 0);
    // Return the root directory of the package that contains the currently
    // executing Lua script. Falls back to the project .ezmk/pkg root when
    // no script context is active (e.g. API used outside of utils script).
    if (!g_current_script_pkg_root.empty()) {
        lua_pushstring(lua_state, g_current_script_pkg_root.generic_string().c_str());
    } else {
        lua_pushstring(lua_state, (g_project_root / ".ezmk/pkg").generic_string().c_str());
    }
    return 1;
}

static int ezmk_temp_dir(lua_State* lua_state) {
    check_arg_count(lua_state, 0);
    lua_pushstring(lua_state, (g_project_root / ".ezmk/temp").generic_string().c_str());
    return 1;
}

static int ezmk_cache_dir(lua_State* lua_state) {
    check_arg_count(lua_state, 0);
    lua_pushstring(lua_state, (g_project_root / ".ezmk/cache").generic_string().c_str());
    return 1;
}

// ===================================================================
// 3.7 JSON (reuses nlohmann/json.hpp)
// ===================================================================

// Recursive helper: push a Lua value from a nlohmann::json object.
// 1.5.0-dev.12 (A-02): returns false on the depth cap instead of calling
// luaL_error — the caller still owns the parsed json tree, and a longjmp here
// would skip its destructor (and leave partially built Lua tables behind).
static bool json_to_lua(lua_State* lua_state, const nlohmann::json& j, int depth = 0) {
    // 1.4.11 Q4-22: symmetric with lua_to_json's kJsonMaxDepth cap — without it
    // a deeply nested JSON document overflows the C++ stack during conversion.
    if (depth > JSON_MAX_DEPTH) {
        return false;
    }
    switch (j.type()) {
    case nlohmann::json::value_t::null:
        lua_pushnil(lua_state);
        break;
    case nlohmann::json::value_t::boolean:
        lua_pushboolean(lua_state, j.get<bool>() ? 1 : 0);
        break;
    case nlohmann::json::value_t::number_integer:
    case nlohmann::json::value_t::number_unsigned:
        lua_pushinteger(lua_state, j.get<lua_Integer>());
        break;
    case nlohmann::json::value_t::number_float:
        lua_pushnumber(lua_state, j.get<lua_Number>());
        break;
    case nlohmann::json::value_t::string: {
        std::string sv = j.get<std::string>();
        lua_pushlstring(lua_state, sv.data(), sv.size());
        break;
    }
    case nlohmann::json::value_t::array: {
        lua_createtable(lua_state, (int)j.size(), 0);
        int idx = 1;
        for (auto& el : j) {
            if (!json_to_lua(lua_state, el, depth + 1)) return false;
            lua_rawseti(lua_state, -2, idx++);
        }
        break;
    }
    case nlohmann::json::value_t::object: {
        lua_createtable(lua_state, 0, (int)j.size());
        for (auto& [k, v] : j.items()) {
            lua_pushlstring(lua_state, k.data(), k.size());
            if (!json_to_lua(lua_state, v, depth + 1)) return false;
            lua_settable(lua_state, -3);
        }
        break;
    }
    default:
        lua_pushnil(lua_state);
        break;
    }
    return true;
}

// Recursive helper: convert a Lua value at the given stack index to nlohmann::json
// NOTE: uses lua_absindex so the index stays valid across stack pushes/pops.
// seen 记录当前引用链上已展开的表（lua_topointer 指针）；真循环（自引用）抛错，
// 共享引用（同一子表挂在多个 key 下）靠 return 前的 erase 放行，允许重复序列化。
static nlohmann::json lua_to_json(lua_State* lua_state, int idx, std::set<const void*>& seen,
                                  int depth) {
    idx = lua_absindex(lua_state, idx);  // stabilize against stack changes
    int t = lua_type(lua_state, idx);
    switch (t) {
    case LUA_TNIL:
        return nullptr;
    case LUA_TBOOLEAN:
        return (bool)lua_toboolean(lua_state, idx);
    case LUA_TNUMBER:
        if (lua_isinteger(lua_state, idx))
            return lua_tointeger(lua_state, idx);
        else
            return lua_tonumber(lua_state, idx);
    case LUA_TSTRING: {
        size_t len = 0;
        const char* s = lua_tolstring(lua_state, idx, &len);
        return std::string(s ? s : "", len);
    }
    case LUA_TTABLE: {
        // 1.4.2 F-19: nesting cap — an acyclic but arbitrarily deep chain of
        // tables would otherwise recurse until the C stack blows up (the seen
        // set only catches cycles). Error out past the cap instead.
        if (depth > JSON_MAX_DEPTH) {
            throw std::runtime_error("json encode: table nesting exceeds depth limit (" +
                                     std::to_string(JSON_MAX_DEPTH) + ")");
        }
        // 1.4.0-pre.1: 循环表检测 —— 同一张表沿引用链再次出现（t[1]=t、t.self=t）
        // 即自引用，直接抛错，避免无限递归打崩 C 栈。共享引用靠下方各 return 前
        // 的 seen.erase(ptr) 放行：兄弟分支重新 insert，允许重复序列化。
        const void* ptr = lua_topointer(lua_state, idx);
        if (!seen.insert(ptr).second)
            throw std::runtime_error("circular reference in table");
        // Determine if this is an array or object.
        // Array = all keys are consecutive integers 1..N with no gaps.
        // Object = everything else (including empty table and mixed keys).
        bool is_array_candidate = true;
        lua_Integer max_int_key = 0;
        lua_Integer int_key_count = 0;
        bool has_any = false;

        lua_pushnil(lua_state);
        while (lua_next(lua_state, idx) != 0) {
            has_any = true;
            if (lua_type(lua_state, -2) == LUA_TNUMBER && lua_isinteger(lua_state, -2)) {
                lua_Integer k = lua_tointeger(lua_state, -2);
                if (k >= 1) {
                    if (k > max_int_key) max_int_key = k;
                    ++int_key_count;
                } else {
                    is_array_candidate = false;
                }
            } else {
                is_array_candidate = false;
            }
            lua_pop(lua_state, 1);
        }

        if (!has_any) {
            seen.erase(ptr);  // 空表也须放行：同一空表共享到多个 key 时不是循环
            return nlohmann::json::object(); // empty → {}
        }

        if (is_array_candidate && int_key_count == max_int_key) {
            // Consecutive 1..N integer keys → JSON array
            nlohmann::json arr = nlohmann::json::array();
            for (lua_Integer i = 1; i <= max_int_key; ++i) {
                lua_rawgeti(lua_state, idx, (int)i);
                arr.push_back(lua_to_json(lua_state, -1, seen, depth + 1));
                lua_pop(lua_state, 1);
            }
            seen.erase(ptr);
            return arr;
        } else {
            // Everything else → JSON object
            nlohmann::json obj = nlohmann::json::object();
            lua_pushnil(lua_state);
            while (lua_next(lua_state, idx) != 0) {
                std::string key;
                if (lua_type(lua_state, -2) == LUA_TSTRING) {
                    size_t klen = 0;
                    const char* ks = lua_tolstring(lua_state, -2, &klen);
                    key.assign(ks ? ks : "", klen);
                } else if (lua_type(lua_state, -2) == LUA_TNUMBER && lua_isinteger(lua_state, -2)) {
                    key = std::to_string(lua_tointeger(lua_state, -2));
                } else {
                    lua_pop(lua_state, 1);
                    continue;
                }
                obj[key] = lua_to_json(lua_state, -1, seen, depth + 1);
                lua_pop(lua_state, 1);
            }
            seen.erase(ptr);
            return obj;
        }
    }
    default:
        return nullptr;
    }
}

static int ezmk_json_encode(lua_State* lua_state) {
    check_arg_count(lua_state, 1);
    luaL_checktype(lua_state, 1, LUA_TTABLE);

    // 1.5.0-dev.12 (A-02): collect the error, leave the catch scope (the
    // exception and the JSON tree are destroyed), then raise. Raising from
    // inside catch is also avoided because longjmp out of a handler is not
    // portable across exception ABIs.
    std::string err;
    std::string encoded;
    try {
        std::set<const void*> seen;  // 1.4.0-pre.1: 循环表检测（入口建一次，贯穿递归）
        nlohmann::json j = lua_to_json(lua_state, 1, seen, 0);
        encoded = j.dump();
    } catch (const std::exception& e) {
        err = e.what();
    }
    if (!err.empty()) {
        lua_pushfstring(lua_state, "json encode error: %s", err.c_str());
        std::string().swap(err);
        std::string().swap(encoded);
        return lua_error(lua_state);
    }
    lua_pushlstring(lua_state, encoded.data(), encoded.size());
    return 1;
}

static int ezmk_json_decode(lua_State* lua_state) {
    check_arg_count(lua_state, 1);
    const char* s = luaL_checkstring(lua_state, 1);

    bool ok = false;
    std::string err;
    try {
        // 1.5.0-dev.12 (A-02): keep the json tree in an inner scope so it is
        // destroyed before the error is raised below.
        {
            nlohmann::json j = nlohmann::json::parse(s);
            ok = json_to_lua(lua_state, j);
        }
    } catch (const std::exception& e) {
        err = e.what();
    }
    if (!err.empty()) {
        lua_pushfstring(lua_state, "json decode error: %s", err.c_str());
        std::string().swap(err);
        return lua_error(lua_state);
    }
    if (!ok) {
        lua_pushfstring(lua_state, "json decode: nesting exceeds depth limit (%d)",
                        JSON_MAX_DEPTH);
        return lua_error(lua_state);
    }
    return 1;
}

// ===================================================================
// API registration table
// ===================================================================

// NOTE (1.5.0-dev.12, A-02): a global try/catch thunk around every API
// function looks attractive but is NOT usable here: on MinGW, longjmp out of
// a C++ catch (luaL_error / lua_error) unwinds through the thunk and is
// delivered as a forced-unwind exception to its catch(...), turning every Lua
// argument/nesting error into a useless "internal error". Lua errors are
// therefore raised directly; functions that can throw catch the C++ exception
// first, destroy their C++ objects, and only then call lua_error.
static const luaL_Reg EZMK_LUA_API[] = {
    // 3.1 Project info
    {"project_root",   ezmk_project_root},
    {"project_name",   ezmk_project_name},
    {"project_type",   ezmk_project_type},
    {"project_config", ezmk_project_config},
    {"build_dir",      ezmk_build_dir},

    // 3.2 Compile options
    {"compile_flags",  ezmk_compile_flags},
    {"include_dirs",   ezmk_include_dirs},
    {"link_flags",     ezmk_link_flags},
    {"link_dirs",      ezmk_link_dirs},

    // 3.3 Filesystem
    {"list_sources",   ezmk_list_sources},
    {"file_exists",    ezmk_file_exists},
    {"file_read",      ezmk_file_read},
    {"file_write",     ezmk_file_write},

    // 3.4 Process execution
    {"run",            ezmk_run},
    {"run_capture",    ezmk_run_capture},

    // 3.5 Logging
    {"info",           ezmk_info},
    {"warn",           ezmk_warn},
    {"error",          ezmk_error},

    // 3.6 Path tools
    {"pkg_dir",        ezmk_pkg_dir},
    {"temp_dir",       ezmk_temp_dir},
    {"cache_dir",      ezmk_cache_dir},

    // 3.7 JSON
    {"json_encode",    ezmk_json_encode},
    {"json_decode",    ezmk_json_decode},

    {nullptr, nullptr}
};

// ===================================================================
// register_api — called once after luaL_newstate()
// ===================================================================

void register_api(lua_State* lua_state, const fs::path& project_root) {
    g_project_root = fs::absolute(project_root);

    // Create the global "ezmk" table
    lua_newtable(lua_state);
    luaL_setfuncs(lua_state, EZMK_LUA_API, 0);

    // 0.9.4+: expose API version for script compatibility checks
    lua_pushinteger(lua_state, EZMK_LUA_API_VERSION);
    lua_setfield(lua_state, -2, "api_version");

    lua_setglobal(lua_state, "ezmk");

    // Invalidate cached config so next access re-reads
    g_cached_config.reset();
    g_config_loaded = false;
}

void open_io_os_libs(lua_State* lua_state) {
    if (!lua_state) return;
    // io/os were removed from linit.c for the sandbox. The unrestricted
    // standalone runtime (ezmk-lua) re-opens them into the global table so its
    // environment is a strict superset of the sandbox.
    luaL_requiref(lua_state, LUA_IOLIBNAME, luaopen_io, 1);
    lua_pop(lua_state, 1);
    luaL_requiref(lua_state, LUA_OSLIBNAME, luaopen_os, 1);
    lua_pop(lua_state, 1);
}

// ===================================================================
// Script execution (with sandbox)
// ===================================================================

// Build a restricted globals table: copy every key of _G except the escape
// vectors (file-loading + introspection functions). It is used as the __index
// target for script sandboxes so lookups fall through to it while writes land
// in the sandbox itself. All stack indices are RELATIVE — callers may have
// residue on the stack. On return the restricted table is on top of the stack.
static void push_restricted_globals(lua_State* lua_state) {
    lua_newtable(lua_state);                        // [restricted]
    lua_getglobal(lua_state, "_G");                 // [restricted][_G]
    lua_pushnil(lua_state);                         // first key
    while (lua_next(lua_state, -2) != 0) {
        // stack: [restricted][_G][key][value]
        lua_pushvalue(lua_state, -2);               // key copy
        const char* key = lua_tostring(lua_state, -1);
        bool blocked = key && (strcmp(key, "dofile") == 0 ||
                               strcmp(key, "loadfile") == 0 ||
                               strcmp(key, "load") == 0 ||
                               strcmp(key, "require") == 0 ||
                               strcmp(key, "debug") == 0 ||
                               strcmp(key, "package") == 0 ||
                               strcmp(key, "collectgarbage") == 0 ||
                               // 1.5.0-pre.1 (D-01): a coroutine gets its own
                               // instruction-count reset; scripts could create
                               // unbounded coroutines to escape the budget.
                               strcmp(key, "coroutine") == 0 ||
                               strcmp(key, "_G") == 0 ||
                               // 1.2.0-dev.11: defense in depth — io/os are
                               // compile-time removed from linit.c, but if any
                               // in-process path re-adds them (e.g. the shared
                               // test state), the restricted copy must not
                               // carry them into sandboxes.
                               strcmp(key, "io") == 0 ||
                               strcmp(key, "os") == 0);
        lua_pop(lua_state, 1);                      // pop key copy
        if (!blocked) {
            lua_pushvalue(lua_state, -2);           // key
            lua_pushvalue(lua_state, -2);           // value
            lua_rawset(lua_state, -6);              // restricted[key] = value
        }
        lua_pop(lua_state, 1);                      // pop value
    }
    lua_pop(lua_state, 1);                          // pop _G
}

int run_script(lua_State* lua_state, const fs::path& script_path,
               const std::vector<std::string>& args) {
    if (!lua_state) return 1;

    // Derive package root from script path.
    // Script path: <pkg_root>/utils/<name>.lua  →  pkg root = parent of utils/
    g_current_script_pkg_root.clear();
    {
        auto parent = script_path.parent_path();
        if (parent.filename() == "utils") {
            g_current_script_pkg_root = parent.parent_path();
        }
    }

    // 0.2.5+ — load the package's declared permissions (if any) and enter
    // script context so controlled APIs enforce them.
    g_current_perms.reset();
    g_in_script_context = true;
    if (!g_current_script_pkg_root.empty()) {
        auto pkg_toml = g_current_script_pkg_root / "ezmk.toml";
        if (ezmk::common::file_exists(pkg_toml)) {
            try {
                auto pkg_cfg = config::parse_config(pkg_toml);
                g_current_perms = pkg_cfg.utils.permissions;
            } catch (...) {
                // Unparseable package config → leave perms nullopt (legacy path).
            }
        }
    }
    struct ScriptContextGuard {
        ~ScriptContextGuard() { g_in_script_context = false; g_current_perms.reset(); }
    } script_ctx_guard;

    // Ensure ezmk API is registered with the CURRENT located project root.
    // 1.4.2 F-18: align with run_lua_script_with_ctx — the old "ezmk is nil"
    // guard was dead code (init() registers at process start, so `ezmk` is
    // never nil), which kept g_project_root pinned to the process CWD when a
    // utils script ran from a project subdirectory. Re-register whenever the
    // located project root differs. Outside any project (global utils) the
    // located root falls back to the CWD, so nothing changes there.
    auto located = ezmk::common::locate_project_root(fs::current_path());
    fs::path abs_root = fs::absolute(located ? *located : fs::current_path());
    lua_getglobal(lua_state, "ezmk");
    bool needs_reg = lua_isnil(lua_state, -1) || g_project_root != abs_root;
    lua_pop(lua_state, 1);
    if (needs_reg) {
        register_api(lua_state, abs_root);
    }

    // ---- Build sandbox environment ----
    // Create a fresh sandbox table with _G as read-only fallback (via __index)

    // [1] sandbox env table
    lua_newtable(lua_state);

    // [2] sandbox metatable
    lua_newtable(lua_state);

    // 1.1.2 S4: __index 指向受限全局表，而非裸 _G。
    // 裸 _G 暴露 dofile/loadfile/load/require/debug/package 等文件加载与内省函数，
    // utils 脚本可读盘上任意文件、执行磁盘上 Lua，完全绕过 [utils.permissions]。
    // 受限表从 _G 拷贝除逃逸面外的全部键；沙箱读回退到它，写仍落在沙箱自身。
    push_restricted_globals(lua_state);                 // [restricted]
    lua_setfield(lua_state, -2, "__index");             // meta.__index = restricted; pop restricted

    // metatable.__newindex = function() error("read-only global") end
    // Actually, we want to allow writing to sandbox globals but not pollute _G.
    // So __newindex writes to sandbox itself (which is the default behavior).
    // No __newindex needed — writes go to sandbox, reads fall through to _G.

    lua_setmetatable(lua_state, -2);
    // Stack: sandbox

    // Make _G resolve to the sandbox itself, so `_G.dofile` cannot reach the real
    // global table (which still contains the escape vectors). Scripts keep using
    // `_G` as usual — lookups fall through sandbox → restricted globals.
    // NOTE: use RELATIVE indices (the stack may carry residue from a prior API
    // call); sandbox is now at -1.
    lua_pushvalue(lua_state, -1);
    lua_setfield(lua_state, -2, "_G");

    // Inject ezmk table into sandbox
    lua_getglobal(lua_state, "ezmk");
    lua_setfield(lua_state, -2, "ezmk");

    int sandbox_idx = lua_gettop(lua_state);

    // ---- Load the script file ----
    if (luaL_loadfile(lua_state, script_path.string().c_str())) {
        // Compile error
        std::string err = error_message(lua_state, -1);
        ezmk::common::error(ezmk::common::i18n::I18nKey::LuaError, {{"msg", err}});
        lua_pop(lua_state, 2); // pop error + sandbox
        return 1;
    }

    // Set the chunk's _ENV upvalue to the sandbox
    // Lua 5.4: the first upvalue of a loaded chunk is _ENV
    lua_pushvalue(lua_state, sandbox_idx);
    if (lua_setupvalue(lua_state, -2, 1) == nullptr) {
        // Lua 5.1 or no _ENV upvalue — set globals instead
        // This shouldn't happen with Lua 5.4, but handle gracefully
        lua_pop(lua_state, 1); // pop the sandbox copy that failed
    }

    // ---- Execute the script chunk (define help/run functions) ----
    // 1.4.2 F-19: arm the instruction budget now — it covers the chunk AND the
    // help()/run() protected calls below; the guard disarms on every exit path.
    InstructionBudgetGuard budget_guard(lua_state);
    if (lua_pcall(lua_state, 0, 0, 0)) {
        // Runtime error in script body
        std::string err = error_message(lua_state, -1);
        ezmk::common::error(ezmk::common::i18n::I18nKey::LuaError, {{"msg", err}});
        lua_pop(lua_state, 2); // pop error + sandbox
        return 1;
    }

    // ---- Check for --help / -h in args ----
    bool show_help = false;
    for (auto& a : args) {
        if (a == "-h" || a == "--help") {
            show_help = true;
            break;
        }
    }

    if (show_help) {
        // Get help function from sandbox
        lua_getfield(lua_state, sandbox_idx, "help");
        if (lua_isfunction(lua_state, -1)) {
            if (lua_pcall(lua_state, 0, 1, 0) == 0) {
                // help() returns a string
                if (lua_isstring(lua_state, -1)) {
                    std::cout << lua_tostring(lua_state, -1) << std::endl;
                }
                lua_pop(lua_state, 1);
            } else {
                std::string err = error_message(lua_state, -1);
                ezmk::common::error(ezmk::common::i18n::I18nKey::LuaError, {{"msg", err}});
                lua_pop(lua_state, 2); // error + sandbox
                return 1;
            }
        } else {
            lua_pop(lua_state, 1); // nil or non-function
        }
        lua_pop(lua_state, 1); // sandbox
        return 0;
    }

    // ---- Call run(args) ----
    lua_getfield(lua_state, sandbox_idx, "run");
    if (!lua_isfunction(lua_state, -1)) {
        ezmk::common::error(ezmk::common::i18n::I18nKey::LuaError,
                    {{"msg", "script does not define a run() function"}});
        lua_pop(lua_state, 2); // nil + sandbox
        return 1;
    }

    // Build args table (Lua array, 1-indexed)
    lua_createtable(lua_state, (int)args.size(), 0);
    for (size_t i = 0; i < args.size(); ++i) {
        lua_pushstring(lua_state, args[i].c_str());
        lua_rawseti(lua_state, -2, (int)i + 1);
    }

    // Call run(args_table)
    if (lua_pcall(lua_state, 1, 1, 0)) {
        // Lua error in run()
        // After pcall failure: function + args are popped, error msg is pushed
        // Stack: [sandbox, error_msg]
        std::string err = error_message(lua_state, -1);
        ezmk::common::error(ezmk::common::i18n::I18nKey::LuaError, {{"msg", err}});
        lua_pop(lua_state, 2); // error_msg + sandbox
        return 1;
    }

    // Get return value (exit code)
    int exit_code = 0;
    if (lua_isinteger(lua_state, -1)) {
        exit_code = (int)lua_tointeger(lua_state, -1);
    } else if (lua_isnumber(lua_state, -1)) {
        exit_code = (int)lua_tonumber(lua_state, -1);
    }
    // non-number return → exit code 0

    lua_pop(lua_state, 2); // return value + sandbox
    return exit_code;
}

// ===================================================================
// Common sandbox execution framework (0.9.10)
//
// Eliminates ~70 lines of duplicated code between run_hook_script and
// run_install_hook_script. Handles the shared pipeline:
//   register_api → sandbox → load → chunk → run() lookup → ctx → run(ctx)
//
// Returns the exit code from run(), or 1 on error.
// ===================================================================

// Callback type: builds the ctx table on the Lua stack.
// The ctx table itself is at the top of the stack on entry.
using BuildCtxFn = std::function<void(lua_State* lua_state)>;

static int run_lua_script_with_ctx(lua_State* lua_state,
                                    const fs::path& script_path,
                                    const fs::path& api_project_root,
                                    BuildCtxFn build_ctx,
                                    bool enforce_utils_permissions = false) {
    if (!lua_state) return 1;

    // 0.9.10: stack position assertion — register_api must not leak/pop
    int top_before = lua_gettop(lua_state);

    // 1.2.0-dev.11: install hooks (package code) enter the same script context
    // as utils scripts — load the package's [utils.permissions] so
    // ezmk.file_read / file_write / run are gated instead of silently
    // unrestricted. Build hooks (the project's own code) keep the legacy
    // behavior — they run with the user's own authority. Restored on all exit
    // paths via RAII.
    struct HookCtxGuard {
        bool active = false;
        ~HookCtxGuard() {
            if (active) { g_in_script_context = false; g_current_perms.reset(); }
        }
    } hook_ctx_guard;
    if (enforce_utils_permissions) {
        g_current_perms.reset();
        g_in_script_context = true;
        hook_ctx_guard.active = true;
        if (!g_current_script_pkg_root.empty()) {
            auto pkg_toml = g_current_script_pkg_root / "ezmk.toml";
            if (ezmk::common::file_exists(pkg_toml)) {
                try {
                    auto pkg_cfg = config::parse_config(pkg_toml);
                    g_current_perms = pkg_cfg.utils.permissions;
                } catch (...) {
                    // Unparseable package config → leave perms nullopt (legacy path).
                }
            }
        }
    }

    // Ensure ezmk API is registered with the CURRENT project root.
    // 1.4.0-dev.5: the old existence-only guard was dead code — init() registers
    // the API at process start with fs::current_path(), so `ezmk` was never nil
    // and hooks running from a located root (build.cpp:495, pkg.cpp:374) kept
    // g_project_root pinned to the CWD. Re-register whenever the root differs
    // (register_api also invalidates the config cache, so a hook after a config
    // change re-reads ezmk.toml correctly).
    fs::path abs_root = fs::absolute(api_project_root);
    lua_getglobal(lua_state, "ezmk");
    bool needs_reg = lua_isnil(lua_state, -1) || g_project_root != abs_root;
    lua_pop(lua_state, 1);
    if (needs_reg) {
        register_api(lua_state, api_project_root);
    }

    assert(lua_gettop(lua_state) == top_before && "register_api must not change stack size");

    // Build sandbox environment
    lua_newtable(lua_state);                          // sandbox
    lua_newtable(lua_state);                          // sandbox mt
    // 1.1.3 S1a: __index 指向受限全局表（与 run_script 一致），而非裸 _G。
    // 裸 _G 暴露 dofile/loadfile/load/require/debug/package 等文件加载与内省函数，
    // 构建/安装钩子脚本可借此读盘上任意文件或执行磁盘上 Lua。
    push_restricted_globals(lua_state);               // restricted
    lua_setfield(lua_state, -2, "__index");           // meta.__index = restricted; pop restricted
    lua_setmetatable(lua_state, -2);
    int sandbox_idx = lua_gettop(lua_state);

    // _G resolves to the sandbox itself so `_G.dofile` cannot reach the real
    // global table (which still contains the escape vectors).
    lua_pushvalue(lua_state, sandbox_idx);
    lua_setfield(lua_state, sandbox_idx, "_G");

    // Inject ezmk table into sandbox
    lua_getglobal(lua_state, "ezmk");
    lua_setfield(lua_state, sandbox_idx, "ezmk");

    // Load the script file
    if (luaL_loadfile(lua_state, script_path.string().c_str())) {
        std::string err = error_message(lua_state, -1);
        ezmk::common::error(ezmk::common::i18n::I18nKey::LuaError, {{"msg", err}});
        lua_pop(lua_state, 2); // error + sandbox
        return 1;
    }

    // Set _ENV upvalue to sandbox
    lua_pushvalue(lua_state, sandbox_idx);
    // 1.4.11 Q4-24: on failure lua_setupvalue leaves the pushed value on the
    // stack — pop it so later relative indices stay balanced.
    if (lua_setupvalue(lua_state, -2, 1) == nullptr) {
        lua_pop(lua_state, 1);
    }

    // Execute the script chunk (define run function)
    // 1.4.2 F-19: arm the instruction budget — covers the chunk and run(ctx);
    // the guard disarms on every exit path.
    InstructionBudgetGuard budget_guard(lua_state);
    if (lua_pcall(lua_state, 0, 0, 0)) {
        std::string err = error_message(lua_state, -1);
        ezmk::common::error(ezmk::common::i18n::I18nKey::LuaError, {{"msg", err}});
        lua_pop(lua_state, 2); // error + sandbox
        return 1;
    }

    // Get run function from sandbox
    lua_getfield(lua_state, sandbox_idx, "run");
    if (!lua_isfunction(lua_state, -1)) {
        ezmk::common::error(ezmk::common::i18n::I18nKey::LuaError,
                    {{"msg", "script does not define a run() function"}});
        lua_pop(lua_state, 2); // nil + sandbox
        return 1;
    }

    // Build ctx table (via callback)
    build_ctx(lua_state);
    // Stack: sandbox, run_func, ctx_table

    // Call run(ctx)
    if (lua_pcall(lua_state, 1, 1, 0)) {
        std::string err = error_message(lua_state, -1);
        ezmk::common::error(ezmk::common::i18n::I18nKey::LuaError, {{"msg", err}});
        lua_pop(lua_state, 2); // error + sandbox
        return 1;
    }

    // Extract exit code
    int exit_code = 0;
    if (lua_isinteger(lua_state, -1)) {
        exit_code = (int)lua_tointeger(lua_state, -1);
    } else if (lua_isnumber(lua_state, -1)) {
        exit_code = (int)lua_tonumber(lua_state, -1);
    }

    lua_pop(lua_state, 2); // return value + sandbox
    return exit_code;
}

// 0.2.3+
int run_hook_script(lua_State* lua_state, const fs::path& script_path,
                    const fs::path& output,
                    const fs::path& project_root,
                    const std::string& profile) {
    // Set current script package root for ezmk API context
    g_current_script_pkg_root.clear();
    {
        auto parent = script_path.parent_path();
        if (parent.filename() == "utils") {
            g_current_script_pkg_root = parent.parent_path();
        }
    }

    // 1.4.2: the lambda parameter is `Lctx` — naming it `L` shadowed the
    // enclosing lua_State* parameter (both are the same state, but -Wshadow
    // made the indirection easy to misread).
    return run_lua_script_with_ctx(lua_state, script_path, project_root, [&](lua_State* lua_ctx) {
        lua_createtable(lua_ctx, 0, 3);
        lua_pushstring(lua_ctx, output.string().c_str());
        lua_setfield(lua_ctx, -2, "output");
        lua_pushstring(lua_ctx, project_root.string().c_str());
        lua_setfield(lua_ctx, -2, "project_root");
        lua_pushstring(lua_ctx, profile.c_str());
        lua_setfield(lua_ctx, -2, "profile");
    });  // build hooks: project's own code — legacy (unrestricted) model
}

// 0.9.9
int run_install_hook_script(lua_State* lua_state, const fs::path& script_path,
                             const std::string& pkg_name,
                             const fs::path& pkg_root,
                             const fs::path& install_path,
                             const std::string& scope) {
    // Set current script package root for ezmk API context
    g_current_script_pkg_root = pkg_root;

    // Read pkg_version and pkg_type from ezmk.toml (captured by value for
    // the lambda, since they must outlive the function scope)
    std::string pkg_version;
    std::string pkg_type;
    auto pkg_toml = pkg_root / "ezmk.toml";
    if (ezmk::common::file_exists(pkg_toml)) {
        try {
            auto cfg = config::parse_config(pkg_toml);
            pkg_version = cfg.project.version;
            pkg_type = cfg.project.type;
        } catch (...) {
            // Non-fatal: fields will be empty strings
        }
    }

    // 1.4.2: `Lctx` — see the note in run_build_hook_script.
    return run_lua_script_with_ctx(lua_state, script_path, pkg_root, [&](lua_State* lua_ctx) {
        lua_createtable(lua_ctx, 0, 6);
        lua_pushstring(lua_ctx, pkg_name.c_str());
        lua_setfield(lua_ctx, -2, "pkg_name");
        lua_pushstring(lua_ctx, pkg_root.string().c_str());
        lua_setfield(lua_ctx, -2, "pkg_root");
        lua_pushstring(lua_ctx, install_path.string().c_str());
        lua_setfield(lua_ctx, -2, "install_path");
        lua_pushstring(lua_ctx, scope.c_str());
        lua_setfield(lua_ctx, -2, "scope");
        lua_pushstring(lua_ctx, pkg_version.c_str());
        lua_setfield(lua_ctx, -2, "pkg_version");
        lua_pushstring(lua_ctx, pkg_type.c_str());
        lua_setfield(lua_ctx, -2, "pkg_type");
    },
    /*enforce_utils_permissions=*/true);  // install hooks: package code, gated like utils scripts
}

// ===================================================================
// 1.2.0-dev.8: unrestricted standalone runtime (`ezmk-lua`)
//
// Same register_api + run(ctx) pipeline as the sandboxed hooks, but executes
// in the FULL global environment: no sandbox table, no restricted globals,
// no [utils.permissions]. It is a strict superset of the sandbox — any hook
// written against the sandboxed ezmk.* subset runs identically here, while
// scripts may additionally use os/io/dofile/etc. Documented contract: export
// hooks should stick to the ezmk.* subset so behavior matches `ezmk build`.
//
// This is a developer tool OUTSIDE the trust boundary — it never runs package
// install hooks or utils scripts (those stay on the sandboxed runtime).
// ===================================================================

int run_script_unrestricted(lua_State* lua_state, const fs::path& script_path,
                            const std::string& project_root,
                            const std::string& profile,
                            const std::string& output) {
    if (!lua_state) return 1;

    // Same pkg-root derivation as run_hook_script so ezmk.pkg_dir resolves for
    // scripts living under <pkg>/utils/.
    g_current_script_pkg_root.clear();
    {
        auto parent = script_path.parent_path();
        if (parent.filename() == "utils") {
            g_current_script_pkg_root = parent.parent_path();
        }
    }

    // Ensure the ezmk API is registered against the injected project root.
    // register_api() sets g_project_root and invalidates the config cache, so
    // config-reading ezmk.* functions resolve ezmk.toml from --project-root
    // (no --project-root → current dir; get_config() degrades to nil/empty
    // when no ezmk.toml is present). Idempotent — safe after ezmk::lua_rt::init().
    register_api(lua_state, project_root.empty() ? fs::current_path() : fs::path(project_root));

    // Re-open io/os (removed by the sandbox linit.c) so the unrestricted
    // environment is a superset of the sandbox: os.execute/io available.
    open_io_os_libs(lua_state);

    // NO sandbox: load the script with the default global environment (which
    // already carries the full stdlib + the ezmk table from register_api).
    if (luaL_loadfile(lua_state, script_path.string().c_str())) {
        std::string err = error_message(lua_state, -1);
        ezmk::common::error(ezmk::common::i18n::I18nKey::LuaError, {{"msg", err}});
        lua_pop(lua_state, 1);
        return 1;
    }

    // Execute the chunk (defines run() in the global env).
    if (lua_pcall(lua_state, 0, 0, 0)) {
        std::string err = error_message(lua_state, -1);
        ezmk::common::error(ezmk::common::i18n::I18nKey::LuaError, {{"msg", err}});
        lua_pop(lua_state, 1);
        return 1;
    }

    // Get run() from globals.
    lua_getglobal(lua_state, "run");
    if (!lua_isfunction(lua_state, -1)) {
        ezmk::common::error(ezmk::common::i18n::I18nKey::LuaError,
                    {{"msg", "script does not define a run() function"}});
        lua_pop(lua_state, 1);
        return 1;
    }

    // Build ctx table { output, project_root, profile } — same shape as
    // run_hook_script so existing hooks are unchanged.
    lua_createtable(lua_state, 0, 3);
    lua_pushstring(lua_state, output.c_str());
    lua_setfield(lua_state, -2, "output");
    lua_pushstring(lua_state, project_root.c_str());
    lua_setfield(lua_state, -2, "project_root");
    lua_pushstring(lua_state, profile.c_str());
    lua_setfield(lua_state, -2, "profile");

    // Call run(ctx).
    if (lua_pcall(lua_state, 1, 1, 0)) {
        std::string err = error_message(lua_state, -1);
        ezmk::common::error(ezmk::common::i18n::I18nKey::LuaError, {{"msg", err}});
        lua_pop(lua_state, 1);
        return 1;
    }

    // Extract exit code (same convention as the sandboxed run(): non-number → 0).
    int exit_code = 0;
    if (lua_isinteger(lua_state, -1)) {
        exit_code = (int)lua_tointeger(lua_state, -1);
    } else if (lua_isnumber(lua_state, -1)) {
        exit_code = (int)lua_tonumber(lua_state, -1);
    }
    lua_pop(lua_state, 1);
    return exit_code;
}

} // namespace ezmk::lua_rt
