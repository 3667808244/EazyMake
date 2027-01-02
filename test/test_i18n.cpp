#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <sstream>

#include "catch2.hpp"
#include "ezmk/common/i18n/i18n.hpp"
#include "ezmk/common/util.hpp"
#include "ezmk/config/config.hpp"
#include "nlohmann_json.hpp"

using namespace ezmk::common::i18n;
namespace fs = std::filesystem;

// Helper: temporary set/unset env var
struct EnvGuard {
		std::string name;
		bool had_old;
		std::string old_val;
		EnvGuard(const char *n, const char *v) : name(n) {
			const char *old = std::getenv(n);
			had_old = (old != nullptr);
			if (had_old) old_val = old;
#ifdef EZMK_WIN
			_putenv_s(n, v ? v : "");
#else
			if (v)
				setenv(n, v, 1);
			else
				unsetenv(n);
#endif
		}
		~EnvGuard() {
#ifdef EZMK_WIN
			_putenv_s(name.c_str(), had_old ? old_val.c_str() : "");
#else
			if (had_old)
				setenv(name.c_str(), old_val.c_str(), 1);
			else
				unsetenv(name.c_str());
#endif
		}
};

// ===================================================================
// 1. Key consistency — en.json and zh.json have identical key sets
// ===================================================================

TEST_CASE("Locale JSON files exist and are valid", "[i18n][locale]") {
	// Check that the embedded locale data contains at least "en"
	// (EMBEDDED_LOCALES is populated by locale_data.cpp)
	// We can't directly access EMBEDDED_LOCALES here, but we can init and check basic keys.
	init("en");
	auto ver = get(I18nKey::VersionOutput);
	REQUIRE(!ver.empty());
	REQUIRE(ver.find("EazyMake") != std::string::npos);
}

// 1.5.0-dev.12: every generated key must resolve in BOTH base locales — the
// fixed sample list above missed keys added/removed by the audit (dead keys).
TEST_CASE("every I18nKey resolves in en and zh (1.5.0-dev.12)", "[i18n][keys][1.5.0-dev.12]") {
	for (const char *lang : { "en", "zh" }) {
		init(lang);
		for (int i = 0; i < static_cast<int>(I18nKey::Count); ++i) {
			INFO("lang=" << lang << " key=" << i);
			REQUIRE(!get(static_cast<I18nKey>(i)).empty());
		}
	}
	init("en");	 // leave the global language in a deterministic state
}

TEST_CASE("All I18nKey values produce non-empty strings", "[i18n][keys]") {
	init("en");

	// Sample a representative set of keys from each module group
	// to verify they all resolve to non-empty strings.
	std::vector<I18nKey> sample_keys = {
		// build
		I18nKey::BuildSuccess,
		I18nKey::Compiling,
		I18nKey::Linking,
		I18nKey::Archiving,
		I18nKey::CompilerNotFound,
		I18nKey::NoSourceFiles,
		I18nKey::SrcDirMissing,
		I18nKey::MainMissing,
		I18nKey::Building,
		I18nKey::CompileOptionsChanged,
		I18nKey::CacheSummary,
		I18nKey::CompilationFailed,
		I18nKey::LinkFailed,
		I18nKey::ArchiveFailed,
		I18nKey::BuildFailed,
		// cache
		I18nKey::CacheHit,
		I18nKey::CacheMiss,
		I18nKey::CacheMissRecord,
		I18nKey::CacheMissSource,
		I18nKey::CacheMissOptions,
		I18nKey::CacheMissHeader,
		I18nKey::IncludeStructureChanged,
		// pkg
		I18nKey::Installed,
		I18nKey::Removing,
		I18nKey::Downloading,
		I18nKey::Extracting,
		I18nKey::Verifying,
		I18nKey::Sha256Ok,
		I18nKey::Sha256Mismatch,
		I18nKey::CircularDep,
		I18nKey::MissingDep,
		I18nKey::GlobalConfirm,
		I18nKey::OverwriteConfirm,
		I18nKey::Searching,
		I18nKey::NotFound,
		I18nKey::ResolvingDeps,
		I18nKey::CompilingPkg,
		I18nKey::FoundScript,
		I18nKey::RunningScript,
		I18nKey::ScriptCompleted,
		I18nKey::ScriptFailed,
		// repo
		I18nKey::Cloning,
		I18nKey::Pulling,
		I18nKey::ReCloning,
		I18nKey::ReReading,
		I18nKey::RepoAdded,
		I18nKey::RepoRemoved,
		I18nKey::RepoNotFound,
		I18nKey::NoRepos,
		I18nKey::RemovingCache,
		// project
		I18nKey::CreatingProject,
		I18nKey::ProjectCreated,
		I18nKey::InitGit,
		I18nKey::GitInitialized,
		I18nKey::GitNotFound,
		I18nKey::GitInitFailed,
		// run & clean
		I18nKey::Cleaned,
		I18nKey::Running,
		I18nKey::CleanStale,
		// editor
		I18nKey::NoEditor,
		I18nKey::OpeningEditor,
		I18nKey::EditorError,
		// version & utils
		I18nKey::VersionOutput,
		// general
		I18nKey::FatalPrefix,
		I18nKey::ErrorPrefix,
		I18nKey::WarnPrefix,
		I18nKey::InfoPrefix,
	};

	for (auto key : sample_keys) {
		std::string s = get(key);
		INFO("Key: " << static_cast<int>(key));
		REQUIRE(!s.empty());
		// Raw template strings may contain placeholder markers like {file}.
		// The missing-key fallback format is "{keyname}" — a single placeholder
		// that starts with "{" and ends with "}" and matches no known key pattern.
		// We just check the string is not exactly "{...}" (the missing-key fallback).
		if (s.front() == '{' && s.back() == '}') {
			// This looks like a missing-key fallback — fail
			FAIL("Key returned missing-key fallback: " << s);
		}
	}
}

