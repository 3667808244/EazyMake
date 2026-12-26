#include "ezmk/common/util.hpp"
#include "ezmk/config/config.hpp"
#include "ezmk/pkg/pkg.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <cctype>
#include <cerrno>
#include <chrono>
#include <cstdio>
#include <ctime>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <functional>
#include <iostream>
#include <mutex>
#include <set>
#include <sstream>
#include <stdexcept>
#include <thread>

#ifdef EZMK_WIN
  #ifndef WIN32_LEAN_AND_MEAN
    #define WIN32_LEAN_AND_MEAN
  #endif
  #include <windows.h>
  #include <winhttp.h>
  #include <fcntl.h>
  #include <io.h>
#elif defined(EZMK_MACOS)
  #include <csignal>
  #include <fcntl.h>
  #include <crt_externs.h>
  #include <mach-o/dyld.h>
  #include <pwd.h>
  #include <unistd.h>
  #include <sys/wait.h>
#else
  #include <csignal>
  #include <fcntl.h>
  #include <pwd.h>
  #include <unistd.h>
  #include <sys/wait.h>
#endif

// ---- miniz (C API, compiled together) ----
// NOTE (1.1.2 S1): do NOT define MINIZ_NO_TIME / MINIZ_NO_ARCHIVE_WRITING_APIS
// here. The vendor sources (miniz_zip.c) are compiled WITHOUT those macros, so
// mz_zip_archive_file_stat would have a different layout (m_time field present
// vs absent) across TUs — mz_zip_reader_file_stat() writes the full struct and
// would corrupt extract_zip()'s local stat (shifted fields + out-of-bounds).
extern "C" {
#include "miniz.h"
}
#include "miniz_zip.h"
#include "miniz_tinfl.h"

