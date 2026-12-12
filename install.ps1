<#
.SYNOPSIS
    EazyMake Windows installer — installs the prebuilt ezmk.exe from GitHub Releases.

.DESCRIPTION
    Downloads the prebuilt ezmk.exe from GitHub Releases (falls back to the Gitee mirror
    when GitHub is unreachable), verifies SHA-256 integrity,
    installs to a user-local directory, configures PATH, and pre-registers the official
    package repository.

    Default install path: $env:LOCALAPPDATA\ezmk (no admin required).

.PARAMETER Version
    Version tag to install (e.g. "0.9.5"). Default: "latest" (auto-detect newest release).

.PARAMETER InstallDir
    Root install directory. The binary goes to <InstallDir>\bin\ezmk.exe.
    Default: $env:LOCALAPPDATA\ezmk

.PARAMETER NoPath
    Skip adding the bin directory to the user PATH environment variable.

.PARAMETER DryRun
    Print what would be done without making any changes.

.EXAMPLE
    # Review the script, then run:
    .\install.ps1

.EXAMPLE
    # One-line remote execution (review recommended first):
    irm https://raw.githubusercontent.com/3667808244/EazyMake/main/install.ps1 | iex

.EXAMPLE
    # Install a specific version to a custom directory:
    .\install.ps1 -Version "0.9.5" -InstallDir "D:\tools\ezmk"

.EXAMPLE
    # Dry run to preview actions:
    .\install.ps1 -DryRun

.NOTES
    Repo: https://github.com/3667808244/EazyMake
    Docs: https://github.com/3667808244/EazyMake#readme
#>

param(
    [string]$Version = "latest",
    [string]$InstallDir = "",
    [switch]$NoPath = $false,
    [switch]$DryRun = $false
)

# ── Strict mode ────────────────────────────────────────────────────────────────
Set-StrictMode -Version Latest
$ErrorActionPreference = "Stop"
$ProgressPreference = "SilentlyContinue"  # faster downloads

# ── Constants ──────────────────────────────────────────────────────────────────
$Script:RepoOwner  = "3667808244"
$Script:RepoName   = "EazyMake"
$Script:ApiBase    = "https://api.github.com/repos/$RepoOwner/$RepoName"
$Script:DownloadBase = "https://github.com/$RepoOwner/$RepoName/releases/download"
# 1.5.4+: GitHub release assets are unreachable on some networks (e.g. mainland
# China); fall back to a Gitee mirror. The mirror must use the same layout as
# GitHub Releases: <base>/<tag>/<file>. Override with EZMK_INSTALL_MIRROR;
# set it to an empty string to use GitHub only.
$Script:MirrorBase = "https://gitee.com/egglzh/ezmk-dist/raw/master"
if ($null -ne $env:EZMK_INSTALL_MIRROR) {
    $m = $env:EZMK_INSTALL_MIRROR.Trim()
    if ($m) {
        $Script:MirrorBase = $m.TrimEnd("/")
    } else {
        $Script:MirrorBase = ""
    }
}
$Script:OfficialRepo = "https://github.com/$RepoOwner/ezmk-repo.git"
# Gitee mirror of the package repository, used when the GitHub clone fails.
$Script:OfficialRepoMirror = "https://gitee.com/egglzh/ezmk-repo.git"
$Script:OfficialRepoName = "official"
$Script:BinName    = "ezmk.exe"
$Script:LuaBinName = "ezmk-lua.exe"  # standalone Lua hook runtime (exported CMake builds)

# ── Logging helpers ────────────────────────────────────────────────────────────
function Write-Info {
    param([string]$Message)
    Write-Host "==> " -NoNewline -ForegroundColor Cyan
    Write-Host $Message
}

function Write-Warn {
    param([string]$Message)
    Write-Host "warning: " -NoNewline -ForegroundColor Yellow
    Write-Host $Message
}

function Write-Err {
    param([string]$Message)
    Write-Host "error: " -NoNewline -ForegroundColor Red
    Write-Host $Message
}

function Write-Die {
    param([string]$Message)
    Write-Err $Message
    exit 1
}

# ── Helper functions ───────────────────────────────────────────────────────────

function Test-DryRun {
    return $DryRun.IsPresent
}

