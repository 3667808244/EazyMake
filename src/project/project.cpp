#include "ezmk/project/project.hpp"

#include <cctype>
#include "ezmk/config/config.hpp"
#include "ezmk/common/skills/skill_data.hpp"
#include "ezmk/common/util.hpp"

#include <cstddef>
#include <sstream>
#include <string>
#include <vector>

namespace ezmk::project {

namespace {
// 1.4.2 F-37: every scaffold write is checked. These writes used to be
// ignored, so a full disk / read-only target produced a half-created project
// skeleton plus a cheerful "project created" message.
void must_write(const fs::path& p, std::string_view content) {
    if (!ezmk::common::file_write(p, content)) {
        ezmk::common::fatal(ezmk::common::i18n::I18nKey::project_err_write_failed,
                    {{"path", p.string()}});
    }
}
bool has_skill_profile(const std::string& profiles, const char* name) {
    if (profiles.empty()) return false;
    const std::string needle = std::string(",") + name + ",";
    return ("," + profiles + ",").find(needle) != std::string::npos;
}

std::vector<std::string> selected_skill_roots(const config::SettingsConfig& settings) {
    std::vector<std::string> roots;
    if (has_skill_profile(settings.gen_agent_skills, "claude")) {
        roots.push_back(".claude/skills");
    }
    if (has_skill_profile(settings.gen_agent_skills, "copilot")) {
        roots.push_back(".github/skills");
    }
    if (has_skill_profile(settings.gen_agent_skills, "agents")) {
        roots.push_back(".agents/skills");
    }
    return roots;
}

// 1.5.0-dev.8: copy the embedded ezmk-user-* skills into the selected agent
// roots. Returns the number of skills written (0 when the embedded table is
// empty, e.g. a Python-less build).
std::size_t write_agent_skills(const fs::path& root,
                               const std::vector<std::string>& roots) {
    if (roots.empty()) return 0;
    std::size_t count = 0;
    const ezmk::common::skills::Skill* embedded = ezmk::common::skills::all(count);
    if (!embedded || count == 0) return 0;
    for (const auto& rel_root : roots) {
        for (std::size_t i = 0; i < count; ++i) {
            fs::path dst = root / rel_root / embedded[i].name / "SKILL.md";
            if (ezmk::common::file_exists(dst)) continue;
            fs::create_directories(dst.parent_path());
            if (!ezmk::common::file_write(dst, embedded[i].content)) {
                ezmk::common::fatal(ezmk::common::i18n::I18nKey::project_err_write_failed,
                            {{"path", dst.string()}});
            }
        }
    }
    return count;
}

void write_agents_md(const fs::path& root,
                     const std::vector<std::string>& roots,
                     std::size_t skill_count) {
    std::string agents = "# AGENTS.md\n\n";
    agents += "This project is managed by EazyMake.\n\n";
    agents += "## Build\n\n- `ezmk build`\n\n";
    agents += "## Test\n\n- `ezmk test`\n\n";
    agents += "## Layout\n\n- `src/` — sources\n- `include/` — headers\n";
    if (skill_count > 0 && !roots.empty()) {
        std::size_t count = 0;
        const ezmk::common::skills::Skill* embedded = ezmk::common::skills::all(count);
        agents += "\n## Agent skills\n\n";
        agents += "This project ships these EazyMake user-project skills for AI agents:\n\n";
        for (std::size_t i = 0; i < count; ++i) {
            agents += "- `";
            agents += embedded[i].name;
            agents += "` — ";
            agents += embedded[i].description;
            agents += "\n";
        }
        agents += "\nGenerated under: ";
        for (std::size_t i = 0; i < roots.size(); ++i) {
            if (i) agents += ", ";
            agents += "`";
            agents += roots[i];
            agents += "/`";
        }
        agents += "\n";
    }
    must_write(root / "AGENTS.md", agents);
}

} // namespace

// 1.2.1: '-', '.', ' ' → '_' so the project name is a valid C++ namespace
// identifier. File names keep the original name (filesystem allows these
// characters); only the C++ identifier needs sanitizing.
std::string sanitize_namespace(const std::string& name) {
    // 1.4.11 Q4-41: map every non-identifier character to '_' (not just - . space)
    // and guarantee a non-digit first character, so names like "2d-physics" or
    // "a+b" still produce a compilable namespace.
    std::string ns;
    ns.reserve(name.size() + 1);
    for (char c : name) {
        if (std::isalnum(static_cast<unsigned char>(c)) || c == '_') ns += c;
        else ns += '_';
    }
    if (ns.empty()) ns = "_";
    if (std::isdigit(static_cast<unsigned char>(ns[0]))) ns = "_" + ns;
    return ns;
}

// 1.4.11 Q4-41: reject names that cannot safely become a directory + a C++
// identifier (path separators, traversal, quotes, control characters).
static bool is_valid_project_name(const std::string& n) {
    if (n.empty() || n == "." || n == "..") return false;
    if (n[0] == '.') return false;  // hidden / traversal
    if (n.find("..") != std::string::npos) return false;
    for (char c : n) {
        if (!(std::isalnum(static_cast<unsigned char>(c)) || c == '-' ||
              c == '_' || c == '.' || c == '+' || c == ' ')) {
            return false;
        }
    }
    return true;
}

void create_project(const std::string& name, const std::string& project_type,
                    bool disable_git_init, bool disable_gitignore) {
    const auto& settings = config::runtime_config().settings;
    // 1.5.0-dev.3: empty --type → configured default project type.
    const std::string effective_type =
        project_type.empty() ? settings.default_project_type : project_type;
    if (!is_valid_project_name(name)) {
        ezmk::common::fatal(ezmk::common::i18n::I18nKey::project_err_invalid_name,
                    {{"name", name}});
    }
    fs::path root = fs::current_path() / name;

    if (ezmk::common::file_exists(root)) {
        ezmk::common::fatal(ezmk::common::i18n::fmt(ezmk::common::i18n::I18nKey::project_dir_exists,
                                    {{"path", root.string()}}));
    }

    ezmk::common::info(ezmk::common::i18n::I18nKey::creating_project,
               {{"name", name}, {"type", effective_type}});

    // Directory structure
    fs::create_directories(root / "include");
    fs::create_directories(root / "src");
    fs::create_directories(ezmk::config::effective_build_dir_for(root));
    fs::create_directories(root / ".ezmk/pkg");
    fs::create_directories(root / ".ezmk/temp");
    fs::create_directories(root / ".ezmk/cache");

    // 1.2.1: source templates branch by project type —
    //   executable → src/main.cpp (Hello world entry, unchanged)
    //   static/shared → include/<name>.hpp + src/<name>.cpp library skeleton
    //                   (no main.cpp — a library never links one)
    //   utils → no C++ code at all (utils/ holds Lua scripts)
    if (effective_type == "static" || effective_type == "shared") {
        const std::string ns = sanitize_namespace(name);

        std::string hpp = "#pragma once\n"
                          "\n"
                          // 1.5.0-dev.12 (A-16): generated files use English
                          // comments consistently (the executable template and the
                          // default config.toml were already English); generated
                          // sources should not depend on the UI language.
                          "// " + name + " — example public API.\n"
                          "// Replace with your library interface: headers in include/,\n"
                          "// implementation in src/.\n"
                          "\n"
                          "namespace " + ns + " {\n"
                          "\n"
                          "// Example function: returns a greeting message.\n"
                          "const char* greeting();\n"
                          "\n"
                          "} // namespace " + ns + "\n";

        std::string cpp = "#include \"" + name + ".hpp\"\n"
                          "\n"
                          "namespace " + ns + " {\n"
                          "\n"
                          "const char* greeting() {\n"
                          "    return \"Hello from " + name + "!\";\n"
                          "}\n"
                          "\n"
                          "} // namespace " + ns + "\n";

        must_write(root / "include" / (name + ".hpp"), hpp);
        must_write(root / "src" / (name + ".cpp"), cpp);
    } else if (effective_type != "utils") {
        // executable (default) and any other non-utils type: Hello world entry.
        std::string main_cpp = R"(#include <iostream>

int main(int argc, char **argv){
    std::cout << "Hello world!" << std::endl;
    return 0;
}
)";
        must_write(root / "src/main.cpp", main_cpp);
    }
    // utils: no C++ code — only the utils/ directory created below.