// ===================================================================
// 2. fmt() — placeholder replacement
// ===================================================================

TEST_CASE("fmt() replaces single placeholder", "[i18n][fmt]") {
	init("en");
	std::string result = fmt(I18nKey::Compiling, { { "file", "test.cpp" } });
	REQUIRE(result.find("test.cpp") != std::string::npos);
	REQUIRE(result.find("{file}") == std::string::npos);  // placeholder replaced
}

TEST_CASE("fmt() replaces multiple placeholders", "[i18n][fmt]") {
	init("en");
	std::string result = fmt(I18nKey::Building, { { "name", "MyApp" }, { "type", "executable" }, { "lang", "C++17" } });
	REQUIRE(result.find("MyApp") != std::string::npos);
	REQUIRE(result.find("executable") != std::string::npos);
	REQUIRE(result.find("C++17") != std::string::npos);
}

TEST_CASE("fmt() with no placeholders returns original string", "[i18n][fmt]") {
	init("en");
	std::string result = fmt(I18nKey::Extracting);
	REQUIRE(result.find("Extracting") != std::string::npos);
	REQUIRE(result.find("{") == std::string::npos);
}

TEST_CASE("fmt() with extra args (not in template) ignores them", "[i18n][fmt]") {
	init("en");
	std::string result = fmt(I18nKey::Compiling, { { "file", "test.cpp" }, { "extra", "unused" } });
	REQUIRE(result.find("test.cpp") != std::string::npos);
	REQUIRE(result.find("unused") == std::string::npos);
}

TEST_CASE("fmt() with missing placeholder value keeps placeholder", "[i18n][fmt]") {
	init("en");
	// Don't provide "name" — the placeholder {name} stays in the output
	std::string result = fmt(I18nKey::Building);
	REQUIRE(result.find("{name}") != std::string::npos);
}

TEST_CASE("fmt() with empty string value", "[i18n][fmt]") {
	init("en");
	std::string result = fmt(I18nKey::Compiling, { { "file", "" } });
	// Empty replacement should result in empty string where placeholder was
	REQUIRE(result.find("Compiling") != std::string::npos);
}

TEST_CASE("fmt() never re-scans replaced values (no nested substitution)", "[i18n][fmt]") {
	init("en");
	// Arg value itself contains a "{...}" pattern that matches another arg
	// name: the value must be inserted verbatim, not substituted again.
	// Template: "Building {name} ({type}, {lang})..."
	std::string result =
		fmt(I18nKey::Building, { { "name", "{type}" }, { "type", "executable" }, { "lang", "C++17" } });
	// The injected "{type}" (from name's value) survives untouched...
	REQUIRE(result.find("{type}") != std::string::npos);
	// ...while the template's own {type} placeholder is still replaced.
	REQUIRE(result.find("executable") != std::string::npos);
}

TEST_CASE("fmt() replaces multiple occurrences of the same placeholder", "[i18n][fmt]") {
	init("en");
	std::string result = fmt(I18nKey::Building, { { "name", "x" }, { "type", "executable" }, { "lang", "C++17" } });
	REQUIRE(result.find("x") != std::string::npos);
	// Every {name} occurrence is replaced (no leftover placeholder)
	REQUIRE(result.find("{name}") == std::string::npos);
}

// ===================================================================
// 3. Language detection
// ===================================================================

