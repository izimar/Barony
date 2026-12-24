# Dot-sourced by the repository's Windows tools. All user state belongs in BaronyDev.
$BaronyRoot = (Get-Item -LiteralPath "$PSScriptRoot\..\..").FullName
$BaronyDev = Join-Path (Split-Path $BaronyRoot) 'BaronyDev'
$BaronySettings = "$BaronyDev\setup.local.json"

function Get-BaronyLocalPath([string]$Key) {
    if (Test-Path -LiteralPath $BaronySettings) {
        $settings = Get-Content -LiteralPath $BaronySettings -Raw -Encoding UTF8 | ConvertFrom-Json
        return $settings.$Key
    }
}

function Assert-BaronyDirectory([string]$Path) {
    if (Test-Path -LiteralPath $Path) {
        $item = Get-Item -LiteralPath $Path -Force
        if (!$item.PSIsContainer -or ($item.Attributes -band [IO.FileAttributes]::ReparsePoint)) {
            throw "Expected a local directory, not a link: $Path"
        }
    }
}

function Assert-BaronyStopped([string]$Runtime) {
    Assert-BaronyDirectory $BaronyDev
    Assert-BaronyDirectory $Runtime
    if (Get-Process -Name barony -ErrorAction SilentlyContinue | Where-Object { !$_.Path -or $_.Path -eq "$Runtime\barony.exe" }) {
        throw "Close the development game in $Runtime first."
    }
}

function Get-BaronyTools {
    if (![Environment]::Is64BitProcess) { throw 'Run 64-bit Windows PowerShell.' }
    foreach ($cmd in 'git.exe','curl.exe','tar.exe','robocopy.exe') {
        if (!(Get-Command $cmd -ErrorAction SilentlyContinue)) { throw "Missing $cmd. See SETUP.md." }
    }
    $locator = Join-Path ([Environment]::GetFolderPath('ProgramFilesX86')) 'Microsoft Visual Studio\Installer\vswhere.exe'
    if (Test-Path -LiteralPath $locator) {
        $vs = & $locator -latest -products '*' -version '[18.0,19.0)' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 Microsoft.VisualStudio.Component.VC.CMake.Project -property installationPath
    }
    if (!$vs) { throw 'Install Visual Studio 2026 with Desktop development with C++ and CMake tools. See SETUP.md or use Setup.ps1 -InstallTools.' }
    $cmake = "$vs\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
    $toolset = (Get-Content -LiteralPath "$vs\VC\Auxiliary\Build\Microsoft.VCToolsVersion.default.txt" -Raw).Trim()
    $bin = "$vs\VC\Tools\MSVC\$toolset\bin\Hostx64\x64"
    foreach ($path in $cmake,"$vs\MSBuild\Current\Bin\MSBuild.exe","$bin\cl.exe","$bin\lib.exe","$bin\dumpbin.exe") {
        if (!(Test-Path -LiteralPath $path -PathType Leaf)) { throw "Incomplete Visual Studio installation: $path" }
    }
    $kits = Get-ItemPropertyValue 'HKLM:\SOFTWARE\WOW6432Node\Microsoft\Windows Kits\Installed Roots' KitsRoot10 -ErrorAction SilentlyContinue
    if (!$kits -or !(Get-Item -Path "$kits\Lib\*\um\x64\OpenGL32.lib" -ErrorAction SilentlyContinue)) {
        throw 'Install a Windows 10 or 11 SDK with Visual Studio Installer.'
    }
    if (!(& $cmake --help | Select-String -SimpleMatch 'Visual Studio 18 2026')) { throw 'Update the Visual Studio CMake component to support Visual Studio 18 2026.' }
    [pscustomobject]@{ VS=$vs; CMake=$cmake; Dump="$bin\dumpbin.exe"; Lib="$bin\lib.exe"; Toolset=$toolset }
}

function Assert-BaronyX64($Tools, [string]$File) {
    $headers = & $Tools.Dump /headers $File
    if ($LASTEXITCODE -or !($headers -match '\b8664\b.*\(x64\)')) { throw "Expected x64 binary: $File" }
}

