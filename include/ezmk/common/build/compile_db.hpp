#pragma once

#include <filesystem>
#include <string>
#include "ezmk/config/config.hpp"
#include "ezmk/common/cli/cli.hpp"
#include "ezmk/common/build/cache.hpp"

namespace ezmk::common::build {
namespace fs = std::filesystem;

// 1.1.1: Generate compile_commands.json (clangd format — `arguments` array,
// `file` relative to project root, `directory` project root absolute, sorted
// by relative path, atomic write via temp → rename).
//
// First overload mirrors a real build: include collection + profile merge via
// ::ezmk::common::build::prepare_compile_input(), then ::ezmk::common::build::build_compile_args() for every
// source. Used by the standalone `ezmk utils cc` interception (Phase 3).
//
// Second overload reuses an already-prepared ::ezmk::common::build::CompileInput — the
// build-time state from `ezmk build` auto-generation (Phase 4) — guaranteeing
// the index matches that build entry-for-entry.
//
// project_root: project root (defaults to cin.proj_root when empty).
// output_path: output file (defaults to <project_root>/compile_commands.json).
// No sources → warning + success (no output file).
void generate_compile_db(const config::EzConfig& cfg,
                         const ::ezmk::common::cli::BuildOptions& opts,
                         const fs::path& project_root,
                         const fs::path& output_path = {});

void generate_compile_db(const ::ezmk::common::build::CompileInput& cin,
                         const fs::path& project_root,
                         const fs::path& output_path = {});

// 1.2.0: shared compile_commands entry — used by both `ezmk project cc` and
// the deprecated `ezmk utils cc` redirect, so both produce identical output.
void generate_compile_db_entry(const std::string& output_path,
                               const std::string& profile);

} // namespace ezmk::common::build
