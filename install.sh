#!/usr/bin/env bash
set -euo pipefail

# EazyMake one-line installer
#
#   curl -fsSL https://raw.githubusercontent.com/3667808244/EazyMake/main/install.sh | bash
#
# Builds ezmk from source and installs it to $PREFIX/bin. Works on Linux, macOS,
# and MSYS2 (Windows). Bare Windows (non-MSYS2) users: download the prebuilt
# ezmk.exe from the GitHub Release instead.
#
# Configurable via environment variables (no interactive prompts, so it is safe
# to pipe from curl):
#   PREFIX               Install prefix.        Default: $HOME/.local
#   EZMK_REF             git tag/branch/commit. Default: repository default branch
#   EZMK_VERSION         Version string baked into the binary.
#                        Default: git describe --tags --always
#   EZMK_NO_COMPLETIONS  Set to 1 to skip zsh completion installation.
#   EZMK_NO_MAN          Set to 1 to skip man page installation (1.4.3).
#   EZMK_NO_DEFAULT_REPO Set to 1 to skip official repo pre-registration.
#   EZMK_INSTALL_MIRROR Gitee mirror of the source repository, used when GitHub
#                        is unreachable. Default: https://gitee.com/egglzh/EazyMake.git
#                        Set to an empty string to use GitHub only.
#   CXX / CC / CXXFLAGS  Passed through to build.sh (compiler override).
#
# Prefer to review before running:
#   curl -fsSL <url> -o install.sh; less install.sh; bash install.sh

REPO_URL="https://github.com/3667808244/EazyMake.git"
# 1.5.4+: GitHub is unreachable on some networks (e.g. mainland China), so
# fall back to the Gitee mirror of the same repository. `${VAR-default}` keeps
# an explicitly empty value, which disables the mirror.
REPO_URL_MIRROR="${EZMK_INSTALL_MIRROR-https://gitee.com/egglzh/EazyMake.git}"
PREFIX="${PREFIX:-$HOME/.local}"

# ------------------------------------------------------------------ logging ---
info()  { printf '\033[1;34m==>\033[0m %s\n' "$*"; }
warn()  { printf '\033[1;33mwarning:\033[0m %s\n' "$*" >&2; }
die()   { printf '\033[1;31merror:\033[0m %s\n' "$*" >&2; exit 1; }

# ------------------------------------------------------------- environment ---
need() { command -v "$1" >/dev/null 2>&1; }

info "Checking build environment"
need git  || die "git is required but not found. Install git and re-run."
need bash || die "bash is required but not found."

CXX_BIN="${CXX:-}"
if [ -z "$CXX_BIN" ]; then
    if need g++;      then CXX_BIN=g++
    elif need clang++; then CXX_BIN=clang++
    else die "No C++ compiler found (need g++ or clang++, C++17). Install one and re-run."
    fi
fi
info "Using C++ compiler: $CXX_BIN"

if ! need python3 && ! need python; then
    warn "Python not found — locale data falls back to English only (build still works)."
fi

# Platform / binary name. ezmk-lua is the standalone Lua hook runtime that ships
# alongside ezmk (needed by exported CMake builds).
case "$(uname -s)" in
    Linux)        PLATFORM=linux;  BIN_NAME=ezmk;     LUA_BIN_NAME=ezmk-lua ;;
    Darwin)       PLATFORM=macos;  BIN_NAME=ezmk;     LUA_BIN_NAME=ezmk-lua ;;
    MINGW*|MSYS*|CYGWIN*) PLATFORM=windows; BIN_NAME=ezmk.exe; LUA_BIN_NAME=ezmk-lua.exe ;;
    *)            PLATFORM=unknown; BIN_NAME=ezmk;    LUA_BIN_NAME=ezmk-lua
                  warn "Unknown platform '$(uname -s)', attempting a generic build." ;;
esac

# --------------------------------------------------------------- work dir ---
WORK="$(mktemp -d "${TMPDIR:-/tmp}/ezmk-install.XXXXXX")"
trap 'rm -rf "$WORK"' EXIT
SRC_DIR="$WORK/EazyMake"

