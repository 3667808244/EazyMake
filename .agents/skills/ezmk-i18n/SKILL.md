---
name: ezmk-i18n
description: How to add or modify translations in EazyMake — X-macro i18n-keys.def mechanism, en.json/zh.json bilingual maintenance.
---

# EazyMake Internationalization (i18n)

## Architecture

EazyMake uses a **compile-time embedded JSON** approach for translations. All user-visible strings are keyed via an enum and translated through JSON locale files embedded into the binary at build time.

### Single source of truth (0.2.6+)

```
include/ezmk/i18n-keys.def   ←  X-macro: one EZMK_I18N_KEY(EnumName, "json_key") per key
        ↓                              ↓
   I18nKey enum               key_name() mapping
   (common/i18n/i18n.hpp)     (common/i18n/i18n.cpp)
        ↓                              ↓
   C++ code uses              JSON files use
   I18nKey::BuildSuccess     "build_success"
```

The X-macro approach guarantees the enum and the JSON key name mapping can never drift out of sync.

### Build-time embedding

```
res/locale/en.json      ──┐
res/locale/zh.json      ──┼── scripts/embed-locale.py ──→ src/common/i18n/locale_data.cpp ──→ binary
res/locale/zh-TW.json   ──┘   (variant — optional, overlays zh)
```

`build.sh` runs `scripts/embed-locale.py` before compilation, which reads every `res/locale/*.json` file (base locales + variants) and generates a C++ source file with the locale data embedded as compile-time strings.

## Adding a new translatable string

### Step 1: Add key to `i18n-keys.def`

Open `include/ezmk/i18n-keys.def` and add a new line:

```c
EZMK_I18N_KEY(MyNewKey, "my_new_key")
```

- The first argument is the PascalCase `I18nKey` enumerator; the second is the JSON key string.
- Place it in the correct section (grouped by module: `// ---- build ----`, `// ---- pkg ----`, etc.)
- The JSON key string MUST match the key in the locale files exactly (case-sensitive)

### Step 2: Add translations to JSON files

Add the key **inside the existing top-level `strings` object** (not at the root of the file).

In `res/locale/en.json`:
```json
"my_new_key": "This is the English text."
```

In `res/locale/zh.json`:
```json
"my_new_key": "这是中文文本。"
```

- Use **brace placeholders** for format arguments — e.g. `"Build successful: {path}"` (`res/locale/en.json:8`), filled at call time by `ezmk::common::i18n::fmt(key, {{"path", …}})`
- Keep new keys inside the top-level `strings` object — the file shape is `{ "meta": { … }, "strings": { … } }`, and `scripts/check-i18n.py` fails when the `strings` object is missing

### Step 3: Rebuild

```bash
bash build.sh
```

This re-runs `scripts/embed-locale.py` and recompiles. The new key is now available as `I18nKey::MyNewKey` in C++ code.

## Using i18n keys in C++ code

```cpp
#include "ezmk/common/i18n/i18n.hpp"

// Simple string
ezmk::common::info_line(ezmk::common::i18n::get(I18nKey::BuildSuccess));

// With format arguments — note: the parameterized API is fmt(), not get()
// Named placeholders: the compiling string is "  Compiling {file}..."
ezmk::common::info(ezmk::common::i18n::fmt(I18nKey::Compiling, {{"file", source_name}}));
// Positional overloads (fmt(key, arg0, arg1, arg2) → {0}, {1}, {2}) also exist,
// but locale strings conventionally use named placeholders.
```

## Debug: audit_missing_keys()

In debug builds, `ezmk::common::i18n::init()` runs `audit_missing_keys()` which warns once per key that exists in the enum but is missing from the loaded locale. If you see warnings like:

```
[i18n] missing key in locale: my_new_key
```

…it means you added the key to `i18n-keys.def` but forgot to add it to `en.json` and/or `zh.json`.

## File roles

| File | Role | Edit? |
|------|------|-------|
| `include/ezmk/i18n-keys.def` | X-macro key list — single source of truth | **Yes** (add new keys here) |
| `res/locale/en.json` | English translations | **Yes** (add new strings here) |
| `res/locale/zh.json` | Chinese translations | **Yes** (add new strings here) |
| `res/locale/zh-TW.json` | Traditional Chinese variant — lists only differences from `zh` | **Yes** (add variant strings here) |
| `src/common/i18n/i18n.cpp` | `key_name()` mapping + `init()` | No (auto-derived from `.def`) |
| `include/ezmk/common/i18n/i18n.hpp` | `I18nKey` enum + `get()` API | No (auto-derived from `.def`) |
| `scripts/embed-locale.py` | Compile-time JSON → C++ embedder | No (infrastructure) |
| `src/common/i18n/locale_data.cpp` | Generated embedded data | No (auto-generated) |

## Supported languages

| Language | File | Env override |
|----------|------|-------------|
| English (default) | `res/locale/en.json` | `EZMK_LANG=en` |
| Chinese | `res/locale/zh.json` | `EZMK_LANG=zh` |
| Chinese (Traditional, variant) | `res/locale/zh-TW.json` | `EZMK_LANG=zh-TW` |

If `EZMK_LANG` is unset, the system locale is auto-detected. English is the fallback when no translation is available.

### Variant mechanism (1.3.0-dev.4+)

- **BCP 47 tag normalization**: language tags are normalized to a canonical form — `zh_TW`, `zh-TW`, and `zh_TW.UTF-8` all resolve to `zh-TW` (underscore → hyphen, region/encoding suffixes stripped).
- **Fallback chain "variant → base → English"**: loading a variant (e.g. `zh-TW`) first loads the base language `zh`, then overlays the variant's differences; keys missing from the variant inherit from `zh`; an entirely unknown base tag falls back to English.
- **Variant files only list differences**: `zh-TW.json` only needs keys that differ from `zh` (`meta.extends` declares the inherited base, defaulting to the tag's first segment).
- **Validation**: `scripts/check-i18n.py` enforces the three-way consistency (`i18n-keys.def` + `en.json` + `zh.json`) and additionally validates variant files (keys ⊆ def, `meta.language` matches the file tag, `meta.extends` points to an existing base locale).