namespace ezmk::common {

// ===================================================================
// Logging
// ===================================================================

// 0.2.3+: Global mutex for thread-safe console output during parallel builds.
static std::mutex g_log_mutex;

// 1.5.0-dev.4: severity filtering + optional <logs>/ezmk.log file log.
namespace {
enum class LogSeverity { Error = 1, Warn = 2, Info = 3, Debug = 4 };

int log_threshold() {
    const std::string& level =
        config::runtime_config().settings.log_level;
    if (level == "off") return 0;
    if (level == "error") return 1;
    if (level == "warn") return 2;
    if (level == "debug") return 4;
    return 3;  // "info" and the built-in default
}

bool log_enabled(LogSeverity severity) {
    const int threshold = log_threshold();
    return threshold > 0 && static_cast<int>(severity) <= threshold;
}

std::ofstream g_log_file;
bool g_log_file_attempted = false;
bool g_log_file_failed = false;

void log_file_write(const char* level, std::string_view msg) {
    if (log_threshold() == 0) return;
    if (g_log_file_failed) return;
    if (!g_log_file_attempted) {
        g_log_file_attempted = true;
        auto logs = config::effective_logs();
        if (!logs) {
            g_log_file_failed = true;
            return;
        }
        std::error_code ec;
        fs::create_directories(*logs, ec);
        if (ec) {
            std::cerr << "[ezmk warn] cannot create log directory "
                      << logs->string() << ": " << ec.message()
                      << " — file logging disabled\n";
            g_log_file_failed = true;
            return;
        }
        const fs::path file = *logs / "ezmk.log";
        g_log_file.open(file, std::ios::app | std::ios::binary);
        if (!g_log_file) {
            std::cerr << "[ezmk warn] cannot open log file "
                      << file.string() << " — file logging disabled\n";
            g_log_file_failed = true;
            return;
        }
    }
    if (!g_log_file) {
        g_log_file_failed = true;
        return;
    }
    std::time_t t = std::chrono::system_clock::to_time_t(
        std::chrono::system_clock::now());
    std::tm tm{};
#ifdef EZMK_WIN
    localtime_s(&tm, &t);
#else
    localtime_r(&t, &tm);
#endif
    char stamp[32]{};
    std::strftime(stamp, sizeof(stamp), "%Y-%m-%d %H:%M:%S", &tm);
    g_log_file << "[" << stamp << "] [" << level << "] " << msg << "\n";
    g_log_file.flush();
    if (!g_log_file) {
        std::cerr << "[ezmk warn] log write failed — file logging disabled\n";
        g_log_file.close();
        g_log_file_failed = true;
    }
}
bool jsonl_mode() {
    return config::runtime_config().settings.ci_mode == config::CiMode::Jsonl;
}

std::string json_escape(std::string_view s) {
    std::string out;
    out.reserve(s.size() + 8);
    static const char* hex = "0123456789abcdef";
    for (unsigned char c : s) {
        switch (c) {
        case '"': out += "\\\""; break;
        case '\\': out += "\\\\"; break;
        case '\b': out += "\\b"; break;
        case '\f': out += "\\f"; break;
        case '\n': out += "\\n"; break;
        case '\r': out += "\\r"; break;
        case '\t': out += "\\t"; break;
        default:
            if (c < 0x20) {
                out += "\\u00";
                out += hex[(c >> 4) & 0xF];
                out += hex[c & 0xF];
            } else {
                out += static_cast<char>(c);
            }
            break;
        }
    }
    return out;
}

// 1.5.1: one JSON object per line on stderr (same stream as the plain logs).
void log_json(const char* level, std::string_view msg) {
    std::cerr << "{\"level\":\"" << level << "\",\"message\":\""
              << json_escape(msg) << "\"}\n";
}
} // namespace

void info(std::string_view msg)  {
    std::lock_guard<std::mutex> lock(g_log_mutex);
    if (!log_enabled(LogSeverity::Info)) return;
    log_file_write("INFO", msg);
    if (jsonl_mode()) { log_json("info", msg); return; }
    if (supports_color())
        std::cerr << color::green << "[ezmk] " << color::reset << msg << "\n";
    else
        std::cerr << "[ezmk] " << msg << "\n";
}
void raw_diagnostics(std::string_view msg) {
    if (msg.empty()) return;
    std::lock_guard<std::mutex> lock(g_log_mutex);
    log_file_write("INFO", msg);
    std::cerr << msg;
    if (msg.back() != '\n') std::cerr << '\n';
}

void warn(std::string_view msg)  {
    std::lock_guard<std::mutex> lock(g_log_mutex);
    if (!log_enabled(LogSeverity::Warn)) return;
    log_file_write("WARN", msg);
    if (jsonl_mode()) { log_json("warn", msg); return; }
    if (supports_color())
        std::cerr << color::yellow << "[ezmk warn] " << color::reset << msg << "\n";
    else
        std::cerr << "[ezmk warn] " << msg << "\n";
}
void error(std::string_view msg) {
    std::lock_guard<std::mutex> lock(g_log_mutex);
    if (!log_enabled(LogSeverity::Error)) return;
    log_file_write("ERROR", msg);
    if (jsonl_mode()) { log_json("error", msg); return; }
    if (supports_color())
        std::cerr << color::red << "[ezmk error] " << color::reset << msg << "\n";
    else
        std::cerr << "[ezmk error] " << msg << "\n";
}

void error_always(std::string_view msg) {
    std::lock_guard<std::mutex> lock(g_log_mutex);
    log_file_write("ERROR", msg);
    if (jsonl_mode()) { log_json("error", msg); return; }
    if (supports_color())
        std::cerr << color::red << "[ezmk error] " << color::reset << msg << "\n";
    else
        std::cerr << "[ezmk error] " << msg << "\n";
}

void fatal(std::string_view msg) {
    {
        std::lock_guard<std::mutex> lock(g_log_mutex);
        log_file_write("FATAL", msg);
        if (jsonl_mode()) {
            log_json("fatal", msg);
        } else if (supports_color()) {
            std::cerr << color::red << "[ezmk fatal] " << color::reset << msg << "\n";
        } else {
            std::cerr << "[ezmk fatal] " << msg << "\n";
        }
    }
    throw ezmk::defines::FatalError(msg);
}

// 0.9.8+: structured info line — same prefix as info() but without color,
// intended for multi-line data output (pkg info, repo info, repo list).
// 1.5.0-dev.4: command data, not a log — never filtered by log_level.
void info_line(std::string_view msg) {
    std::lock_guard<std::mutex> lock(g_log_mutex);
    std::cerr << "[ezmk] " << msg << "\n";
}

void debug(std::string_view msg) {
    std::lock_guard<std::mutex> lock(g_log_mutex);
    if (!log_enabled(LogSeverity::Debug)) return;
    log_file_write("DEBUG", msg);
    if (jsonl_mode()) { log_json("debug", msg); return; }
    std::cerr << "[ezmk debug] " << msg << "\n";
}

void reset_log_file_for_test() {
    std::lock_guard<std::mutex> lock(g_log_mutex);
    if (g_log_file.is_open()) g_log_file.close();
    g_log_file.clear();
    g_log_file_attempted = false;
    g_log_file_failed = false;
}

// ---- I18n-aware logging overloads ----

void info(ezmk::common::i18n::I18nKey key, const std::map<std::string, std::string>& args) {
    info(ezmk::common::i18n::fmt(key, args));
}
void warn(ezmk::common::i18n::I18nKey key, const std::map<std::string, std::string>& args) {
    warn(ezmk::common::i18n::fmt(key, args));
}
void error(ezmk::common::i18n::I18nKey key, const std::map<std::string, std::string>& args) {
    error(ezmk::common::i18n::fmt(key, args));
}
void fatal(ezmk::common::i18n::I18nKey key, const std::map<std::string, std::string>& args) {
    fatal(ezmk::common::i18n::fmt(key, args));
}
void debug(ezmk::common::i18n::I18nKey key, const std::map<std::string, std::string>& args) {
    debug(ezmk::common::i18n::fmt(key, args));
}

// ===================================================================
// Color support
// ===================================================================

namespace color {
    const char* reset = "\033[0m";
    const char* green = "\033[32m";
    const char* yellow = "\033[33m";
    const char* red = "\033[31m";
    const char* cyan = "\033[36m";
    const char* bold = "\033[1m";
    const char* dim = "\033[2m";
}

static bool g_console_initialized = false;

// 0.2.6+: global color policy, set once from --color=<mode> (or left Auto).
static ColorMode g_color_mode = ColorMode::Auto;

void set_color_mode(ColorMode mode) {
    g_color_mode = mode;
#ifdef EZMK_WIN
    // Forcing color on may target a legacy conhost without VT100 enabled;
    // try to turn it on so escape codes render instead of showing as garbage.
    if (mode == ColorMode::Always) {
        init_console();
    }
#endif
}

ColorMode get_color_mode() {
    return g_color_mode;
}

void init_console() {
    if (g_console_initialized) return;
    g_console_initialized = true;

#ifdef EZMK_WIN
    // Enable VT100 processing on Windows 10+
    HANDLE h_out = GetStdHandle(STD_ERROR_HANDLE);
    if (h_out != INVALID_HANDLE_VALUE && h_out != nullptr) {
        DWORD mode = 0;
        if (GetConsoleMode(h_out, &mode)) {
            mode |= ENABLE_VIRTUAL_TERMINAL_PROCESSING;
            SetConsoleMode(h_out, mode);
        }
    }
#endif
}

bool supports_color() {
    // 1.5.1: CI normal/jsonl never emits ANSI (machine-readable output).
    if (config::runtime_config().settings.ci_mode != config::CiMode::Off) {
        return false;
    }
    // Explicit --color=always/never (0.2.6+) overrides everything, including
    // the NO_COLOR environment variable (matching git/ls conventions).
    if (g_color_mode == ColorMode::Always) return true;
    if (g_color_mode == ColorMode::Never) return false;

    // ColorMode::Auto — respect NO_COLOR convention: https://no-color.org/
    const char* no_color = std::getenv("NO_COLOR");
    if (no_color && no_color[0] != '\0') return false;

    // Check if stderr is a terminal
#ifdef EZMK_WIN
    HANDLE h_err = GetStdHandle(STD_ERROR_HANDLE);
    if (h_err == INVALID_HANDLE_VALUE || h_err == nullptr) return false;
    DWORD mode = 0;
    return GetConsoleMode(h_err, &mode) != 0;
#else
    return isatty(STDERR_FILENO);
#endif
}

bool stderr_is_tty() {
#ifdef EZMK_WIN
    HANDLE h_err = GetStdHandle(STD_ERROR_HANDLE);
    if (h_err == INVALID_HANDLE_VALUE || h_err == nullptr) return false;
    DWORD mode = 0;
    return GetConsoleMode(h_err, &mode) != 0;
#else
    return isatty(STDERR_FILENO);
#endif
}

// 0.9.6+: Progress line with \r for in-place refresh.
// Thread-safe: uses the same g_log_mutex as info/warn/error.
void progress(std::string_view msg) {
    std::lock_guard<std::mutex> lock(g_log_mutex);
    if (!log_enabled(LogSeverity::Info)) return;
    if (supports_color())
        std::cerr << "\r" << color::green << "[ezmk] " << color::reset << msg << std::flush;
    else
        std::cerr << "\r[ezmk] " << msg << std::flush;
}

void progress_newline() {
    std::lock_guard<std::mutex> lock(g_log_mutex);
    if (!log_enabled(LogSeverity::Info)) return;
    std::cerr << "\n";
}

std::string color_msg(const char* color, std::string_view msg) {
    if (!supports_color()) return std::string(msg);
    std::string result;
    result.reserve(strlen(color) + msg.size() + strlen(color::reset) + 1);
    result += color;
    result += msg;
    result += color::reset;
    return result;
}

// ===================================================================
// Filesystem
// ===================================================================

bool file_exists(const fs::path& p) {
    std::error_code ec;
    return fs::exists(p, ec);
}

std::string file_read(const fs::path& p) {
    std::ifstream f(p, std::ios::binary | std::ios::ate);
    if (!f) return {};
    auto sz = f.tellg();
    // 1.5.0: tellg() can fail (-1) for unseekable special files; casting that
    // to size_t allocated SIZE_MAX and threw length_error/bad_alloc.
    if (sz < 0) return {};
    f.seekg(0);
    std::string s(static_cast<size_t>(sz), '\0');
    if (sz > 0) f.read(s.data(), sz);
    if (f.bad()) return {};      // partial read is not a valid file body
    s.resize(static_cast<size_t>(f.gcount()));
    return s;
}

bool file_write(const fs::path& p, std::string_view content) {
    // 1.4.6 Q-27: create_directories can throw despite the bool contract.
    try {
        fs::create_directories(p.parent_path());
    } catch (const std::exception& e) {
        error(std::string("cannot create directory for: ") + p.string() +
              " (" + e.what() + ")");
        return false;
    }
    std::ofstream f(p, std::ios::binary | std::ios::trunc);
    if (!f) {
        error(std::string("cannot write: ") + p.string());
        return false;
    }
    f.write(content.data(), static_cast<std::streamsize>(content.size()));
    if (!f) {
        error(std::string("write failed: ") + p.string());
        return false;
    }
    return true;
}

void create_directories(const fs::path& p) {
    std::error_code ec;
    fs::create_directories(p, ec);
}

// 1.1.2 C6: surface real filesystem failures instead of silently ignoring them.
// fs::remove_all on a NONEXISTENT path is a no-op (no ec) — only genuine errors
// (permission, disk full, ...) throw, so best-effort cleanup of possibly-missing
// dirs keeps working.
void remove_all(const fs::path& p) {
    std::error_code ec;
    fs::remove_all(p, ec);
    if (ec) {
        throw std::runtime_error("failed to remove: " + p.string() + " (" + ec.message() + ")");
    }
}

void copy_recursive(const fs::path& from, const fs::path& to) {
    std::error_code ec;
    fs::copy(from, to, fs::copy_options::recursive, ec);
    if (ec) {
        throw std::runtime_error("failed to copy " + from.string() + " -> " +
                                 to.string() + " (" + ec.message() + ")");
    }
}

// 1.1.2 C1: atomic move of a build artifact into place. rename first; if that
// fails (e.g. the target is locked by a running exe / antivirus on Windows),
// fall back to copy_file + remove the temp. If both fail, fatal — a caller that
// ignores this would otherwise report success with a stale/missing artifact.
void atomic_rename(const fs::path& from, const fs::path& to) {
    std::error_code ec;
    fs::rename(from, to, ec);
    if (!ec) return;
    // 1.4.6 Q-04: rename failed (e.g. the target is locked by a running exe on
    // Windows) — fall back to copy. The source must survive a failed copy:
    // removing it before the error check left the caller with neither the
    // original nor the artifact.
    ec.clear();
    fs::copy_file(from, to, fs::copy_options::overwrite_existing, ec);
    if (ec) {
        fatal("failed to move build output into place: " + to.string() +
              " (" + ec.message() + ")");
    }
    std::error_code rm_ec;
    fs::remove(from, rm_ec);   // copy succeeded; best-effort source cleanup
}

// 1.5.0-dev.12 (A-05): private temp directory. POSIX uses mkdtemp (atomic
// create + 0700), so a local attacker cannot pre-create/symlink the path;
// Windows uses an unpredictable name under the per-user %TEMP%.
fs::path make_temp_dir(std::string_view prefix) {
    const fs::path base = fs::temp_directory_path();
#ifdef EZMK_WIN
    static std::atomic<unsigned long long> seq{0};
    for (int attempt = 0; attempt < 64; ++attempt) {
        const auto now = std::chrono::steady_clock::now().time_since_epoch().count();
        fs::path p = base / (std::string(prefix) + std::to_string(now) + "_" +
                             std::to_string(seq.fetch_add(1, std::memory_order_relaxed)));
        std::error_code ec;
        if (fs::create_directory(p, ec) && !ec) return p;
    }
    throw std::runtime_error("failed to create a private temp directory under " +
                             base.string());
#else
    std::string tmpl = (base / (std::string(prefix) + "XXXXXX")).string();
    std::vector<char> buf(tmpl.begin(), tmpl.end());
    buf.push_back('\0');
    if (::mkdtemp(buf.data()) == nullptr) {
        throw std::runtime_error("failed to create a private temp directory under " +
                                 base.string());
    }
    return fs::path(buf.data());
#endif
}

// 1.4.5: crash-safe text write — same temp → atomic_rename recipe the cache
// (record.json), compile_commands.json and the .vscode trio already use, lifted
// into one place for the generated TOML→JSON artifacts (lockfile, repo registry).
bool atomic_write_text(const fs::path& p, std::string_view content) {
    // 1.5.0-dev.12 (A-12): unique temp name per write. A fixed "<p>.tmp" let
    // two concurrent ezmk processes truncate each other's temp file and then
    // publish an interleaved artifact.
    static std::atomic<unsigned long long> seq{0};
    auto tmp = p;
    tmp += ".tmp" + std::to_string(seq.fetch_add(1, std::memory_order_relaxed));
    if (!file_write(tmp, content)) return false;  // file_write creates parent dirs
    // Best-effort durability before the rename: a crash right after the rename
    // must not publish a valid-looking but empty artifact.
#ifdef EZMK_WIN
    if (int fd = _wopen(tmp.c_str(), _O_RDWR | _O_BINARY); fd >= 0) {
        _commit(fd);
        _close(fd);
    }
#else
    if (int fd = ::open(tmp.c_str(), O_RDONLY); fd >= 0) {
        ::fsync(fd);
        ::close(fd);
    }
#endif
    try {
        atomic_rename(tmp, p);
    } catch (const std::exception&) {
        // atomic_rename already reported why; drop the temp so a failed write
        // cannot leave a file that looks like a valid artifact.
        std::error_code ec;
        fs::remove(tmp, ec);
        return false;
    }
#ifndef EZMK_WIN
    // Make the rename itself durable (POSIX): fsync the containing directory.
    auto parent = p.parent_path();
    if (!parent.empty()) {
        if (int dfd = ::open(parent.c_str(), O_RDONLY); dfd >= 0) {
            ::fsync(dfd);
            ::close(dfd);
        }
    }
#endif
    return true;
}

// 1.1.2 C5: TOML double-quoted string literal with escaping.
std::string toml_quote(std::string_view s) {
    std::string r;
    r.reserve(s.size() + 2);
    r += '"';
    for (char c : s) {
        switch (c) {
            case '"':  r += "\\\""; break;
            case '\\': r += "\\\\"; break;
            case '\n': r += "\\n";  break;
            case '\t': r += "\\t";  break;
            case '\r': r += "\\r";  break;
            default:
                // 1.4.6 Q-23: TOML forbids raw U+0000..U+001F / U+007F in a
                // basic string; escape the remaining control characters.
                if (static_cast<unsigned char>(c) < 0x20 ||
                    static_cast<unsigned char>(c) == 0x7f) {
                    char esc[8];
                    std::snprintf(esc, sizeof(esc), "\\u%04X",
                                  static_cast<unsigned char>(c));
                    r += esc;
                } else {
                    r += c;
                }
                break;
        }
    }
    r += '"';
    return r;
}

std::vector<fs::path> list_files(const fs::path& dir,
                                 const std::vector<std::string>& exts) {
    std::vector<fs::path> result;
    std::error_code ec;
    for (auto& entry : fs::directory_iterator(dir, ec)) {
        if (!entry.is_regular_file(ec)) continue;
        auto ext = entry.path().extension().string();
        for (auto& e : exts) {
            if (ext == e) {
                result.push_back(entry.path());
                break;
            }
        }
    }
    // 1.4.6 Q-19: directory_iterator order is filesystem-dependent; callers feed
    // the result into build/link inputs, so make it deterministic.
    std::sort(result.begin(), result.end());
    return result;
}

// 1.4.10: recursive variant backing the opt-in "/**" source-dir syntax.
// Prunes hidden ('.'-prefixed) directories and any directory named "build" at
// every depth — the same prune set copy_pack_source_dir uses — so recursively
// scanning "." cannot pull build output or internal state into the source set.
// Directory symlinks are not followed (recursive_directory_iterator default),
// which also makes self-referential links harmless. Sorted for determinism
// (1.4.6 Q-19).
// ===================================================================
// 1.5.3: controlled glob subset (*, ?, **, []) for source/include dirs
// ===================================================================
namespace {

bool glob_ci() {
#ifdef EZMK_WIN
    return true;
#else
    return false;
#endif
}

char glob_fold(char c) {
    return static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
}

bool glob_char_eq(char a, char b, bool ci) {
    return ci ? glob_fold(a) == glob_fold(b) : a == b;
}

bool glob_is_meta(char c) {
    return c == '*' || c == '?' || c == '[';
}

bool glob_segment_match(std::string_view pat, std::string_view text, bool ci) {
    size_t p = 0, t = 0;
    size_t star_p = std::string_view::npos, star_t = 0;
    while (t < text.size()) {
        bool advanced = false;
        if (p < pat.size()) {
            char c = pat[p];
            if (c == '\\' && p + 1 < pat.size() && glob_is_meta(pat[p + 1])) {
                c = pat[p + 1];
                if (glob_char_eq(c, text[t], ci)) { p += 2; ++t; advanced = true; }
            } else if (c == '?') {
                p++; t++; advanced = true;
            } else if (c == '*') {
                star_p = p++;
                star_t = t;
                continue;
            } else if (c == '[') {
                size_t after = 0;
                bool matched = false;
                size_t i = p + 1;
                bool first = true;
                while (i < pat.size() && (pat[i] != ']' || first)) {
                    char lo = pat[i];
                    if (lo == '\\' && i + 1 < pat.size()) lo = pat[++i];
                    if (i + 2 < pat.size() && pat[i + 1] == '-' && pat[i + 2] != ']') {
                        char hi = pat[i + 2];
                        if (hi == '\\' && i + 3 < pat.size()) hi = pat[i + 3];
                        if (glob_char_eq(lo, text[t], ci) ||
                            (glob_fold(lo) <= glob_fold(text[t]) &&
                             glob_fold(text[t]) <= glob_fold(hi))) {
                            if (!ci && lo <= text[t] && text[t] <= hi) matched = true;
                            else if (ci) matched = true;
                        }
                        i += (hi == pat[i + 2] ? 3 : 4);
                    } else {
                        if (glob_char_eq(lo, text[t], ci)) matched = true;
                        ++i;
                    }
                    first = false;
                }
                if (i < pat.size() && pat[i] == ']') {
                    after = i + 1;
                    if (matched) { p = after; ++t; advanced = true; }
                }
            } else if (glob_char_eq(c, text[t], ci)) {
                p++; t++; advanced = true;
            }
        }
        if (!advanced) {
            if (star_p == std::string_view::npos) return false;
            p = star_p + 1;
            t = ++star_t;
        }
    }
    while (p < pat.size() && pat[p] == '*') ++p;
    return p == pat.size();
}

std::vector<std::string_view> glob_split(std::string_view s) {
    std::vector<std::string_view> out;
    size_t start = 0;
    while (start <= s.size()) {
        size_t slash = s.find('/', start);
        out.push_back(s.substr(start, slash == std::string_view::npos
                                         ? std::string_view::npos
                                         : slash - start));
        if (slash == std::string_view::npos) break;
        start = slash + 1;
    }
    return out;
}

std::string glob_normalize(std::string_view s) {
    std::string out;
    out.reserve(s.size());
    size_t i = 0;
    if (s.size() >= 2 && s[0] == '.' && s[1] == '/') i = 2;
    for (; i < s.size(); ++i) {
        char c = s[i];
        if (c == '\\') {
            // Keep an escape only when it protects a glob metacharacter;
            // otherwise treat it as a path separator (Windows-friendly).
            if (i + 1 < s.size() && glob_is_meta(s[i + 1])) {
                out += '\\';
                out += s[++i];
            } else {
                out += '/';
            }
        } else {
            out += c;
        }
    }
    return out;
}

} // namespace

bool has_glob_meta(std::string_view pattern) {
    for (size_t i = 0; i < pattern.size(); ++i) {
        if (pattern[i] == '\\' && i + 1 < pattern.size()) { ++i; continue; }
        if (glob_is_meta(pattern[i])) return true;
    }
    return false;
}

bool validate_glob_pattern(std::string_view pattern, std::string* error) {
    auto fail = [&](const char* msg) {
        if (error) *error = msg;
        return false;
    };
    if (pattern.empty()) return fail("empty pattern");
    std::string p = glob_normalize(pattern);
    if (!p.empty() && p[0] == '/') return fail("absolute pattern");
    if (p.size() >= 2 && std::isalpha(static_cast<unsigned char>(p[0])) &&
        p[1] == ':') return fail("absolute pattern");
    size_t i = 0;
    while (i < p.size()) {
        // Segment boundaries for '**'.
        size_t seg_end = p.find('/', i);
        if (seg_end == std::string::npos) seg_end = p.size();
        std::string_view seg(p.data() + i, seg_end - i);
        if (seg == "..") return fail("'..' is not allowed");
        if (seg.find("**") != std::string_view::npos && seg != "**") {
            return fail("'**' must be a whole path segment");
        }
        for (size_t j = 0; j < seg.size(); ++j) {
            if (seg[j] == '\\') {
                if (j + 1 >= seg.size()) return fail("trailing escape");
                ++j;
            } else if (seg[j] == '[') {
                size_t close = seg.find(']', j + 1);
                if (close == std::string_view::npos) return fail("unterminated '[' class");
                j = close;
            }
        }
        if (seg_end == p.size()) break;
        i = seg_end + 1;
    }
    return true;
}

bool glob_match(std::string_view pattern, std::string_view rel_path) {
    std::string p = glob_normalize(pattern);
    std::string s = glob_normalize(rel_path);
    auto pats = glob_split(p);
    auto parts = glob_split(s);
    const bool ci = glob_ci();
    std::vector<std::vector<signed char>> memo(
        pats.size() + 1, std::vector<signed char>(parts.size() + 1, -1));
    std::function<bool(size_t, size_t)> go = [&](size_t pi, size_t si) -> bool {
        signed char& m = memo[pi][si];
        if (m != -1) return m != 0;
        bool ok = false;
        if (pi == pats.size()) {
            ok = (si == parts.size());
        } else if (pats[pi] == "**") {
            ok = go(pi + 1, si) || (si < parts.size() && go(pi, si + 1));
        } else if (si < parts.size()) {
            ok = glob_segment_match(pats[pi], parts[si], ci) && go(pi + 1, si + 1);
        }
        m = ok ? 1 : 0;
        return ok;
    };
    return go(0, 0);
}

std::vector<GlobHit> expand_glob(const fs::path& root, std::string_view pattern) {
    static constexpr size_t k_max_hits = 100000;
    std::string p = glob_normalize(pattern);
    std::string err;
    if (!validate_glob_pattern(p, &err)) {
        throw std::runtime_error("invalid glob pattern '" + std::string(pattern) +
                                 "': " + err);
    }
    auto segs = glob_split(p);
    fs::path start = root;
    for (auto seg : segs) {
        if (seg == "**" || has_glob_meta(seg)) break;
        start /= std::string(seg);
    }
    std::error_code ec;
    if (!fs::is_directory(start, ec)) return {};

    std::vector<GlobHit> hits;
    std::function<void(const fs::path&)> walk = [&](const fs::path& dir) {
        for (auto it = fs::directory_iterator(dir, ec);
             !ec && it != fs::directory_iterator(); it.increment(ec)) {
            const fs::path& path = it->path();
            std::error_code lec;
            if (it->is_symlink(lec)) continue;
            bool is_dir = it->is_directory(lec);
            std::string name = path.filename().string();
            if (is_dir && ((!name.empty() && name[0] == '.') || name == "build")) {
                continue;
            }
            std::error_code rec;
            fs::path rel = fs::relative(path, root, rec);
            if (rec) continue;
            std::string rel_s = rel.generic_string();
            if (glob_match(p, rel_s)) {
                if (hits.size() >= k_max_hits) {
                    throw std::runtime_error(
                        "glob expansion exceeded 100,000 matches: " + std::string(pattern));
                }
                hits.push_back({path, is_dir});
            }
            if (is_dir) walk(path);
        }
    };
    walk(start);
    std::sort(hits.begin(), hits.end(), [](const GlobHit& a, const GlobHit& b) {
        return a.path.generic_string() < b.path.generic_string();
    });
    hits.erase(std::unique(hits.begin(), hits.end(), [](const GlobHit& a, const GlobHit& b) {
        return a.path == b.path;
    }), hits.end());
    return hits;
}

std::vector<fs::path> expand_include_dirs(const fs::path& root,
                                         const std::vector<std::string>& specs) {
    std::vector<fs::path> out;
    std::set<std::string> seen;
    auto add = [&](const fs::path& p) {
        std::string key = p.lexically_normal().generic_string();
        if (seen.insert(key).second) out.push_back(p);
    };
    for (const auto& spec : specs) {
        if (has_glob_meta(spec)) {
            bool any_dir = false;
            for (const auto& hit : expand_glob(root, spec)) {
                if (hit.is_dir) {
                    add(hit.path);
                    any_dir = true;
                } else {
                    ezmk::common::warn("include glob matched a non-directory, skipping: " +
                               hit.path.generic_string());
                }
            }
            if (!any_dir) {
                ezmk::common::warn("include directory glob matched nothing, skipping: " + spec);
            }
            continue;
        }
        fs::path d = spec;
        if (d.is_relative()) d = root / d;
        std::error_code ec;
        if (fs::is_directory(d, ec)) add(d);
        else ezmk::common::warn("include directory not found, skipping: " + spec);
    }
    return out;
}

std::vector<fs::path> list_files_recursive(const fs::path& dir,
                                           const std::vector<std::string>& exts) {
    std::vector<fs::path> result;
    std::error_code ec;
    for (auto it = fs::recursive_directory_iterator(dir, ec);
         !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
        const fs::path& p = it->path();
        std::string name = p.filename().string();
        if (it->is_directory(ec)) {
            if ((!name.empty() && name[0] == '.') || name == "build") {
                it.disable_recursion_pending();
            }
            continue;  // symlinked dirs are not descended into by default
        }
        if (!it->is_regular_file(ec)) continue;
        std::string ext = p.extension().string();
        for (auto& e : exts) {
            if (ext == e) {
                result.push_back(p);
                break;
            }
        }
    }
    std::sort(result.begin(), result.end());
    return result;
}

// 1.2.0-dev.7: Upward project-root search. `start` is level 0; checks at most
// `max_up` parent directories (max_up+1 candidates total) for an ezmk.toml.
// Stops at the filesystem root to avoid looping forever.
std::optional<fs::path> locate_project_root(const fs::path& start, int max_up) {
    fs::path cur = start;
    for (int i = 0; i <= max_up; ++i) {
        if (ezmk::common::file_exists(cur / "ezmk.toml")) return cur;
        if (cur == cur.parent_path()) break;  // reached filesystem root
        cur = cur.parent_path();
    }
    return std::nullopt;
}

// ===================================================================
// 1.4.2 F-12: project-root-relative path flags
// ===================================================================

bool cwd_is(const fs::path& dir) {
    std::error_code ec;
    auto cwd = fs::current_path(ec);
    if (ec) return false;
    auto a = fs::weakly_canonical(cwd, ec);
    if (ec) a = cwd.lexically_normal();
    auto b = fs::weakly_canonical(fs::absolute(dir), ec);
    if (ec) b = fs::absolute(dir).lexically_normal();
    return a == b;
}

std::vector<std::string> resolve_relative_paths(const std::vector<std::string>& paths,
                                                const fs::path& base) {
    std::vector<std::string> out;
    out.reserve(paths.size());
    for (const auto& p : paths) {
        if (p.empty()) {
            out.push_back(p);
            continue;
        }
        fs::path fp(p);
        if (fp.is_absolute()) {
            out.push_back(p);
        } else {
            out.push_back((base / fp).lexically_normal().string());
        }
    }
    return out;
}

std::vector<std::string> resolve_relative_path_flags(const std::vector<std::string>& flags,
                                                     const fs::path& base) {
    auto resolve = [&](const std::string& value) -> std::string {
        if (value.empty()) return value;
        fs::path fp(value);
        if (fp.is_absolute()) return value;
        return (base / fp).lexically_normal().string();
    };
    // Flags whose path operand is the NEXT element ("-I" "dir", "/I" "dir").
    auto is_split = [](const std::string& f) {
        return f == "-I" || f == "-L" || f == "-include" || f == "-isystem" ||
               f == "/I" || f == "/LIBPATH:";
    };
    // Flags whose path operand is joined to the flag ("-Iinc", "/LIBPATH:lib").
    auto joined_prefix = [](const std::string& f) -> std::string {
        // 1.4.11 Q4-44: some flags merely START with a path-flag prefix
        // (/INCREMENTAL, /IMPLIB, /IGNORE, -include-pch, -isystem-after) and
        // must not be split into a bogus include/lib path.
        static const char* k_not_path[] = {
            "/INCREMENTAL", "/IMPLIB", "/IGNORE", "/INCLUDE", "/INTERFACE",
            "-include-pch", "-isystem-after"};
        for (const char* np : k_not_path) {
            const size_t n = std::strlen(np);
            if (f.size() >= n && f.compare(0, n, np) == 0) return {};
        }
        static const char* k_prefixes[] = {"-I", "-L", "-include", "-isystem",
                                          "/I", "/LIBPATH:"};
        for (const char* p : k_prefixes) {
            const size_t n = std::strlen(p);
            if (f.size() > n && f.compare(0, n, p) == 0) {
                const unsigned char c = static_cast<unsigned char>(f[n]);
                if (c == '/' || c == '\\' || c == '.' ||
                    std::isalnum(c) || c == '_' || c == '-') {
                    return std::string(p);
                }
            }
        }
        return {};
    };

    std::vector<std::string> out;
    out.reserve(flags.size());
    for (size_t i = 0; i < flags.size(); ++i) {
        const std::string& f = flags[i];
        if (is_split(f) && i + 1 < flags.size()) {
            out.push_back(f);
            out.push_back(resolve(flags[++i]));
            continue;
        }
        std::string prefix = joined_prefix(f);
        if (!prefix.empty()) {
            out.push_back(prefix + resolve(f.substr(prefix.size())));
            continue;
        }
        out.push_back(f);
    }
    return out;
}

// 1.1.0-dev.2: Returns a simplified platform tag (e.g. "win-x64", "linux-x64", "mac-arm64").
// Used for precompiled package file matching and index.toml platform filtering.
// Distinct from repo.cpp's build_platform_key() which uses "os_arch_toolchain" triplets.
std::string detect_platform_tag() {
    std::string os;
#ifdef EZMK_WIN
    os = "win";
#elif defined(EZMK_MACOS)
    os = "mac";
#else
    os = "linux";
#endif

    std::string arch;
#if defined(__x86_64__) || defined(__amd64__) || defined(_M_X64) || defined(_M_AMD64)
    arch = "x64";
#elif defined(__aarch64__) || defined(__arm64__) || defined(_M_ARM64)
    arch = "arm64";
#elif defined(__i386__) || defined(__i686__) || defined(_M_IX86)
    arch = "x86";
#else
    arch = "unknown";
#endif

    return os + "-" + arch;
}

fs::path get_home_dir() {
#ifdef EZMK_WIN
    // 0.2.3+: Check HOME first for Git Bash / MSYS2 compatibility.
    // 1.4.2 F-37: but only when HOME is a *native* Windows path. A shell that
    // exports a POSIX-style HOME (MSYS2: HOME=/home/user) made every "user
    // scope" path resolve against the current drive (E:\home\user\.local\ezmk)
    // — silently the wrong directory. Native HOMEs (Git Bash: C:/Users/x) keep
    // their priority; a POSIX-looking one falls through to USERPROFILE.
    const char* home = std::getenv("HOME");
    if (home && *home) {
        std::string h(home);
        bool native = h.size() >= 2 && std::isalpha(static_cast<unsigned char>(h[0]))
                      && h[1] == ':';
        if (!native && (h.rfind("//", 0) == 0 || h.rfind("\\\\", 0) == 0)) {
            native = true; // UNC \\server\share (also accepted as //server/share)
        }
        if (native) return fs::path(h);
    }
    home = std::getenv("USERPROFILE");
    if (home && *home) return fs::path(home);
    const char* home_drive = std::getenv("HOMEDRIVE");
    const char* home_path  = std::getenv("HOMEPATH");
    if (home_drive && home_path) return fs::path(std::string(home_drive) + home_path);
    return fs::path("C:/Users");
#else
    const char* home = std::getenv("HOME");
    if (home && *home) return fs::path(home);
    // 1.4.2 F-37: HOME unset — ask the password database instead of silently
    // dropping user-scope installs into /tmp (world-writable, cleared on boot).
    if (auto* pw = getpwuid(getuid()); pw && pw->pw_dir && *pw->pw_dir) {
        return fs::path(pw->pw_dir);
    }
    return fs::path("/tmp");
#endif
}

// 1.4.2 F-37: thread-safe replacement for the four duplicated
// `std::localtime` call sites (cache record timestamps, lockfile generated_at,
// repo index updated_at, install manifest). std::localtime hands back a pointer
// to one shared static std::tm; two -jN worker threads formatting a timestamp
// concurrently could observe a torn value. An out-of-range time_t (localtime_r
// returns null / localtime_s fails) yields an empty string instead of
// dereferencing null.
static bool local_tm(std::time_t t, std::tm& out) {
#ifdef EZMK_WIN
    return localtime_s(&out, &t) == 0;
#else
    return localtime_r(&t, &out) != nullptr;
#endif
}

// Two fixed-format formatters: the format string is a literal at each call, so
// -Wformat-nonliteral stays quiet under the warning gate.
std::string iso_time_now() {
    std::tm tm_buf{};
    if (!local_tm(std::time(nullptr), tm_buf)) return {};
    char buf[64];
    if (std::strftime(buf, sizeof(buf), "%Y-%m-%dT%H:%M:%SZ", &tm_buf) == 0) return {};
    return buf;
}

std::string local_time_string(std::time_t t) {
    std::tm tm_buf{};
    if (!local_tm(t, tm_buf)) return {};
    char buf[64];
    if (std::strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S", &tm_buf) == 0) return {};
    return buf;
}

fs::path get_exe_dir() {
#ifdef EZMK_WIN
    // 1.4.2 F-20: wide API — a non-ASCII install path (e.g. C:\工具\ezmk)
    // came back mangled through GetModuleFileNameA.
    wchar_t buf[32768];
    DWORD len = GetModuleFileNameW(nullptr, buf, static_cast<DWORD>(std::size(buf)));
    if (len > 0) return fs::path(wide_to_utf8(std::wstring_view(buf, len))).parent_path();
    return fs::current_path();
#elif defined(EZMK_MACOS)
    char buf[4096];
    uint32_t size = sizeof(buf);
    if (_NSGetExecutablePath(buf, &size) == 0)
        return fs::path(std::string(buf)).parent_path();
    return fs::current_path();
#else
    char buf[4096];
    ssize_t n = readlink("/proc/self/exe", buf, sizeof(buf) - 1);
    if (n > 0) return fs::path(std::string(buf, n)).parent_path();
    return fs::current_path();
#endif
}

// ===================================================================
// 1.4.2 F-20: UTF-8 <-> UTF-16 conversion (Windows)
// ===================================================================
#ifdef EZMK_WIN
std::wstring utf8_to_wide(std::string_view s) {
    if (s.empty()) return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(),
                                      static_cast<int>(s.size()), nullptr, 0);
    if (n <= 0) return {};
    std::wstring out(static_cast<size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()),
                        out.data(), n);
    return out;
}

