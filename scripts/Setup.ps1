[CmdletBinding()]
param(
    [string]$SteamPath,
    [string]$FmodRoot,
    [switch]$InstallTools,
    [switch]$Offline,
    [switch]$Fallback,
    [switch]$Launch
)
$ErrorActionPreference = 'Stop'
. "$PSScriptRoot\windows\Common.ps1"
if ($InstallTools -and $Offline) { throw 'Tool installation requires online setup.' }
if ($BaronyRoot -notlike '*\Barony') { throw 'Use sibling folders named Barony and Barony-Content. See SETUP.md.' }
$runtime = if ($Fallback) { "$BaronyDev\runtime" } else { "$BaronyDev\runtime-fmod" }
Assert-BaronyStopped $runtime
& "$PSScriptRoot\Test-Content.ps1"

# Never change an existing IDE installation. Modify missing workloads in VS Installer.
if ($InstallTools) {
    $locator = Join-Path ([Environment]::GetFolderPath('ProgramFilesX86')) 'Microsoft Visual Studio\Installer\vswhere.exe'
    if (!(Test-Path -LiteralPath $locator) -or !(& $locator -products '*' -version '[18.0,19.0)' -property installationPath)) {
        if (!(Get-Command winget.exe -ErrorAction SilentlyContinue)) { throw 'Install Visual Studio 2026 manually. See SETUP.md.' }
        & winget.exe install --id Microsoft.VisualStudio.Community --exact --source winget --override '--wait --passive --norestart --add Microsoft.VisualStudio.Workload.NativeDesktop --includeRecommended'
        if ($LASTEXITCODE) { throw 'Check the Visual Studio installation, reboot if requested, then retry setup.' }
    }
}
$tools = Get-BaronyTools
$game = Find-BaronyGame $SteamPath
Write-Host "Using MSVC $($tools.Toolset) at $($tools.VS)"
Write-Host "Reading purchased assets from $game"
if (!$Fallback) {
    $sdk = Find-BaronyFmod $tools $FmodRoot
    $FmodRoot = $sdk.Root
}
& "$PSScriptRoot\windows\Install-Dependencies.ps1" -SteamPath $game -Offline:$Offline
& "$PSScriptRoot\Build.ps1" -FmodRoot $FmodRoot -Fallback:$Fallback
& "$PSScriptRoot\Sync.ps1" -SteamPath $game -MissingOnly -Fallback:$Fallback
$profileArgs = @{}
if ($Fallback) { $profileArgs.Fallback = $true }
& "$PSScriptRoot\Launch-Content.ps1" @profileArgs -PrepareOnly

# Only explicit overrides are saved. Automatic discovery can follow relocated installs.
if ($SteamPath -or (!$Fallback -and $PSBoundParameters.ContainsKey('FmodRoot'))) {
    $paths = [ordered]@{ SteamPath=(Get-BaronyLocalPath SteamPath); FmodRoot=(Get-BaronyLocalPath FmodRoot) }
    if ($SteamPath) { $paths.SteamPath = $game }
    if (!$Fallback -and $PSBoundParameters.ContainsKey('FmodRoot')) { $paths.FmodRoot = $FmodRoot }
    if ((Test-Path -LiteralPath $BaronySettings) -and
        ((Get-Item -LiteralPath $BaronySettings -Force).Attributes -band [IO.FileAttributes]::ReparsePoint)) {
        throw "Refusing to overwrite a link: $BaronySettings"
    }
    $paths | ConvertTo-Json | Set-Content -LiteralPath $BaronySettings -Encoding UTF8
}
foreach ($name in 'Build.ps1','Launch.ps1','Sync.ps1') {
    $source = "$PSScriptRoot\windows\entrypoints\$name"
    $dest = "$BaronyDev\$name"
    if (!(Test-Path -LiteralPath $dest)) {
        Copy-Item -LiteralPath $source -Destination $dest
    } elseif ((Get-FileHash -LiteralPath $dest).Hash -ne (Get-FileHash -LiteralPath $source).Hash) {
        Write-Warning "Preserved existing $dest. Compare it with $source before using the shortcut."
    }
}
Write-Host "Ready in $runtime. See SETUP.md for launch and verification."
if ($Launch) { & "$PSScriptRoot\Launch-Content.ps1" @profileArgs }