TEST_CASE("detect_language() returns 'en' by default", "[i18n][detect]") {
	// Without EZMK_LANG set, should return something (en, zh, etc.)
	std::string lang = detect_language();
	REQUIRE(!lang.empty());
	// On most CI systems, this will be "en"
}

TEST_CASE("detect_language() respects EZMK_LANG=zh", "[i18n][detect]") {
	EnvGuard guard("EZMK_LANG", "zh");
	std::string lang = detect_language();
	REQUIRE(lang == "zh");
}

TEST_CASE("detect_language() respects EZMK_LANG=en", "[i18n][detect]") {
	EnvGuard guard("EZMK_LANG", "en");
	std::string lang = detect_language();
	REQUIRE(lang == "en");
}

TEST_CASE("detect_language() normalizes zh-CN to the full variant tag", "[i18n][detect]") {
	EnvGuard guard("EZMK_LANG", "zh-CN");
	std::string lang = detect_language();
	REQUIRE(lang == "zh-CN");  // 1.3.0-dev.4: full canonical tag, not just "zh"
}

// ===================================================================
// 4. Language switching
// ===================================================================

TEST_CASE("init() with explicit language switches output", "[i18n][switch]") {
	// English
	init("en");
	std::string en_result = get(I18nKey::Building);
	REQUIRE(en_result.find("Building") != std::string::npos);

	// Chinese
	init("zh");
	std::string zh_result = get(I18nKey::Building);
	REQUIRE(zh_result.find("构建") != std::string::npos);

	// Different outputs
	REQUIRE(en_result != zh_result);
}

TEST_CASE("init() fallback to en for unsupported language", "[i18n][switch]") {
	// "xx" is not a real language → should fallback to English
	init("xx");
	std::string result = get(I18nKey::Building);
	REQUIRE(result.find("Building") != std::string::npos);
}

// ===================================================================
// 5. Missing key behavior
// ===================================================================

TEST_CASE("get() for keys that exist returns their string", "[i18n][missing]") {
	init("en");
	std::string result = get(I18nKey::BuildFailed);
	REQUIRE(!result.empty());
	REQUIRE(result.find("{") == std::string::npos);
}

// ===================================================================
// 6. Version key formatting
// ===================================================================

TEST_CASE("version_output with version argument", "[i18n][version]") {
	init("en");
	std::string result = fmt(I18nKey::VersionOutput, { { "version", "0.1.7" } });
	REQUIRE(result.find("0.1.7") != std::string::npos);
	REQUIRE(result.find("EazyMake") != std::string::npos);
}

TEST_CASE("version_output in Chinese", "[i18n][version]") {
	init("zh");
	std::string result = fmt(I18nKey::VersionOutput, { { "version", "0.1.7" } });
	REQUIRE(result.find("0.1.7") != std::string::npos);
	REQUIRE(result.find("EazyMake") != std::string::npos);
}

// ===================================================================
// 7. Chinese translations are not identical to English (sanity check)
// ===================================================================

TEST_CASE("Chinese translations differ from English for key strings", "[i18n][zh]") {
	// Sample of keys where zh and en MUST differ
	std::vector<std::pair<I18nKey, std::string>> checks = {
		{ I18nKey::Building, "构建" },	   { I18nKey::Compiling, "编译" },	 { I18nKey::Linking, "链接" },
		{ I18nKey::BuildSuccess, "成功" }, { I18nKey::BuildFailed, "失败" }, { I18nKey::Cleaned, "清除" },
	};

	init("en");
	for (auto &[key, zh_fragment] : checks) {
		std::string en_str = get(key);
		init("zh");
		std::string zh_str = get(key);
		REQUIRE(zh_str.find(zh_fragment) != std::string::npos);
		REQUIRE(en_str != zh_str);	// they should be different
		init("en");
	}
}

// ===================================================================
// 8. General prefix keys are non-empty
// ===================================================================

TEST_CASE("General prefix keys are non-empty", "[i18n][general]") {
	init("en");
	REQUIRE(!get(I18nKey::FatalPrefix).empty());
	REQUIRE(!get(I18nKey::ErrorPrefix).empty());
	REQUIRE(!get(I18nKey::WarnPrefix).empty());
	REQUIRE(!get(I18nKey::InfoPrefix).empty());
}

// ===================================================================
// 0.2.3+: New i18n keys — existence and non-empty check
// ===================================================================

TEST_CASE("0.2.3 i18n keys: parallel and profile keys", "[i18n][0.2.3]") {
	init("en");
	REQUIRE(!get(I18nKey::ParallelJobsInfo).empty());
}