std::string wide_to_utf8(std::wstring_view s) {
    if (s.empty()) return {};
    const int n = WideCharToMultiByte(CP_UTF8, 0, s.data(),
                                      static_cast<int>(s.size()),
                                      nullptr, 0, nullptr, nullptr);
    if (n <= 0) return {};
    std::string out(static_cast<size_t>(n), '\0');
    WideCharToMultiByte(CP_UTF8, 0, s.data(), static_cast<int>(s.size()),
                        out.data(), n, nullptr, nullptr);
    return out;
}
#endif

// ===================================================================
// Archive creation (1.1.0-dev.2)
// ===================================================================

// 1.4.2 F-20: fopen by UTF-8 path — the wide CRT on Windows (non-ASCII paths),
// plain fopen elsewhere. Used wherever miniz needs a stream of our own.
static FILE* fopen_utf8(const fs::path& p, const char* mode) {
#ifdef EZMK_WIN
    std::wstring wmode(mode, mode + std::strlen(mode));
    return _wfopen(utf8_to_wide(p.generic_string()).c_str(), wmode.c_str());
#else
    return std::fopen(p.string().c_str(), mode);
#endif
}

// 1.4.2 F-20: miniz extraction callback writing into a FILE* we opened (kept
// separate from miniz's narrow-path *_to_file helper).
static size_t zip_write_cb(void* opaque, mz_uint64 /*file_ofs*/,
                           const void* buf, size_t n) {
    FILE* f = static_cast<FILE*>(opaque);
    return std::fwrite(buf, 1, n, f);
}

// 1.3.6: the single staging traversal shared by create_targz and create_zip —
// recursive walk → relative names → forward slashes → dirs trailing '/' →
// sorted. Both archive formats consume this, so their internal layout stays
// identical (the 1.3.5 tar.gz/zip equivalence test locks this).
//
// 1.4.2 F-37: pack-side size limit. The extractor refuses any archive whose
// entry (or total uncompressed size) exceeds kMaxDecompressedSize, and both
// packers build the whole archive in memory — so without this check `ezmk pack`
// could produce a package that ezmk itself can never install. Failing here is
// honest and cheap; file_size() is consulted first so an oversized file is
// never read into memory just to be rejected.
constexpr size_t MAX_STAGE_BYTES = size_t(1) << 30; // 1 GiB (mirrors the extract limit)

std::vector<StageEntry> collect_stage_entries(const fs::path& source_dir) {
    std::vector<StageEntry> entries;
    size_t staged_bytes = 0;
    for (auto& e : fs::recursive_directory_iterator(source_dir)) {
        StageEntry te;
        auto rel = fs::relative(e.path(), source_dir);
        te.name = rel.generic_string();
        // archive convention: forward slashes
        std::replace(te.name.begin(), te.name.end(), '\\', '/');
        if (e.is_directory()) {
            te.is_dir = true;
            if (!te.name.empty() && te.name.back() != '/') te.name += '/';
        } else {
            std::error_code szec;
            auto sz = fs::file_size(e.path(), szec);
            if (!szec && sz > MAX_STAGE_BYTES) {
                throw std::runtime_error("file too large to pack (limit 1 GiB): " +
                                         e.path().string());
            }
            std::string raw = file_read(e.path());
            if (raw.size() > MAX_STAGE_BYTES - staged_bytes) {
                throw std::runtime_error(
                    "staged content exceeds the 1 GiB archive limit: " +
                    e.path().string());
            }
            staged_bytes += raw.size();
            te.content.assign(raw.begin(), raw.end());
        }
        entries.push_back(std::move(te));
    }
    std::sort(entries.begin(), entries.end(),
              [](const StageEntry& a, const StageEntry& b) { return a.name < b.name; });
    return entries;
}

