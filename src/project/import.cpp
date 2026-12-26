// src/project/import.cpp — CMake 项目导入（1.2.0，实验性）
// 轻量 CMake 解析 + 有限变量展开（§3.2「变量展开策略」）。
// 阶段一：命令骨架 + 解析器；阶段二：核心映射（§3.2 八命令）+ find_package /
// 条件编译 best-effort。拒绝逻辑（阶段三）与生成物打磨（阶段三）后续补充。
#include "ezmk/project/import.hpp"
#include "ezmk/common/i18n/i18n.hpp"
#include "ezmk/common/util.hpp"
#include "ezmk/project/pkg_alias.hpp"      // 共享包别名表（dev.2 export / dev.4 import）

#include <algorithm>
#include <cctype>
#include <cstring>
#include <ctime>
#include <fstream>
#include <map>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace ezmk::project {

namespace {

static std::string comment_safe(std::string s);

// ===================================================================
// 轻量 CMake 解析
// ===================================================================

struct CmakeCall {
    std::string name;
    std::vector<std::string> args;
};

std::string read_file(const fs::path& p) {
    std::ifstream f(p);
    std::ostringstream ss;
    ss << f.rdbuf();
    return ss.str();
}

void skip_space(const std::string& s, size_t& i) {
    while (i < s.size() && std::isspace(static_cast<unsigned char>(s[i]))) ++i;
}

// 解析 [[...]] / [=[...]=] 长字符串（i 指向第一个 '['）。
std::string parse_bracket(const std::string& s, size_t& i) {
    size_t eq = 0, j = i + 1;
    while (j < s.size() && s[j] == '=') { ++eq; ++j; }
    ++j;  // 跳过第二个 '['
    std::string closer = "]" + std::string(eq, '=') + "]";
    size_t pos = s.find(closer, j);
    std::string out;
    if (pos == std::string::npos) { out = s.substr(j); i = s.size(); }
    else { out = s.substr(j, pos - j); i = pos + closer.size(); }
    return out;
}

// 跳过注释（i 指向 '#'）。CMake 的括号注释 `#[[ ... ]]` / `#[=[ ... ]=]` 可跨行——
// 只跳到行尾会把注释体当真实命令解析（含 add_custom_command 时误拒绝，含
// add_executable 时静默污染结果）。先检测括号注释形态，否则按行注释处理。
void skip_comment(const std::string& s, size_t& i) {
    if (i + 1 < s.size() && s[i] == '#' &&
        (s[i + 1] == '[' ||
         (s[i + 1] == '=' && i + 2 < s.size() && s[i + 2] == '['))) {
        // `#[[` 或 `#[=` 起头：跳过 '#' 后复用 parse_bracket 的 [=[...]=] 扫描。
        size_t j = i + 1;
        parse_bracket(s, j);
        i = j;
        return;
    }
    while (i < s.size() && s[i] != '\n') ++i;
}

// 解析 "..."（i 指向开引号），返回去转义后的内容。
std::string parse_quoted(const std::string& s, size_t& i) {
    ++i;  // 跳过开引号
    std::string out;
    while (i < s.size() && s[i] != '"') {
        if (s[i] == '\\' && i + 1 < s.size()) {
            char c = s[i + 1];
            out += (c == 'n') ? '\n' : (c == 't') ? '\t' : (c == 'r') ? '\r' : c;
            i += 2;
        } else {
            out += s[i];
            ++i;
        }
    }
    if (i < s.size()) ++i;  // 跳过闭引号
    return out;
}

// 解析裸参数（到空白 / '(' / ')' / '#'）。
std::string parse_unquoted(const std::string& s, size_t& i) {
    std::string out;
    while (i < s.size()) {
        char c = s[i];
        if (std::isspace(static_cast<unsigned char>(c)) || c == '(' || c == ')' || c == '#')
            break;
        out += c;
        ++i;
    }
    return out;
}

// 解析命令调用参数列表（i 指向 '('）。
std::vector<std::string> parse_args(const std::string& s, size_t& i) {
    ++i;  // 跳过 '('
    std::vector<std::string> args;
    while (i < s.size()) {
        skip_space(s, i);
        if (i >= s.size()) break;
        char c = s[i];
        if (c == '#') { skip_comment(s, i); continue; }
        if (c == ')') { ++i; break; }
        if (c == '"') { args.push_back(parse_quoted(s, i)); continue; }
        if (c == '[' && i + 1 < s.size() && (s[i + 1] == '[' || s[i + 1] == '=')) {
            args.push_back(parse_bracket(s, i)); continue;
        }
        if (c == '(') { ++i; continue; }  // 嵌套 '(' —— 跳过（mapped 命令不用）
        std::string arg = parse_unquoted(s, i);
        if (arg.empty()) { if (i < s.size()) ++i; continue; }  // 保证前进，防死循环
        args.push_back(arg);
    }
    return args;
}

// 解析整个 CMakeLists.txt → 命令调用列表。
std::vector<CmakeCall> parse_cmake(const std::string& src) {
    std::vector<CmakeCall> calls;
    size_t i = 0;
    while (i < src.size()) {
        skip_space(src, i);
        if (i >= src.size()) break;
        char c = src[i];
        if (c == '#') { skip_comment(src, i); continue; }
        if (!std::isalpha(static_cast<unsigned char>(c)) && c != '_') { ++i; continue; }
        size_t start = i;
        while (i < src.size()) {
            char d = src[i];
            if (!std::isalnum(static_cast<unsigned char>(d)) && d != '_') break;
            ++i;
        }
        std::string name = src.substr(start, i - start);
        skip_space(src, i);
        if (i < src.size() && src[i] == '(') {
            calls.push_back({name, parse_args(src, i)});
        }
    }
    return calls;
}

// ===================================================================
// 有限变量表（§3.2 变量展开策略）
// ===================================================================

// 值是否为常量（不含 ${} / $<...> / $ENV{}）。
bool is_constant(const std::string& v) {
    return v.find("${") == std::string::npos
        && v.find("$<") == std::string::npos
        && v.find("$ENV{") == std::string::npos;
}

// 构建有限变量表：仅捕获顶层、条件块外的常量 set()；被修改的变量剔除。
std::map<std::string, std::string> build_var_table(const std::vector<CmakeCall>& calls) {
    std::map<std::string, std::string> table;
    int depth = 0;  // 条件/函数块嵌套深度
    for (const auto& call : calls) {
        if (call.name == "if" || call.name == "function" || call.name == "macro"
            || call.name == "foreach" || call.name == "while")
            ++depth;
        else if (call.name == "endif" || call.name == "endfunction"
                 || call.name == "endmacro" || call.name == "endforeach"
                 || call.name == "endwhile")
            depth = depth > 0 ? depth - 1 : 0;

        if (depth == 0 && call.name == "set" && call.args.size() >= 2) {
            const std::string& vname = call.args[0];
            if (vname.find("${") == std::string::npos && vname.find("$<") == std::string::npos) {
                bool all_const = true;
                for (size_t k = 1; k < call.args.size(); ++k)
                    if (!is_constant(call.args[k])) { all_const = false; break; }
                if (all_const) {
                    std::string val;
                    for (size_t k = 1; k < call.args.size(); ++k) {
                        if (k > 1) val += ";";
                        val += call.args[k];
                    }
                    table[vname] = val;
                }
            }
        } else {
            // 变量被任何命令修改 → 剔除（再次 set / list(APPEND ...)）
            if (call.name == "set" && !call.args.empty())
                table.erase(call.args[0]);
            if (call.name == "list" && call.args.size() >= 2 && call.args[0] == "APPEND")
                table.erase(call.args[1]);
        }
    }
    return table;
}

// 单层（非递归）${VAR} 展开。
std::string expand_var(std::string arg, const std::map<std::string, std::string>& table) {
    std::string out;
    size_t i = 0;
    while (i < arg.size()) {
        if (arg[i] == '$' && i + 1 < arg.size() && arg[i + 1] == '{') {
            size_t close = arg.find('}', i + 2);
            if (close != std::string::npos) {
                std::string vname = arg.substr(i + 2, close - (i + 2));
                auto it = table.find(vname);
                if (it != table.end()) { out += it->second; i = close + 1; continue; }
            }
        }
        out += arg[i];
        ++i;
    }
    return out;
}

// 展开 + 按 ';' 拆分（CMake 列表展开为多个参数）。
std::vector<std::string> expand_args(const std::string& raw,
                                     const std::map<std::string, std::string>& table) {
    std::string e = expand_var(raw, table);
    std::vector<std::string> out;
    size_t start = 0;
    for (size_t i = 0; i <= e.size(); ++i) {
        if (i == e.size() || e[i] == ';') {
            out.push_back(e.substr(start, i - start));
            start = i + 1;
        }
    }
    return out;
}

// 是否仍含未解析变量/生成器表达式。
bool unparsed(const std::string& s) {
    return s.find("${") != std::string::npos || s.find("$<") != std::string::npos;
}

// ===================================================================
// 平台条件求值（best-effort，§3.3-2）
// ===================================================================

// 当前平台模型：导入运行平台即目标平台（Windows 开发机 → WIN32=true）。
std::optional<bool> eval_cond(const std::vector<std::string>& args,
                              const std::map<std::string, std::string>& table) {
    if (args.empty()) return std::nullopt;
    if (args.size() == 1) {
        const std::string& a = args[0];
        // 1.4.11 Q4-32: evaluate against the HOST platform (the importer's
        // "imported platform == target platform" model) instead of hardcoding
        // Windows, which imported the WIN32 branch on Linux/macOS too.
        if (a == "WIN32") {
#ifdef EZMK_WIN
            return true;
#else
            return false;
#endif
        }
        if (a == "UNIX") {
#if defined(EZMK_WIN)
            return false;
#else
            return true;
#endif
        }
        if (a == "APPLE") {
#if defined(__APPLE__)
            return true;
#else
            return false;
#endif
        }
        if (a == "MSVC")    return false;  // ezmk 用 g++
        if (a == "ANDROID" || a == "IOS") return false;
        if (a == "CMAKE_SYSTEM_NAME") return false;
        if (a.find("${") != std::string::npos || a.find("$ENV") != std::string::npos)
            return std::nullopt;
        // 常量变量查表：set(VAR ON/OFF) / 非空
        auto it = table.find(a);
        if (it != table.end()) {
            std::string v = it->second;
            for (auto& c : v) c = static_cast<char>(std::toupper((unsigned char)c));
            return v == "ON" || v == "TRUE" || v == "1" || v == "YES";
        }
        return std::nullopt;  // 自定义变量未解析 → 无法求值
    }
    if (args.size() >= 2 && args[0] == "NOT") {
        std::vector<std::string> inner(args.begin() + 1, args.end());
        auto r = eval_cond(inner, table);
        if (r) return !*r;
        return std::nullopt;
    }
    if (args.size() >= 3 && args[0] == "CMAKE_SYSTEM_NAME") {
        std::string target = args[2];
        for (auto& c : target) c = static_cast<char>(std::toupper((unsigned char)c));
#ifdef EZMK_WIN
        return target.find("WINDOW") != std::string::npos;
#else
        return target.find("LINUX") != std::string::npos;
#endif
    }
    return std::nullopt;  // AND/OR/比较 → 无法求值（跳过 + TODO）
}

// ===================================================================
// 核心映射（§3.2）
// ===================================================================

bool is_source_file(const std::string& p) {
    static const char* k_src_ext[] = {".c", ".cc", ".cpp", ".cxx", ".c++", ".m", ".mm"};
    for (auto ext : k_src_ext)
        if (p.size() >= std::strlen(ext) &&
            p.compare(p.size() - std::strlen(ext), std::strlen(ext), ext) == 0)
            return true;
    return false;
}

void ascii_upper(std::string& s) {
    for (auto& c : s) c = static_cast<char>(std::toupper((unsigned char)c));
}
void ascii_lower(std::string& s) {
    for (auto& c : s) c = static_cast<char>(std::tolower((unsigned char)c));
}

// 1.2.0-dev.11: CMake target_* visibility/config keywords — these must be
// skipped, not collected as paths/options. Covers the common set plus
// target_link_libraries SYSTEM and per-config keywords.
bool is_target_keyword(const std::string& s) {
    std::string u = s;
    ascii_upper(u);
    // 1.4.11 Q4-33: also cover debug/optimized/general (link config) and
    // BEFORE (include order) — these were imported as bogus libs/include dirs.
    return u == "PRIVATE" || u == "PUBLIC" || u == "INTERFACE" ||
           u == "SYSTEM" || u == "REQUIRED" || u == "EXCLUDE_FROM_ALL" ||
           u == "OBJECT" || u == "ALL" || u == "DEBUG" || u == "OPTIMIZED" ||
           u == "GENERAL" || u == "BEFORE";
}

std::string join(const std::vector<std::string>& v, const char* sep = " ") {
    std::string out;
    for (size_t i = 0; i < v.size(); ++i) {
        if (i) out += sep;
        out += v[i];
    }
    return out;
}

// ISO 8601 时间戳（与 repo.cpp::now_iso 同格式，%Y-%m-%dT%H:%M:%SZ）。
// 1.4.2 F-37: 线程安全（localtime_r/localtime_s，见 ezmk::common::iso_time_now）。
std::string now_iso() {
    return ezmk::common::iso_time_now();
}

// ===================================================================
// 拒绝检测（§3.4 非声明式写法 → 事务性中止）
// ===================================================================

// 返回首个拒绝原因（空串 = 无拒绝）。检测：
//   自定义命令 add_custom_command / add_custom_target
//   外部依赖查找 pkg_check_modules / execute_process
//   函数/宏定义 function() / macro()
//   生成器表达式 $<...>
std::string find_rejection(const std::vector<CmakeCall>& calls) {
    static const char* k_reject_cmds[] = {
        "add_custom_command", "add_custom_target",
        "pkg_check_modules", "execute_process",
    };
    for (const auto& call : calls) {
        for (auto c : k_reject_cmds)
            if (call.name == c)
                return call.name + "(" + join(call.args) + ")";
        if (call.name == "function" || call.name == "macro")
            return call.name + "(" + join(call.args) + ")";
        for (const auto& a : call.args)
            if (a.find("$<") != std::string::npos)
                return "generator expression " + a;
    }
    return "";
}

struct ImportedProject {
    std::string name;
    std::string type = "executable";
    std::string version = "0.1.0";
    std::string language = "C++17";
    bool header_only = false;                   // 1.4.2 F-07: INTERFACE library → header-only
    std::string main_target;                    // 首个 add_executable/library 目标
    std::vector<std::string> src_files;
    std::vector<std::string> src_dirs;          // 源文件所在目录（相对项目根，去重）
    std::vector<std::string> include_dirs;
    std::map<std::string, std::string> macros;
    std::vector<std::string> compile_flags;
    std::vector<std::string> targets;    // 无法识别的链接库（去 -l）
    std::set<std::string> find_packages;        // find_package → ezmk 包名
    std::map<std::string, std::string> find_pkg_versions;
    std::vector<std::string> todos;             // 未解析参数/未求值条件块的 TODO 注释
};

ImportedProject build_project(const std::vector<CmakeCall>& calls,
                              const std::map<std::string, std::string>& table,
                              const fs::path& project_root) {
    ImportedProject p;
    p.name = project_root.filename().string();

    // 条件栈：optional<bool>，nullopt = 无法求值（跳过内容 + TODO）。
    std::vector<std::optional<bool>> cond_stack;
    // 1.4.11 Q4-31: per-frame "a branch was already taken" latch. Storing the
    // taken state as false made it indistinguishable from "condition false",
    // so a later elseif/else executed even after an earlier branch ran.
    std::vector<bool> cond_taken;
    std::set<std::string> todo_seen;

    // 1.4.0-dev.4: CMake 标准跟踪——set_target_properties / target_compile_features
    // 提取 CXX_STANDARD/C_STANDARD → 区间 language（">=CPP<N>"，语义 A）。
    bool std_seen = false;
    bool std_is_cxx = true;      // family 由设置标准的属性决定
    int std_ver = 0;
    bool std_extensions = false; // CXX_EXTENSIONS 显式 ON → GNU 前缀

    auto add_todo = [&](const std::string& note) {
        if (todo_seen.insert(note).second) p.todos.push_back(note);
    };
    auto is_skipped = [&]() {
        for (auto& c : cond_stack)
            if (!c.value_or(false)) return true;
        return false;
    };

    for (const auto& call : calls) {
        // ---- 条件/函数块 ----
        if (call.name == "if") {
            auto r = eval_cond(call.args, table);
            if (r) {
                cond_stack.push_back(*r);
                cond_taken.push_back(*r);
            } else {
                cond_stack.push_back(std::nullopt);
                cond_taken.push_back(false);
                add_todo("未求值的条件块: if(" + join(call.args) + ")");
            }
            continue;
        }
        if (call.name == "elseif") {
            if (!cond_stack.empty()) {
                if (!cond_stack.back().has_value()) {
                    // 1.4.2 F-08: the enclosing if could not be evaluated, so the
                    // whole chain is indeterminate — never adopt this branch
                    // (the old code evaluated it and replaced the nullopt frame,
                    // effectively treating an unknown condition as true).
                    add_todo("未求值的条件块: elseif(" + join(call.args) + ")");
                } else if (cond_taken.back()) {
                    // 1.4.11 Q4-31: an earlier branch already ran — this one and
                    // any later branch must stay inactive.
                    cond_stack.back() = false;
                } else {
                    auto r = eval_cond(call.args, table);
                    cond_stack.back() = r;
                    if (r && *r) cond_taken.back() = true;
                    if (!r) add_todo("未求值的条件块: elseif(" + join(call.args) + ")");
                }
            }
            continue;
        }
        if (call.name == "else") {
            if (!cond_stack.empty()) {
                if (!cond_stack.back().has_value()) {
                    // 1.4.2 F-08: keep the indeterminate frame — the else branch
                    // of an unevaluated condition must stay skipped, not be
                    // inverted into "true".
                    add_todo("未求值的条件块: else()");
                } else if (cond_taken.back()) {
                    // 1.4.11 Q4-31: a previous branch already ran.
                    cond_stack.back() = false;
                } else {
                    cond_stack.back() = true;
                    cond_taken.back() = true;
                }
            }
            continue;
        }
        if (call.name == "endif") {
            if (!cond_stack.empty()) cond_stack.pop_back();
            if (!cond_taken.empty()) cond_taken.pop_back();
            continue;
        }
        // 函数/宏/循环：内容跳过（阶段三再决定拒绝策略）。
        if (call.name == "function" || call.name == "macro" ||
            call.name == "foreach" || call.name == "while") {
            cond_stack.push_back(false);
            cond_taken.push_back(false);
            continue;
        }
        if (call.name == "endfunction" || call.name == "endmacro" ||
            call.name == "endforeach" || call.name == "endwhile") {
            if (!cond_stack.empty()) cond_stack.pop_back();
            if (!cond_taken.empty()) cond_taken.pop_back();
            continue;
        }

        if (is_skipped()) continue;

        // ---- 映射命令 ----
        if (call.name == "project") {
            if (!call.args.empty()) {
                p.name = call.args[0];
                for (size_t k = 1; k + 1 < call.args.size(); ++k) {
                    std::string key = call.args[k];
                    ascii_upper(key);
                    if (key == "VERSION") p.version = call.args[k + 1];
                    else if (key == "LANGUAGES") {
                        // 1.5.0: LANGUAGES takes a LIST — the old code read a
                        // single token, so project(... LANGUAGES C CXX) was
                        // imported as C17 and the .cpp sources failed to build.
                        bool saw_c = false, saw_cxx = false;
                        size_t m = k + 1;
                        for (; m < call.args.size(); ++m) {
                            std::string lang = call.args[m];
                            ascii_upper(lang);
                            if (lang == "VERSION" || lang == "DESCRIPTION" ||
                                lang == "HOMEPAGE" || lang == "LANGUAGES") {
                                break;
                            }
                            if (lang.find("CXX") != std::string::npos) saw_cxx = true;
                            else if (lang.find("C") != std::string::npos) saw_c = true;
                        }
                        if (saw_cxx) p.language = "C++17";
                        else if (saw_c) p.language = "C17";
                        k = (m > k + 1) ? m - 1 : k;
                    }
                }
            }
        } else if (call.name == "add_executable") {
            if (!call.args.empty()) { p.main_target = call.args[0]; p.type = "executable"; }
            for (size_t k = 1; k < call.args.size(); ++k) {
                for (auto& a : expand_args(call.args[k], table)) {
                    if (unparsed(a)) add_todo("未解析的参数: " + call.args[k]);
                    else if (is_source_file(a)) p.src_files.push_back(a);
                }
            }
        } else if (call.name == "add_library") {
            // 1.4.2 F-07: keyword-aware parsing. The old code read args[1] as the
            // library type and never collected sources: `add_library(foo a.cpp)`
            // imported as an executable with no sources, and INTERFACE libraries
            // silently became static ones.
            if (!call.args.empty()) p.main_target = call.args[0];
            std::string lib_type;
            for (size_t k = 1; k < call.args.size(); ++k) {
                const std::string& a = call.args[k];
                std::string u = a;
                ascii_upper(u);
                if (u == "STATIC" || u == "SHARED" || u == "MODULE" || u == "INTERFACE") {
                    if (lib_type.empty()) lib_type = u;
                    continue;
                }
                if (u == "OBJECT") {
                    // 1.4.11 Q4-33: record OBJECT explicitly (handled below).
                    if (lib_type.empty()) lib_type = u;
                    continue;
                }
                if (u == "EXCLUDE_FROM_ALL" || u == "ALIAS" || u == "IMPORTED" ||
                    u == "GLOBAL" || is_target_keyword(u)) {
                    continue;
                }
                for (auto& src : expand_args(a, table)) {
                    if (unparsed(src)) add_todo("未解析的参数: " + a);
                    else if (is_source_file(src)) p.src_files.push_back(src);
                }
            }
            if (lib_type == "INTERFACE") {
                // Header-only library: static type + header_only, so only
                // include/ is installed and nothing is compiled.
                p.type = "static";
                p.header_only = true;
            } else if (lib_type == "MODULE") {
                // CMake MODULE = runtime-loadable plugin → closest EazyMake
                // mapping is a shared library (flagged as a TODO).
                p.type = "shared";
                add_todo("MODULE 库按 shared 处理: " +
                         (call.args.empty() ? std::string("<unnamed>") : call.args[0]));
            } else if (lib_type == "SHARED") {
                p.type = "shared";
            } else if (lib_type == "OBJECT") {
                // CMake OBJECT libraries have no direct EazyMake equivalent;
                // closest is static (flagged as a TODO).
                p.type = "static";
                add_todo("OBJECT 库按 static 处理: " +
                         (call.args.empty() ? std::string("<unnamed>") : call.args[0]));
            } else {
                // No explicit type → CMake's default is STATIC (never executable).
                p.type = "static";
            }
        } else if (call.name == "target_sources" && !p.main_target.empty() &&
                   call.args.size() >= 2 && call.args[0] == p.main_target) {
            // 1.2.0-dev.11: keyword-aware — "target_sources(foo PRIVATE a.cpp)"
            // and the legacy no-keyword form both work; keyword tokens skipped.
            size_t start = (call.args.size() >= 2 && is_target_keyword(call.args[1])) ? 2 : 1;
            for (size_t k = start; k < call.args.size(); ++k) {
                if (is_target_keyword(call.args[k])) continue;
                for (auto& a : expand_args(call.args[k], table)) {
                    if (unparsed(a)) add_todo("未解析的参数: " + call.args[k]);
                    else if (is_source_file(a)) p.src_files.push_back(a);
                }
            }
        } else if (call.name == "target_include_directories" && !p.main_target.empty() &&
                   call.args.size() >= 2 && call.args[0] == p.main_target) {
            size_t start = (call.args.size() >= 2 && is_target_keyword(call.args[1])) ? 2 : 1;
            for (size_t k = start; k < call.args.size(); ++k) {
                if (is_target_keyword(call.args[k])) continue;
                for (auto& a : expand_args(call.args[k], table)) {
                    if (unparsed(a)) add_todo("未解析的参数: " + call.args[k]);
                    else p.include_dirs.push_back(a);
                }
            }
        } else if (call.name == "target_compile_definitions" && !p.main_target.empty() &&
                   call.args.size() >= 2 && call.args[0] == p.main_target) {
            size_t start = (call.args.size() >= 2 && is_target_keyword(call.args[1])) ? 2 : 1;
            for (size_t k = start; k < call.args.size(); ++k) {
                if (is_target_keyword(call.args[k])) continue;
                std::string a = expand_var(call.args[k], table);
                if (unparsed(a)) { add_todo("未解析的参数: " + call.args[k]); continue; }
                auto eq = a.find('=');
                if (eq != std::string::npos) p.macros[a.substr(0, eq)] = a.substr(eq + 1);
                else p.macros[a] = "";
            }
        } else if (call.name == "target_compile_options" && !p.main_target.empty() &&
                   call.args.size() >= 2 && call.args[0] == p.main_target) {
            size_t start = (call.args.size() >= 2 && is_target_keyword(call.args[1])) ? 2 : 1;
            for (size_t k = start; k < call.args.size(); ++k) {
                if (is_target_keyword(call.args[k])) continue;
                std::string a = expand_var(call.args[k], table);
                if (unparsed(a)) { add_todo("未解析的参数: " + call.args[k]); continue; }
                p.compile_flags.push_back(a);
            }
        } else if (call.name == "target_link_libraries" && !p.main_target.empty() &&
                   call.args.size() >= 2 && call.args[0] == p.main_target) {
            size_t start = (call.args.size() >= 2 && is_target_keyword(call.args[1])) ? 2 : 1;
            for (size_t k = start; k < call.args.size(); ++k) {
                if (is_target_keyword(call.args[k])) continue;
                for (auto& a : expand_args(call.args[k], table)) {
                    if (unparsed(a)) { add_todo("未解析的参数: " + call.args[k]); continue; }
                    std::string lib = a;
                    if (lib.rfind("-l", 0) == 0) lib = lib.substr(2);
                    std::string low = lib;
                    ascii_lower(low);
                    if (p.find_packages.count(low)) continue;  // 走 [depends]
                    p.targets.push_back(lib);
                }
            }
        } else if (call.name == "find_package") {
            if (!call.args.empty()) {
                std::string raw = call.args[0];
                const char* mapped = pkg_alias_from_find(raw);
                std::string pkg = (mapped && mapped[0]) ? std::string(mapped) : raw;
                ascii_lower(pkg);
                p.find_packages.insert(pkg);
                if (call.args.size() >= 2 && call.args[1] != "REQUIRED" &&
                    call.args[1].find("REQUIRED") == std::string::npos) {
                    p.find_pkg_versions[pkg] = call.args[1];
                }
            }
        } else if (call.name == "set_target_properties") {
            // 1.4.0-dev.4: PROPERTIES 键值对扫描——CXX_STANDARD/C_STANDARD → N、
            // CXX_EXTENSIONS/C_EXTENSIONS ON → GNU 前缀、CXX_STANDARD_REQUIRED
            // （信息性：ezmk 区间语义天然"达不到就警告"，无需映射）。
            // 标准以"最后出现"为准；非数字/变量未解析 → 忽略（回退现状）。
            bool in_props = false;
            for (size_t k = 0; k + 1 < call.args.size(); ++k) {
                std::string key = call.args[k];
                ascii_upper(key);
                if (key == "PROPERTIES") { in_props = true; continue; }
                if (!in_props) continue;
                std::string val = expand_var(call.args[k + 1], table);
                if (key == "CXX_STANDARD" || key == "C_STANDARD") {
                    try {
                        int v = std::stoi(val);
                        if (v > 0) {
                            std_ver = v;
                            std_is_cxx = (key == "CXX_STANDARD");
                            std_seen = true;
                        }
                    } catch (...) {}
                } else if (key == "CXX_EXTENSIONS" || key == "C_EXTENSIONS") {
                    std::string u = val;
                    ascii_upper(u);
                    std_extensions = (u == "ON" || u == "TRUE" || u == "1");
                }
                ++k;  // consume the value token
            }
        } else if (call.name == "target_compile_features" && !call.args.empty()) {
            // 1.4.0-dev.4: cxx_std_<N> / c_std_<N>（双路径，坑 1）。
            for (size_t k = 1; k < call.args.size(); ++k) {
                std::string a = call.args[k];
                if (unparsed(a)) continue;
                try {
                    if (a.rfind("cxx_std_", 0) == 0 && a.size() > 8) {
                        int v = std::stoi(a.substr(8));
                        if (v > 0) { std_ver = v; std_is_cxx = true; std_seen = true; }
                    } else if (a.rfind("c_std_", 0) == 0 && a.size() > 6) {
                        int v = std::stoi(a.substr(6));
                        if (v > 0) { std_ver = v; std_is_cxx = false; std_seen = true; }
                    }
                } catch (...) {}
            }
        }
    }

    // 1.4.0-dev.4: 标准映射——CXX_STANDARD/C_STANDARD → 区间 language
    // （">=CPP<N>"，语义 A：编译取 min=N，dev.3 协商自动惠及）；CXX_EXTENSIONS
    // 显式 ON → GNU 前缀（">=GNUCPP<N>"）；无标准 → 现状回退（LANGUAGES 决定）。
    if (std_seen && std_ver > 0) {
        std::string v = std::to_string(std_ver);
        if (std_is_cxx)
            p.language = std_extensions ? (">=GNUCPP" + v) : (">=CPP" + v);
        else
            p.language = std_extensions ? (">=GNUC" + v) : (">=C" + v);
    }

    // 源文件所在目录 → src_dirs（相对项目根，去重保序）。
    {
        std::vector<std::string> dirs;
        std::set<std::string> seen;
        for (auto& f : p.src_files) {
            fs::path fp(f);
            std::string dir = fp.parent_path().empty() ? "." : fp.parent_path().string();
            std::replace(dir.begin(), dir.end(), '\\', '/');
            if (seen.insert(dir).second) dirs.push_back(dir);
        }
        p.src_dirs = dirs;
    }
    return p;
}

std::string str_array(const std::vector<std::string>& v) {
    std::string out = "[";
    for (size_t i = 0; i < v.size(); ++i) {
        if (i) out += ", ";
        out += ezmk::common::toml_quote(v[i]);
    }
    out += "]";
    return out;
}

std::string build_toml(const ImportedProject& p) {
    std::string t;
    t += "# ============================================\n";
    t += "# 此文件由 `ezmk project import --from cmake` 自动生成 (v1.2.0)\n";
    t += "# 基于: CMakeLists.txt\n";
    t += "# 转换时间: " + now_iso() + "\n";
    t += "# 该命令为实验性功能，请手动校对库链接和平台宏定义\n";
    t += "# ============================================\n\n";

    t += "[project]\n";
    t += "name = " + ezmk::common::toml_quote(p.name) + "\n";
    t += "type = " + ezmk::common::toml_quote(p.type) + "\n";
    // 1.4.2 F-07: INTERFACE library → header-only project.
    if (p.header_only) t += "header_only = true\n";
    t += "version = " + ezmk::common::toml_quote(p.version) + "\n";
    t += "language = " + ezmk::common::toml_quote(p.language) + "\n\n";

    t += "[compile]\n";
    if (p.compile_flags.empty())
        t += "flags = [\"-Wall\", \"-Wextra\"]\n";
    else
        t += "flags = " + str_array(p.compile_flags) + "\n";
    t += "default_profile = \"debug\"\n";
    if (!p.include_dirs.empty())
        t += "include_dirs = " + str_array(p.include_dirs) + "\n";
    if (!p.src_dirs.empty())
        t += "src_dirs = " + str_array(p.src_dirs) + "\n";
    t += "\n";

    t += "[compile.profile.debug]\n";
    t += "flags = [\"-g\", \"-O0\"]\n";
    t += "msvc_flags = [\"/Zi\", \"/Od\"]\n\n";
    t += "[compile.profile.release]\n";
    t += "flags = [\"-O2\", \"-DNDEBUG\"]\n";
    t += "msvc_flags = [\"/O2\", \"/DNDEBUG\"]\n";
    t += "export_objs = true\n\n";

    if (!p.macros.empty()) {
        t += "[compile.macros]\n";
        for (auto& [k, v] : p.macros)
            t += ezmk::common::toml_quote(k) + " = " + ezmk::common::toml_quote(v) + "\n";
        t += "\n";
    }

    t += "[link]\n";
    t += "flags = []\n";
    t += "link_dirs = []\n";
    t += "targets = " + str_array(p.targets) + "\n\n";

    t += "[depends]\n";
    for (auto& name : p.find_packages) {
        std::string spec = name;
        auto it = p.find_pkg_versions.find(name);
        if (it != p.find_pkg_versions.end()) spec += "@" + it->second;
        const std::string safe_name = comment_safe(name);
        t += "# TODO: 原 CMake 引用了 " + safe_name +
             "，请手动执行 `ezmk pkg install " + safe_name + "` 后取消注释\n";
        t += "# lib = [" + ezmk::common::toml_quote(spec) + "]\n";
    }
    t += "lib = []\n";

    for (auto& note : p.todos)
        t += "# TODO: " + comment_safe(note) + "\n";

    return t;
}

// 1.5.0-pre.1 (C-10): values copied into `#` comments must never smuggle a
// newline that turns the rest of the line into an active TOML key.
static std::string comment_safe(std::string s) {
    for (auto& c : s) {
        if (c == '\n' || c == '\r') c = ' ';
    }
    return s;
}

} // namespace