    // For utils projects, create the utils/ directory for Lua scripts
    if (effective_type == "utils") {
        fs::create_directories(root / "utils");
    }

    // ezmk.toml
    config::write_default_config(root / "ezmk.toml", name, effective_type);

    // README.md (1.5.0-dev.3: [settings].gen_readme)
    if (settings.gen_readme) {
        must_write(root / "README.md", "");
    }

    // .gitignore (1.5.0-dev.3: [settings].gen_gitignore)
    if (!disable_gitignore && settings.gen_gitignore) {
        // 1.5.0-pre.1 (B-08): keep the project-relative layout (e.g.
        // "out/build"), not just the final path component.
        fs::path build_dir = config::effective_build_dir_for(root);
        fs::path rel = build_dir.lexically_relative(root);
        std::string build_name =
            (rel.empty() ? build_dir.filename() : rel).generic_string();
        if (build_name.empty() || build_name == ".") build_name = "build";
        std::string gitignore = "# EazyMake build artifacts\n";
        gitignore += build_name + "/\n";
        gitignore += ".ezmk/\n*.o\n*.obj\n*.tmp.o\n*.tmp.obj\n";
        must_write(root / ".gitignore", gitignore);
    }

    // 1.5.0-dev.8: distribute embedded user-project skills first, then let
    // AGENTS.md describe the directories that actually exist.
    const auto skill_roots = selected_skill_roots(settings);
    const std::size_t skill_count = write_agent_skills(root, skill_roots);