// 1.1.0-dev.2: Create a .tar.gz archive from a source directory.
// Uses miniz for gzip compression (raw deflate) + hand-rolled ustar tar.
void create_targz(const fs::path& source_dir, const fs::path& output_file) {
    // --- Step 1: walk source_dir and collect sorted entries ---
    auto entries = collect_stage_entries(source_dir);

    // --- Step 2: build tar byte stream (ustar format) ---
    std::vector<uint8_t> tar;
    auto pad512 = [&]() {
        size_t rem = tar.size() % 512;
        if (rem) tar.insert(tar.end(), 512 - rem, 0);
    };

    for (auto& entry : entries) {
        // Split name into prefix+name if > 100 chars (ustar extension).
        // 1.2.0-dev.11: split at the LAST slash so the name part fits 100 bytes
        // — the previous first-slash split left the name >100 chars, which was
        // then truncated and could not be reconstructed on extraction.
        std::string hdr_name = entry.name;
        std::string hdr_prefix;
        if (hdr_name.size() > 100) {
            size_t slash = hdr_name.rfind('/');
            if (slash != std::string::npos &&
                hdr_name.size() - (slash + 1) <= 100) {
                hdr_prefix = hdr_name.substr(0, slash);
                hdr_name = hdr_name.substr(slash + 1);
                // 1.5.0-dev.12 (A-11): never truncate silently — a truncated
                // prefix/name extracts under the wrong path (and diverges from
                // the zip writer). Fail with an actionable message instead.
                if (hdr_prefix.size() > 155) {
                    throw std::runtime_error(
                        "path too long for tar.gz (ustar prefix limit 155): " +
                        entry.name + " — use --format zip");
                }
            } else {
                throw std::runtime_error(
                    "path too long for tar.gz (ustar name limit 100): " +
                    entry.name + " — use --format zip");
            }
        }

        std::array<char, 512> hdr{};
        auto set_field = [&](int off, int len, const std::string& v) {
            for (size_t i = 0; i < v.size() && i < (size_t)len - 1; ++i)
                hdr[off + i] = v[i];
        };
        // 1.2.0-dev.11: numeric fields are LEFT-PADDED with '0' — the previous
        // null-padding (zeroed array) made ezmk's own octal_to_size (which
        // stops at the first null/space) read the size as 0, so packed archives
        // could not be extracted back: content was misread as the next header.
        auto set_octal = [&](int off, int len, size_t v) {
            char buf[32];
            int n = snprintf(buf, sizeof(buf), "%zo", v);
            int start = len - 1 - n;
            if (start < 0) start = 0;
            for (int i = 0; i < start; ++i) hdr[off + i] = '0';
            for (int i = 0; i < n && (start + i) < len - 1; ++i)
                hdr[off + start + i] = buf[i];
            hdr[off + len - 1] = '\0';
        };

        set_field(0, 100, hdr_name);
        set_octal(100, 8, entry.is_dir ? 0755 : 0644); // mode
        set_octal(108, 8, 0);                           // uid
        set_octal(116, 8, 0);                           // gid
        set_octal(124, 12, entry.content.size());       // size
        set_octal(136, 12, 0);                          // mtime = 0 (deterministic)
        hdr[156] = entry.is_dir ? '5' : '0';            // typeflag
        set_field(157, 100, "");                        // linkname
        set_field(257, 6, "ustar");                     // magic
        set_field(263, 2, "00");                        // version
        set_field(265, 32, "");                         // uname
        set_field(297, 32, "");                         // gname
        set_field(329, 8, "");                          // devmajor
        set_field(337, 8, "");                          // devminor
        set_field(345, 155, hdr_prefix);                // prefix

        // Checksum: sum all bytes with the checksum field treated as 8 SPACES
        // (POSIX), then write the space-padded octal value.
        for (int i = 148; i < 156; ++i) hdr[i] = ' ';
        unsigned sum = 0;
        for (auto c : hdr) sum += static_cast<unsigned char>(c);
        char chk[16];
        int cn = snprintf(chk, sizeof(chk), "%o", sum);
        int cstart = 155 - cn;  // right-align within 7 digits, byte 155 = space
        if (cstart < 148) cstart = 148;
        for (int i = 0; i < cn && cstart + i < 155; ++i) hdr[cstart + i] = chk[i];
        hdr[155] = ' ';

        tar.insert(tar.end(), hdr.begin(), hdr.end());
        if (!entry.is_dir && !entry.content.empty()) {
            tar.insert(tar.end(), entry.content.begin(), entry.content.end());
            pad512();
        }
    }
    // Two zero blocks mark end of archive
    tar.insert(tar.end(), 1024, 0);

    // --- Step 3: gzip compress with miniz (raw deflate) ---
    // Gzip header: ID1=0x1f, ID2=0x8b, CM=0x08(deflate), FLG=0, MTIME=0, XFL=0, OS=255(unknown)
    const uint8_t gzip_hdr[] = {0x1f, 0x8b, 0x08, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xff};

    z_stream strm{};
    // -MZ_DEFAULT_WINDOW_BITS = raw deflate (no zlib/adler32 wrapper)
    // 1.4.6 Q-26: check init — a failed init leaves the stream uninitialised and
    // the later deflate calls would operate on garbage.
    int init_rc = mz_deflateInit2(&strm, MZ_DEFAULT_COMPRESSION, Z_DEFLATED,
                                  -MZ_DEFAULT_WINDOW_BITS, 8, Z_DEFAULT_STRATEGY);
    if (init_rc != MZ_OK) {
        throw std::runtime_error("gzip compression init failed (rc=" +
                                 std::to_string(init_rc) + ")");
    }

    mz_ulong bound = mz_deflateBound(&strm, static_cast<mz_ulong>(tar.size()));
    std::vector<uint8_t> deflated(bound);

    strm.next_in = tar.data();
    strm.avail_in = static_cast<mz_uint>(tar.size());
    strm.next_out = deflated.data();
    strm.avail_out = static_cast<mz_uint>(deflated.size());

    int rc = mz_deflate(&strm, MZ_FINISH);
    if (rc != MZ_STREAM_END) {
        mz_deflateEnd(&strm);
        throw std::runtime_error("gzip compression failed (rc=" + std::to_string(rc) + ")");
    }
    mz_deflateEnd(&strm);

    size_t deflated_size = strm.total_out;
    deflated.resize(deflated_size);

    // --- Step 4: write gzip file (header + deflated data + footer) ---
    // Gzip footer: CRC32 (4 bytes LE) + uncompressed size (4 bytes LE, mod 2^32)
    mz_ulong crc = mz_crc32(MZ_CRC32_INIT, tar.data(), tar.size());
    mz_uint32 isize = static_cast<mz_uint32>(tar.size());

    std::vector<uint8_t> gz;
    gz.insert(gz.end(), gzip_hdr, gzip_hdr + sizeof(gzip_hdr));
    gz.insert(gz.end(), deflated.begin(), deflated.end());
    gz.push_back(static_cast<uint8_t>(crc & 0xff));
    gz.push_back(static_cast<uint8_t>((crc >> 8) & 0xff));
    gz.push_back(static_cast<uint8_t>((crc >> 16) & 0xff));
    gz.push_back(static_cast<uint8_t>((crc >> 24) & 0xff));
    gz.push_back(static_cast<uint8_t>(isize & 0xff));
    gz.push_back(static_cast<uint8_t>((isize >> 8) & 0xff));
    gz.push_back(static_cast<uint8_t>((isize >> 16) & 0xff));
    gz.push_back(static_cast<uint8_t>((isize >> 24) & 0xff));

    // Atomic write
    fs::create_directories(output_file.parent_path());
    // 1.5.0-dev.12 (A-12): unique temp name — two concurrent packs of the same
    // output used to write the same "<archive>.tmp".
    static std::atomic<unsigned long long> pack_seq{0};
    auto tmp = output_file.string() + ".tmp" +
               std::to_string(pack_seq.fetch_add(1, std::memory_order_relaxed));
    {
        // 1.5.0: pass the path through std::filesystem::path so libstdc++ uses
        // the wide-character open on Windows — a narrow std::ofstream failed
        // for non-ASCII output directories (the zip writer already used
        // fopen_utf8).
        std::ofstream of(fs::path(tmp), std::ios::binary);
        if (!of) throw std::runtime_error("cannot create: " + tmp);
        of.write(reinterpret_cast<const char*>(gz.data()), gz.size());
        if (!of) throw std::runtime_error("write failed: " + tmp);
    }
    std::error_code ec;
    fs::rename(tmp, output_file, ec);
    if (ec) throw std::runtime_error("rename failed: " + output_file.string());
}

// 1.3.5: Create a .zip from a source directory (miniz zip writer).
// Entry names match create_targz EXACTLY (relative to source_dir, forward
// slashes, sorted) so `pkg install` and other consumers see identical package
// contents regardless of format.
void create_zip(const fs::path& source_dir, const fs::path& output_file) {
    // --- Step 1: walk source_dir and collect sorted entries (same as targz) ---
    auto entries = collect_stage_entries(source_dir);

    // 坑 2: names are built from fs::relative of descendants, so they cannot
    // contain ".." components — verify component-wise anyway (defense in depth,
    // aligned with the extract-side safe_extract_path checks).
    auto safe_zip_name = [](const std::string& n) -> bool {
        if (n.empty() || n[0] == '/') return false;
        size_t start = 0;
        for (;;) {
            auto slash = n.find('/', start);
            std::string comp = n.substr(start,
                slash == std::string::npos ? std::string::npos : slash - start);
            if (comp == ".." || comp == ".") return false;
            if (slash == std::string::npos) break;
            start = slash + 1;
        }
        return true;
    };

    // --- Step 2: write the zip via miniz ---
    // 1.4.2 F-20: open the output ourselves (wide CRT on Windows) and use the
    // miniz cfile writer — its *_file variant takes a narrow path.
    // 1.4.6 Q-24: write to a temp and rename into place, matching create_targz.
    // The old direct write truncated an existing archive before it was known
    // whether the new one could be produced.
    fs::path tmp_out = output_file;
    tmp_out += ".tmp";
    fs::create_directories(output_file.parent_path());
    FILE* out_file = fopen_utf8(tmp_out, "wb");
    if (!out_file) {
        throw std::runtime_error("failed to create ZIP: " + output_file.string());
    }
    mz_zip_archive zip{};
    if (!mz_zip_writer_init_cfile(&zip, out_file, 0)) {
        std::fclose(out_file);
        std::error_code ec;
        fs::remove(tmp_out, ec);
        throw std::runtime_error("failed to create ZIP: " + output_file.string());
    }
    bool ok = true;
    for (auto& e : entries) {
        if (!safe_zip_name(e.name)) { ok = false; break; }
        if (e.is_dir) {
            ok = mz_zip_writer_add_mem(&zip, e.name.c_str(), nullptr, 0,
                                       MZ_NO_COMPRESSION);
        } else {
            ok = mz_zip_writer_add_mem(&zip, e.name.c_str(),
                                       e.content.empty() ? nullptr : e.content.data(),
                                       e.content.size(), MZ_DEFAULT_COMPRESSION);
        }
        if (!ok) break;
    }
    if (ok) ok = mz_zip_writer_finalize_archive(&zip);
    mz_zip_writer_end(&zip);   // frees allocations (the FILE* is ours to close)
    std::fclose(out_file);
    if (!ok) {
        std::error_code rm_ec;
        fs::remove(tmp_out, rm_ec);  // best-effort cleanup of a partial archive
        throw std::runtime_error("failed to write ZIP: " + output_file.string());
    }
    atomic_rename(tmp_out, output_file);   // publish atomically
}

// ===================================================================
// Archive extraction
// ===================================================================

// 1.1.2 S1: 解压输出大小上限，防止 zip-bomb（解压后数据超过该值直接拒绝）。
// tar.gz 路径先把整个解压结果读进内存，故必须有界。
constexpr size_t MAX_DECOMPRESSED_SIZE = size_t(1) << 30; // 1 GiB

// 1.2.0-dev.11: 下载大小上限（与解压上限一致）——恶意/异常服务器不能无限灌数据。
constexpr uint64_t MAX_DOWNLOAD_SIZE = size_t(1) << 30;   // 1 GiB

// 1.1.3 S2: 校验包/项目名可作为单一路径段使用。拒绝规则与 safe_extract_path 同口径
// （路径分隔符、盘符、绝对路径、`.`/`..`、隐藏前缀），非法即抛 runtime_error。
void validate_pkg_name(const std::string& name) {
    if (name.empty() || name == "." || name == "..") {
        throw std::runtime_error("invalid package name: " + name);
    }
    if (name.find('/') != std::string::npos || name.find('\\') != std::string::npos) {
        throw std::runtime_error("invalid package name: " + name);  // 路径分隔符
    }
    if (name.find(':') != std::string::npos) {
        throw std::runtime_error("invalid package name: " + name);  // 盘符
    }
    if (name[0] == '/' || name[0] == '\\' || name[0] == '.') {
        throw std::runtime_error("invalid package name: " + name);  // 绝对 / 隐藏
    }
}

// 1.1.2 S1: 把归档条目名解析为 dest 内的安全目标路径。
// 归档条目名是不可信输入，须同时防三种逃逸：
//   - `..` 分量（`../evil`、`..\evil`）——`\` 与 `/` 一律视为分隔符处理；
//   - 绝对路径（以 `/` 或 `\` 开头，POSIX 下 operator/ 会整体替换 dest）；
//   - 盘符 / UNC（`C:\...`、`\\server\share`，仅 Windows 有意义，统一拒绝）。
// 最后再经 lexically_normal 做一次目录边界兜底检查，任何一步违规抛 runtime_error。
static fs::path safe_extract_path(const fs::path& dest, std::string_view entry) {
    std::string name(entry);

    // 盘符（`C:`）与 UNC 前缀（`\\server` / `//server`）
    if (name.size() >= 2 && std::isalpha(static_cast<unsigned char>(name[0])) && name[1] == ':') {
        throw std::runtime_error("unsafe path in archive: " + name);
    }
    if (name.compare(0, 2, "\\\\") == 0 || name.compare(0, 2, "//") == 0) {
        throw std::runtime_error("unsafe path in archive: " + name);
    }

    // 绝对路径
    if (!name.empty() && (name.front() == '/' || name.front() == '\\')) {
        throw std::runtime_error("unsafe path in archive: " + name);
    }

    // 按 `/` 与 `\` 切分，拒绝任何 `..` 分量（`.`. 分量无害，normalize 时消除）
    std::string component;
    for (size_t i = 0; i <= name.size(); ++i) {
        char c = (i < name.size()) ? name[i] : '\0';
        if (i == name.size() || c == '/' || c == '\\') {
            if (component == "..") {
                throw std::runtime_error("unsafe path in archive: " + name);
            }
            component.clear();
        } else {
            component += c;
        }
    }

    // 兜底：normalize 后必须仍在 dest 之内（前缀 + 目录边界，防上述检查漏判）
    fs::path joined = (dest / name).lexically_normal();
    std::string jp = joined.generic_string();
    std::string dp = dest.lexically_normal().generic_string();
    // 1.4.11 Q4-46: normalize the destination before the prefix compare — a
    // dest of "." or "out/" used to reject every (in fact safe) entry.
    while (dp.size() > 1 && (dp.back() == '/' || dp.back() == '\\')) dp.pop_back();
    if (dp == ".") dp.clear();
    if (!dp.empty()) {
        if (jp.size() < dp.size() ||
            jp.compare(0, dp.size(), dp) != 0 ||
            (jp.size() > dp.size() && jp[dp.size()] != '/')) {
            throw std::runtime_error("unsafe path in archive: " + name);
        }
    }
    return joined;
}

