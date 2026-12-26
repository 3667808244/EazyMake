#include "ezmk/common/util.hpp"
#include "ezmk/common/file_watcher.hpp"

#include <algorithm>
#include <cctype>
#include <set>

// Platform-specific includes (must match EZMK_FILEWATCHER_* macros defined in file_watcher.hpp)
#ifdef EZMK_FILEWATCHER_WIN
  #ifndef WIN32_LEAN_AND_MEAN
    #define WIN32_LEAN_AND_MEAN
  #endif
  #include <windows.h>
#elif defined(EZMK_FILEWATCHER_LINUX)
  #include <sys/inotify.h>
  #include <sys/poll.h>
  #include <unistd.h>
  #include <limits.h>
#elif defined(EZMK_FILEWATCHER_MACOS)
  #include <sys/event.h>
  #include <sys/time.h>
  #include <fcntl.h>
  #include <unistd.h>
#endif

namespace ezmk::common {

// ===================================================================
// Common helpers
// ===================================================================

// Normalize a path to a canonical string key for dedup
static std::string path_key(const fs::path& p) {
    return fs::absolute(p).generic_string();
}

// 1.4.2 F-32: Windows path comparison is case-insensitive.
static std::string fold_case(std::string s) {
#ifdef EZMK_FILEWATCHER_WIN
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
#endif
    return s;
}

// ===================================================================
// Constructor / Destructor
// ===================================================================

FileWatcher::FileWatcher(Callback cb, int debounce_ms)
    : _callback(std::move(cb))
    , _debounce_ms(debounce_ms) {
}

FileWatcher::~FileWatcher() {
    stop();
}

#if !defined(EZMK_FILEWATCHER_WIN)
// 1.5.0-dev.12 (A-03): prune the same directories the recursive source
// collector prunes, so `.git/` and build output never generate watch events.
static bool watch_prune_dir(const std::string& name) {
    return (!name.empty() && name[0] == '.') || name == "build";
}
#endif

void FileWatcher::add_directory(const fs::path& dir, bool recursive) {
    if (dir.empty()) {
        ezmk::common::warn("FileWatcher: skipping empty directory path");
        return;
    }
    const fs::path abs = fs::absolute(dir);
    const std::string key = fold_case(path_key(abs));
    if (!_watch_keys.insert(key).second) return;   // already watched
    _dirs.push_back(abs);

    // 1.5.0-dev.12 (A-03): Windows watches the subtree with one handle, so
    // only the root is registered. Linux/macOS need one watch per directory —
    // expand the existing subtree now; subdirectories created later are
    // discovered by refresh_recursive_dirs().
#if !defined(EZMK_FILEWATCHER_WIN)
    if (recursive) {
        _recursive_roots.push_back(abs);
        std::error_code ec;
        for (fs::recursive_directory_iterator it(
                 abs, fs::directory_options::skip_permission_denied, ec), end;
             !ec && it != end; it.increment(ec)) {
            std::error_code sec;
            const auto st = it->symlink_status(sec);
            if (sec) { it.disable_recursion_pending(); continue; }
            if (fs::is_symlink(st)) { it.disable_recursion_pending(); continue; }
            std::error_code dec;
            if (!it->is_directory(dec)) continue;
            if (watch_prune_dir(it->path().filename().string())) {
                it.disable_recursion_pending();
                continue;
            }
            if (_watch_keys.insert(fold_case(path_key(it->path()))).second) {
                _dirs.push_back(it->path());
            }
        }
    }
#else
    (void)recursive;   // bWatchSubtree=TRUE handles recursion
#endif
}

void FileWatcher::refresh_recursive_dirs() {
#if !defined(EZMK_FILEWATCHER_WIN)
    for (const auto& root : _recursive_roots) {
        if (!ezmk::common::file_exists(root)) continue;
        std::error_code ec;
        for (fs::recursive_directory_iterator it(
                 root, fs::directory_options::skip_permission_denied, ec), end;
             !ec && it != end; it.increment(ec)) {
            std::error_code sec;
            const auto st = it->symlink_status(sec);
            if (sec) { it.disable_recursion_pending(); continue; }
            if (fs::is_symlink(st)) { it.disable_recursion_pending(); continue; }
            std::error_code dec;
            if (!it->is_directory(dec)) continue;
            if (watch_prune_dir(it->path().filename().string())) {
                it.disable_recursion_pending();
                continue;
            }
            const std::string key = fold_case(path_key(it->path()));
            if (!_watch_keys.insert(key).second) continue;
            fs::path p = it->path();
            bool added = false;
#if defined(EZMK_FILEWATCHER_LINUX)
            {
                std::lock_guard<std::mutex> lock(_platform_mutex);
                added = linux_add_watch(p);
                if (added) _dirs.push_back(p);
            }
#elif defined(EZMK_FILEWATCHER_MACOS)
            {
                std::lock_guard<std::mutex> lock(_platform_mutex);
                added = macos_add_watch(p);
                if (added) _dirs.push_back(p);
            }
#endif
            if (!added) _watch_keys.erase(key);   // retry on the next pass
        }
    }
#endif
}

// 1.4.2 F-32: build-artifact filtering. A prefix matches whole directory trees
// (e.g. <root>/build/), a suffix matches extensions (e.g. ".o"). Both are
// normalized the same way events are (absolute generic string, folded case on
// Windows) so the comparison is stable across platforms.
void FileWatcher::add_ignore_prefix(const std::string& prefix) {
    if (prefix.empty()) return;
    fs::path p(prefix);
    if (p.is_relative()) p = fs::absolute(p);
    std::string s = fold_case(p.lexically_normal().generic_string());
    if (s.empty()) return;
    if (s.back() != '/') s.push_back('/');
    _ignore_prefixes.push_back(s);
}

void FileWatcher::add_ignore_suffix(const std::string& suffix) {
    if (suffix.empty()) return;
    _ignore_suffixes.push_back(fold_case(suffix));
}

bool FileWatcher::is_ignored(const std::string& abs_generic) const {
    if (abs_generic.empty()) return false;
    std::string s = fold_case(abs_generic);
    for (const auto& p : _ignore_prefixes) {
        if (p.empty()) continue;
        if (s.size() >= p.size() && s.compare(0, p.size(), p) == 0) {
            return true;  // under the ignored directory
        }
        // The ignored directory ITSELF (event for "…/build" vs rule "…/build/").
        if (s.size() + 1 == p.size() && p.compare(0, s.size(), s) == 0) {
            return true;
        }
    }
    for (const auto& suf : _ignore_suffixes) {
        if (!suf.empty() && s.size() >= suf.size() &&
            s.compare(s.size() - suf.size(), suf.size(), suf) == 0) {
            return true;
        }
    }
    return false;
}

// 1.4.2 F-32: single entry point for platform events — ignore-filtered insert
// into the debounce set (used by all three platform workers).
void FileWatcher::note_event(const fs::path& p) {
    std::string key = path_key(p);
    if (is_ignored(key)) return;
    std::lock_guard<std::mutex> lock(_pending_mutex);
    _pending_paths.insert(std::move(key));
    _last_event = std::chrono::steady_clock::now();
}

// 1.4.2 F-05: record a platform-worker hard error so run() can exit.
void FileWatcher::report_worker_error(const std::string& msg) {
    {
        std::lock_guard<std::mutex> lock(_worker_error_mutex);
        _worker_error_msg = msg;
    }
    _worker_error.store(true);
}

std::string FileWatcher::worker_error_message() const {
    std::lock_guard<std::mutex> lock(_worker_error_mutex);
    return _worker_error_msg;
}

void FileWatcher::stop() {
    _stop_requested = true;
}

// Debounce: accumulate changed paths, fire callback after debounce_ms of silence
void FileWatcher::flush_pending() {
    std::unordered_set<std::string> paths;
    {
        std::lock_guard<std::mutex> lock(_pending_mutex);
        if (_pending_paths.empty()) return;
        paths.swap(_pending_paths);
        _last_event = std::chrono::steady_clock::time_point{};
    }

    // Filter: only keep files that actually exist (ignore transient editor temp
    // files) and fire callback for each unique path.
    // 1.4.2 F-32: the existence check is what the pre-1.4.2 comment claimed but
    // never did — a delete event must not trigger a rebuild (the file is gone),
    // and it also drops paths that were removed before the debounce expired.
    for (auto& p : paths) {
        fs::path fp(p);
        // Skip editor temp/swap files
        auto ext = fp.extension().string();
        auto name = fp.filename().string();
        if (!name.empty() && name[0] == '.') continue;  // hidden files
        // 1.1.3 C5: 根目录（如 C:\）上 fp.filename() 可能为空，name.back() 是 UB
        if (!name.empty() && name.back() == '~') continue;  // vim backup files
        if (ext == ".swp" || ext == ".swx" || ext == ".tmp") continue;

        // 1.4.2 F-32: ignore rules are also applied here (a path could have
        // entered pending before a rule existed, and platform-side filtering is
        // best-effort on macOS which reports directories).
        if (is_ignored(p)) continue;

        std::error_code ec;
        if (!fs::exists(fp, ec) || ec) continue;  // 1.4.2 F-32: deletion → no rebuild

        // 1.5.0: a throwing callback used to escape run() (and the watcher
        // thread) → std::terminate with platform resources never released.
        // A failed build is recoverable; keep watching.
        try {
            _callback(fp);
        } catch (const std::exception& e) {
            ezmk::common::warn(std::string("FileWatcher: change callback failed: ") + e.what());
        } catch (...) {
            ezmk::common::warn("FileWatcher: change callback failed");
        }
    }
}

// Check if debounce window has elapsed and flush pending paths if so.
void FileWatcher::check_and_flush() {
    bool should_flush = false;
    {
        std::lock_guard<std::mutex> lock(_pending_mutex);
        if (!_pending_paths.empty() &&
            _last_event != std::chrono::steady_clock::time_point{}) {
            auto now = std::chrono::steady_clock::now();
            auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
                now - _last_event).count();
            if (elapsed >= _debounce_ms) {
                should_flush = true;
            }
        }
    }
    if (should_flush) {
        flush_pending();
    }
}

