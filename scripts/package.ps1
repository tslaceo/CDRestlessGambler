# Builds the release archive out\RestlessGambler-<version>.zip, to be extracted into the game folder.
# The version comes from mod\src\version.h (the line #define RG_VERSION "x.y.z"); CHANGELOG.md must have a "## x.y.z"
# section for it. The archive holds exactly three files:
#   bin64/winmm.dll                      Ultimate ASI Loader 10.1.4 for x64 (its dinput8.dll under another name)
#   bin64/RestlessGambler.asi            the mod, built here by build.sh
#   bin64/RestlessGambler-licenses.txt   LICENSE and everything in licenses\
# Nothing else may go in: a .json or an .exe makes the Crimson Desert extension for Vortex put the files elsewhere.
# Needs Git for Windows (its sh runs build.sh) and the folder of tools, the same one build.sh uses: RG_TOOLS as a full
# Windows path, or .tools next to this repository's folder. The loader is <tools>\asi-loader-10.1.4\dinput8.dll.
# Usage: powershell -NoProfile -ExecutionPolicy Bypass -File scripts\package.ps1
$ErrorActionPreference = "Stop"
$repoRoot = Split-Path $PSScriptRoot -Parent
$tools = if ($env:RG_TOOLS) { $env:RG_TOOLS } else { Join-Path $repoRoot "..\.tools" }
if (-not (Test-Path -LiteralPath $tools -PathType Container)) { throw "No folder of tools: $tools (set RG_TOOLS to its full path)" }
$tools = (Resolve-Path -LiteralPath $tools).ProviderPath

function Read-Text($path) { [System.IO.File]::ReadAllText($path).Replace("`r`n", "`n") }   # drops a BOM

# Version and changelog.
$found = [regex]::Match((Read-Text (Join-Path $repoRoot "mod\src\version.h")), '(?m)^#define RG_VERSION "(\d+\.\d+\.\d+)"\s*$')
if (-not $found.Success) { throw "version.h has no line: #define RG_VERSION ""x.y.z""" }
$version = $found.Groups[1].Value

# An archive from an earlier run goes first: a run that fails leaves none behind.
$outDir = Join-Path $repoRoot "out"
$zip = Join-Path $outDir "RestlessGambler-$version.zip"
if (Test-Path -LiteralPath $zip) { Remove-Item -LiteralPath $zip -Force -Confirm:$false }

if ((Read-Text (Join-Path $repoRoot "CHANGELOG.md")) -notmatch ('(?m)^## ' + [regex]::Escape($version) + '\s*$')) {
    throw "CHANGELOG.md has no section '## $version'"
}

# The loader: exactly the file that was checked, dinput8.dll of Ultimate ASI Loader 10.1.4 for x64. The licenses below
# belong to this build: with another one, find out anew what is inside.
$sha = [System.Security.Cryptography.SHA256]::Create()
function Get-Hash($stream) {
    try { [BitConverter]::ToString($sha.ComputeHash($stream)).Replace("-", "").ToLowerInvariant() } finally { $stream.Dispose() }
}
$loader = Join-Path $tools "asi-loader-10.1.4\dinput8.dll"
if (-not (Test-Path -LiteralPath $loader -PathType Leaf)) { throw "Missing $loader" }
$hash = Get-Hash ([System.IO.File]::OpenRead($loader))
if ($hash -ne "c4248c3cf49f2647d15a32d546cd30bfb5f572e5c95c80e62b0389baf8920d68") { throw "Not the loader this script knows: $loader, SHA-256 $hash" }

# The licenses. A file this script does not know means a new third party: it needs a heading here.
$parts = [ordered]@{
    "LICENSE"                        = "Restless Gambler (RestlessGambler.asi)"
    "licenses\MinHook.txt"           = "MinHook (part of RestlessGambler.asi and of winmm.dll)"
    "licenses\MinGW-w64-runtime.txt" = "MinGW-w64 runtime (part of RestlessGambler.asi)"
    "licenses\UltimateASILoader.txt" = "Ultimate ASI Loader (winmm.dll)"
    "licenses\Hooking.Patterns.txt"  = "Hooking.Patterns (part of winmm.dll)"
    "licenses\miniz.txt"             = "miniz (part of winmm.dll)"
    "licenses\Zydis.txt"             = "Zydis (part of winmm.dll)"
    "licenses\Zycore.txt"            = "Zycore (part of winmm.dll)"
}
$wantLicenses = @($parts.Keys | Where-Object { $_ -like "licenses\*" })
$haveLicenses = @(Get-ChildItem -LiteralPath (Join-Path $repoRoot "licenses") -Recurse -Force -File |
    ForEach-Object { $_.FullName.Substring($repoRoot.Length + 1) })
if (Compare-Object $wantLicenses $haveLicenses) {
    throw "licenses\ must hold exactly $($wantLicenses -join ', '), has: $($haveLicenses -join ', ')"
}
$line = "=" * 80
$licenses = @(foreach ($part in $parts.GetEnumerator()) {
    "$line`n$($part.Value)`n$line`n`n$((Read-Text (Join-Path $repoRoot $part.Key)).Trim())`n"
}) -join "`n"