// 1.4.2 F-23: containment check for repo index.toml paths. `child` may be
// relative (resolved against `parent`); anything that normalizes outside
// `parent` — a `..` escape, an absolute path, a drive letter or a UNC prefix —
// is rejected. Comparison folds case on Windows.
bool is_path_within(const fs::path& child, const fs::path& parent) {
    if (child.empty()) return false;
    fs::path base = fs::absolute(parent).lexically_normal();
    fs::path combined = child.is_absolute() ? child.lexically_normal()
                                            : (base / child).lexically_normal();
    std::string needle = combined.generic_string();
    std::string hay = base.generic_string();
#ifdef EZMK_WIN
    auto fold = [](std::string s) {
        for (auto& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        return s;
    };
    needle = fold(needle);
    hay = fold(hay);
#endif
    while (hay.size() > 1 && hay.back() == '/') hay.pop_back();
    if (needle == hay) return true;
    return needle.size() > hay.size() && needle.compare(0, hay.size(), hay) == 0 &&
           needle[hay.size()] == '/';
}

void extract_zip(const fs::path& archive, const fs::path& dest) {
    // 1.4.2 F-20: open the archive ourselves (UTF-8 path → FILE* with the wide
    // CRT on Windows) and hand the stream to miniz — miniz's *_file APIs take a
    // narrow filename, so non-ASCII archive paths never opened.
    FILE* archive_file = fopen_utf8(archive, "rb");
    if (!archive_file) {
        throw std::runtime_error("failed to open ZIP: " + archive.string());
    }
    mz_zip_archive zip{};
    if (!mz_zip_reader_init_cfile(&zip, archive_file, 0, 0)) {
        std::fclose(archive_file);
        throw std::runtime_error("failed to open ZIP: " + archive.string());
    }
    mz_uint num = mz_zip_reader_get_num_files(&zip);
    // 1.1.2 S1: ensure mz_zip_reader_end() runs even when a malicious entry name
    // makes safe_extract_path throw — otherwise the reader's FILE* leaks and the
    // archive stays locked on Windows, so callers can't delete it.
    try {
        // 1.1.2 S1: zip-bomb 防护 —— 累计解压总量（与 targz 的 kMaxDecompressedSize
        // 上限同口径）；目录条目不占配额。m_uncomp_size 是 uint64，size_t 均为 64 位。
        size_t total = 0;
        for (mz_uint i = 0; i < num; ++i) {
            mz_zip_archive_file_stat stat{};
            if (!mz_zip_reader_file_stat(&zip, i, &stat)) continue;
            // 单条目解压大小不得超过 1 GiB（miniz 只把 m_uncomp_size 声明为 uint32，
            // 但 stat 里已是 uint64；伪造中央目录即可声称任意大小，须在解压前拦截）
            if (stat.m_uncomp_size > MAX_DECOMPRESSED_SIZE) {
                throw std::runtime_error("zip entry exceeds size limit: " + std::string(stat.m_filename));
            }
            fs::path out = safe_extract_path(dest, stat.m_filename);
            if (mz_zip_reader_is_file_a_directory(&zip, i)) {
                fs::create_directories(out);
            } else {
                // 累计总量同样限 1 GiB；用减法判断防 total 溢出（每条已限 ≤ 1 GiB）
                if (stat.m_uncomp_size > MAX_DECOMPRESSED_SIZE - total) {
                    throw std::runtime_error("zip archive exceeds total size limit");
                }
                total += stat.m_uncomp_size;
                fs::create_directories(out.parent_path());
                // 1.4.2 F-20: write through our own（宽路径）FILE* — miniz's
                // *_to_file helper takes a narrow name and fails on non-ASCII.
                FILE* out_file = fopen_utf8(out, "wb");
                if (!out_file ||
                    !mz_zip_reader_extract_to_callback(&zip, i, zip_write_cb,
                                                       out_file, 0)) {
                    if (out_file) std::fclose(out_file);
                    // 1.4.6 Q-01: the enclosing catch closes the reader and the
                    // archive FILE exactly once. Closing here too double-fclose()d
                    // the same FILE* — UB (freed/recycled CRT stream, or an
                    // unrelated fd reused by a -jN thread).
                    throw std::runtime_error("failed to extract: " + std::string(stat.m_filename));
                }
                std::fclose(out_file);
            }
        }
    } catch (...) {
        mz_zip_reader_end(&zip);
        std::fclose(archive_file);
        throw;
    }
    mz_zip_reader_end(&zip);
    std::fclose(archive_file);
}

// Gzip header parsing: returns offset to start of deflate data
static size_t skip_gzip_header(const uint8_t* data, size_t len) {
    if (len < 10 || data[0] != 0x1f || data[1] != 0x8b || data[2] != 0x08) {
        throw std::runtime_error("not a valid gzip file");
    }
    size_t pos = 10;
    uint8_t flags = data[3];
    if (flags & 0x04) { // FEXTRA
        if (pos + 2 > len) throw std::runtime_error("truncated gzip header");
        uint16_t xlen = data[pos] | (uint16_t(data[pos + 1]) << 8);
        // 1.4.6 Q-22: bound the extra field — the old code let pos run past the
        // buffer, after which decompression silently produced an empty result.
        if (pos + 2 + xlen > len) throw std::runtime_error("truncated gzip header");
        pos += 2 + xlen;
    }
    if (flags & 0x08) { // FNAME
        while (pos < len && data[pos] != 0) ++pos;
        if (pos >= len) throw std::runtime_error("truncated gzip header");
        ++pos; // skip null
    }
    if (flags & 0x10) { // FCOMMENT
        while (pos < len && data[pos] != 0) ++pos;
        if (pos >= len) throw std::runtime_error("truncated gzip header");
        ++pos;
    }
    if (flags & 0x02) { // FHCRC
        if (pos + 2 > len) throw std::runtime_error("truncated gzip header");
        pos += 2;
    }
    if (pos > len) throw std::runtime_error("truncated gzip header");
    return pos;
}

void extract_targz(const fs::path& archive, const fs::path& dest) {
    // Read compressed file
    std::string compressed = file_read(archive);
    if (compressed.empty()) throw std::runtime_error("cannot read archive: " + archive.string());

    const auto* src = reinterpret_cast<const uint8_t*>(compressed.data());
    size_t src_len = compressed.size();

    size_t data_off = skip_gzip_header(src, src_len);

    // Decompress with tinfl — gzip uses raw deflate (no zlib header).
    // The gzip header was already stripped by skip_gzip_header.
    std::vector<uint8_t> out;
    // 1.1.2 S1: 初始容量与增长都封顶，超限抛错（防 zip-bomb / OOM）
    size_t initial = compressed.size() * 4;
    out.resize(std::min<size_t>(std::max<size_t>(initial, 1), MAX_DECOMPRESSED_SIZE));
    size_t out_pos = 0;

    tinfl_decompressor inflator{};
    tinfl_init(&inflator);

    bool done = false;
    size_t in_pos = data_off;
    while (in_pos < src_len) {
        size_t in_bytes = src_len - in_pos;
        size_t out_bytes = out.size() - out_pos;
        if (out_bytes == 0) {
            size_t new_size = std::min<size_t>(out.size() * 2, MAX_DECOMPRESSED_SIZE);
            if (new_size <= out_pos) {
                throw std::runtime_error("gzip decompression exceeds size limit");
            }
            out.resize(new_size);
            out_bytes = out.size() - out_pos;
        }

        tinfl_status st = tinfl_decompress(
            &inflator,
            src + in_pos, &in_bytes,
            out.data(), out.data() + out_pos, &out_bytes,
            TINFL_FLAG_USING_NON_WRAPPING_OUTPUT_BUF
        );

        in_pos += in_bytes;
        out_pos += out_bytes;

        if (st == TINFL_STATUS_DONE) { done = true; break; }
        // 1.4.6 Q-05: every negative tinfl status is a hard error. The old code
        // only caught FAILED(-1); FAILED_CANNOT_MAKE_PROGRESS(-4) — returned for
        // a truncated stream without TINFL_FLAG_HAS_MORE_INPUT — fell through and
        // a partial archive was parsed as if complete.
        if (st < 0) {
            throw std::runtime_error("gzip decompression failed");
        }
    }
    if (!done) {
        throw std::runtime_error("gzip decompression failed (truncated stream)");
    }

    out.resize(out_pos);

    // 1.4.11 Q4-47: verify the gzip footer (CRC32 + ISIZE). Raw deflate has no
    // internal checksum, so a bit-flipped archive could otherwise be parsed as
    // valid tar. The footer is the last 8 bytes of the compressed file.
    if (src_len < 8) {
        throw std::runtime_error("truncated gzip stream");
    }
    auto rd32 = [&](size_t off) -> uint32_t {
        return static_cast<uint32_t>(src[off]) |
               (static_cast<uint32_t>(src[off + 1]) << 8) |
               (static_cast<uint32_t>(src[off + 2]) << 16) |
               (static_cast<uint32_t>(src[off + 3]) << 24);
    };
    const uint32_t want_crc = rd32(src_len - 8);
    const uint32_t want_size = rd32(src_len - 4);
    const uint32_t got_crc = static_cast<uint32_t>(
        mz_crc32(MZ_CRC32_INIT, out.data(), out.size()));
    if (got_crc != want_crc ||
        static_cast<uint32_t>(out.size()) != want_size) {
        throw std::runtime_error("gzip checksum mismatch (corrupted archive)");
    }

    // Parse tar from decompressed data
    // Tar format: 512-byte header blocks, each file entry has:
    //   name[100] | mode[8] | uid[8] | gid[8] | size[12] | mtime[12] | chksum[8] | typeflag[1] | linkname[100] | ...
    //   File data follows, padded to 512 bytes.
    //   End of archive: two consecutive zero-filled 512-byte blocks.

    auto octal_to_size = [](const char* s, size_t len) -> size_t {
        // 1.4.6 Q-05: strict octal. s[i] - '0' on a high-bit byte sign-extends
        // to a huge value; a crafted 12-byte size field (e.g. all 0xFF) could
        // overflow the bounds check below. Reject anything outside 0-7.
        size_t v = 0;
        for (size_t i = 0; i < len && s[i] && s[i] != ' '; ++i) {
            if (s[i] < '0' || s[i] > '7')
                throw std::runtime_error("corrupt tar.gz: non-octal size field");
            v = (v << 3) | static_cast<size_t>(s[i] - '0');
        }
        return v;
    };

    size_t off = 0;
    while (off + 512 <= out.size()) {
        const uint8_t* blk = out.data() + off;

        // Check for end-of-archive (all zeros)
        bool all_zero = true;
        for (int i = 0; i < 512; ++i) {
            if (blk[i] != 0) { all_zero = false; break; }
        }
        if (all_zero) {
            // Check for second zero block
            bool all_zero2 = true;
            if (off + 1024 <= out.size()) {
                for (int i = 512; i < 1024; ++i) {
                    if (out[off + i] != 0) { all_zero2 = false; break; }
                }
            }
            if (all_zero2) break; // normal end
            break;
        }

        std::string name(reinterpret_cast<const char*>(blk), std::min(size_t(100), out.size() - off));
        name = name.c_str(); // trim at null
        // 1.2.0-dev.11: ustar long names use the prefix field (offset 345,
        // 155 bytes) + name — create_targz writes it, extraction must read it
        // back or packed deep include trees extract truncated.
        std::string prefix(reinterpret_cast<const char*>(blk + 345),
                           std::min(size_t(155), out.size() - (off + 345)));
        prefix = prefix.c_str();
        if (!prefix.empty()) name = prefix + "/" + name;
        size_t fsize = octal_to_size(reinterpret_cast<const char*>(blk + 124), 12);
        char typeflag = static_cast<char>(blk[156]);

        off += 512;

        // 1.2.0-dev.11: a size field beyond the remaining data means a corrupt
        // or truncated archive — fail loudly instead of silently skipping.
        // 1.4.6 Q-05: subtract (off <= out.size() here) so a crafted huge fsize
        // cannot wrap the addition around the check.
        if (fsize > out.size() - off) {
            throw std::runtime_error("corrupt tar.gz: entry '" + name +
                                     "' size exceeds archive data");
        }

        if (typeflag == '0' || typeflag == '\0') {
            // Regular file
            fs::path outpath = safe_extract_path(dest, name);
            fs::create_directories(outpath.parent_path());
            std::ofstream fout(outpath, std::ios::binary);
            // 1.4.6 Q-25: a failed open/write must not silently produce a
            // missing or truncated file.
            if (!fout)
                throw std::runtime_error("cannot write extracted file: " + outpath.string());
            fout.write(reinterpret_cast<const char*>(out.data() + off),
                       static_cast<std::streamsize>(fsize));
            if (!fout)
                throw std::runtime_error("failed writing extracted file: " + outpath.string());
        } else if (typeflag == '5') {
            // Directory
            fs::create_directories(safe_extract_path(dest, name));
        }
        // Skip data, rounded up to 512
        off += (fsize + 511) & ~511ULL;
    }
}

void extract_archive(const fs::path& archive, const fs::path& dest) {
    auto ext = archive.extension().string();
    auto name = archive.filename().string();
    // Handle .tar.gz
    auto ends_with = [](const std::string& s, const std::string& suffix) {
        return s.size() >= suffix.size() && s.compare(s.size() - suffix.size(), suffix.size(), suffix) == 0;
    };
    if (ends_with(name, ".tar.gz") || ends_with(name, ".tgz")) {
        extract_targz(archive, dest);
    } else if (ext == ".zip") {
        extract_zip(archive, dest);
    } else {
        throw std::runtime_error("unsupported archive format: " + archive.string());
    }
}

// 1.2.0-dev.11: see header comment.
fs::path find_package_archive(const fs::path& build_dir,
                              const std::string& pkg_name) {
    fs::path canonical_a  = build_dir / ("lib" + pkg_name + ".a");
    fs::path canonical_lib = build_dir / ("lib" + pkg_name + ".lib");
    if (file_exists(canonical_a)) return canonical_a;
    if (file_exists(canonical_lib)) return canonical_lib;
    std::vector<fs::path> candidates;
    if (file_exists(build_dir)) {
        for (auto& e : fs::directory_iterator(build_dir)) {
            auto ext = e.path().extension().string();
            if (ext == ".a" || ext == ".lib") candidates.push_back(e.path());
        }
    }
    if (candidates.empty()) return {};
    std::sort(candidates.begin(), candidates.end());
    return candidates.front();
}

// ===================================================================
// HTTP download
// ===================================================================

static void download_once(std::string_view url_sv, const fs::path& dest) {
    std::string url(url_sv);
    const auto& net = ezmk::config::runtime_config().settings;

#ifdef EZMK_WIN
    // Parse URL
    bool https = false;
    std::string host, path = "/";

    auto starts_with = [](const std::string& s, const std::string& prefix) {
        return s.size() >= prefix.size() && s.compare(0, prefix.size(), prefix) == 0;
    };
    if (starts_with(url, "https://")) {
        https = true;
        url = url.substr(8);
    } else if (starts_with(url, "http://")) {
        url = url.substr(7);
    }

    size_t slash = url.find('/');
    if (slash != std::string::npos) {
        path = url.substr(slash);
        host = url.substr(0, slash);
    } else {
        host = url;
    }

    // 1.4.11 Q4-45: split userinfo and port out of the authority —
    // WinHttpConnect expects a bare hostname plus a numeric port, but the old
    // code passed the whole "host:port" and let resolution fail.
    INTERNET_PORT port = https ? INTERNET_DEFAULT_HTTPS_PORT
                               : INTERNET_DEFAULT_HTTP_PORT;
    auto at = host.rfind('@');
    if (at != std::string::npos) host = host.substr(at + 1);
    auto colon = host.rfind(':');
    if (colon != std::string::npos && host.find(']') == std::string::npos) {
        std::string port_str = host.substr(colon + 1);
        if (!port_str.empty()) {
            try {
                int p = std::stoi(port_str);
                if (p > 0 && p <= 65535) port = static_cast<INTERNET_PORT>(p);
            } catch (...) { /* leave the default port */ }
            host = host.substr(0, colon);
        }
    }

    std::wstring whost(host.begin(), host.end());
    std::wstring wpath(path.begin(), path.end());

    HINTERNET h_session = WinHttpOpen(
        L"EazyMake/1.0",
        WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
        WINHTTP_NO_PROXY_NAME,
        WINHTTP_NO_PROXY_BYPASS, 0);
    if (!h_session) throw std::runtime_error("WinHttpOpen failed");
    if (net.network_timeout > 0) {
        const int ms = net.network_timeout * 1000;
        WinHttpSetTimeouts(h_session, ms, ms, ms, ms);
    }
    if (!net.proxy.empty()) {
        std::wstring wproxy = utf8_to_wide(net.proxy);
        WINHTTP_PROXY_INFO pi{};
        pi.dwAccessType = WINHTTP_ACCESS_TYPE_NAMED_PROXY;
        pi.lpszProxy = const_cast<wchar_t*>(wproxy.c_str());
        WinHttpSetOption(h_session, WINHTTP_OPTION_PROXY, &pi, sizeof(pi));
    }

    HINTERNET h_connect = WinHttpConnect(h_session, whost.c_str(), port, 0);
    if (!h_connect) {
        WinHttpCloseHandle(h_session);
        throw std::runtime_error("WinHttpConnect failed");
    }

    HINTERNET h_request = WinHttpOpenRequest(h_connect, L"GET", wpath.c_str(),
        nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
        https ? WINHTTP_FLAG_SECURE : 0);
    if (!h_request) {
        WinHttpCloseHandle(h_connect);
        WinHttpCloseHandle(h_session);
        throw std::runtime_error("WinHttpOpenRequest failed");
    }

    BOOL ok = WinHttpSendRequest(h_request, WINHTTP_NO_ADDITIONAL_HEADERS, 0,
        WINHTTP_NO_REQUEST_DATA, 0, 0, 0);
    if (!ok) {
        WinHttpCloseHandle(h_request);
        WinHttpCloseHandle(h_connect);
        WinHttpCloseHandle(h_session);
        throw std::runtime_error("WinHttpSendRequest failed");
    }

    ok = WinHttpReceiveResponse(h_request, nullptr);
    if (!ok) {
        WinHttpCloseHandle(h_request);
        WinHttpCloseHandle(h_connect);
        WinHttpCloseHandle(h_session);
        throw std::runtime_error("WinHttpReceiveResponse failed");
    }

    // Check HTTP status code — reject non-2xx responses
    {
        DWORD status_code = 0;
        DWORD status_code_size = sizeof(status_code);
        if (WinHttpQueryHeaders(h_request,
                WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                WINHTTP_HEADER_NAME_BY_INDEX,
                &status_code, &status_code_size, WINHTTP_NO_HEADER_INDEX)) {
            if (status_code < 200 || status_code >= 300) {
                WinHttpCloseHandle(h_request);
                WinHttpCloseHandle(h_connect);
                WinHttpCloseHandle(h_session);
                throw std::runtime_error(
                    "download failed: HTTP " + std::to_string(status_code) +
                    " for " + std::string(url_sv));
            }
        }
        // If QueryHeaders fails, continue anyway (conservative — the server
        // might not support this query, but we already have a response)
    }

    // Read response
    fs::create_directories(dest.parent_path());
    std::ofstream fout(dest, std::ios::binary);

    // 1.2.0-dev.11: cap the download (mirrors the 1 GiB extract limit) and
    // check the output stream — a malicious/broken server must not fill the
    // disk, and a failed open/write must not silently leave a half file.
    uint64_t total = 0;
    DWORD dw_size = 0;
    DWORD dw_downloaded = 0;
    char buf[8192];
    bool write_ok = fout.good();
    bool read_ok = true;
    for (;;) {
        dw_size = 0;
        // 1.4.6 Q-06: a failed query/read is a real error — the old code left
        // dwSize at 0, exited the loop and reported success on a dropped
        // connection (truncated file accepted as a complete download).
        if (!WinHttpQueryDataAvailable(h_request, &dw_size)) { read_ok = false; break; }
        if (dw_size == 0) break;   // end of response
        DWORD to_read = (dw_size < sizeof(buf)) ? dw_size : sizeof(buf);
        if (!WinHttpReadData(h_request, buf, to_read, &dw_downloaded)) { read_ok = false; break; }
        if (dw_downloaded == 0) break;
        // Count every received byte (even after a write failure) so the cap
        // cannot be bypassed by a broken output stream.
        total += dw_downloaded;
        if (total > MAX_DOWNLOAD_SIZE) {
            fout.close();
            std::error_code ec;
            fs::remove(dest, ec);
            WinHttpCloseHandle(h_request);
            WinHttpCloseHandle(h_connect);
            WinHttpCloseHandle(h_session);
            throw std::runtime_error("download exceeds size limit");
        }
        if (write_ok) {
            fout.write(buf, dw_downloaded);
            write_ok = fout.good();
        }
    }
    fout.close();
    if (!read_ok) {
        std::error_code ec;
        fs::remove(dest, ec);
        WinHttpCloseHandle(h_request);
        WinHttpCloseHandle(h_connect);
        WinHttpCloseHandle(h_session);
        throw std::runtime_error("download failed while reading the response");
    }
    if (!write_ok) {
        std::error_code ec;
        fs::remove(dest, ec);
        WinHttpCloseHandle(h_request);
        WinHttpCloseHandle(h_connect);
        WinHttpCloseHandle(h_session);
        throw std::runtime_error("failed to write download to: " + dest.string());
    }

    WinHttpCloseHandle(h_request);
    WinHttpCloseHandle(h_connect);
    WinHttpCloseHandle(h_session);

#else
    // Fallback: use curl command — escape single quotes in both URL and dest path.
    // Single-quote style: break out of quotes, insert escaped quote, re-enter quotes.
    auto escape_sq = [](const std::string& s) -> std::string {
        std::string r;
        for (char c : s) {
            if (c == '\'') r += "'\\''";
            else r += c;
        }
        return r;
    };
    std::string escaped_url = escape_sq(url);
    std::string escaped_dest = escape_sq(dest.string());
    std::string cmd = "curl -sL --fail --max-filesize 1073741824";
    if (net.network_timeout > 0) {
        cmd += " --max-time " + std::to_string(net.network_timeout);
    }
    if (!net.proxy.empty()) {
        cmd += " --proxy '" + escape_sq(net.proxy) + "'";
    }
    cmd += " -o '" + escaped_dest +
                      "' '" + escaped_url + "'";
    auto res = run_command(cmd);
    if (res.exit_code != 0) {
        throw std::runtime_error("download failed: " + res.err);
    }
#endif
}

// ===================================================================
// Process
// ===================================================================

// 1.1.2: int overload (backward compat) forwards to the RunOptions version.
ProcResult run_command(const std::string& cmd, int timeout_sec) {
    RunOptions opts;
    opts.timeout_sec = timeout_sec;
    return run_command(cmd, opts);
}

#ifdef EZMK_WIN
// Build an environment block (double-null-terminated "K=V\0...") that is the
// current process environment with `extra` applied (keys added or replaced).
// Returns an empty vector when extra is empty → caller passes nullptr (inherit).
// The child gets a private environment, so no parent-global mutation / race.
// 1.4.2 F-20: WIDE block (GetEnvironmentStringsW) — the ANSI variant mangled
// non-ASCII values and could not be passed to CreateProcessW.
static std::vector<wchar_t> build_env_block(const std::map<std::string, std::string>& extra) {
    std::vector<wchar_t> block;
    if (extra.empty()) return block;
    // 1.5.0-dev.12 (A-06): Windows environment variable names are
    // case-insensitive. The old case-sensitive lookup left the inherited
    // "PATH" in the block while appending vcvars' "Path", so the child could
    // resolve the stale value (cl/link then missed the vcvars tools).
    auto fold = [](std::string s) {
        for (char& c : s) {
            c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        }
        return s;
    };
    std::set<std::string> extra_keys;
    for (const auto& kv : extra) extra_keys.insert(fold(kv.first));
    wchar_t* env = GetEnvironmentStringsW();
    if (env) {
        for (wchar_t* p = env; *p; p += wcslen(p) + 1) {
            std::string entry = wide_to_utf8(p);
            auto eq = entry.find('=');
            std::string key = (eq == std::string::npos) ? entry : entry.substr(0, eq);
            if (extra_keys.find(fold(key)) == extra_keys.end()) {
                block.insert(block.end(), p, p + wcslen(p));
                block.push_back(L'\0');
            }
            // else: replaced by `extra` below
        }
        FreeEnvironmentStringsW(env);
    }
    for (auto& [k, v] : extra) {
        std::wstring entry = utf8_to_wide(k + "=" + v);
        block.insert(block.end(), entry.begin(), entry.end());
        block.push_back(L'\0');
    }
    block.push_back(L'\0');
    return block;
}
#endif

ProcResult run_command(const std::string& cmd, const RunOptions& opts) {
    ProcResult result{};
#ifdef EZMK_WIN
    HANDLE h_read_out, h_write_out, h_read_err, h_write_err;
    SECURITY_ATTRIBUTES sa = { sizeof(SECURITY_ATTRIBUTES), nullptr, TRUE };

    // 1.4.6 Q-26: check CreatePipe — the old code passed uninitialised HANDLEs
    // to CreateProcess on failure.
    if (!CreatePipe(&h_read_out, &h_write_out, &sa, 0)) {
        result.exit_code = 1;
        result.err = "failed to create stdout pipe for command";
        return result;
    }
    SetHandleInformation(h_read_out, HANDLE_FLAG_INHERIT, 0);
    if (!CreatePipe(&h_read_err, &h_write_err, &sa, 0)) {
        CloseHandle(h_read_out);
        CloseHandle(h_write_out);
        result.exit_code = 1;
        result.err = "failed to create stderr pipe for command";
        return result;
    }
    SetHandleInformation(h_read_err, HANDLE_FLAG_INHERIT, 0);

    STARTUPINFOW si{};
    si.cb = sizeof(STARTUPINFOW);
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdOutput = h_write_out;
    si.hStdError  = h_write_err;
    // 1.5.0: STARTF_USESTDHANDLES makes the child take ALL three standard
    // handles from STARTUPINFO. hStdInput used to stay null, so every child
    // started through run_command had an invalid stdin (interactive programs
    // launched by `ezmk run` / `watch --run` failed their first read).
    si.hStdInput = GetStdHandle(STD_INPUT_HANDLE);

    PROCESS_INFORMATION pi{};
    // 1.4.2 F-20: the command line is UTF-8 throughout ezmk — convert it (and
    // cwd/env) to UTF-16 and spawn with CreateProcessW, so non-ASCII paths and
    // arguments survive instead of being reinterpreted as cp936 bytes.
    std::wstring wcmd = utf8_to_wide(cmd);
    std::vector<wchar_t> cmd_line_buf(wcmd.begin(), wcmd.end());
    cmd_line_buf.push_back(L'\0');

    // 1.1.2: optional working directory + private environment block
    std::wstring cwd_str = opts.cwd.empty() ? std::wstring()
                                            : utf8_to_wide(opts.cwd.string());
    LPCWSTR cwd_ptr = cwd_str.empty() ? nullptr : cwd_str.c_str();
    std::vector<wchar_t> env_block = build_env_block(opts.env);
    LPVOID env_ptr = env_block.empty() ? nullptr : env_block.data();

    // 1.4.2 F-20: a Unicode environment block MUST be paired with
    // CREATE_UNICODE_ENVIRONMENT — without the flag CreateProcessW interprets
    // the block as ANSI and fails with ERROR_INVALID_PARAMETER (87).
    DWORD creation_flags = env_block.empty() ? 0 : CREATE_UNICODE_ENVIRONMENT;

    if (CreateProcessW(nullptr, cmd_line_buf.data(), nullptr, nullptr, TRUE,
                       creation_flags, env_ptr, cwd_ptr, &si, &pi)) {
        CloseHandle(h_write_out);
        CloseHandle(h_write_err);

        // Drain whatever is currently available without blocking (non-blocking
        // reads via PeekNamedPipe). A normal child that exits flushes its own
        // handles; a child that spawns grandchildren may hold the pipe open
        // longer than we wait — but we must never block here, or a hung child
        // would defeat the timeout.
        auto drain_pipe = [](HANDLE h_pipe, std::string& sink) {
            for (;;) {
                DWORD avail = 0;
                if (!PeekNamedPipe(h_pipe, nullptr, 0, nullptr, &avail, nullptr)) break;
                if (avail == 0) break;
                char buf[4096];
                DWORD n = avail > sizeof(buf) - 1 ? sizeof(buf) - 1 : avail;
                if (!ReadFile(h_pipe, buf, n, &n, nullptr) || n == 0) break;
                sink.append(buf, n);
            }
        };

        auto deadline = std::chrono::steady_clock::now();
        if (opts.timeout_sec > 0) deadline += std::chrono::seconds(opts.timeout_sec);
        for (;;) {
            drain_pipe(h_read_out, result.out);
            drain_pipe(h_read_err, result.err);

            DWORD wr = WaitForSingleObject(pi.hProcess, 25);
            if (wr == WAIT_OBJECT_0) break;           // child exited
            if (wr != WAIT_TIMEOUT) break;            // wait failed
            if (opts.timeout_sec > 0 && std::chrono::steady_clock::now() >= deadline) {
                TerminateProcess(pi.hProcess, 1);
                WaitForSingleObject(pi.hProcess, INFINITE);
                result.timed_out = true;
                break;
            }
        }
        // Final drain: the child has exited, capture whatever remains buffered.
        drain_pipe(h_read_out, result.out);
        drain_pipe(h_read_err, result.err);

        DWORD child_exit_code = 0;
        GetExitCodeProcess(pi.hProcess, &child_exit_code);
        result.exit_code = static_cast<int>(child_exit_code);

        CloseHandle(pi.hProcess);
        CloseHandle(pi.hThread);
    } else {
        // CreateProcess failed — command not found or not executable
        result.exit_code = 1;
        // 1.4.0-dev.5: the write ends of both pipes leak here (only the read
        // handles were closed). Close them too — every failed spawn (missing
        // git, toolchain probe of a nonexistent compiler) would leak 2 handles.
        CloseHandle(h_write_out);
        CloseHandle(h_write_err);
    }
    CloseHandle(h_read_out);
    CloseHandle(h_read_err);
#else
    // Use temporary files to capture stdout and stderr separately.
    // Respect $TMPDIR; fall back to /tmp (POSIX).
    const char* tmpdir = std::getenv("TMPDIR");
    std::string tmp_prefix = tmpdir ? std::string(tmpdir) : "/tmp";
    if (!tmp_prefix.empty() && tmp_prefix.back() != '/') tmp_prefix += '/';

    std::string out_tmpl = tmp_prefix + "ezmk_stdout_XXXXXX";
    std::string err_tmpl = tmp_prefix + "ezmk_stderr_XXXXXX";
    // mkstemp modifies the buffer in-place; use &out_tmpl[0] (C++11 guarantees
    // contiguous storage for std::string).
    int out_fd = mkstemp(&out_tmpl[0]);
    int err_fd = mkstemp(&err_tmpl[0]);
    if (out_fd < 0 || err_fd < 0) {
        if (out_fd >= 0) { close(out_fd); unlink(out_tmpl.c_str()); }
        if (err_fd >= 0) { close(err_fd); unlink(err_tmpl.c_str()); }
        // 1.4.0-dev.5: a failed mkstemp must not look like a successful run
        // (exit_code 0 made callers like git_available() report success).
        result.exit_code = 1;
        result.err = "failed to create temporary files for command output";
        return result;
    }

    // Wrap the user command in a brace group so our stdout/stderr redirections
    // apply to the whole command. Appending "1>out 2>err" directly composes
    // incorrectly with any fd redirection inside `cmd` (e.g. `echo x >&2` would
    // otherwise land in the stdout capture because the later `1>out` overrides
    // the user's `>&2`). The group makes the outer redirections authoritative.
    // 1.4.6 Q-21: quote the redirect targets — TMPDIR may contain spaces or
    // shell metacharacters.
    // 1.5.4 Q-02: close the brace group with a newline, not " ; }". POSIX
    // shells reject `{ cmd & ; }` (two separators in a row) — every
    // backgrounded command failed to parse before it ever ran. A newline is
    // also valid after a trailing `# comment`, which the old form commented
    // out together with the closing brace.
    std::string cmd2 = "{ " + cmd + "\n} 1>\"" +
                       escape_shell_arg(out_tmpl) + "\" 2>\"" +
                       escape_shell_arg(err_tmpl) + "\"";

    // 1.4.11 Q4-01: build the merged child environment BEFORE fork(). Calling
    // setenv() in the forked child is not async-signal-safe (it may malloc), and
    // a multi-threaded -jN parent can have a sibling holding the allocator lock
    // at fork time — the child would then deadlock before exec.
    std::vector<std::string> env_storage;
    std::vector<char*> envp;
    if (!opts.env.empty()) {
#if defined(__APPLE__)
        // macOS has no linkable 'environ' symbol; the C runtime exposes it via
        // _NSGetEnviron() (crt_externs.h).
        char** env_begin = *_NSGetEnviron();
#else
        char** env_begin = environ;
#endif
        for (char** e = env_begin; e && *e; ++e) {
            std::string entry(*e);
            auto eq = entry.find('=');
            if (eq != std::string::npos && opts.env.count(entry.substr(0, eq)))
                continue;  // overridden below
            env_storage.push_back(std::move(entry));
        }
        for (auto& [k, v] : opts.env) env_storage.push_back(k + "=" + v);
        envp.reserve(env_storage.size() + 1);
        for (auto& s : env_storage) envp.push_back(const_cast<char*>(s.c_str()));
        envp.push_back(nullptr);
    }

    pid_t pid = fork();
    if (pid == 0) {
        // Child: apply cwd + extra env BEFORE exec — fork() copy-on-write means
        // these only affect the child, so no parent-global mutation / race.
        // (1.1.2 C4/C7: this is how run_script cwd and SOURCE_DATE_EPOCH reach
        // the child without process-global setenv in a multi-threaded build.)
        //
        // 1.4.2 F-37: for timed commands, put the child in its own process
        // group so the timeout can kill the whole subtree (`sh -c "a | b"` left
        // grandchildren running when only the shell was signalled, and those
        // grandchildren kept the output temp files open). Only done when a
        // timeout is set — otherwise the child stays in ezmk's group and a
        // terminal Ctrl+C still reaches it directly, exactly as before.
        if (opts.timeout_sec > 0) setpgid(0, 0);
        if (!opts.cwd.empty() && chdir(opts.cwd.string().c_str()) != 0) {
            _exit(126); // chdir failed
        }
        // 1.4.11 Q4-01: no setenv() here — the merged environment was built
        // before fork() and is handed to execve() (async-signal-safe).
        // Bind stdout/stderr to the temp files, then exec the shell.
        dup2(out_fd, STDOUT_FILENO);
        dup2(err_fd, STDERR_FILENO);
        close(out_fd);
        close(err_fd);
        if (!envp.empty()) {
            char* const argv[] = {const_cast<char*>("sh"),
                                  const_cast<char*>("-c"),
                                  const_cast<char*>(cmd2.c_str()), nullptr};
            execve("/bin/sh", argv, envp.data());
        } else {
            execl("/bin/sh", "sh", "-c", cmd2.c_str(), (char*)nullptr);
        }
        _exit(127); // exec failed
    } else if (pid > 0) {
        // 1.4.2 F-37: parent closes its copies of the write ends exactly once
        // (the old code closed them here AND at the end — a double close() that
        // could hit an unrelated fd reused by another -jN thread in between).
        close(out_fd);
        close(err_fd);

        // 1.4.2 F-37: race-free group setup — both sides call setpgid so the
        // group exists no matter which one runs first (the child may already
        // have exec'd before we get here, which makes the parent's call fail
        // with EACCES; that is expected and harmless).
        if (opts.timeout_sec > 0) setpgid(pid, pid);

        int status = 0;
        bool reaped = false;
        if (opts.timeout_sec > 0) {
            // Poll waitpid (WNOHANG) against a deadline; SIGKILL on timeout.
            auto deadline = std::chrono::steady_clock::now()
                + std::chrono::seconds(opts.timeout_sec);
            bool timed_out = false;
            for (;;) {
                pid_t r = waitpid(pid, &status, WNOHANG);
                if (r == pid) { reaped = true; break; }
                if (r < 0) {
                    // 1.5.0-dev.12 (A-07): a signal (EINTR) must retry, not
                    // silently report exit code 0. Any other failure means the
                    // status is unknown — fail the command.
                    if (errno == EINTR) continue;
                    result.exit_code = 1;
                    break;
                }
                if (std::chrono::steady_clock::now() >= deadline) {
                    // 1.4.2 F-37: kill the whole process group (falls back to
                    // the shell itself if the group is already gone).
                    if (kill(-pid, SIGKILL) != 0) kill(pid, SIGKILL);
                    pid_t kr;
                    do { kr = waitpid(pid, &status, 0); } while (kr < 0 && errno == EINTR);
                    result.exit_code = 1;
                    result.timed_out = true;
                    timed_out = true;
                    break;
                }
                std::this_thread::sleep_for(std::chrono::milliseconds(50));
            }
            if (!timed_out && reaped) {
                if (WIFEXITED(status)) result.exit_code = WEXITSTATUS(status);
                else result.exit_code = status;
            }
        } else {
            // 1.5.0-dev.12 (A-07): same EINTR handling on the blocking path;
            // the old code ignored the return value and read a zero status.
            pid_t r;
            do { r = waitpid(pid, &status, 0); } while (r < 0 && errno == EINTR);
            if (r < 0) {
                result.exit_code = 1;
            } else if (WIFEXITED(status)) {
                result.exit_code = WEXITSTATUS(status);
            } else {
                result.exit_code = status;
            }
        }
    } else {
        // fork failed
        result.exit_code = 1;
        close(out_fd);
        close(err_fd);
    }

    // Read stdout
    {
        std::ifstream fout(out_tmpl);
        if (fout) {
            std::ostringstream ss;
            ss << fout.rdbuf();
            result.out = ss.str();
        }
    }
    // Read stderr
    {
        std::ifstream ferr(err_tmpl);
        if (ferr) {
            std::ostringstream ss;
            ss << ferr.rdbuf();
            result.err = ss.str();
        }
    }

    // 1.4.2 F-37: no close() here — the parent closed both fds right after the
    // fork (see above) and the child closed its copies after dup2. A second
    // close() on a reused descriptor is a real bug under -jN.
    unlink(out_tmpl.c_str());
    unlink(err_tmpl.c_str());
#endif
    return result;
}

// ===================================================================
// Git helpers
// ===================================================================

// 1.4.1: extracted from repo.cpp's private is_git_url() so `repo add` and
// `pkg install` share one implementation. Loose heuristic (repo semantics):
//   git@... / any scheme:// / bare host/user/repo with '.' + '/' — while
//   drive-letter, absolute and rooted paths are always treated as local.
bool is_git_url(std::string_view s) {
    // git@... style (SSH)
    if (s.substr(0, 4) == "git@") return true;
    // https://... or http://...
    if (s.find("://") != std::string_view::npos) return true;
    // Windows drive letter (e.g., C:/...) or absolute path → local
    if (s.size() >= 2 && s[1] == ':') return false;
    if (s.size() >= 1 && (s[0] == '/' || s[0] == '\\')) return false;
    // If it looks like a URL (contains dots in host), treat as git
    if (s.find('.') != std::string_view::npos &&
        s.find('/') != std::string_view::npos) return true;
    return false;
}

std::string git_executable() {
    std::string configured = config::runtime_config().settings.git_path;
    return configured.empty() ? std::string("git") : configured;
}

bool git_available() {
    auto res = run_command(quote_cli_arg(git_executable()) + " --version");
    return res.exit_code == 0;
}

bool git_clone(const std::string& url, const fs::path& dest,
               std::string_view branch, bool shallow) {
    std::ostringstream cmd;
    // branch is quoted like url/dest: escape_shell_arg only covers `" \ ` $`,
    // and a bare branch name with spaces/; would split or inject under sh -c.
    cmd << quote_cli_arg(git_executable()) << " clone";
    // 1.4.1: `--depth 1` — single-branch shallow clone. Only used for
    // branch/tag/default-head clones (repo.cpp callers never set it).
    if (shallow) cmd << " --depth 1";
    // An empty branch means "remote default branch" — omit --branch entirely.
    if (!branch.empty()) {
        cmd << " --branch " << quote_cli_arg(branch);
    }
    // 1.5.0: platform-correct quoting. Windows run_command goes straight to
    // CreateProcess (no shell), so POSIX escaping doubled every backslash and
    // corrupted UNC / \\?\ / $-containing paths.
    cmd << " " << quote_cli_arg(url) << " " << quote_cli_arg(dest.string());
    const auto& net = config::runtime_config().settings;
    RunOptions net_opts;
    // 1.5.0-dev.12 (A-22): git has no built-in timeout; a stalled TCP
    // connection or credential prompt could hang a CI job forever. Use the
    // configured timeout, else a conservative 300 s cap.
    net_opts.timeout_sec = net.network_timeout > 0 ? net.network_timeout : 300;
    // Never prompt for credentials when there is no terminal to answer.
    if (!stderr_is_tty()) net_opts.env["GIT_TERMINAL_PROMPT"] = "0";
    if (!net.proxy.empty()) {
        net_opts.env["HTTPS_PROXY"] = net.proxy;
        net_opts.env["HTTP_PROXY"] = net.proxy;
    }
    for (int attempt = 0; attempt <= net.retries; ++attempt) {
        auto res = run_command(cmd.str(), net_opts);
        if (res.exit_code == 0) return true;
        if (attempt < net.retries) {
            warn("git clone failed (retry " + std::to_string(attempt + 1) +
                 "/" + std::to_string(net.retries) + "): " + res.err);
        } else {
            error(std::string("git clone failed: ") + res.err);
        }
    }
    return false;
}

bool git_pull(const fs::path& repo_dir, std::string_view branch) {
    std::ostringstream cmd;
    cmd << quote_cli_arg(git_executable()) << " -C " << quote_cli_arg(repo_dir.string())
        << " pull origin " << quote_cli_arg(branch);
    const auto& net = config::runtime_config().settings;
    RunOptions net_opts;
    // 1.5.0-dev.12 (A-22): git has no built-in timeout; a stalled TCP
    // connection or credential prompt could hang a CI job forever. Use the
    // configured timeout, else a conservative 300 s cap.
    net_opts.timeout_sec = net.network_timeout > 0 ? net.network_timeout : 300;
    // Never prompt for credentials when there is no terminal to answer.
    if (!stderr_is_tty()) net_opts.env["GIT_TERMINAL_PROMPT"] = "0";
    if (!net.proxy.empty()) {
        net_opts.env["HTTPS_PROXY"] = net.proxy;
        net_opts.env["HTTP_PROXY"] = net.proxy;
    }
    for (int attempt = 0; attempt <= net.retries; ++attempt) {
        auto res = run_command(cmd.str(), net_opts);
        if (res.exit_code == 0) return true;
        if (attempt < net.retries) {
            warn("git pull failed (retry " + std::to_string(attempt + 1) +
                 "/" + std::to_string(net.retries) + "): " + res.err);
        } else {
            error(std::string("git pull failed: ") + res.err);
        }
    }
    return false;
}

std::string git_last_commit_time(const fs::path& repo_dir) {
    std::ostringstream cmd;
    cmd << quote_cli_arg(git_executable()) << " -C " << quote_cli_arg(repo_dir.string())
        << " log -1 --format=%cI";
    auto res = run_command(cmd.str());
    if (res.exit_code != 0) return {};
    // Trim trailing newline
    auto s = res.out;
    while (!s.empty() && (s.back() == '\n' || s.back() == '\r')) s.pop_back();
    return s;
}

// 1.4.1: `git rev-parse HEAD` — the full commit SHA currently checked out.
// Used by `pkg install <git-url>` to record the installed commit in the
// lockfile and by `--locked` to reject force-pushed / drifted refs.
std::string git_head_commit(const fs::path& repo_dir) {
    std::ostringstream cmd;
    cmd << quote_cli_arg(git_executable()) << " -C " << quote_cli_arg(repo_dir.string())
        << " rev-parse HEAD";
    auto res = run_command(cmd.str());
    if (res.exit_code != 0) return {};
    auto s = res.out;
    while (!s.empty() && (s.back() == '\n' || s.back() == '\r')) s.pop_back();
    return s;
}

// ===================================================================
// Editor & script execution
// ===================================================================

std::string find_editor() {
    // 0.2.3+: Check EDITOR and VISUAL environment variables (cross-platform)
    const char* editor_env = std::getenv("EDITOR");
    if (editor_env && editor_env[0] != '\0') return editor_env;
    const char* visual_env = std::getenv("VISUAL");
    if (visual_env && visual_env[0] != '\0') return visual_env;
    // 1.5.0-dev.2: [settings].editor (after explicit EDITOR/VISUAL).
    if (!config::runtime_config().settings.editor.empty()) {
        return config::runtime_config().settings.editor;
    }
#ifdef EZMK_WIN
    // Fallback: notepad (always available on Windows)
    return "notepad";
#else
    // Try editors in order: vim, nano, emacs
    for (const char* editor : {"vim", "nano", "emacs"}) {
        // 1.1.3 S5: run_command + escape_shell_arg，顺带移除全库唯一 std::system()
        auto res = run_command(std::string("command -v ") + escape_shell_arg(editor));
        if (res.exit_code == 0) {
            return editor;
        }
    }
    return {}; // none found
#endif
}

std::string build_editor_command(const std::string& editor, const fs::path& file) {
#ifdef EZMK_WIN
    // 1.4.11 Q4-05: run_command on Windows goes straight to CreateProcessW (no
    // shell), so the POSIX escape_shell_arg (which doubles backslashes) corrupted
    // UNC / '$'-containing paths. Use the MSVCRT-quoting helper here.
    return quote_cli_arg(editor) + " " + quote_cli_arg(file.string());
#else
    return "\"" + escape_shell_arg(editor) + "\" \"" + escape_shell_arg(file.string()) + "\" < /dev/tty > /dev/tty 2>&1";
#endif
}

void open_in_editor(const fs::path& file) {
    std::string editor = find_editor();
    if (editor.empty()) {
        warn(ezmk::common::i18n::I18nKey::NoEditor);
        return;
    }
    info(ezmk::common::i18n::I18nKey::OpeningEditor,
         {{"file", file.string()}, {"editor", editor}});
    auto res = run_command(build_editor_command(editor, file));
    if (res.exit_code != 0 && !res.err.empty()) {
        warn(ezmk::common::i18n::I18nKey::EditorError, {{"msg", res.err}});
    }
}

// 1.5.5: config-edit-only editor resolution.  Kept separate from the legacy
// find_editor()/open_in_editor() used by package install hooks (unchanged).
namespace {
bool config_editor_has_whitespace(const std::string& s) {
    for (unsigned char c : s)
        if (std::isspace(c)) return true;
    return false;
}

#ifdef EZMK_WIN
std::string config_editor_lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}
std::vector<std::string> config_editor_name_variants(const std::string& name) {
    const std::string ext = config_editor_lower(fs::path(name).extension().string());
    if (ext == ".exe" || ext == ".cmd" || ext == ".bat" || ext == ".com")
        return {name};
    std::vector<std::string> out{name};
    for (const char* suffix : {".exe", ".cmd", ".bat", ".com"})
        out.push_back(name + suffix);
    return out;
}
bool config_editor_file_usable(const fs::path& p) {
    const DWORD attrs = GetFileAttributesW(p.c_str());
    return attrs != INVALID_FILE_ATTRIBUTES && !(attrs & FILE_ATTRIBUTE_DIRECTORY);
}
std::string config_editor_path_text(const fs::path& p) {
    return wide_to_utf8(p.wstring());
}
fs::path config_editor_path_from_text(std::string_view s) {
    return fs::path(utf8_to_wide(s));
}
#else
std::vector<std::string> config_editor_name_variants(const std::string& name) {
    return {name};
}
bool config_editor_file_usable(const fs::path& p) {
    std::error_code ec;
    if (!fs::exists(p, ec) || ec) return false;
    if (fs::is_directory(p, ec) || ec) return false;
    return ::access(p.c_str(), X_OK) == 0;
}
std::string config_editor_path_text(const fs::path& p) {
    return p.string();
}
fs::path config_editor_path_from_text(std::string_view s) {
    return fs::path(std::string(s));
}
#endif

// Resolve one candidate to a directly launchable executable path.  A value
// containing whitespace is only accepted when that exact string names an
// executable path; it is never split into words or passed to a shell.
std::optional<std::string> config_editor_resolve_single(const std::string& value) {
    if (value.empty()) return std::nullopt;
    bool direct = value.find_first_of("/\\") != std::string::npos;
#ifdef EZMK_WIN
    if (value.size() >= 2 && value[1] == ':') direct = true;
#endif
    if (direct || config_editor_has_whitespace(value)) {
        for (const auto& n : config_editor_name_variants(value)) {
            const fs::path p = config_editor_path_from_text(n);
            if (config_editor_file_usable(p)) return config_editor_path_text(p);
        }
        return std::nullopt;
    }
    const char* path_env = std::getenv("PATH");
    if (!path_env) return std::nullopt;
#ifdef EZMK_WIN
    constexpr char k_path_sep = ';';
#else
    constexpr char k_path_sep = ':';
#endif
    const std::string_view path_sv(path_env);
    size_t pos = 0;
    for (;;) {
        const size_t sep = path_sv.find(k_path_sep, pos);
        const std::string dir = (sep == std::string_view::npos)
            ? std::string(path_sv.substr(pos))
            : std::string(path_sv.substr(pos, sep - pos));
        for (const auto& n : config_editor_name_variants(value)) {
            const fs::path candidate =
                (dir.empty() ? fs::path(".") : config_editor_path_from_text(dir)) /
                config_editor_path_from_text(n);
            if (config_editor_file_usable(candidate))
                return config_editor_path_text(candidate);
        }
        if (sep == std::string_view::npos) break;
        pos = sep + 1;
    }
    return std::nullopt;
}
} // namespace