// 1.4.2: shared run() main loop — debounce flushing, worker-death detection
// (F-05) and the low-frequency watch-repair pass (F-31). Returns when stop()
// was called or the platform worker died.
void FileWatcher::main_loop() {
    auto next_repair = std::chrono::steady_clock::now() + std::chrono::seconds(2);
    while (!_stop_requested) {
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        check_and_flush();

        if (_worker_error.load()) {
            ezmk::common::warn(std::string("FileWatcher: worker stopped: ") + worker_error_message());
            break;
        }

        auto now = std::chrono::steady_clock::now();
        if (now >= next_repair) {
            next_repair = now + std::chrono::seconds(2);
#ifdef EZMK_FILEWATCHER_WIN
            win32_repair_watches();
#elif defined(EZMK_FILEWATCHER_LINUX)
            linux_repair_watches();
#elif defined(EZMK_FILEWATCHER_MACOS)
            macos_repair_watches();
#endif
            // 1.5.0-dev.12 (A-03): pick up subdirectories created at runtime.
            refresh_recursive_dirs();
        }
    }
}

// ===================================================================
// Windows implementation (ReadDirectoryChangesW + IOCP)
// ===================================================================
#ifdef EZMK_FILEWATCHER_WIN

// Post one ReadDirectoryChangesW on an existing watch entry. Caller must hold
// platform_mutex_ (or be the single-threaded startup path).
bool FileWatcher::win32_arm(WatchEntry& w) {
    OVERLAPPED* ov = static_cast<OVERLAPPED*>(w.overlapped);
    memset(ov, 0, sizeof(OVERLAPPED));  // reused across re-arms — must be clean
    DWORD filter = FILE_NOTIFY_CHANGE_FILE_NAME |
                   FILE_NOTIFY_CHANGE_DIR_NAME |
                   FILE_NOTIFY_CHANGE_LAST_WRITE |
                   FILE_NOTIFY_CHANGE_SIZE;
    if (!ReadDirectoryChangesW(
            static_cast<HANDLE>(w.dir_handle),
            w.buffer.data(),
            static_cast<DWORD>(w.buffer.size()),
            TRUE,  // watch subtree
            filter,
            nullptr,
            ov,
            nullptr)) {
        w.armed = false;
        return false;
    }
    w.armed = true;
    return true;
}