function Find-BaronyFmod($Tools, [string]$FmodRoot) {
    if (!$FmodRoot) { $FmodRoot = $env:FMOD_DIR }
    if (!$FmodRoot) { $FmodRoot = Get-BaronyLocalPath FmodRoot }
    if (!$FmodRoot) {
        foreach ($base in [Environment]::GetFolderPath('ProgramFilesX86'),$env:ProgramFiles) {
            $candidate = "$base\FMOD SoundSystem\FMOD Studio API Windows"
            if (Test-Path -LiteralPath "$candidate\api\core\inc\fmod.hpp") { $FmodRoot = $candidate; break }
        }
    }
    if (!$FmodRoot) { throw 'Install FMOD Studio API Windows 2.02.14, specify -FmodRoot or build the silent profile with -Fallback.' }
    $root = (Get-Item -LiteralPath $FmodRoot).FullName
    $core = "$root\api\core"
    $lib = "$core\lib\x64\fmod_vc.lib"
    $dll = "$core\lib\x64\fmod.dll"
    foreach ($name in 'fmod.hpp','fmod.h','fmod_common.h','fmod_errors.h','fmod_dsp.h','fmod_dsp_effects.h') {
        if (!(Test-Path -LiteralPath "$core\inc\$name" -PathType Leaf)) { throw "Missing FMOD header $name under $root\api\core\inc" }
    }
    if (!(Select-String -Quiet -LiteralPath "$core\inc\fmod_common.h" -Pattern '^\s*#define\s+FMOD_VERSION\s+0x00020214\b') -or
        (Get-Item -LiteralPath $dll).VersionInfo.FileVersion -notmatch '^2\.0?2\.14\b') { throw "Expected FMOD Core 2.02.14 at $core" }
    Assert-BaronyX64 $Tools $lib
    Assert-BaronyX64 $Tools $dll
    [pscustomobject]@{Root=$root; Include="$core\inc"; Lib=$lib; Dll=$dll}
}

function Get-BaronyLibraries([string]$SteamRoot) {
    $SteamRoot
    $vdf = Join-Path $SteamRoot 'steamapps\libraryfolders.vdf'
    if (Test-Path -LiteralPath $vdf) {
        foreach ($line in Get-Content -LiteralPath $vdf -Encoding UTF8) {
            if ($line -match '^\s*"path"\s+"([^"]+)"') { $Matches[1].Replace('\\','\') }
        }
    }
}

function Find-BaronyGame([string]$SteamPath) {
    if (!$SteamPath) { $SteamPath = $env:BARONY_STEAM_PATH }
    if (!$SteamPath) { $SteamPath = Get-BaronyLocalPath SteamPath }
    if ($SteamPath) {
        $candidates = @($SteamPath)
    } else {
        $roots = @(
            Get-ItemPropertyValue 'HKCU:\Software\Valve\Steam' SteamPath -ErrorAction SilentlyContinue
            Get-ItemPropertyValue 'HKLM:\SOFTWARE\WOW6432Node\Valve\Steam' InstallPath -ErrorAction SilentlyContinue
            Join-Path ([Environment]::GetFolderPath('ProgramFilesX86')) Steam
        )
        $candidates = foreach ($root in ($roots | Select-Object -Unique)) {
            if (!$root -or !(Test-Path -LiteralPath $root -PathType Container)) { continue }
            foreach ($library in Get-BaronyLibraries $root) {
                if (!(Test-Path -LiteralPath $library -PathType Container)) { continue }
                $apps = Join-Path $library 'steamapps'
                $acf = "$apps\appmanifest_371970.acf"
                if (!(Test-Path -LiteralPath $acf)) { continue }
                $info = Get-Content -LiteralPath $acf -Raw -Encoding UTF8
                if ($info -match '"installdir"\s+"([^"\\/]+)"') { "$apps\common\$($Matches[1])" }
            }
        }
    }
    foreach ($path in $candidates) {
        if (!(Test-Path -LiteralPath "$path\barony.exe" -PathType Leaf)) { continue }
        $game = (Get-Item -LiteralPath $path).FullName.TrimEnd('\')
        if ($game -eq $BaronyDev -or $game.StartsWith("$BaronyDev\",[StringComparison]::OrdinalIgnoreCase) -or
            $BaronyDev.StartsWith("$game\",[StringComparison]::OrdinalIgnoreCase)) { throw 'Keep the purchased game separate from BaronyDev.' }
        foreach ($file in 'maps\start.lmp','items\items.json','physfs.dll','zlib.dll','zlib1.dll','libpng16.dll','glew32.dll') {
            if (!(Test-Path -LiteralPath "$game\$file" -PathType Leaf)) { throw "Missing $game\$file. Verify Barony in Steam." }
        }
        return $game
    }
    throw 'Steam app 371970 was not found. Pass -SteamPath with the full purchased Barony folder containing barony.exe.'
}