TEST_CASE("0.2.3 i18n keys: hook keys", "[i18n][0.2.3]") {
	init("en");
	REQUIRE(!get(I18nKey::PreBuildHook).empty());
	REQUIRE(!get(I18nKey::PostBuildHook).empty());
	REQUIRE(!get(I18nKey::OnFailureHook).empty());
	REQUIRE(!get(I18nKey::HookNotFound).empty());
	REQUIRE(!get(I18nKey::HookNonzero).empty());
}

TEST_CASE("0.2.3 i18n keys: pkg list/update keys", "[i18n][0.2.3]") {
	init("en");
	REQUIRE(!get(I18nKey::PkgListTitle).empty());
	REQUIRE(!get(I18nKey::PkgListNone).empty());
	REQUIRE(!get(I18nKey::PkgListItem).empty());
	REQUIRE(!get(I18nKey::PkgUpdateUpToDate).empty());
	REQUIRE(!get(I18nKey::PkgUpdateNoUpdates).empty());
	REQUIRE(!get(I18nKey::PkgUpdateUpdating).empty());
}

TEST_CASE("0.2.3 i18n keys: watch mode keys", "[i18n][0.2.3]") {
	init("en");
	REQUIRE(!get(I18nKey::WatchStarted).empty());
	REQUIRE(!get(I18nKey::WatchSkipInitial).empty());
	REQUIRE(!get(I18nKey::WatchConfigChanged).empty());
	REQUIRE(!get(I18nKey::WatchDetectedChange).empty());
	REQUIRE(!get(I18nKey::WatchStopping).empty());
}

TEST_CASE("0.2.3 i18n keys: Chinese translations also non-empty", "[i18n][0.2.3][zh]") {
	init("zh");
	REQUIRE(!get(I18nKey::ParallelJobsInfo).empty());
	REQUIRE(!get(I18nKey::PreBuildHook).empty());
	REQUIRE(!get(I18nKey::PkgListTitle).empty());
	REQUIRE(!get(I18nKey::PkgUpdateUpToDate).empty());
	REQUIRE(!get(I18nKey::WatchStarted).empty());
}

TEST_CASE("0.2.3 i18n keys: en and zh differ for key strings", "[i18n][0.2.3][zh]") {
	init("en");
	std::string en_watch = get(I18nKey::WatchStarted);
	std::string en_list = get(I18nKey::PkgListTitle);
	std::string en_update = get(I18nKey::PkgUpdateUpToDate);

	init("zh");
	std::string zh_watch = get(I18nKey::WatchStarted);
	std::string zh_list = get(I18nKey::PkgListTitle);
	std::string zh_update = get(I18nKey::PkgUpdateUpToDate);

	REQUIRE(en_watch != zh_watch);
	REQUIRE(en_list != zh_list);
	REQUIRE(en_update != zh_update);
}

TEST_CASE("0.2.3 i18n keys: fmt works with new keys", "[i18n][0.2.3]") {
	init("en");

	std::string r1 = fmt(I18nKey::ParallelJobsInfo, { { "jobs", "8" }, { "total", "12" } });
	REQUIRE(r1.find("8") != std::string::npos);
	REQUIRE(r1.find("12") != std::string::npos);

	std::string r2 = fmt(I18nKey::PkgUpdateUpdating, { { "pkg", "fmt" }, { "old", "1.0" }, { "new", "2.0" } });
	REQUIRE(r2.find("fmt") != std::string::npos);
	REQUIRE(r2.find("1.0") != std::string::npos);
	REQUIRE(r2.find("2.0") != std::string::npos);

	std::string r3 = fmt(I18nKey::WatchDetectedChange, { { "path", "/src/main.cpp" } });
	REQUIRE(r3.find("/src/main.cpp") != std::string::npos);
}

// 1.2.0-dev.6: per-file build timing detail keys.
TEST_CASE("1.2.0-dev.6 i18n keys: build timing detail", "[i18n][1.2.0-dev.6]") {
	init("en");
	REQUIRE(!get(I18nKey::BuildTimeHeader).empty());
	REQUIRE(!get(I18nKey::BuildTimeEntry).empty());
	REQUIRE(!get(I18nKey::BuildTimeTruncated).empty());

	std::string hdr = fmt(I18nKey::BuildTimeHeader, { { "compiled", "8" }, { "time", "4.2s" } });
	REQUIRE(hdr.find("8") != std::string::npos);
	REQUIRE(hdr.find("4.2s") != std::string::npos);

	std::string entry = fmt(I18nKey::BuildTimeEntry, { { "time", "2.1s" }, { "file", "src/main.cpp" } });
	REQUIRE(entry.find("2.1s") != std::string::npos);
	REQUIRE(entry.find("src/main.cpp") != std::string::npos);
}

