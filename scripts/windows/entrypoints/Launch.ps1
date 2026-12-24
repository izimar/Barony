[CmdletBinding(DefaultParameterSetName='Audio')]
param(
    [Parameter(ParameterSetName='Audio')][switch]$Build,
    [Parameter(ParameterSetName='Audio')][switch]$Vanilla,
    [Parameter(ParameterSetName='Silent',Mandatory=$true)][switch]$Fallback
)
$ErrorActionPreference = 'Stop'
# Keep the standard desktop entry point and the repository launcher in sync.
& "$PSScriptRoot\..\Barony\scripts\Launch-Content.ps1" @PSBoundParameters
