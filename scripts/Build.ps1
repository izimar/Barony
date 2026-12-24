[CmdletBinding()]
param([string]$FmodRoot, [switch]$Fallback, [ValidateNotNullOrEmpty()][string]$SteamworksSdk)
$ErrorActionPreference = 'Stop'
. "$PSScriptRoot\windows\Common.ps1"
if ($SteamworksSdk) {
    if ($Fallback) { throw 'Steamworks requires the FMOD profile in this script.' }
    $sdk = (Resolve-Path -LiteralPath $SteamworksSdk).Path
    $steamBin = "$sdk\redistributable_bin\win64"
    foreach ($file in @("$sdk\public\steam\steam_api.h", "$steamBin\steam_api64.lib", "$steamBin\steam_api64.dll")) {
        if (!(Test-Path -LiteralPath $file -PathType Leaf)) { throw "Missing Steamworks SDK file: $file" }
    }
}
$tools = Get-BaronyTools
$profile = if ($SteamworksSdk) { 'build-steam' } elseif ($Fallback) { 'build' } else { 'build-fmod' }
$build = "$BaronyDev\$profile"
$deps = "$BaronyDev\deps"
Assert-BaronyDirectory $BaronyDev
Assert-BaronyDirectory $build
if (!(Test-Path -LiteralPath "$deps\lib\physfs.lib")) { throw 'Run scripts\Setup.ps1 to prepare dependencies first.' }
$options = @(
    "-DCMAKE_GENERATOR_INSTANCE:PATH=$($tools.VS)"
    '-DCMAKE_POLICY_VERSION_MINIMUM=3.5'
    "-DCMAKE_PROJECT_barony_INCLUDE:FILEPATH=$PSScriptRoot\windows\windows.cmake"
    "-DCMAKE_PREFIX_PATH:PATH=$deps"
    "-DPNG_LIBRARY:FILEPATH=$deps\lib\libpng16.lib"
    '-DCMAKE_CXX_FLAGS:STRING=/EHsc'
    '-DCMAKE_EXE_LINKER_FLAGS:STRING='
    '-DOPENAL_ENABLED=OFF'
)
if ($Fallback) {
    $options += '-DFMOD_ENABLED=OFF'
} else {
    $fmod = Find-BaronyFmod $tools $FmodRoot
    $options += @('-DFMOD_ENABLED=ON',"-DFMOD_INCLUDE_DIR:PATH=$($fmod.Include)","-DFMOD_LIBRARY:FILEPATH=$($fmod.Lib)")
    Write-Host "Verified FMOD 2.02.14 x64 at $($fmod.Root)"
}

# CMakeLists reads environment values before its cache. Restore the caller's profile.
$profileEnv = @{
    BARONY_WIN32_LIBRARIES=$deps.Replace('\','/'); EDITOR_ENABLED='0'; GAME_ENABLED='1'
    STEAMWORKS_ENABLED='0'; EOS_ENABLED='0'; PLAYFAB_ENABLED='0'
    THEORAPLAYER_ENABLED='0'; CURL_ENABLED='0'; OPUS_ENABLED='0'
}
$old = @{}
if ($SteamworksSdk) {
    Assert-BaronyX64 $tools "$steamBin\steam_api64.dll"
    $profileEnv.STEAMWORKS_ENABLED = '1'
    $options += @('-DSTEAMWORKS:BOOL=ON', "-DSTEAMWORKS_INCLUDE_DIR:PATH=$sdk\public", "-DSTEAMWORKS_LIBRARY:FILEPATH=$steamBin\steam_api64.lib")
}
try {
    foreach ($key in $profileEnv.Keys) {
        $old[$key] = [Environment]::GetEnvironmentVariable($key)
        [Environment]::SetEnvironmentVariable($key,$profileEnv[$key])
    }
    & $tools.CMake -S $BaronyRoot -B $build -G 'Visual Studio 18 2026' -A x64 @options
    if ($LASTEXITCODE) { throw 'CMake configure failed.' }
    & $tools.CMake --build $build --config Release --target barony | Tee-Object -FilePath "$BaronyDev\$profile.log"
    if ($LASTEXITCODE) { throw "Build failed. See $BaronyDev\$profile.log" }
    $exe = "$build\Release\barony.exe"
    Assert-BaronyX64 $tools $exe
    $imports = & $tools.Dump /dependents $exe
    if ($LASTEXITCODE -or ([bool]($imports -match '^\s*fmod\.dll\s*$') -eq [bool]$Fallback)) {
        throw 'Executable dependencies do not match the requested audio profile.'
    }
    if (!$Fallback) { Copy-Item -LiteralPath $fmod.Dll -Destination "$build\Release\fmod.dll" -Force }
    if ($SteamworksSdk) {
        if (!($imports -match '^\s*steam_api64\.dll\s*$')) { throw 'Missing Steamworks import in barony.exe.' }
        Copy-Item -LiteralPath "$steamBin\steam_api64.dll" -Destination "$build\Release\steam_api64.dll" -Force
    }
} finally {
    foreach ($key in $old.Keys) { [Environment]::SetEnvironmentVariable($key,$old[$key]) }
}