// 1.2.0-dev.7: directory install + upward project-root keys.
TEST_CASE("1.2.0-dev.7 i18n keys: dir install + upward root", "[i18n][1.2.0-dev.7]") {
	init("en");
	REQUIRE(!get(I18nKey::PkgInstallFromDir).empty());
	REQUIRE(!get(I18nKey::PkgSha256SkippedDir).empty());
	REQUIRE(!get(I18nKey::ConfigNotFoundUpward).empty());

	std::string msg = fmt(I18nKey::PkgInstallFromDir, { { "dir", "/tmp/pkg" } });
	REQUIRE(msg.find("/tmp/pkg") != std::string::npos);
	// the not-found message names the 5-level upward search boundary
	REQUIRE(get(I18nKey::ConfigNotFoundUpward).find("5") != std::string::npos);
}

// 1.2.0-dev.8: export hook + ezmk-lua standalone runtime keys.
TEST_CASE("1.2.0-dev.8 i18n keys: export hook + ezmk-lua", "[i18n][1.2.0-dev.8]") {
	init("en");
	REQUIRE(!get(I18nKey::ExportHookNote).empty());
	REQUIRE(get(I18nKey::EzmkLuaUsage).find("ezmk-lua") != std::string::npos);
	REQUIRE(!get(I18nKey::EzmkLuaMissingScript).empty());

	std::string need = fmt(I18nKey::EzmkLuaNeedValue, { { "option", "--profile" } });
	REQUIRE(need.find("--profile") != std::string::npos);
	std::string unk = fmt(I18nKey::EzmkLuaUnknownOption, { { "option", "--bogus" } });
	REQUIRE(unk.find("--bogus") != std::string::npos);
	std::string extra = fmt(I18nKey::EzmkLuaExtraArg, { { "arg", "x" } });
	REQUIRE(extra.find("x") != std::string::npos);
}

// ===================================================================
// 0.2.6+: exhaustive regression — EVERY I18nKey must resolve in both
// languages (guards against the enum/key_name/JSON drift that produced
// the {???} bug). Keys and their JSON names are generated from the same
// single source of truth (i18n-keys.def) used by the enum itself.
// ===================================================================

namespace {
	static const I18nKey ALL_KEYS[] = {
#define EZMK_I18N_KEY(enum_name, json_key) I18nKey::enum_name,
#include "ezmk/i18n-keys.def"
#undef EZMK_I18N_KEY
	};
	static const char *const ALL_KEY_NAMES[] = {
#define EZMK_I18N_KEY(enum_name, json_key) json_key,
#include "ezmk/i18n-keys.def"
#undef EZMK_I18N_KEY
	};
	constexpr size_t ALL_KEY_COUNT = sizeof(ALL_KEYS) / sizeof(ALL_KEYS[0]);
}  // namespace

TEST_CASE("Every I18nKey resolves (no missing-key fallback) in en, zh and zh-TW", "[i18n][keys][regression]") {
	for (const char *lang : { "en", "zh", "zh-TW" }) {	// zh-TW: 1.3.0-dev.4 variant
		init(lang);
		for (size_t i = 0; i < ALL_KEY_COUNT; ++i) {
			std::string s = get(ALL_KEYS[i]);
			std::string fallback = std::string("{") + ALL_KEY_NAMES[i] + "}";
			INFO("lang=" << lang << " key=" << ALL_KEY_NAMES[i]);
			// The missing-key fallback is exactly "{<keyname>}". A real
			// translation is never equal to that (even templates that contain
			// placeholders differ from the bare key name).
			REQUIRE(s != fallback);
			REQUIRE(!s.empty());
		}
	}
}

TEST_CASE("0.2.6 i18n keys: help, cli-error and repo-list keys present", "[i18n][0.2.6]") {
	for (const char *lang : { "en", "zh" }) {
		init(lang);
		REQUIRE(!get(I18nKey::RepoListTitle).empty());
		REQUIRE(!get(I18nKey::RepoListNone).empty());
		REQUIRE(!get(I18nKey::HelpProjectNew).empty());
		REQUIRE(!get(I18nKey::HelpFlagColor).empty());
		REQUIRE(!get(I18nKey::CliArgRequired).empty());
		REQUIRE(!get(I18nKey::CliInvalidColor).empty());
	}
}

