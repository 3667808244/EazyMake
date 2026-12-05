# EazyMake Homebrew formula
#
# Installs the prebuilt binary for the current platform from the EazyMake
# GitHub Release. Each tarball (ezmk-<os>-<arch>.tar.gz) contains `ezmk`
# (the binary), `ezmk-lua` (standalone Lua hook runtime, 1.2.0-dev.8+),
# `_ezmk` (zsh completion) and `man/` (ezmk(1), ezmk-lua(1), ezmk.toml(5),
# ezmk-workspace.toml(5); 1.4.3+).
#
# NOTE 1.5.3: version/url/sha256 are filled from the v1.5.3 Release asset digests
# (`gh api repos/3667808244/EazyMake/releases/tags/v1.4.11`) — assets carry man/.
#
#   brew tap 3667808244/eazymake
#   brew install ezmk
#
# Repo: https://github.com/3667808244/EazyMake
# Release assets: https://github.com/3667808244/EazyMake/releases
#
# Note: macOS Intel (x64) has no prebuilt asset by default — the x64 release job
# is skipped unless the repository variable ENABLE_MACOS_X64 is 'true' (the
# `macos-13` runner is not allocated on GitHub's free tier, so an always-on job
# stalls the whole Release run; see .github/workflows/release.yml). Intel Macs
# get a clean "unsupported on this architecture" error from brew until then.

class Ezmk < Formula
  desc "A simple C/C++ build tool (GCC/Clang/MSVC)"
  homepage "https://github.com/3667808244/EazyMake"
  version "1.5.3"
  license "MIT"

  on_macos do
    if Hardware::CPU.arm?
      url "https://github.com/3667808244/EazyMake/releases/download/v1.5.3/ezmk-macos-arm64.tar.gz"
      sha256 "50693435eb3c767ad594b6cd4a9d58a852a05725d3e6ed9f9fd8c002ed959453"
    end
  end

  on_linux do
    url "https://github.com/3667808244/EazyMake/releases/download/v1.5.3/ezmk-linux-x64.tar.gz"
    sha256 "9f233a1aa005624d9056c1c4256508d7588696a475a008a15fe8b0aebf464f53"
  end

  def install
    # Tarball root dir carries the platform triple (e.g. ezmk-macos-arm64).
    dir = stable.url.split("/").last.sub(/\.tar\.gz$/, "")
    chdir dir do
      bin.install "ezmk"
      bin.install "ezmk-lua"
      zsh_completion.install "_ezmk"
      # 1.4.3: man pages, shipped inside the release tarball as man/
      man1.install "man/ezmk.1"
      man1.install "man/ezmk-lua.1"
      man5.install "man/ezmk.toml.5"
      man5.install "man/ezmk-workspace.toml.5"
    end
  end

  test do
    assert_match version.to_s, shell_output("#{bin}/ezmk version")
  end
end
