#pragma once

// Basic value types shared across EazyMake modules.
// Kept free of module dependencies so every subsystem can include this header.

#include <stdexcept>
#include <string>
#include <string_view>

namespace ezmk::defines {

// Fatal error — thrown instead of exit(1) so destructors run and temp files get cleaned.
class fatal_error : public std::runtime_error {
public:
    explicit fatal_error(std::string_view msg) : std::runtime_error(std::string(msg)) {}
};

// 0.9.6+ — Version constraint for dependency entries
struct VersionConstraint {
    enum Op { None, Exact, Compatible, Approx, Gte, Gt };
    Op op = None;
    std::string version;  // e.g. "1.2.3"
};

// Parse a language string like "C++17" into compiler name and -std= flag.
// Returns {"g++", "-std=c++17"} for C++; {"gcc", "-std=c11"} for C.
struct LanguageInfo {
    std::string compiler;            // default compiler from config ("g++" or "gcc")
    std::string std_flag;            // 1.3.1: effective flag — a range takes min ("-std=c++17" / "-std=gnu++17")
    std::string detected_compiler;   // runtime-detected compiler, empty if not yet probed
    bool gnu_extensions = false;     // 1.1.0-dev.4: true if GNU prefix detected
    std::string normalized_lang;     // 1.1.0-dev.4: e.g. "CPP17" (for EZMK_LANG macro); a range yields the min canonical form
    int min_ver = 0;                 // 1.3.1: parsed lower bound (0 = not declared); exact values fill this too
    int max_ver = 0;                 // 1.3.1: upper bound (0 = no upper bound / not declared)
};

} // namespace ezmk::defines