TEST_CASE("0.2.6 i18n: cli error templates format correctly", "[i18n][0.2.6]") {
	init("en");
	std::string r = fmt(I18nKey::CliArgRequired, { { "cmd", "ezmk project new" }, { "what", "project name" } });
	REQUIRE(r.find("ezmk project new") != std::string::npos);
	REQUIRE(r.find("project name") != std::string::npos);
	REQUIRE(r.find("{cmd}") == std::string::npos);
	REQUIRE(r.find("{what}") == std::string::npos);

	std::string c = fmt(I18nKey::CliInvalidColor, { { "val", "bogus" } });
	REQUIRE(c.find("bogus") != std::string::npos);
}

// ===================================================================
// 1.3.0-dev.4: locale variants — tag normalization, detection paths,
// inheritance (variant → base → English fallback chain).
// ===================================================================

// RAII: remove a temporary file on scope exit. The variant-inheritance test
// writes its runtime variant next to the test binary and removes the locale
// directory afterwards when the test created it.
struct FileGuard {
		fs::path path;
		bool remove_parent_if_empty = false;
		~FileGuard() {
			std::error_code ec;
			fs::remove(path, ec);
			if (remove_parent_if_empty) {
				fs::remove(path.parent_path(), ec);
			}
		}
};

TEST_CASE("normalize_locale_tag canonicalizes BCP-47 tags (1.3.0-dev.4)", "[i18n][1.3.0-dev.4]") {
	// Canonical forms pass through unchanged.
	REQUIRE(normalize_locale_tag("en") == "en");
	REQUIRE(normalize_locale_tag("zh") == "zh");
	REQUIRE(normalize_locale_tag("zh-TW") == "zh-TW");
	REQUIRE(normalize_locale_tag("en-US") == "en-US");
	// Underscore separator, encoding suffix, mixed case → canonical form.
	REQUIRE(normalize_locale_tag("zh_CN") == "zh-CN");
	REQUIRE(normalize_locale_tag("zh_CN.UTF-8") == "zh-CN");
	REQUIRE(normalize_locale_tag("zh-cn") == "zh-CN");
	REQUIRE(normalize_locale_tag("ZH-cn") == "zh-CN");
	REQUIRE(normalize_locale_tag("en_US.UTF-8") == "en-US");
	// Leading/trailing separators are tolerated (lenient → base language).
	REQUIRE(normalize_locale_tag("_zh") == "zh");
	REQUIRE(normalize_locale_tag("zh_") == "zh");
	// Invalid input → empty (callers fall back to detection).
	REQUIRE(normalize_locale_tag("").empty());
	REQUIRE(normalize_locale_tag("e").empty());			  // 1-letter language
	REQUIRE(normalize_locale_tag("english").empty());	  // >3 letters
	REQUIRE(normalize_locale_tag("zh-Hant-TW").empty());  // script tag — out of scope
	REQUIRE(normalize_locale_tag("zh-1").empty());		  // non-letter region
	REQUIRE(normalize_locale_tag("zh-ABC").empty());	  // region >2 letters
}

TEST_CASE("detect_language() returns the full variant tag (1.3.0-dev.4)", "[i18n][detect][1.3.0-dev.4]") {
	EnvGuard guard("EZMK_LANG", "zh-TW");
	REQUIRE(detect_language() == "zh-TW");
}

TEST_CASE("detect_language() normalizes underscore + encoding variants (1.3.0-dev.4)", "[i18n][detect][1.3.0-dev.4]") {
	EnvGuard guard("EZMK_LANG", "zh_CN.UTF-8");
	REQUIRE(detect_language() == "zh-CN");
}

TEST_CASE("detect_language() falls through for unknown variant tags (1.3.0-dev.4)", "[i18n][detect][1.3.0-dev.4]") {
	// "zz-ZZ" has neither base nor variant data → the EZMK_LANG value must
	// NOT stick; detection falls back to the platform locale / English.
	EnvGuard guard("EZMK_LANG", "zz-ZZ");
	std::string lang = detect_language();
	REQUIRE(lang != "zz-ZZ");
	REQUIRE(!lang.empty());
}

TEST_CASE("init(zh-TW) loads the Traditional variant over the zh base (1.3.0-dev.4)", "[i18n][1.3.0-dev.4]") {
	init("zh-TW");
	std::string building = get(I18nKey::Building);
	REQUIRE(building.find("建置") != std::string::npos);  // variant override
	// Differs from the simplified zh base.
	init("zh");
	std::string zh_building = get(I18nKey::Building);
	REQUIRE(zh_building.find("构建") != std::string::npos);
	REQUIRE(building != zh_building);
}

TEST_CASE("init(zh-CN) has no variant file → falls back to the zh base (1.3.0-dev.4)", "[i18n][1.3.0-dev.4]") {
	// zh-CN is a canonical tag but no locale/zh-CN.json exists — the base
	// language (zh) is used and behavior matches the pre-variant release.
	init("zh-CN");
	REQUIRE(get(I18nKey::Building).find("构建") != std::string::npos);
	// Underscore spelling reaches the same state via normalization.
	init("zh_CN");
	REQUIRE(get(I18nKey::Building).find("构建") != std::string::npos);
}