size_t FileWatcher::win32_index_of_overlapped(void* ov) const {
    for (size_t i = 0; i < _watches.size(); ++i) {
        if (_watches[i].overlapped == ov) return i;
    }
    return _watches.size();  // not found
}

bool FileWatcher::win32_add_watch(const fs::path& dir) {
    if (!ezmk::common::file_exists(dir)) {
        ezmk::common::warn(std::string("watch directory not found, skipping: ") + dir.string());
        return false;
    }

    // Open directory handle for overlapped I/O
    // 1.4.2 F-20: CP_UTF8 → UTF-16 conversion (the old byte-by-byte cast mangled
    // every non-ASCII directory name, e.g. 中文 paths).
    std::string dir_str = dir.string();
    std::wstring wdir = ezmk::common::utf8_to_wide(dir_str);

    HANDLE h_dir = CreateFileW(
        wdir.c_str(),
        FILE_LIST_DIRECTORY,
        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
        nullptr,
        OPEN_EXISTING,
        FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OVERLAPPED,
        nullptr
    );

    if (h_dir == INVALID_HANDLE_VALUE) {
        ezmk::common::warn(std::string("failed to open watch directory: ") + dir_str);
        return false;
    }

    // The completion key is the watch index — stable for the entry's lifetime
    // (repair re-opens the handle but keeps the same key).
    size_t index = _watches.size();
    if (CreateIoCompletionPort(h_dir, static_cast<HANDLE>(_iocp), (ULONG_PTR)index, 0) == nullptr) {
        CloseHandle(h_dir);
        ezmk::common::warn(std::string("failed to associate directory with IOCP: ") + dir_str);
        return false;
    }

    WatchEntry entry;
    entry.dir_path = dir_str;
    entry.dir_handle = h_dir;
    entry.buffer.resize(64 * 1024); // 64KB buffer

    // 1.1.3 C3: OVERLAPPED 生命周期归本实例（overlapped_pool_），不再共享文件级全局池
    auto* ov = new OVERLAPPED();
    memset(ov, 0, sizeof(OVERLAPPED));
    entry.overlapped = ov;
    _overlapped_pool.push_back(ov);

    _watches.push_back(std::move(entry));
    return true;
}

