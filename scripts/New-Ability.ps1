# Create a working example in the paired private checkout. Never replace existing authored files.
[CmdletBinding(SupportsShouldProcess)]
param(
    [Parameter(Mandatory)][string]$Id,
    [Parameter(Mandatory)][ValidateSet('run_start','update','before_consume','spell_cast')][string]$Event,
    [string]$Class = 'all',
    [ValidateRange(1,100)][int]$Power = 1
)
$ErrorActionPreference = 'Stop'
if ($Id -cnotmatch '^[a-z][a-z0-9_]*$' -or $Id -match '^(con|prn|aux|nul|com[0-9]|lpt[0-9])$') {
    throw 'Choose a lower-case ability id beginning with a letter, using letters, digits and underscores.'
}
$Event = $Event.ToLowerInvariant()
$check = "$PSScriptRoot/Validate-Content.ps1"
$package = & $check
if ($Id -cin $package.NativeAbilityIds -or @($package.Files -cmatch "^lua/abilities/(.*/)?$Id\.lua$").Count) {
    throw "Ability already exists: $Id"
}
if ($package.ClassTargets -cnotcontains $Class) { throw "Invalid ability class: $Class" }
if ($Event -ceq 'spell_cast' -and $Class -cnotin @($package.RallyClasses + 'all')) { throw 'Invalid ability class: only a class that starts with Rally casts it' }
$owner = if ($Class -ceq 'all') { 'shared' } else { $Class }
$script = Join-Path $package.Root "lua/abilities/$owner/$Id.lua"
if (Test-Path -LiteralPath $script) { throw "Existing file preserved: $script" }
$filters = @()
if ($Class -cne 'all') { $filters += "class = `"$Class`"" }
$effect = switch ($Event) {
    'run_start' { "e.unit:add_max_hp($Power)" }
    'update' { "e.unit:set_modifier(`"$Id/`" .. e.unit.id, { ac = $Power }, e.ticks * 2)" }
    'spell_cast' { $filters += 'spell = "rally"'; "e.unit:restore_mp($Power)" }
    'before_consume' { $filters += 'category = "ration"'; "e.minutes = $Power" }
}
$filter = if ($filters.Count) { "{ $($filters -join ', ') }, " } else { '' }
if (!$PSCmdlet.ShouldProcess($package.Root, "Create ability $Id for $Class on $Event")) { return }
[void][IO.Directory]::CreateDirectory((Split-Path $script))
$bytes = [Text.Encoding]::UTF8.GetBytes("on(`"$Event`", ${filter}function(e)`n  $effect`nend)`n")
$file = [IO.File]::Open($script,[IO.FileMode]::CreateNew,[IO.FileAccess]::Write,[IO.FileShare]::None)
try { $file.Write($bytes,0,$bytes.Length) } finally { $file.Dispose() }
try { $null = & $check -WarningAction SilentlyContinue }
catch {
    Remove-Item -LiteralPath $script -Force
    throw
}
Write-Host "Created $script. Review the effect, run Barony Test native loader and relaunch."
