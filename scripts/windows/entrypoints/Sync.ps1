param([string]$SteamPath, [switch]$Fallback, [switch]$MissingOnly)
$ErrorActionPreference = 'Stop'
& "$PSScriptRoot\..\Barony\scripts\Sync.ps1" @PSBoundParameters
