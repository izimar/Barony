param([string]$FmodRoot, [switch]$Fallback)
$ErrorActionPreference = 'Stop'
& "$PSScriptRoot\..\Barony\scripts\Build.ps1" @PSBoundParameters