ConfigEditorLookup find_config_editor(const std::string& explicit_editor) {
    ConfigEditorLookup out;
    if (!explicit_editor.empty()) {
        // An explicit --editor is authoritative: never silently substitute a
        // lower-priority source when it is invalid.
        out.tried.push_back(explicit_editor);
        if (auto r = config_editor_resolve_single(explicit_editor)) {
            out.command = *r;
        } else if (config_editor_has_whitespace(explicit_editor)) {
            out.rejected_whitespace = true;
        }
        return out;
    }
    auto attempt = [&](const std::string& value) -> bool {
        if (value.empty()) return false;
        out.tried.push_back(value);
        if (auto r = config_editor_resolve_single(value)) {
            out.command = *r;
            return true;
        }
        return false;
    };
    if (const char* e = std::getenv("EZMK_EDITOR")) {
        if (*e && attempt(e)) return out;
    }
#ifndef EZMK_WIN
    // Windows deliberately ignores VISUAL/EDITOR (1.5.5 C-04).
    if (const char* e = std::getenv("VISUAL")) {
        if (*e && attempt(e)) return out;
    }
    if (const char* e = std::getenv("EDITOR")) {
        if (*e && attempt(e)) return out;
    }
#endif
    const std::string& configured = config::runtime_config().settings.editor;
    if (!configured.empty() && attempt(configured)) return out;
#ifdef EZMK_WIN
    static const char* k_candidates[] = {"edit", "nvim", "nano", "vim",
                                         "vi", "micro", "notepad"};
#else
    static const char* k_candidates[] = {"nano", "nvim", "vim", "vi",
                                         "micro", "hx", "emacs"};
#endif
    for (const char* candidate : k_candidates) {
        if (attempt(candidate)) return out;
    }
    return out;
}