// ===================================================================
// 入口
// ===================================================================

std::string import_cmake_text(const std::string& cmakelists_src,
                              const fs::path& project_root) {
    auto calls = parse_cmake(cmakelists_src);

    // 事务性中止：任何非声明式写法 → 报错退出，不产出半成品。
    if (std::string rejected = find_rejection(calls); !rejected.empty())
        ezmk::common::fatal(ezmk::common::i18n::I18nKey::ImportRejectUnsupported,
                    {{"content", rejected}});

    auto table = build_var_table(calls);
    auto project = build_project(calls, table, project_root);
    return build_toml(project);
}

int import_project(const ezmk::common::cli::ProjectImportOptions& opts,
                   const fs::path& project_root) {
    auto cmake_file = project_root / "CMakeLists.txt";
    if (!fs::is_regular_file(cmake_file))
        ezmk::common::fatal(ezmk::common::i18n::I18nKey::ImportMissingCmakelists);

    auto toml_file = project_root / "ezmk.toml";
    if (fs::exists(toml_file) && !opts.overwrite)
        ezmk::common::fatal(ezmk::common::i18n::I18nKey::ExportExistsRefuse, {{"path", toml_file.string()}});

    std::string src = read_file(cmake_file);
    std::string text = import_cmake_text(src, project_root);

    if (!ezmk::common::file_write(toml_file, text))
        ezmk::common::fatal(ezmk::common::i18n::I18nKey::ImportWriteFailed,
                    {{"path", toml_file.string()}});
    ezmk::common::info("wrote " + toml_file.string());
    return 0;
}

} // namespace ezmk::project