void FileWatcher::win32_worker() {
    // Post initial ReadDirectoryChangesW for each watch
    {
        std::lock_guard<std::mutex> lock(_platform_mutex);
        for (size_t i = 0; i < _watches.size(); ++i) {
            auto& w = _watches[i];
            if (!win32_arm(w)) {
                ezmk::common::warn(std::string("FileWatcher: initial watch failed for ") +
                           w.dir_path + " (error " + std::to_string(GetLastError()) + ")");
            }
        }
    }

    // Event loop
    while (!_stop_requested) {
        DWORD bytes_transferred = 0;
        ULONG_PTR completion_key = 0;
        OVERLAPPED* ov = nullptr;

        // Wait up to 500ms for IOCP events
        BOOL ok = GetQueuedCompletionStatus(
            static_cast<HANDLE>(_iocp),
            &bytes_transferred,
            &completion_key,
            &ov,
            500  // timeout ms
        );

        if (!ok) {
            DWORD err = GetLastError();
            if (ov == nullptr && err == WAIT_TIMEOUT) {
                // Timeout — debounce flushing happens in run()'s main loop.
                continue;
            }
            if (ov != nullptr) {
                // 1.4.2 F-31: a read failed — the watch died (e.g. the
                // directory was removed). Drop the armed mark; run()'s repair
                // pass re-opens the handle once the directory is back.
                std::lock_guard<std::mutex> lock(_platform_mutex);
                size_t idx = win32_index_of_overlapped(ov);
                if (idx < _watches.size()) _watches[idx].armed = false;
                continue;
            }
            // 1.2.0-dev.11: a real IOCP error previously fell into the same
            // branch as a timeout and the loop spun forever. Fail loudly and
            // let run() observe the death (1.4.2 F-05) instead of hanging.
            report_worker_error("IOCP error " + std::to_string(err));
            break;
        }

        if (ov == nullptr) {
            // Shutdown sentinel (PostQueuedCompletionStatus) — see stop handling.
            continue;
        }

        std::lock_guard<std::mutex> lock(_platform_mutex);
        size_t idx = static_cast<size_t>(completion_key);
        if (idx >= _watches.size()) continue;
        auto& w = _watches[idx];

        if (bytes_transferred == 0) {
            // 1.5.0: an asynchronous ReadDirectoryChangesW that overflows its
            // buffer completes "successfully" with zero bytes and the whole
            // batch is discarded by the kernel. Treating that as "directory
            // gone" left the watch disarmed until the 2 s repair pass, so a
            // burst of changes (git checkout, formatter run) silently stopped
            // rebuilds. Re-arm immediately and warn once per watch.
            if (!w.lost_warned) {
                w.lost_warned = true;
                ezmk::common::warn(std::string("FileWatcher: change buffer overflow for ") +
                           w.dir_path + " — some events were dropped");
            }
            if (win32_arm(w)) w.armed = true;
            continue;
        }

        auto* info = reinterpret_cast<FILE_NOTIFY_INFORMATION*>(w.buffer.data());
        while (true) {
            // Convert wide-char filename to UTF-8 path (1.4.2 F-20: real CP_UTF8
            // conversion instead of a byte-cast that mangled non-ASCII names).
            std::wstring wfname(info->FileName, info->FileNameLength / sizeof(WCHAR));
            std::string fname = ezmk::common::wide_to_utf8(wfname);
            note_event(fs::path(w.dir_path) / fname);

            if (info->NextEntryOffset == 0) break;
            info = reinterpret_cast<FILE_NOTIFY_INFORMATION*>(
                reinterpret_cast<uint8_t*>(info) + info->NextEntryOffset);
        }

        // Re-post the read
        if (!win32_arm(w)) {
            // 1.4.2 F-31: warn once per loss (no error spam), retry via repair.
            if (!w.lost_warned) {
                w.lost_warned = true;
                ezmk::common::warn(std::string("FileWatcher: read re-arm failed for ") +
                           w.dir_path + " (error " + std::to_string(GetLastError()) +
                           ") — will retry");
            }
        }
    }
}