int run_config_editor(const std::string& editor, const fs::path& file,
                      std::string* error) {
    if (error) error->clear();
#ifdef EZMK_WIN
    const fs::path editor_path = config_editor_path_from_text(editor);
    const std::string ext = config_editor_lower(editor_path.extension().string());
    const bool is_batch = (ext == ".cmd" || ext == ".bat");
    const std::string file_text = wide_to_utf8(file.wstring());
    std::wstring application;
    std::string command_line;
    if (is_batch) {
        wchar_t comspec_buf[32768];
        const DWORD n = GetEnvironmentVariableW(L"ComSpec", comspec_buf, 32768);
        const std::wstring comspec = (n > 0 && n < 32768)
            ? std::wstring(comspec_buf, n) : std::wstring(L"cmd.exe");
        application = comspec;
        // cmd /s /c strips the outer quote pair, leaving "<editor>" "<file>".
        command_line = wide_to_utf8(comspec) + " /d /s /c \"" +
                       quote_windows_arg(editor) + " " +
                       quote_windows_arg(file_text) + "\"";
    } else {
        application = editor_path.wstring();
        command_line = quote_windows_arg(editor) + " " + quote_windows_arg(file_text);
    }
    std::wstring wcmd = utf8_to_wide(command_line);
    std::vector<wchar_t> cmd_buf(wcmd.begin(), wcmd.end());
    cmd_buf.push_back(L'\0');
    STARTUPINFOW si{};
    si.cb = sizeof(STARTUPINFOW);
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
    si.hStdOutput = GetStdHandle(STD_OUTPUT_HANDLE);
    si.hStdError = GetStdHandle(STD_ERROR_HANDLE);
    PROCESS_INFORMATION pi{};
    if (!CreateProcessW(application.c_str(), cmd_buf.data(), nullptr, nullptr, TRUE,
                        0, nullptr, nullptr, &si, &pi)) {
        if (error) *error = "Windows error " + std::to_string(GetLastError());
        return 1;
    }
    WaitForSingleObject(pi.hProcess, INFINITE);
    DWORD code = 1;
    if (!GetExitCodeProcess(pi.hProcess, &code)) {
        if (error) *error = "Windows error " + std::to_string(GetLastError());
        code = 1;
    }
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return static_cast<int>(code);
#else
    const pid_t pid = ::fork();
    if (pid < 0) {
        if (error) *error = std::strerror(errno);
        return 1;
    }
    if (pid == 0) {
        const char* exe = editor.c_str();
        const char* arg = file.c_str();
        ::execl(exe, exe, arg, static_cast<char*>(nullptr));
        ::_exit(127);
    }
    int status = 0;
    pid_t waited = -1;
    do {
        waited = ::waitpid(pid, &status, 0);
    } while (waited < 0 && errno == EINTR);
    if (waited < 0) {
        if (error) *error = std::strerror(errno);
        return 1;
    }
    if (WIFEXITED(status)) return WEXITSTATUS(status);
    if (WIFSIGNALED(status)) return 128 + WTERMSIG(status);
    return 1;
#endif
}