# Native tools (ezmk, git) write progress to stderr; with
# $ErrorActionPreference = "Stop" PowerShell turns that into a terminating
# error. Run them with stderr tolerated and hand back the real exit code.
function Invoke-Native {
    param(
        [string]$Exe,
        [string[]]$NativeArgs
    )
    $prevEap = $ErrorActionPreference
    $prevLang = $env:EZMK_LANG
    $ErrorActionPreference = "Continue"
    # Force English so the installer can match messages deterministically.
    $env:EZMK_LANG = "en"
    $out = & $Exe @NativeArgs 2>&1 | Out-String
    $code = $LASTEXITCODE
    $env:EZMK_LANG = $prevLang
    $ErrorActionPreference = $prevEap
    return @{ ExitCode = $code; Output = $out }
}

function Invoke-RealOrDry {
    param(
        [string]$Description,
        [ScriptBlock]$Action
    )
    Write-Info $Description
    if (Test-DryRun) {
        Write-Host "       [DRY RUN] Would execute: $($Action.ToString().Trim())" -ForegroundColor DarkGray
    } else {
        & $Action
    }
}

function Test-CommandExists {
    param([string]$Name)
    return (Get-Command $Name -ErrorAction SilentlyContinue) -ne $null
}

function Get-DefaultInstallDir {
    if ($InstallDir) { return $InstallDir }
    return Join-Path $env:LOCALAPPDATA "ezmk"
}

function Get-BinDir {
    return Join-Path (Get-DefaultInstallDir) "bin"
}

function Get-BinPath {
    return Join-Path (Get-BinDir) $Script:BinName
}

function Get-LuaBinPath {
    return Join-Path (Get-BinDir) $Script:LuaBinName
}

# ── Pre-flight checks ──────────────────────────────────────────────────────────