    // 1.5.0-dev.3: optional AGENTS.md scaffolding. 1.5.0-dev.8 appends the
    // Agent skills section only when skills were actually generated.
    if (settings.gen_agent_md) {
        write_agents_md(root, skill_roots, skill_count);
    }

    // git init (1.5.0-dev.3: [settings].auto_init_git; only if git available)
    if (!disable_git_init && settings.auto_init_git) {
        if (ezmk::common::git_available()) {
            ezmk::common::info(ezmk::common::i18n::I18nKey::init_git);
            std::ostringstream cmd;
            // 1.4.11 Q4-04: platform-correct quoting (Windows has no shell).
            cmd << ezmk::common::quote_cli_arg(ezmk::common::git_executable()) << " init "
                << ezmk::common::quote_cli_arg(root.string());
            auto res = ezmk::common::run_command(cmd.str());
            if (res.exit_code == 0) {
                ezmk::common::info(ezmk::common::i18n::I18nKey::git_initialized);
                if (settings.initial_commit_enabled) {
                    const std::string git =
                        ezmk::common::quote_cli_arg(ezmk::common::git_executable());
                    const std::string root_q =
                        ezmk::common::quote_cli_arg(root.string());
                    auto add = ezmk::common::run_command(
                        git + " -C " + root_q + " add -A");
                    if (add.exit_code != 0) {
                        ezmk::common::warn("initial commit skipped (git add failed): " +
                                   add.err);
                    } else {
                        const std::string msg =
                            settings.initial_commit_message.empty()
                                ? std::string("chore(init): initial commit")
                                : settings.initial_commit_message;
                        auto commit = ezmk::common::run_command(
                            git + " -C " + root_q + " commit -m " +
                            ezmk::common::quote_cli_arg(msg));
                        if (commit.exit_code != 0) {
                            ezmk::common::warn("initial commit failed: " + commit.err);
                        }
                    }
                }
            } else {
                ezmk::common::warn(ezmk::common::i18n::I18nKey::git_init_failed,
                           {{"code", std::to_string(res.exit_code)}});
                if (!res.err.empty()) ezmk::common::warn(res.err);
            }
        } else {
            ezmk::common::info(ezmk::common::i18n::I18nKey::git_not_found);
        }
    }

    ezmk::common::info(ezmk::common::i18n::I18nKey::project_created, {{"path", root.string()}});
}

} // namespace ezmk::project