# ----------------------------------------------------------------- clone ----
# Try each source in order; the first successful clone wins.
# A hanging connection would block the fallback, so abort any clone that
# drops below ~1 KB/s for 20s (git-native, works on macOS too).
GIT_LOWSPEED=(-c http.lowSpeedLimit=1000 -c http.lowSpeedTime=20)
CLONED_FROM=""
for repo_url in "$REPO_URL" "$REPO_URL_MIRROR"; do
    [ -n "$repo_url" ] || continue
    info "Cloning EazyMake${EZMK_REF:+ (ref: $EZMK_REF)} from $repo_url"
    rm -rf "$SRC_DIR"
    if [ -n "${EZMK_REF:-}" ]; then
        if git "${GIT_LOWSPEED[@]}" clone --depth 1 --branch "$EZMK_REF" "$repo_url" "$SRC_DIR" 2>/dev/null \
           || git "${GIT_LOWSPEED[@]}" clone "$repo_url" "$SRC_DIR" 2>/dev/null; then
            if ( cd "$SRC_DIR" && git checkout --quiet "$EZMK_REF" ); then
                CLONED_FROM="$repo_url"
                break
            fi
        fi
    else
        if git "${GIT_LOWSPEED[@]}" clone --depth 1 "$repo_url" "$SRC_DIR" 2>/dev/null; then
            CLONED_FROM="$repo_url"
            break
        fi
    fi
    warn "Could not clone from $repo_url, trying next source."
done
[ -n "$CLONED_FROM" ] || die "Failed to clone EazyMake from any source."
info "Source: $CLONED_FROM"

# ----------------------------------------------------------------- build ----
# A shallow clone carries no tags, so `git describe` degenerates to a bare
# commit hash. Recover a human-meaningful label from the remote tags: when
# HEAD is exactly a release tag use "1.5.3", otherwise "1.5.3-<short hash>".
resolve_version() {
    local describe head_sha tag tag_sha short
    describe="$(cd "$SRC_DIR" && git describe --tags --always 2>/dev/null)" || describe=""
    head_sha="$(cd "$SRC_DIR" && git rev-parse HEAD 2>/dev/null)" || head_sha=""

    # Tags are present locally: describe already produced a version-like string.
    case "$describe" in
        *[0-9].[0-9]*) printf '%s\n' "${describe#v}"; return ;;
    esac

    # NOTE: `sort -V` is GNU-only; macOS ships BSD sort. Emit numeric keys
    # with awk so POSIX `sort -k` orders them correctly on both.
    tag="$(git ls-remote --tags --refs "$CLONED_FROM" 2>/dev/null \
        | sed 's#.*refs/tags/##' \
        | grep -E '^v?[0-9]+\.[0-9]+\.[0-9]+$' \
        | awk -F'[v.]' '{print $(NF-2) " " $(NF-1) " " $NF " " $0}' \
        | sort -k1,1n -k2,2n -k3,3n \
        | tail -1 | awk '{print $4}')" || tag=""

    if [ -n "$tag" ]; then
        tag_sha="$(git ls-remote --tags --refs "$CLONED_FROM" "refs/tags/$tag" 2>/dev/null \
            | cut -f1 | head -1)" || tag_sha=""
        short="$(cd "$SRC_DIR" && git rev-parse --short HEAD 2>/dev/null)" || short=""
        if [ -n "$tag_sha" ] && [ "$tag_sha" = "$head_sha" ]; then
            printf '%s\n' "${tag#v}"
        else
            printf '%s-%s\n' "${tag#v}" "$short"
        fi
        return
    fi

    printf '%s\n' "${describe:-unknown}"
}
RESOLVED_VERSION="${EZMK_VERSION:-$(resolve_version)}"
info "Building ezmk $RESOLVED_VERSION"
(
    cd "$SRC_DIR"
    EZMK_VERSION="$RESOLVED_VERSION" bash build.sh
)

BUILT_BIN="$SRC_DIR/build/$BIN_NAME"
[ -f "$BUILT_BIN" ] || die "Build did not produce $BIN_NAME (looked in $SRC_DIR/build/)."
BUILT_LUA_BIN="$SRC_DIR/build/$LUA_BIN_NAME"
[ -f "$BUILT_LUA_BIN" ] || die "Build did not produce $LUA_BIN_NAME (looked in $SRC_DIR/build/)."

