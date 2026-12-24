[CmdletBinding(DefaultParameterSetName='Audio')]
param(
    [Parameter(ParameterSetName='Audio')][switch]$Build,
    [Parameter(ParameterSetName='Audio')][switch]$Vanilla,
    [Parameter(ParameterSetName='Silent',Mandatory=$true)][switch]$Fallback,
    [switch]$PrepareOnly
)
$ErrorActionPreference = 'Stop'
. "$PSScriptRoot\windows\Common.ps1"
$dev = $BaronyDev
$runtime = if ($Fallback) { "$dev\runtime" } else { "$dev\runtime-fmod" }
$exe = "$runtime\barony.exe"
Assert-BaronyStopped $runtime
foreach ($path in $exe,"$runtime\fmod.dll") {
    if ((Test-Path -LiteralPath $path) -and ((Get-Item -LiteralPath $path -Force).Attributes -band [IO.FileAttributes]::ReparsePoint)) {
        throw "Refusing to overwrite a link: $path"
    }
}
if (!$Fallback) {
    if ($Build) { & "$PSScriptRoot\Build.ps1" }
    $release = "$dev\build-fmod\Release"
    foreach ($file in 'barony.exe','fmod.dll') {
        if (!(Test-Path -LiteralPath "$release\$file")) { throw "Missing $file. Run scripts\Setup.ps1 first." }
    }
    if (!(Test-Path "$runtime\SDL2_ttf.dll") -or !(Test-Path "$runtime\sound")) {
        & "$PSScriptRoot\Sync.ps1" -MissingOnly
    }
    Copy-Item -LiteralPath "$release\fmod.dll","$release\barony.exe" -Destination $runtime -Force
    & "$PSScriptRoot\Deploy-Content.ps1" -Remove:$Vanilla
} elseif ($PrepareOnly) {
    Copy-Item -LiteralPath "$dev\build\Release\barony.exe" -Destination $runtime -Force
}
if (!(Test-Path -LiteralPath $exe -PathType Leaf)) { throw 'Missing executable. Run Setup.ps1 with the requested profile.' }
if ($PrepareOnly) { return }
$log = "$runtime\log.txt"
if (Test-Path -LiteralPath $log) {
    Move-Item -LiteralPath $log -Destination "$runtime\log.previous.txt" -Force
}
$process = Start-Process -FilePath $exe -WorkingDirectory $runtime -PassThru
$timer = [Diagnostics.Stopwatch]::StartNew()
while ($timer.Elapsed.TotalSeconds -lt 90) {
    if ($process.WaitForExit(500)) { throw "Game exited with $($process.ExitCode). Check $log" }
    if (!(Test-Path -LiteralPath $log)) { continue }
    $lines = Get-Content -LiteralPath $log
    if (!$Fallback -and ($lines -match 'DISABLING AUDIO|\[FMOD\].*ailed to create')) {
        throw "Audio initialization failed. Check $log"
    }
    if ($lines -match 'running main loop\.') {
        if (!$Fallback) {
            $device = $lines -match '\[FMOD\]: Current audio device: \d+'
            if (!$device -or !($lines -match '\[FMOD\] Audio device found:')) {
                throw "No FMOD output device confirmed. Check $log"
            }
            Write-Host $device[-1]
        }
        $process.Refresh()
        $process | Select-Object Id,Path,MainWindowTitle,Responding
        return
    }
}
throw "Startup not confirmed within 90 seconds. Check $log and the game window."
