[CmdletBinding()]
param([string]$ContentRoot)
$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
if (!$ContentRoot) { $ContentRoot = Join-Path $PSScriptRoot '..\..\Barony-Content' }

function Assert-PlainEntry([string]$Path) {
    $entry = Get-Item -LiteralPath $Path -Force
    if ($entry.Attributes -band [IO.FileAttributes]::ReparsePoint) { throw "Links are unsupported: $Path" }
}

function Read-ContentObject([string]$Path, [string[]]$Fields, [string[]]$Optional = @()) {
    Assert-PlainEntry $Path
    $file = Get-Item -LiteralPath $Path
    if ($file.Length -ge 65536) { throw "File must be smaller than 64 KiB: $Path" }
    $raw = [Text.UTF8Encoding]::new($false,$true).GetString([IO.File]::ReadAllBytes($file.FullName))
    # Both objects are flat. Restrict the token set before ConvertFrom-Json
    # can silently accept comments, trailing commas or duplicate properties.
    $key = '"[a-z_]+"'
    $value = '(?:"[a-zA-Z0-9_./-]+"|0|[1-9][0-9]*|true|false|\[\s*"[a-z_./]+"\s*\])'
    $pair = "$key\s*:\s*$value"
    if ($raw -cmatch '[^\x20-\x7e\r\n\t]' -or $raw -cnotmatch "^\s*\{\s*$pair(?:\s*,\s*$pair)*\s*\}\s*$") {
        throw "Expected a flat JSON object in UTF-8 without BOM: $Path"
    }
    $names = @([regex]::Matches($raw, '"([a-z_]+)"\s*:') | ForEach-Object { $_.Groups[1].Value })
    $expected = $Fields + @($Optional | Where-Object { $names -ccontains $_ })
    if ($names.Count -ne $expected.Count -or (Compare-Object $expected $names -CaseSensitive)) {
        throw "Unexpected, missing or duplicate property in $Path"
    }
    $raw | ConvertFrom-Json
}

function Test-GameDirectory([string]$Path) {
    foreach ($entry in Get-ChildItem -LiteralPath $Path -Force) {
        Assert-PlainEntry $entry.FullName
        if ($entry.PSIsContainer) { Test-GameDirectory $entry.FullName }
        elseif ($entry.Name -ceq '.gitkeep' -and $entry.Length -eq 0) { continue }
        elseif ($entry.FullName -cne $payload) { throw "Undeclared game file: $($entry.FullName)" }
    }
}

$root = (Get-Item -LiteralPath $ContentRoot).FullName
Assert-PlainEntry $root
$game = Join-Path $root 'game'
Assert-PlainEntry $game
$manifest = Read-ContentObject "$root\content.json" @('id','version','base_game','content_schema','enabled','files')
if ($manifest.id -isnot [string] -or $manifest.id -cne 'barony-overhaul' -or
    $manifest.base_game -isnot [string] -or $manifest.base_game -cne '5.0.2' -or
    $manifest.version -isnot [string] -or $manifest.version -cnotmatch '^\d+\.\d+\.\d+(-poc\.\d+)?$' -or
    ($manifest.content_schema -isnot [int] -and $manifest.content_schema -isnot [long]) -or $manifest.content_schema -ne 2 -or
    $manifest.enabled -isnot [bool] -or
    $manifest.files -isnot [array] -or $manifest.files.Count -ne 1 -or
    $manifest.files[0] -cne 'data/gameplaymodifiers.json') { throw 'Incompatible game content manifest.' }

$payload = Join-Path $game $manifest.files[0]
Test-GameDirectory $game
$before = (Get-FileHash -LiteralPath $payload).Hash
$radiusFields = @('scroll_magic_mapping_base_radius','scroll_magic_mapping_radius_per_beatitude')
$config = Read-ContentObject $payload @('version','global_xp_award_percent') $radiusFields
foreach ($field in $radiusFields) {
    if ($config.PSObject.Properties.Name -ccontains $field) {
        $value = $config.$field
        if (($value -isnot [int] -and $value -isnot [long]) -or $value -lt 0 -or $value -gt 46340) {
            throw "$field must be an integer from 0 through 46340."
        }
    }
}
foreach ($n in $config.version,$config.global_xp_award_percent) {
    if ($n -isnot [int] -and $n -isnot [long]) { throw 'Modifier values must be JSON integers.' }
}
if ($config.version -ne 1 -or $config.global_xp_award_percent -lt 0 -or $config.global_xp_award_percent -gt [int]::MaxValue) {
    throw 'Expected modifier version 1 and a nonnegative 32-bit integer XP percentage.'
}
if ((Get-FileHash -LiteralPath $payload).Hash -cne $before) { throw 'Content changed during validation. Retry.' }
[pscustomobject]@{
    Id = $manifest.id
    Version = $manifest.version
    BaseGame = $manifest.base_game
    Enabled = $manifest.enabled
    RelativePath = $manifest.files[0]
    XPPercent = $config.global_xp_award_percent
    File = $payload
    SHA256 = $before
}