# --------------------------------------------------------------- install ----
DEST_DIR="$PREFIX/bin"
DEST="$DEST_DIR/$BIN_NAME"
LUA_DEST="$DEST_DIR/$LUA_BIN_NAME"
mkdir -p "$DEST_DIR"
# Install atomically: copy to a temp name in the target dir, then mv into place.
TMP_DEST="$DEST_DIR/.ezmk.install.$$"
cp "$BUILT_BIN" "$TMP_DEST"
chmod 755 "$TMP_DEST"
mv -f "$TMP_DEST" "$DEST"
info "Installed: $DEST"
# ezmk-lua — standalone Lua hook runtime for exported CMake builds.
TMP_LUA_DEST="$DEST_DIR/.ezmk-lua.install.$$"
cp "$BUILT_LUA_BIN" "$TMP_LUA_DEST"
chmod 755 "$TMP_LUA_DEST"
mv -f "$TMP_LUA_DEST" "$LUA_DEST"
info "Installed: $LUA_DEST"

# ------------------------------------------------- built-in ezmk-cc ------
# ezmk-cc (`ezmk utils cc`) is now part of the ezmk-official-utils package (§8).
# The package is pre-installed below so users have cc + link + gen-build-package.
# We keep the pkg/ezmk-cc/ copy as a buildless fallback for offline installs.
if [ -d "$SRC_DIR/pkg/ezmk-cc" ]; then
    mkdir -p "$DEST_DIR/pkg/ezmk-cc"
    cp -R "$SRC_DIR/pkg/ezmk-cc/." "$DEST_DIR/pkg/ezmk-cc/"
    info "Installed built-in fallback: ezmk-cc"
fi

# ------------------------------------------------- default repo -----------
# Pre-register the official EazyMake package repository (user scope) so that
# `ezmk pkg install <name>` works without manual `ezmk repo add`.
# Set EZMK_NO_DEFAULT_REPO=1 to skip this.
OFFICIAL_REPO_URL="https://github.com/3667808244/ezmk-repo.git"
# Gitee mirror of the package repository, used when the GitHub clone fails.
OFFICIAL_REPO_MIRROR="https://gitee.com/egglzh/ezmk-repo.git"
OFFICIAL_REPO_NAME="official"

if [ "${EZMK_NO_DEFAULT_REPO:-}" != "1" ]; then
    REGISTERED_FROM=""
    for repo_src in "$OFFICIAL_REPO_URL" "$OFFICIAL_REPO_MIRROR"; do
        [ -n "$repo_src" ] || continue
        # EZMK_LANG=en keeps the message matchable regardless of locale.
        if ADD_OUT="$(EZMK_LANG=en "$DEST" repo add -u "$repo_src" --name "$OFFICIAL_REPO_NAME" 2>&1)"; then
            REGISTERED_FROM="$repo_src"
            break
        fi
        case "$ADD_OUT" in
            *"already registered"*)
                info "Official repo ($OFFICIAL_REPO_NAME) already registered - keeping it."
                REGISTERED_FROM="kept"
                break ;;
        esac
        warn "Could not clone official repo from $repo_src, trying next source."
    done

    if [ -n "$REGISTERED_FROM" ]; then
        if [ "$REGISTERED_FROM" != "kept" ]; then
            info "Registered official repo ($OFFICIAL_REPO_NAME) from $REGISTERED_FROM"
        fi
        if "$DEST" repo update -u "$OFFICIAL_REPO_NAME" 2>/dev/null; then
            info "Updated official repo index"
        else
            warn "Could not update official repo (no network?); run 'ezmk repo update -u $OFFICIAL_REPO_NAME' later"
        fi
    else
        warn "Could not register official repo (it may already exist or network is unavailable)"
    fi
else
    info "EZMK_NO_DEFAULT_REPO=1 — skipping official repo registration"
fi

# ------------------------------------------- pre-install ezmk-official-utils --
# 1.1.0-dev.5: Pre-install official utils package (cc + link + gen-build-package).
# Uses -g (global scope) so all projects can use the tools.
# Non-fatal: the package is deprecated (cc/link became built-in CLI in 1.2.0)
# and may no longer be published - that is not a network failure.
OFFICIAL_UTILS_PKG="ezmk-official-utils"
# EZMK_LANG=en keeps the message matchable regardless of system locale.
if UTILS_OUT="$(EZMK_LANG=en "$DEST" pkg install -g "$OFFICIAL_UTILS_PKG" -y 2>&1)"; then
    info "Pre-installed official utils package: $OFFICIAL_UTILS_PKG"