# Git's own sh: the bash that Windows finds first can be the one of WSL.
$gitRoots = @(
    foreach ($key in "HKLM:\SOFTWARE\GitForWindows", "HKCU:\SOFTWARE\GitForWindows") {
        if (Test-Path $key) { (Get-ItemProperty $key).InstallPath }
    }
    foreach ($git in @(Get-Command git.exe -All -CommandType Application -ErrorAction SilentlyContinue)) {
        Split-Path (Split-Path $git.Source -Parent) -Parent
    }
)
$sh = $gitRoots | Where-Object { $_ } | ForEach-Object { Join-Path $_ "bin\sh.exe" } |
    Where-Object { Test-Path -LiteralPath $_ -PathType Leaf } | Select-Object -First 1
if (-not $sh) { throw "Git for Windows not found: its sh runs scripts\build.sh" }

# Build. The old file goes first, so that a build that made nothing cannot pass.
$asi = Join-Path $outDir "RestlessGambler.asi"
if (Test-Path -LiteralPath $asi) { Remove-Item -LiteralPath $asi -Force -Confirm:$false }
$env:RG_TOOLS = $tools.Replace('\', '/')
& $sh (Join-Path $PSScriptRoot "build.sh").Replace('\', '/') mod
if ($LASTEXITCODE -ne 0) { throw "build.sh failed with code $LASTEXITCODE" }
if (-not (Test-Path -LiteralPath $asi -PathType Leaf)) { throw "build.sh made no $asi" }

# The release must not tell where or by whom it was built: no name of the user, and none of the folders that hold the
# repository and the tools. A path of this machine has one of these names in it. A common word as a name can give a
# false alarm.
$ownNames = @($env:USERNAME, (Split-Path $env:USERPROFILE -Leaf)) +
    @($repoRoot, $tools | ForEach-Object { Split-Path (Split-Path $_ -Parent) -Leaf })
$latin1 = [System.Text.Encoding]::GetEncoding(28591)
$content = $latin1.GetString([System.IO.File]::ReadAllBytes($asi)).Replace("`0", "")   # without zeros UTF-16 reads like ASCII
foreach ($name in $ownNames | Where-Object { $_ } | Select-Object -Unique) {
    if ($content.IndexOf($name, [StringComparison]::OrdinalIgnoreCase) -ge 0) { throw "RestlessGambler.asi holds a name from this machine: $name" }
}

# The loader needs no exports from the mod: any name here is an internal one that rules.mk failed to hide.
$exports = & (Join-Path $tools "llvm-mingw-20261215-ucrt-x86_64\bin\llvm-readobj.exe") --coff-exports $asi | Select-String '^\s*Name: '
if ($LASTEXITCODE -ne 0 -or $exports) { throw "RestlessGambler.asi must export nothing (code $LASTEXITCODE): $($exports | Select-Object -First 3) ..." }

# Pack. Entry names have forward slashes; Compress-Archive in Windows PowerShell writes backslashes.
$licensesFile = Join-Path $outDir "RestlessGambler-licenses.txt"
[System.IO.File]::WriteAllText($licensesFile, $licenses.Replace("`n", "`r`n"))
$items = [ordered]@{
    "bin64/winmm.dll"                    = $loader
    "bin64/RestlessGambler.asi"          = $asi
    "bin64/RestlessGambler-licenses.txt" = $licensesFile
}
Add-Type -AssemblyName System.IO.Compression, System.IO.Compression.FileSystem
$done = $false
try {
    $archive = [System.IO.Compression.ZipFile]::Open($zip, [System.IO.Compression.ZipArchiveMode]::Create)
    try {
        foreach ($item in $items.GetEnumerator()) {
            [void][System.IO.Compression.ZipFileExtensions]::CreateEntryFromFile(
                $archive, $item.Value, $item.Key, [System.IO.Compression.CompressionLevel]::Optimal)
        }
    } finally {
        $archive.Dispose()
    }

    # Read the archive back: exactly these entries, each with the bytes of its file.
    $check = [System.IO.Compression.ZipFile]::OpenRead($zip)
    try {
        $check.Entries | ForEach-Object { "{0,9}  {1}" -f $_.Length, $_.FullName }
        $names = @($check.Entries | ForEach-Object { $_.FullName })
        if (Compare-Object @($items.Keys) $names -CaseSensitive) { throw "The archive must hold exactly $(@($items.Keys) -join ', '), has: $($names -join ', ')" }
        foreach ($entry in $check.Entries) {
            $source = $items[$entry.FullName]
            if ((Get-Hash $entry.Open()) -ne (Get-Hash ([System.IO.File]::OpenRead($source)))) { throw "$($entry.FullName) in the archive differs from $source" }
        }
    } finally {
        $check.Dispose()
    }
    $done = $true
} finally {
    if (-not $done -and (Test-Path -LiteralPath $zip)) { Remove-Item -LiteralPath $zip -Force -Confirm:$false }
}
Write-Output "Packaged $zip ($($names.Count) files)"