ProcResult run_script(const fs::path& script, const fs::path& cwd) {
    auto ext = script.extension().string();
    std::ostringstream cmd;

    if (ext == ".sh") {
        // 1.5.0: platform-correct quoting — Windows has no shell here.
        cmd << "bash " << quote_cli_arg(script.string());
    } else if (ext == ".ps1") {
        cmd << "powershell -ExecutionPolicy Bypass -File "
            << quote_cli_arg(script.string());
    } else if (ext == ".bat") {
        cmd << "cmd /c \"" << escape_cmd_arg(script.string()) << "\"";
    } else {
        ProcResult bad;
        bad.exit_code = 1;
        bad.err = "unsupported script extension: " + ext;
        return bad;
    }

    // 1.1.2 C4: cwd is passed via RunOptions (Windows lpCurrentDirectory /
    // POSIX chdir-after-fork), NOT a "cd <cwd> && ..." shell prefix. On Windows
    // `cd` is a cmd builtin, not an executable — CreateProcessA would fail to
    // spawn it, so every install script (.sh/.ps1/.bat) failed to run.
    RunOptions opts;
    opts.cwd = cwd;
    return run_command(cmd.str(), opts);
}

std::string escape_shell_arg(std::string_view s) {
    std::string r;
    r.reserve(s.size() + 8); // small reserve for occasional escapes
    for (char c : s) {
        if (c == '"' || c == '\\' || c == '`' || c == '$')
            r += '\\';
        r += c;
    }
    return r;
}

// 1.2.0-dev.11: see header comment — cmd.exe /c metachar escaping (^ is the
// caret escape). `%` is also escaped because double quotes do NOT suppress
// variable expansion in cmd.
std::string escape_cmd_arg(std::string_view s) {
    std::string r;
    r.reserve(s.size() + 8);
    for (char c : s) {
        if (c == '&' || c == '|' || c == '<' || c == '>' ||
            c == '^' || c == '"' || c == '%')
            r += '^';
        r += c;
    }
    return r;
}

// 1.4.2 F-15: MSVCRT command-line quoting for CreateProcess (no shell involved).
// The rules the C runtime's argv splitter implements:
//   * the argument is wrapped in double quotes;
//   * a run of N backslashes before a quote → 2N+1 backslashes + quote;
//   * a run of N backslashes before the closing quote → 2N backslashes.
// Backslashes NOT adjacent to a quote stay literal — that is why POSIX escaping
// (which doubles every backslash) corrupts Windows paths.
std::string quote_windows_arg(std::string_view s) {
    std::string out;
    out.reserve(s.size() + 2);
    out.push_back('"');
    size_t backslashes = 0;
    for (char c : s) {
        if (c == '\\') {
            ++backslashes;
            continue;
        }
        if (c == '"') {
            out.append(backslashes * 2 + 1, '\\');
            out.push_back('"');
            backslashes = 0;
            continue;
        }
        out.append(backslashes, '\\');
        backslashes = 0;
        out.push_back(c);
    }
    // Trailing backslashes must be doubled so they do not escape the closing quote.
    out.append(backslashes * 2, '\\');
    out.push_back('"');
    return out;
}

std::string quote_cli_arg(std::string_view s) {
#ifdef EZMK_WIN
    // CreateProcess parses the raw command line — MSVCRT quoting only.
    return quote_windows_arg(s);
#else
    // /bin/sh -c: keep the established double-quote + backslash escaping.
    return "\"" + escape_shell_arg(s) + "\"";
#endif
}

// ===================================================================
// Link syntax (1.1.0-dev.5)
// ===================================================================

LinkRef parse_link_syntax(std::string_view raw) {
    LinkRef result;
    const std::string_view prefix = "@link:";

    // Trim leading whitespace
    auto start = raw.find_first_not_of(" \t");
    if (start == std::string_view::npos) return result;
    raw = raw.substr(start);

    // Must start with "@link:"
    if (raw.size() < prefix.size() || raw.substr(0, prefix.size()) != prefix) {
        return result; // not a link reference
    }

    auto remaining = raw.substr(prefix.size());
    if (remaining.empty()) return result; // "@link:" with no name

    // Find the first '/' to split name from sub-path
    auto slash_pos = remaining.find('/');
    std::string_view name_part, sub_part;
    if (slash_pos != std::string_view::npos) {
        name_part = remaining.substr(0, slash_pos);
        sub_part = remaining.substr(slash_pos + 1); // may be empty for trailing slash
    } else {
        name_part = remaining;
        // sub_part stays empty
    }

    // Validate name: [A-Za-z0-9_-]+
    if (name_part.empty()) return result;
    for (char c : name_part) {
        if (!std::isalnum(static_cast<unsigned char>(c)) && c != '_' && c != '-') {
            return result;
        }
    }

    result.name = std::string(name_part);
    result.sub_path = std::string(sub_part);
    return result;
}

// ===================================================================
// Utils / Lua plugin discovery
// ===================================================================

fs::path find_utils_script(const std::string& name) {
    // Search for <name>.lua across project → user → global scope.
    // Uses the same scope paths as pkg_install_dir() in pkg.cpp.

    std::string script_file = name + ".lua";

    // Helper: scan a directory for <pkg>/utils/<name>.lua
    auto scan_dir = [&](const fs::path& pkg_root) {
        if (!fs::exists(pkg_root)) return fs::path();
        for (auto& pkg_entry : fs::directory_iterator(pkg_root)) {
            if (!pkg_entry.is_directory()) continue;
            auto candidate = pkg_entry.path() / "utils" / script_file;
            if (fs::exists(candidate)) return candidate;
        }
        return fs::path();
    };

    // 1) Project scope
    auto found = scan_dir(pkg::pkg_install_dir(ezmk::common::cli::Scope::Project));
    if (!found.empty()) return found;

    // 2) User scope (honors [base_dir].installed_packages)
    found = scan_dir(pkg::pkg_install_dir(ezmk::common::cli::Scope::User));
    if (!found.empty()) return found;

    // 3) Global scope (honors [base_dir].installed_packages)
    found = scan_dir(pkg::pkg_install_dir(ezmk::common::cli::Scope::Global));
    if (!found.empty()) return found;

    // 4) Development fallback: pkg/ under the current working directory
    fs::path dev_pkg_dir = fs::current_path() / "pkg";
    found = scan_dir(dev_pkg_dir);
    if (!found.empty()) return found;

    return {};
}

// ---- Fuzzy matching (0.9.4+) ----

// Levenshtein distance — standard dynamic programming algorithm.
static int levenshtein_distance(const std::string& a, const std::string& b) {
    size_t n = a.size(), m = b.size();
    std::vector<int> prev(m + 1), cur(m + 1);
    for (size_t j = 0; j <= m; ++j) prev[j] = static_cast<int>(j);
    for (size_t i = 1; i <= n; ++i) {
        cur[0] = static_cast<int>(i);
        for (size_t j = 1; j <= m; ++j) {
            int cost = (a[i - 1] == b[j - 1]) ? 0 : 1;
            cur[j] = std::min({cur[j - 1] + 1, prev[j] + 1, prev[j - 1] + cost});
        }
        prev.swap(cur);
    }
    return prev[m];
}

std::vector<std::string> closest_match(
    const std::string& input,
    const std::vector<std::string>& candidates,
    int max_distance)
{
    std::vector<std::pair<int, std::string>> matches;
    for (const auto& c : candidates) {
        int d = levenshtein_distance(input, c);
        if (d <= max_distance) {
            matches.emplace_back(d, c);
        }
    }
    std::sort(matches.begin(), matches.end());
    std::vector<std::string> result;
    result.reserve(matches.size());
    for (auto& [d, s] : matches) result.push_back(std::move(s));
    return result;
}

void download(std::string_view url_sv, const fs::path& dest) {
    const auto& net = ezmk::config::runtime_config().settings;
    for (int attempt = 0; attempt <= net.retries; ++attempt) {
        try {
            download_once(url_sv, dest);
            return;
        } catch (const std::exception& e) {
            const std::string msg = e.what();
            const bool permanent = msg.find("HTTP 4") != std::string::npos;
            if (permanent || attempt >= net.retries) throw;
            warn("download failed (retry " + std::to_string(attempt + 1) +
                 "/" + std::to_string(net.retries) + "): " + msg);
        }
    }
}

} // namespace ezmk::common