// 1.4.2 F-31: re-open watches whose directory disappeared and came back.
// Runs on run()'s thread; must hold platform_mutex_ (the worker arms reads
// under the same lock, so no read can be in flight for an unarmed entry).
void FileWatcher::win32_repair_watches() {
    std::lock_guard<std::mutex> lock(_platform_mutex);
    for (size_t i = 0; i < _watches.size(); ++i) {
        auto& w = _watches[i];
        if (w.armed) continue;

        fs::path dir(w.dir_path);
        if (!ezmk::common::file_exists(dir)) continue;  // still gone — keep waiting

        if (w.dir_handle) {
            CancelIo(static_cast<HANDLE>(w.dir_handle));
            CloseHandle(static_cast<HANDLE>(w.dir_handle));
            w.dir_handle = nullptr;
        }

        std::wstring wdir = ezmk::common::utf8_to_wide(w.dir_path);
        HANDLE h_dir = CreateFileW(
            wdir.c_str(),
            FILE_LIST_DIRECTORY,
            FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
            nullptr,
            OPEN_EXISTING,
            FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OVERLAPPED,
            nullptr
        );
        if (h_dir == INVALID_HANDLE_VALUE) {
            if (!w.lost_warned) {
                w.lost_warned = true;
                ezmk::common::warn(std::string("FileWatcher: watch lost for ") + w.dir_path +
                           " (error " + std::to_string(GetLastError()) + ") — will retry");
            }
            continue;
        }
        if (CreateIoCompletionPort(h_dir, static_cast<HANDLE>(_iocp), (ULONG_PTR)i, 0) == nullptr) {
            CloseHandle(h_dir);
            if (!w.lost_warned) {
                w.lost_warned = true;
                ezmk::common::warn(std::string("FileWatcher: watch lost for ") + w.dir_path +
                           " (IOCP re-associate failed) — will retry");
            }
            continue;
        }

        w.dir_handle = h_dir;
        if (win32_arm(w)) {
            if (w.lost_warned) {
                ezmk::common::info(std::string("FileWatcher: re-established watch for ") + w.dir_path);
            }
            w.lost_warned = false;
            w.repaired = true;
        } else if (!w.lost_warned) {
            w.lost_warned = true;
            ezmk::common::warn(std::string("FileWatcher: watch lost for ") + w.dir_path +
                       " (error " + std::to_string(GetLastError()) + ") — will retry");
        }
    }
}

void FileWatcher::win32_cleanup() {
    // 1.5.0-pre.1 (A-01): CancelIo only cancels I/O issued by the calling
    // thread, but the reads were posted by the worker. CancelIoEx cancels all
    // pending I/O for the handle, then we wait for exactly one completion per
    // armed read before closing handles / freeing OVERLAPPED and buffers.
    size_t pending = 0;
    for (auto& w : _watches) {
        if (!w.dir_handle) continue;
        if (w.armed) ++pending;
        CancelIoEx(static_cast<HANDLE>(w.dir_handle), nullptr);
    }
    if (_iocp) {
        size_t drained = 0;
        while (drained < pending) {
            DWORD bytes = 0;
            ULONG_PTR key = 0;
            OVERLAPPED* ov = nullptr;
            if (!GetQueuedCompletionStatus(static_cast<HANDLE>(_iocp), &bytes,
                                           &key, &ov, INFINITE)) {
                // A failed/cancelled completion still carries its OVERLAPPED;
                // only a null OVERLAPPED means the queue itself failed.
                if (ov) { ++drained; continue; }
                break;
            }
            if (ov) ++drained;
        }
    }
    for (auto& w : _watches) {
        if (w.dir_handle) {
            CloseHandle(static_cast<HANDLE>(w.dir_handle));
            w.dir_handle = nullptr;
        }
    }
    _watches.clear();
    // 1.1.3 C3: 释放本实例持有的 OVERLAPPED（仅清理自己的，不影响其他实例）
    for (void* p : _overlapped_pool) delete static_cast<OVERLAPPED*>(p);
    _overlapped_pool.clear();
    if (_iocp) {
        CloseHandle(static_cast<HANDLE>(_iocp));
        _iocp = nullptr;
    }
}

#endif // EZMK_FILEWATCHER_WIN

// ===================================================================
// Linux implementation (inotify)
// ===================================================================
#ifdef EZMK_FILEWATCHER_LINUX