else
    case "$UTILS_OUT" in
        *"not found"*)
            info "Optional utils package $OFFICIAL_UTILS_PKG is not published — skipped." ;;
        *)
            warn "Could not pre-install $OFFICIAL_UTILS_PKG (no network?)."
            warn "Run 'ezmk pkg install -g $OFFICIAL_UTILS_PKG -y' later to get cc, link, and gen-build-package." ;;
    esac
fi

# ----------------------------------------------------- zsh completions ------
if [ "${EZMK_NO_COMPLETIONS:-}" != "1" ] && need zsh; then
    COMP_SRC="$SRC_DIR/res/ezmk.zsh"
    if [ -f "$COMP_SRC" ]; then
        COMP_DIR="$HOME/.zsh/completions"
        mkdir -p "$COMP_DIR"
        cp "$COMP_SRC" "$COMP_DIR/_ezmk"
        # Honor ZDOTDIR: zsh sources $ZDOTDIR/.zshrc (defaults to $HOME/.zshrc).
        ZSHRC="${ZDOTDIR:-$HOME}/.zshrc"
        touch "$ZSHRC"
        # Idempotent: only append the fpath/compinit lines if OUR marker is absent.
        # Check the marker, NOT a bare "zsh/completions" substring — a comment or
        # unrelated line containing that string must not suppress the setup.
        if ! grep -qF '# Added by EazyMake installer' "$ZSHRC"; then
            {
                echo ''
                echo '# Added by EazyMake installer'
                echo 'fpath=(~/.zsh/completions $fpath)'
                echo 'autoload -Uz compinit && compinit'
            } >> "$ZSHRC"
            info "Installed zsh completions to $COMP_DIR and updated $ZSHRC"
        else
            info "Installed zsh completions to $COMP_DIR (fpath already configured)"
        fi
    fi
fi

# ----------------------------------------------------------- man pages ------
# 1.4.3: ezmk(1) + ezmk-lua(1) + ezmk.toml(5) + ezmk-workspace.toml(5). $PREFIX
# is usually not on the default man path (e.g. $HOME/.local), so print the
# MANPATH hint when it is not.
if [ "${EZMK_NO_MAN:-}" != "1" ]; then
    MAN_SRC_DIR="$SRC_DIR/man"
    if [ -f "$MAN_SRC_DIR/ezmk.1" ] && [ -f "$MAN_SRC_DIR/ezmk.toml.5" ]; then
        MAN1_DIR="$PREFIX/share/man/man1"
        MAN5_DIR="$PREFIX/share/man/man5"
        mkdir -p "$MAN1_DIR" "$MAN5_DIR"
        # The two core pages are mandatory; the companion pages are optional so
        # an older checkout (or a slimmed tarball) still installs the basics.
        for page in ezmk.1 ezmk-lua.1; do
            [ -f "$MAN_SRC_DIR/$page" ] && cp "$MAN_SRC_DIR/$page" "$MAN1_DIR/$page"
        done
        for page in ezmk.toml.5 ezmk-workspace.toml.5; do
            [ -f "$MAN_SRC_DIR/$page" ] && cp "$MAN_SRC_DIR/$page" "$MAN5_DIR/$page"
        done
        info "Installed man pages: $MAN1_DIR/ezmk.1, $MAN5_DIR/ezmk.toml.5 (plus companion pages when present)"
        case ":${MANPATH:-}:" in
            *":$PREFIX/share/man:"*) ;;
            *) echo
               echo "  'man ezmk' needs this prefix on the man path:"
               echo "    export MANPATH=\"$PREFIX/share/man:\$MANPATH\"" ;;
        esac
    else
        warn "man/ sources not found in the checkout — skipping man pages"
    fi
fi

# ----------------------------------------------------------------- done -----
echo
info "Done. Installed version:"
"$DEST" version || true

case ":$PATH:" in
    *":$DEST_DIR:"*) ;;
    *) echo
       warn "$DEST_DIR is not in your PATH."
       echo "  Add it, e.g.:  export PATH=\"$DEST_DIR:\$PATH\""
       echo "  (put that line in your shell rc: ~/.bashrc, ~/.zshrc, ...)" ;;
esac

if [ "${EZMK_NO_COMPLETIONS:-}" != "1" ] && need zsh; then
    echo "Restart your terminal or run: source ~/.zshrc"
fi