function Test-Prerequisites {
    Write-Info "Checking environment..."

    # PowerShell version (needs 5.1+ for TLS 1.2 and Expand-Archive)
    if ($PSVersionTable.PSVersion.Major -lt 5) {
        Write-Die "PowerShell 5.1 or later is required. Current: $($PSVersionTable.PSVersion)"
    }

    # Enable TLS 1.2
    [Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12
    Write-Info "PowerShell $($PSVersionTable.PSVersion) — OK"

    # git is not needed to install ezmk.exe, but the official package repo IS
    # a git repository: without git, repo registration and pkg install cannot
    # work. Say so up front instead of failing later with a vague message.
    if (Test-CommandExists "git") {
        Write-Info "git found — package repository registration available"
    } else {
        Write-Warn "git not found — the official package repo cannot be registered."
        Write-Warn "  ezmk.exe itself works, but 'ezmk pkg install' needs git."
        Write-Warn "  Install git (e.g. 'winget install Git.Git') and re-run this installer."
    }
}

# ── Version resolution ─────────────────────────────────────────────────────────

function Resolve-Version {
    param([string]$RequestedVersion)

    if ($RequestedVersion -eq "latest") {
        Write-Info "Resolving latest version from GitHub Releases..."
        if (Test-DryRun) {
            Write-Host "       [DRY RUN] Would query: $Script:ApiBase/releases/latest" -ForegroundColor DarkGray
            return "0.0.0-dryrun"
        }
        try {
            $release = Invoke-RestMethod -Uri "$Script:ApiBase/releases/latest" -Method Get `
                -Headers @{ "Accept" = "application/vnd.github.v3+json" }
            $tag = $release.tag_name
            Write-Info "Latest version: $tag"
            return $tag
        } catch {
            Write-Die "Failed to query GitHub Releases API. Check your network connection.`n  $($_.Exception.Message)"
        }
    }

    # Validate that the specified version exists
    if (Test-DryRun) {
        Write-Host "       [DRY RUN] Would verify version: $RequestedVersion" -ForegroundColor DarkGray
        return $RequestedVersion
    }
    try {
        $release = Invoke-RestMethod -Uri "$Script:ApiBase/releases/tags/$RequestedVersion" -Method Get `
            -Headers @{ "Accept" = "application/vnd.github.v3+json" }
        Write-Info "Found release: $($release.tag_name)"
        return $release.tag_name
    } catch {
        Write-Die "Version '$RequestedVersion' not found on GitHub Releases. Check the tag name.`n  $($_.Exception.Message)"
    }
}

# ── Download ───────────────────────────────────────────────────────────────────

function Invoke-BinaryDownload {
    param(
        [string]$VersionTag,
        [string]$DestDir,
        [string]$BinName,
        [string]$DisplayName
    )

    if (-not $DestDir) {
        Write-Die "Internal error: Invoke-BinaryDownload called without a destination directory."
    }

    $dest = Join-Path $DestDir $BinName
    $checksumDest = Join-Path $DestDir "$BinName.sha256"

    Write-Info "Downloading $DisplayName (version $VersionTag)..."

    if (Test-DryRun) {
        Write-Host "       [DRY RUN] Would download to: $dest" -ForegroundColor DarkGray
        return @{ Binary = $dest; Checksum = $checksumDest }
    }

    # Try each download source in order; the first success wins.
    # Mirror first: a blocked GitHub connection can hang during the response
    # body read, which -TimeoutSec does not interrupt (it only covers headers),
    # so GitHub-first would stall the fallback indefinitely.
    $sources = @(
        @{ Name = "Gitee";  Base = $Script:MirrorBase }
        @{ Name = "GitHub"; Base = $Script:DownloadBase }
    ) | Where-Object { $_.Base }

    $okBase = $null
    foreach ($src in $sources) {
        $candidate = "$($src.Base)/$VersionTag/$BinName"
        Write-Info "  URL: $candidate"
        try {
            Invoke-WebRequest -Uri $candidate -OutFile $dest -UseBasicParsing -TimeoutSec 60
            $okBase = $src.Base
            Write-Info "  Source: $($src.Name)"
            break
        } catch {
            Write-Warn "$($src.Name) unavailable, trying next mirror."
            Remove-Item $dest -Force -ErrorAction SilentlyContinue
        }
    }

    if (-not $okBase) {
        Write-Die "Failed to download $DisplayName from all mirrors. Check your network and the version tag."
    }

    if (-not (Test-Path $dest)) {
        Write-Die "Download completed but file not found: $dest"
    }

    $size = (Get-Item $dest).Length
    Write-Info "Downloaded: $dest ($([math]::Round($size/1KB, 1)) KB)"

    # Checksum must come from the same mirror as the binary; otherwise a working
    $checksumUrl = "$okBase/$VersionTag/$BinName.sha256"
    try {
        Invoke-WebRequest -Uri $checksumUrl -OutFile $checksumDest -UseBasicParsing -TimeoutSec 30
        Write-Info "Downloaded checksum: $checksumDest"
    } catch {
        Write-Warn "SHA-256 checksum file not available for this release (downloaded without verification)."
        Remove-Item $checksumDest -ErrorAction SilentlyContinue
        $checksumDest = $null
    }

    return @{ Binary = $dest; Checksum = $checksumDest }
}

function Invoke-Download {
    param(
        [string]$VersionTag,
        [string]$DestDir
    )

    $ezmk = Invoke-BinaryDownload -VersionTag $VersionTag -DestDir $DestDir `
        -BinName $Script:BinName -DisplayName "ezmk.exe"
    # 1.2.0-dev.8: also fetch the standalone Lua hook runtime (exported CMake).
    $lua  = Invoke-BinaryDownload -VersionTag $VersionTag -DestDir $DestDir `
        -BinName $Script:LuaBinName -DisplayName "ezmk-lua.exe"
    return @{ Ezmk = $ezmk; EzmkLua = $lua }
}

# ── SHA-256 verification ──────────────────────────────────────────────────────

function Test-Checksum {
    param(
        [string]$BinaryPath,
        [string]$ChecksumPath
    )

    if (Test-DryRun) {
        Write-Host "       [DRY RUN] Would verify: $BinaryPath" -ForegroundColor DarkGray
        return $true
    }

    if (-not $ChecksumPath -or -not (Test-Path $ChecksumPath)) {
        Write-Warn "No checksum file — skipping verification."
        return $true
    }

    Write-Info "Verifying SHA-256 checksum..."

    $actualHash = (Get-FileHash -Path $BinaryPath -Algorithm SHA256).Hash.ToLower()
    $expectedLine = Get-Content $ChecksumPath -First 1
    # Expected format: "<sha256>  ezmk.exe" or just "<sha256>"
    $expectedHash = ($expectedLine -split '\s+')[0].ToLower()

    if ($actualHash -ne $expectedHash) {
        Write-Err "SHA-256 mismatch!"
        Write-Err "  Expected: $expectedHash"
        Write-Err "  Actual:   $actualHash"
        Write-Die "Checksum verification failed. The downloaded file may be corrupted or tampered with."
    }

    Write-Info "SHA-256 checksum OK"
    return $true
}

# ── Install ────────────────────────────────────────────────────────────────────

function Install-Binary {
    param([string]$SourceBinary, [string]$Dest, [string]$TempPrefix)

    $binDir = Get-BinDir

    Write-Info "Installing to: $Dest"

    if (Test-DryRun) {
        Write-Host "       [DRY RUN] Would install: $SourceBinary -> $Dest" -ForegroundColor DarkGray
        return
    }

    # Create target directory
    if (-not (Test-Path $binDir)) {
        New-Item -ItemType Directory -Path $binDir -Force | Out-Null
    }

    # Atomic install: copy to temp name, then rename into place
    $tmpDest = Join-Path $binDir ".$TempPrefix.install.$pid"
    Copy-Item $SourceBinary $tmpDest -Force

    # Remove existing if present
    if (Test-Path $Dest) {
        Remove-Item $Dest -Force
    }

    Move-Item $tmpDest $Dest -Force
    Write-Info "Installed: $Dest"
}

function Install-Ezmk {
    param([string]$SourceBinary)
    Install-Binary -SourceBinary $SourceBinary -Dest (Get-BinPath) -TempPrefix "ezmk"
}

function Install-EzmkLua {
    param([string]$SourceBinary)
    Install-Binary -SourceBinary $SourceBinary -Dest (Get-LuaBinPath) -TempPrefix "ezmk-lua"
}

# ── PATH configuration ─────────────────────────────────────────────────────────

function Update-Path {
    if ($NoPath.IsPresent) {
        Write-Info "-NoPath specified — skipping PATH configuration."
        return
    }

    $binDir = Get-BinDir
    Write-Info "Configuring user PATH..."

    if (Test-DryRun) {
        Write-Host "       [DRY RUN] Would add to user PATH: $binDir" -ForegroundColor DarkGray
        return
    }

    # Read current user PATH.
    # NOTE: a single-entry PATH makes "-split ';' | Where-Object" emit a
    # SCALAR string, and "scalar + string" concatenates without a separator,
    # silently corrupting PATH (e.g. "...WindowsAppsC:\...\ezmk\bin").
    # Forcing an array keeps the join below correct.
    $currentUserPath = @(
        [Environment]::GetEnvironmentVariable("Path", "User") -split ';' |
            Where-Object { $_ -ne '' }
    )

    # Check if already present (case-insensitive comparison on Windows).
    # NOTE: user PATH often contains directories that no longer exist.
    # Resolve-Path returns $null for those, and under StrictMode reading
    # .ProviderPath on $null throws PropertyNotFoundStrict, so guard both sides.
    $binKey = $null
    $resolvedBin = Resolve-Path -LiteralPath $binDir -ErrorAction SilentlyContinue
    if ($resolvedBin) { $binKey = $resolvedBin.ProviderPath.TrimEnd('\') }

    $alreadyPresent = $false
    if ($binKey) {
        foreach ($entry in $currentUserPath) {
            $resolvedEntry = Resolve-Path -LiteralPath $entry -ErrorAction SilentlyContinue
            if ($resolvedEntry -and $resolvedEntry.ProviderPath.TrimEnd('\') -eq $binKey) {
                $alreadyPresent = $true
                break
            }
        }
    }

    if ($alreadyPresent) {
        Write-Info "$binDir is already in your user PATH — skipping."
        return
    }

    # Also check bare string match (for non-resolvable paths)
    if ($currentUserPath -contains $binDir) {
        Write-Info "$binDir is already in your user PATH — skipping."
        return
    }

    # Append to user PATH
    $newPath = ($currentUserPath + $binDir) -join ';'
    [Environment]::SetEnvironmentVariable("Path", $newPath, "User")

    Write-Info "Added to user PATH: $binDir"
    Write-Warn "You may need to restart your terminal for PATH changes to take effect."
}

# ── Official repo pre-registration ─────────────────────────────────────────────

function Register-OfficialRepo {
    $ezmkBin = Get-BinPath

    if (Test-DryRun) {
        Write-Info "Registering official package repository ($Script:OfficialRepoName)..."
        Write-Host "       [DRY RUN] Would try repo add in order: $Script:OfficialRepoMirror, $Script:OfficialRepo" -ForegroundColor DarkGray
        Write-Host "       [DRY RUN] Would run: $ezmkBin repo add -u <source> --name $Script:OfficialRepoName" -ForegroundColor DarkGray
        Write-Host "       [DRY RUN] Would run: $ezmkBin repo update -u $Script:OfficialRepoName" -ForegroundColor DarkGray
        return
    }

    if (-not (Test-Path $ezmkBin)) {
        Write-Warn "ezmk.exe not found at $ezmkBin — skipping repo registration."
        return
    }

    Write-Info "Registering official package repository ($Script:OfficialRepoName)..."

    # repo add -u (user scope); mirror first. "already registered" is success.
    $registered = $false
    foreach ($repoUrl in @($Script:OfficialRepoMirror, $Script:OfficialRepo) | Where-Object { $_ }) {
        $add = Invoke-Native -Exe $ezmkBin -NativeArgs @("repo", "add", "-u", $repoUrl, "--name", $Script:OfficialRepoName)
        if ($add.ExitCode -eq 0) {
            Write-Info "Registered official repo ($Script:OfficialRepoName) from $repoUrl"
            $registered = $true
            break
        }
        if ($add.Output -match "already registered") {
            Write-Info "Official repo ($Script:OfficialRepoName) already registered — keeping it."
            $registered = $true
            break
        }
        Write-Warn "Could not register from $repoUrl, trying next source."
    }
    if (-not $registered) {
        Write-Warn "Could not register official repo (it may already exist or network is unavailable)."
        Write-Warn "Run 'ezmk repo add -u $Script:OfficialRepo --name $Script:OfficialRepoName' manually later."
        return
    }

    # repo update -u (fetch index)
    $update = Invoke-Native -Exe $ezmkBin -NativeArgs @("repo", "update", "-u", $Script:OfficialRepoName)
    if ($update.ExitCode -eq 0) {
        Write-Info "Updated official repo index"
    } else {
        Write-Warn "Could not update official repo (no network?); run 'ezmk repo update -u $Script:OfficialRepoName' later."
    }
}

# ── Pre-install official utils package (1.1.0-dev.5) ─────────────────────────────

function Preinstall-OfficialUtils {
    $ezmkBin = Get-BinPath

    $pkgName = "ezmk-official-utils"

    if (Test-DryRun) {
        Write-Info "Pre-installing official utils package ($pkgName)..."
        Write-Host "       [DRY RUN] Would run: $ezmkBin pkg install -g $pkgName -y" -ForegroundColor DarkGray
        return
    }

    if (-not (Test-Path $ezmkBin)) {
        Write-Warn "ezmk.exe not found at $ezmkBin — skipping utils pre-install."
        return
    }

    Write-Info "Pre-installing official utils package ($pkgName)..."

    $install = Invoke-Native -Exe $ezmkBin -NativeArgs @("pkg", "install", "-g", $pkgName, "-y")
    if ($install.ExitCode -eq 0) {
        Write-Info "Pre-installed official utils package: $pkgName (cc, link, gen-build-package)"
    } elseif ($install.Output -match "not found") {
        # Deprecated package: cc/link became built-in CLI in 1.2.0, so the
        # package may be absent from the official repo. Not a network fault.
        Write-Info "Optional utils package $pkgName is not published in the registered repos — skipped."
    } else {
        Write-Warn "Could not pre-install $pkgName (no network?)."
        Write-Warn "Run 'ezmk pkg install -g $pkgName -y' manually later."
    }
}

# ── Verification ───────────────────────────────────────────────────────────────

function Confirm-Installation {
    $ezmkBin = Get-BinPath

    if (Test-DryRun) {
        Write-Info ""
        Write-Host "       [DRY RUN] Would run: $ezmkBin version" -ForegroundColor DarkGray
        return
    }

    if (-not (Test-Path $ezmkBin)) {
        Write-Warn "Cannot verify — ezmk.exe not found at $ezmkBin"
        return
    }

    Write-Info ""
    Write-Info "Verifying installation..."
    Write-Host "────────────────────────────────────────────────────────────"

    $verify = Invoke-Native -Exe $ezmkBin -NativeArgs @("version")
    if ($verify.ExitCode -eq 0) {
        Write-Host $verify.Output
    } else {
        Write-Warn "ezmk --version returned non-zero exit code. Installation may be incomplete."
    }

    Write-Host ""
    Write-Info "Done. EazyMake is installed at: $ezmkBin"
}

# ── PATH reminder ──────────────────────────────────────────────────────────────

function Show-PathReminder {
    if ($NoPath.IsPresent) { return }

    $binDir = Get-BinDir
    $currentPath = @([Environment]::GetEnvironmentVariable("Path", "User") -split ';' | Where-Object { $_ -ne '' })
    $inPath = ($currentPath -contains $binDir)

    if (-not $inPath -and -not (Test-DryRun)) {
        Write-Host ""
        Write-Warn "$binDir is not in your PATH. Add it manually:"
        Write-Host "  setx PATH `"%PATH%;$binDir`""
        Write-Host "  (restart your terminal afterward)"
    }
}

# ── Cleanup ────────────────────────────────────────────────────────────────────

function Remove-TempFiles {
    param([string]$TempDir)
    if ($TempDir -and (Test-Path $TempDir)) {
        Remove-Item $TempDir -Recurse -Force -ErrorAction SilentlyContinue
    }
}

# ═══════════════════════════════════════════════════════════════════════════════
# Main
# ═══════════════════════════════════════════════════════════════════════════════

function Main {
    Write-Host ""
    Write-Host "  ______                __  ___            " -ForegroundColor Cyan
    Write-Host " /_  __/__ ___ _  __ _/  |/  /___ _____   " -ForegroundColor Cyan
    Write-Host "  / / /_  __  / |/_/ / /|_/ / _  / __ \  " -ForegroundColor Cyan
    Write-Host " /_/ /_/ /_/ /_>  </ /_/ /_/  \_,_/_/ /_/  " -ForegroundColor Cyan
    Write-Host "                                          " -ForegroundColor Cyan
    Write-Host "  EazyMake Windows Installer" -ForegroundColor White
    Write-Host ""

    if (Test-DryRun) {
        Write-Warn "DRY RUN MODE — no changes will be made."
        Write-Host ""
    }

    # 1. Pre-flight checks
    Test-Prerequisites

    # 2. Resolve version
    $resolvedVersion = Resolve-Version -RequestedVersion $Version

    # 3. Prepare temp directory
    # Compute the display path in both modes; create the directory only for a real
    # install so -DryRun stays side-effect free (Remove-TempFiles guards on existence).
    $tempDir = Join-Path ([System.IO.Path]::GetTempPath()) "ezmk-install.$pid"
    if (-not (Test-DryRun)) {
        New-Item -ItemType Directory -Path $tempDir -Force | Out-Null
    }

    try {
        # 4. Download (ezmk.exe + ezmk-lua.exe)
        $downloadResult = Invoke-Download -VersionTag $resolvedVersion -DestDir $tempDir

        # 5. SHA-256 verification
        Test-Checksum -BinaryPath $downloadResult.Ezmk.Binary -ChecksumPath $downloadResult.Ezmk.Checksum
        Test-Checksum -BinaryPath $downloadResult.EzmkLua.Binary -ChecksumPath $downloadResult.EzmkLua.Checksum

        # 6. Install
        Install-Ezmk -SourceBinary $downloadResult.Ezmk.Binary
        Install-EzmkLua -SourceBinary $downloadResult.EzmkLua.Binary

        # 7. PATH configuration
        Update-Path

        # 8. Official repo pre-registration
        Register-OfficialRepo

        # 9. Pre-install official utils package (1.1.0-dev.5: cc + link + gen-build-package)
        Preinstall-OfficialUtils

        # 11. Verification
        Confirm-Installation

        # 12. PATH reminder
        Show-PathReminder

    } finally {
        # Cleanup temp files
        Remove-TempFiles $tempDir
    }

    Write-Host ""
}

# ── Entry point ────────────────────────────────────────────────────────────────
Main