// 1.5.0-dev.12 (A-03): register one directory. The caller holds
// platform_mutex_ (the worker's repair/refresh paths both do).
bool FileWatcher::linux_add_watch(const fs::path& dir) {
    if (inotify_fd_ < 0) return false;
    const std::string path = dir.string();
    for (const auto& [wd, p] : wd_to_path_) {
        (void)wd;
        if (p == path) return true;
    }
    const uint32_t mask = IN_CLOSE_WRITE | IN_CREATE | IN_DELETE | IN_MOVED_TO | IN_MODIFY;
    const int wd = inotify_add_watch(inotify_fd_, path.c_str(), mask);
    if (wd < 0) return false;
    wd_to_path_[wd] = path;
    return true;
}

void FileWatcher::linux_worker() {
    char buf[4096 * 4] __attribute__((aligned(__alignof__(struct inotify_event))));

    while (!_stop_requested) {
        struct pollfd pfd;
        pfd.fd = inotify_fd_;
        pfd.events = POLLIN;

        int ret = poll(&pfd, 1, 500); // 500ms timeout
        if (ret < 0) {
            if (errno == EINTR) continue;
            report_worker_error("inotify poll failed (errno " + std::to_string(errno) + ")");
            break;
        }
        if (ret == 0) {
            // Timeout — check debounce
            continue;
        }

        ssize_t len = read(inotify_fd_, buf, sizeof(buf));
        if (len < 0) {
            // 1.4.6 Q-29: the fd is non-blocking — a spurious poll wakeup can
            // yield EAGAIN; retry instead of killing the watch.
            if (errno == EINTR || errno == EAGAIN || errno == EWOULDBLOCK) continue;
            report_worker_error("inotify read failed (errno " + std::to_string(errno) + ")");
            break;
        }

        for (char* ptr = buf; ptr < buf + len; ) {
            auto* event = reinterpret_cast<struct inotify_event*>(ptr);

            // 1.4.2 F-31: the kernel dropped this watch (directory removed or
            // moved away, or the watch was explicitly removed). Erase the wd
            // mapping so a reused descriptor can never resolve to the stale
            // path; run()'s repair pass re-adds the watch when the directory
            // returns.
            if (event->mask & IN_IGNORED) {
                std::lock_guard<std::mutex> lock(_platform_mutex);
                wd_to_path_.erase(event->wd);
                ptr += sizeof(struct inotify_event) + event->len;
                continue;
            }

            if (event->len > 0) {
                std::string dir;
                {
                    std::lock_guard<std::mutex> lock(_platform_mutex);
                    auto it = wd_to_path_.find(event->wd);
                    if (it != wd_to_path_.end()) dir = it->second;
                }
                if (!dir.empty()) {
                    std::string fname = event->name;
                    // Skip editor temp files
                    if (!fname.empty() && (fname[0] == '.' || fname.back() == '~')) {
                        ptr += sizeof(struct inotify_event) + event->len;
                        continue;
                    }
                    note_event(fs::path(dir) / fname);
                }
            }
            ptr += sizeof(struct inotify_event) + event->len;
        }
    }
}

// 1.4.2 F-31: re-add watches whose directory disappeared and came back.
void FileWatcher::linux_repair_watches() {
    std::lock_guard<std::mutex> lock(_platform_mutex);
    for (auto& dir : _dirs) {
        std::string path = dir.string();

        bool watched = false;
        for (const auto& [wd, p] : wd_to_path_) {
            (void)wd;
            if (p == path) { watched = true; break; }
        }
        if (watched) {
            repair_warned_.erase(path);
            continue;
        }
        if (!ezmk::common::file_exists(dir)) continue;  // still gone — keep waiting

        if (!linux_add_watch(dir)) {
            // 1.4.2 F-31: warn once per loss instead of spamming every 2s.
            if (repair_warned_.insert(path).second) {
                ezmk::common::warn(std::string("FileWatcher: watch lost for ") + path +
                           " (errno " + std::to_string(errno) + ") — will retry");
            }
            continue;
        }
        bool was_warned = repair_warned_.erase(path) > 0;
        if (was_warned) {
            ezmk::common::info(std::string("FileWatcher: re-established watch for ") + path);
        }
    }
}

void FileWatcher::linux_cleanup() {
    if (inotify_fd_ >= 0) {
        close(inotify_fd_);
        inotify_fd_ = -1;
    }
}

#endif // EZMK_FILEWATCHER_LINUX

// ===================================================================
// macOS implementation (kqueue)
// ===================================================================
#ifdef EZMK_FILEWATCHER_MACOS

// 1.5.0-dev.12 (A-03): open + register one directory. The caller holds
// platform_mutex_ (worker repair/refresh and the initial single-threaded run).
bool FileWatcher::macos_add_watch(const fs::path& dir) {
    if (kq_ < 0) return false;
    const std::string path = dir.string();
    for (const auto& w : _watches) {
        if (w.path == path) return true;
    }
    if (!ezmk::common::file_exists(dir)) return false;
    const int fd = open(path.c_str(), O_RDONLY);
    if (fd < 0) return false;
    KqWatch w;
    w.path = path;
    w.fd = fd;
    if (!macos_register(w)) {
        close(fd);
        return false;
    }
    _watches.push_back(std::move(w));
    return true;
}