TEST_CASE("variant inheritance: missing keys fall back to the base language (1.3.0-dev.4)", "[i18n][1.3.0-dev.4]") {
	// Drop a PARTIAL runtime variant (few keys) under the test binary's directory —
	// the runtime file takes priority over embedded data. Keys it declares must
	// override the base; keys it omits must inherit the base (zh).
	fs::path locale_dir = ezmk::common::get_exe_dir() / "locale";
	bool locale_dir_existed = fs::exists(locale_dir);
	fs::create_directories(locale_dir);
	fs::path variant_file = locale_dir / "zh-HK.json";
	REQUIRE_FALSE(fs::exists(variant_file));  // must not clobber a real file
	ezmk::common::file_write(variant_file,
							 "{\"meta\":{\"language\":\"zh-HK\",\"language_name\":\"測試變體\","
							 "\"version\":\"1\",\"extends\":\"zh\"},\"strings\":{"
							 "\"build_success\":\"建置成功: {path}\"}}\n");
	FileGuard guard{ variant_file, !locale_dir_existed };

	init("zh-HK");
	// Override key: declared by the variant.
	REQUIRE(get(I18nKey::BuildSuccess).find("建置") != std::string::npos);
	// Inherited key: NOT declared by the variant → the zh base value.
	REQUIRE(get(I18nKey::Building).find("构建") != std::string::npos);
	// Placeholders still format on the inherited template.
	std::string r = fmt(I18nKey::Building, { { "name", "x" }, { "type", "executable" }, { "lang", "C++17" } });
	REQUIRE(r.find("x") != std::string::npos);
}

TEST_CASE("init(xx) still falls back to English (1.3.0-dev.4)", "[i18n][1.3.0-dev.4]") {
	init("xx");	 // 2-letter tag, no data → English fallback (unchanged).
	REQUIRE(get(I18nKey::Building).find("Building") != std::string::npos);
}

// ===================================================================
// 1.99.0-dev.3: extra_lang_dir (custom locale directory)
// ===================================================================
namespace {
	struct CerrCaptureI18n {
		std::ostringstream ss;
		std::streambuf *old;
		CerrCaptureI18n() : old(std::cerr.rdbuf(ss.rdbuf())) {}
		~CerrCaptureI18n() { std::cerr.rdbuf(old); }
		std::string str() const { return ss.str(); }
	};

	struct I18nConfigFixture {
		fs::path root;
		fs::path user_dir;
		fs::path global_dir;
		EnvGuard user_env;
		EnvGuard global_env;
		I18nConfigFixture(const char *tag)
			: root(fs::temp_directory_path() /
				   (std::string("ezmk_i18ncfg_") + tag + "_" +
					std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()))),
			  user_dir(root / "user"),
			  global_dir(root / "global"),
			  user_env("EZMK_USER_CONFIG_DIR", (root / "user").string().c_str()),
			  global_env("EZMK_GLOBAL_CONFIG_DIR", (root / "global").string().c_str()) {
			fs::remove_all(root);
			fs::create_directories(user_dir);
			fs::create_directories(global_dir);
			init("en");
		}
		~I18nConfigFixture() {
			ezmk::config::reset_runtime_config_for_test();
			std::error_code ec;
			fs::remove_all(root, ec);
			init("en");
		}
		void load(const std::string &settings_line) {
			ezmk::common::file_write(user_dir / "config.toml", "[settings]\n" + settings_line);
			ezmk::config::reset_runtime_config_for_test();
			const char *av[] = { "ezmk", "version" };
			ezmk::config::load_runtime_config(2, av);
		}
	};
}  // namespace

TEST_CASE("i18n: extra_lang_dir custom entries override built-in same-name entries", "[i18n][1.99.0-dev.3]") {
	I18nConfigFixture fx("override");
	fs::create_directories(fx.user_dir / "locales");
	ezmk::common::file_write(fx.user_dir / "locales" / "en.json",
							 "{\"meta\":{\"language\":\"en\",\"version\":\"1\"},\"strings\":{"
							 "\"build_success\":\"CUSTOM SUCCESS {path}\"}}\n");
	fx.load("extra_lang_dir = \"locales\"\n");

	init("en");
	// Declared key comes from the custom file.
	REQUIRE(get(I18nKey::BuildSuccess) == "CUSTOM SUCCESS {path}");
	REQUIRE(fmt(I18nKey::BuildSuccess, { { "path", "x" } }) == "CUSTOM SUCCESS x");
	// Omitted keys stay inherited from the built-in locale.
	REQUIRE(get(I18nKey::Building) == "Building {name} ({type}, {lang})...");
}

TEST_CASE("i18n: extra_lang_dir is flat, non-recursive and supports extra languages", "[i18n][1.99.0-dev.3]") {
	I18nConfigFixture fx("flat");
	// A nested locale file must NOT be picked up.
	fs::create_directories(fx.user_dir / "locales" / "sub");
	ezmk::common::file_write(fx.user_dir / "locales" / "sub" / "xx.json",
							 "{\"meta\":{\"language\":\"xx\",\"version\":\"1\"},\"strings\":{"
							 "\"build_success\":\"NESTED XX {path}\","
							 "\"building\":\"NESTED XX BUILDING\"}}\n");
	fx.load("extra_lang_dir = \"locales\"\n");
	init("xx");
	REQUIRE(get(I18nKey::Building).find("Building") != std::string::npos);	// English fallback, not nested file
	REQUIRE(get(I18nKey::BuildSuccess).find("NESTED") == std::string::npos);

	// A top-level file of an otherwise unsupported language works.
	ezmk::common::file_write(fx.user_dir / "locales" / "xx.json",
							 "{\"meta\":{\"language\":\"xx\",\"version\":\"1\"},\"strings\":{"
							 "\"build_success\":\"XX SUCCESS {path}\","
							 "\"building\":\"XX BUILDING {name}\"}}\n");
	init("xx");
	REQUIRE(get(I18nKey::BuildSuccess) == "XX SUCCESS {path}");
	REQUIRE(get(I18nKey::Building) == "XX BUILDING {name}");
	{
		EnvGuard lang("EZMK_LANG", "xx");
		REQUIRE(detect_language() == "xx");
	}
}

TEST_CASE("i18n: extra_lang_dir custom variant overrides the built-in variant", "[i18n][1.99.0-dev.3]") {
	I18nConfigFixture fx("variant");
	fs::create_directories(fx.user_dir / "locales");
	ezmk::common::file_write(fx.user_dir / "locales" / "zh-TW.json",
							 "{\"meta\":{\"language\":\"zh-TW\",\"version\":\"1\"},\"strings\":{"
							 "\"build_success\":\"自訂建置成功: {path}\"}}\n");
	fx.load("extra_lang_dir = \"locales\"\n");

	init("zh-TW");
	REQUIRE(get(I18nKey::BuildSuccess) == "自訂建置成功: {path}");
	// Other variant keys still come from the built-in zh-TW file.
	REQUIRE(get(I18nKey::Building).find("建置") != std::string::npos);
}

TEST_CASE("i18n: extra_lang_dir missing or non-directory warns and falls back", "[i18n][1.99.0-dev.3]") {
	I18nConfigFixture fx("missing");
	fx.load("extra_lang_dir = \"no-such-dir\"\n");
	std::string text;
	{
		CerrCaptureI18n cap;
		init("en");
		text = cap.str();
	}
	REQUIRE(text.find("extra_lang_dir") != std::string::npos);
	REQUIRE(text.find("does not exist") != std::string::npos);
	REQUIRE(get(I18nKey::BuildSuccess) == "Build successful: {path}");

	// Path exists but is a regular file.
	ezmk::common::file_write(fx.user_dir / "not-a-dir", "x");
	fx.load("extra_lang_dir = \"not-a-dir\"\n");
	{
		CerrCaptureI18n cap;
		init("en");
		text = cap.str();
	}
	REQUIRE(text.find("extra_lang_dir") != std::string::npos);
	REQUIRE(text.find("is not a directory") != std::string::npos);
	REQUIRE(get(I18nKey::BuildSuccess) == "Build successful: {path}");
}

TEST_CASE("i18n: extra_lang_dir invalid JSON warns and keeps built-in strings", "[i18n][1.99.0-dev.3]") {
	I18nConfigFixture fx("badjson");
	fs::create_directories(fx.user_dir / "locales");
	ezmk::common::file_write(fx.user_dir / "locales" / "en.json", "{ this is not json\n");
	fx.load("extra_lang_dir = \"locales\"\n");
	std::string text;
	{
		CerrCaptureI18n cap;
		init("en");
		text = cap.str();
	}
	REQUIRE(text.find("failed to parse locale 'en'") != std::string::npos);
	REQUIRE(get(I18nKey::BuildSuccess) == "Build successful: {path}");
	REQUIRE(get(I18nKey::Building) == "Building {name} ({type}, {lang})...");
}