bool FileWatcher::macos_register(KqWatch& w) {
    struct kevent ch;
    EV_SET(&ch, static_cast<uintptr_t>(w.fd), EVFILT_VNODE,
           EV_ADD | EV_CLEAR | EV_ENABLE,
           NOTE_WRITE | NOTE_DELETE | NOTE_RENAME | NOTE_EXTEND,
           0, nullptr);
    return kevent(kq_, &ch, 1, nullptr, 0, nullptr) == 0;
}

void FileWatcher::macos_worker() {
    // kqueue EVFILT_VNODE semantics (1.2.0-dev.11):
    //  - The watch is on the directory vnode itself, NOT on its entries, and
    //    NOT recursive. Only the directory's own NOTE_WRITE/NOTE_DELETE/
    //    NOTE_RENAME/NOTE_EXTEND arrive — per-file events are NOT delivered.
    //  - Consequently the callback receives the watched directory path
    //    (w.path), never a specific changed file — unlike Windows/Linux.
    //    FSEvents-based per-file reporting is a separate, deferred work item.
    //  - 1.4.2 F-31: if the directory is deleted or renamed away the vnode goes
    //    stale; the watch is marked lost and run()'s repair pass reopens the
    //    (recreated) directory. (The watch still does not FOLLOW a rename.)
    //  - 1.4.2 F-36: the event arrays are sized from the watch count instead of
    //    a fixed 32 slots (which truncated events and overflowed `changes`).
    size_t n = 1;
    {
        std::lock_guard<std::mutex> lock(_platform_mutex);
        if (!_watches.empty()) n = _watches.size();
    }
    std::vector<struct kevent> events(n);

    while (!_stop_requested) {
        // 1.5.0-dev.12 (A-03): refresh_recursive_dirs() can add watches at
        // runtime; grow the event array so new fds are never truncated.
        {
            std::lock_guard<std::mutex> lock(_platform_mutex);
            if (_watches.size() > events.size()) events.resize(_watches.size());
        }
        struct timespec ts;
        ts.tv_sec = 0;
        ts.tv_nsec = 500 * 1000000; // 500ms

        int nev = kevent(kq_, nullptr, 0, events.data(),
                         static_cast<int>(events.size()), &ts);
        if (nev < 0) {
            if (errno == EINTR) continue;
            report_worker_error("kevent wait failed (errno " + std::to_string(errno) + ")");
            break;
        }

        for (int i = 0; i < nev; ++i) {
            if (events[i].filter != EVFILT_VNODE) continue;

            std::lock_guard<std::mutex> lock(_platform_mutex);
            for (auto& w : _watches) {
                if (static_cast<uintptr_t>(events[i].ident) !=
                    static_cast<uintptr_t>(w.fd)) {
                    continue;
                }
                if (events[i].fflags & (NOTE_DELETE | NOTE_RENAME)) {
                    // vnode gone — stop reporting it; repair reopens if the
                    // directory comes back.
                    w.lost = true;
                    break;
                }
                note_event(fs::path(w.path));
                if (!macos_register(w)) {
                    w.lost = true;
                    ezmk::common::warn(std::string("FileWatcher: kevent re-register failed for ") +
                               w.path + " (errno " + std::to_string(errno) + ")");
                }
                break;
            }
        }
    }
}

// 1.4.2 F-31: reopen watches whose directory disappeared and came back.
void FileWatcher::macos_repair_watches() {
    std::lock_guard<std::mutex> lock(_platform_mutex);
    for (auto& w : _watches) {
        if (!w.lost) continue;
        fs::path dir(w.path);
        if (!ezmk::common::file_exists(dir)) continue;  // still gone — keep waiting

        // 1.4.6 Q-09: reset the descriptor after closing it. Without this the
        // next repair pass closed the same (possibly recycled) fd again.
        if (w.fd >= 0) { close(w.fd); w.fd = -1; }
        int fd = open(w.path.c_str(), O_RDONLY);
        if (fd < 0) {
            if (repair_warned_.insert(w.path).second) {
                ezmk::common::warn(std::string("FileWatcher: watch lost for ") + w.path +
                           " (errno " + std::to_string(errno) + ") — will retry");
            }
            continue;
        }
        w.fd = fd;
        if (!macos_register(w)) {
            if (repair_warned_.insert(w.path).second) {
                ezmk::common::warn(std::string("FileWatcher: watch lost for ") + w.path +
                           " (kevent register failed) — will retry");
            }
            close(w.fd);
            w.fd = -1;
            continue;
        }
        bool was_warned = repair_warned_.erase(w.path) > 0;
        w.lost = false;
        if (was_warned) {
            ezmk::common::info(std::string("FileWatcher: re-established watch for ") + w.path);
        }
    }
}

void FileWatcher::macos_cleanup() {
    for (auto& w : _watches) {
        if (w.fd >= 0) close(w.fd);
    }
    _watches.clear();
    if (kq_ >= 0) {
        close(kq_);
        kq_ = -1;
    }
}

#endif // EZMK_FILEWATCHER_MACOS

// ===================================================================
// run() — platform dispatch
// ===================================================================

void FileWatcher::run() {
    if (_dirs.empty()) {
        ezmk::common::warn("FileWatcher: no directories to watch");
        return;
    }

    _running = true;
    _stop_requested = false;
    _worker_error = false;
    {
        std::lock_guard<std::mutex> lock(_worker_error_mutex);
        _worker_error_msg.clear();
    }

#ifdef EZMK_FILEWATCHER_WIN
    // Create IOCP
    _iocp = CreateIoCompletionPort(INVALID_HANDLE_VALUE, nullptr, 0, 1);
    if (!_iocp) {
        ezmk::common::error("FileWatcher: failed to create IOCP");
        _running = false;
        return;
    }

    // Add all watches (each entry keeps its own handle/buffer/OVERLAPPED; the
    // worker posts the initial reads).
    for (auto& dir : _dirs) {
        win32_add_watch(dir);
    }

    if (_watches.empty()) {
        ezmk::common::error("FileWatcher: no directories could be opened for watching");
        CloseHandle(static_cast<HANDLE>(_iocp));
        _iocp = nullptr;
        _running = false;
        return;
    }

    // Start worker thread
    _worker = std::thread(&FileWatcher::win32_worker, this);

    // Main loop: debounce flushing + worker-death detection + watch repair
    main_loop();

    // Signal IOCP to wake up worker
    PostQueuedCompletionStatus(static_cast<HANDLE>(_iocp), 0, 0, nullptr);

    if (_worker.joinable()) _worker.join();
    win32_cleanup();
    _running = false;

#elif defined(EZMK_FILEWATCHER_LINUX)
    inotify_fd_ = inotify_init1(IN_NONBLOCK);
    if (inotify_fd_ < 0) {
        ezmk::common::error("FileWatcher: inotify_init failed");
        _running = false;
        return;
    }

    for (auto& dir : _dirs) {
        if (!ezmk::common::file_exists(dir)) {
            ezmk::common::warn(std::string("watch directory not found, skipping: ") + dir.string());
            continue;
        }
        if (!linux_add_watch(dir)) {
            ezmk::common::warn(std::string("failed to watch directory: ") + dir.string());
        }
    }

    if (wd_to_path_.empty()) {
        ezmk::common::error("FileWatcher: no directories could be opened for watching");
        close(inotify_fd_);
        inotify_fd_ = -1;
        _running = false;
        return;
    }

    _worker = std::thread(&FileWatcher::linux_worker, this);

    // Main loop: debounce flushing + worker-death detection + watch repair
    main_loop();

    if (_worker.joinable()) _worker.join();
    linux_cleanup();
    _running = false;

#elif defined(EZMK_FILEWATCHER_MACOS)
    kq_ = kqueue();
    if (kq_ < 0) {
        ezmk::common::error("FileWatcher: kqueue creation failed");
        _running = false;
        return;
    }

    // 1.5.0-dev.12 (A-03): macos_add_watch opens AND registers each directory
    // immediately (one kevent per fd); recursion is expanded into extra watches.
    for (auto& dir : _dirs) {
        if (!ezmk::common::file_exists(dir)) {
            ezmk::common::warn(std::string("watch directory not found, skipping: ") + dir.string());
            continue;
        }
        if (!macos_add_watch(dir)) {
            ezmk::common::warn(std::string("failed to open watch directory: ") + dir.string());
        }
    }

    if (_watches.empty()) {
        ezmk::common::error("FileWatcher: no directories could be opened for watching");
        close(kq_);
        kq_ = -1;
        _running = false;
        return;
    }

    _worker = std::thread(&FileWatcher::macos_worker, this);

    // Main loop: debounce flushing + worker-death detection + watch repair
    main_loop();

    if (_worker.joinable()) _worker.join();
    macos_cleanup();
    _running = false;

#else
    ezmk::common::error("FileWatcher: unsupported platform");
    _running = false;
#endif

    // Final flush of any remaining pending paths
    flush_pending();
}

} // namespace ezmk::common
