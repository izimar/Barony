[CmdletBinding()]
param([string]$Log)
$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
$valid = & "$PSScriptRoot\Validate-Content.ps1"
function Assert-Rejected([scriptblock]$Action, [string]$Reason) {
    try { & $Action | Out-Null }
    catch {
        if ($_.Exception.Message -notmatch $Reason) { throw }
        return
    }
    throw "Expected rejection: $Reason"
}

# Exercise the real tools in a disposable sibling layout without the game.
$temp = (Get-Item -LiteralPath ([IO.Path]::GetTempPath())).FullName
$leaf = 'Barony-Test-' + [guid]::NewGuid().ToString('N')
$root = Join-Path $temp $leaf
New-Item -ItemType Directory -Path $root | Out-Null
try {
    $scripts = "$root\Barony\scripts"
    $source = "$root\Barony-Content"
    $runtime = "$root\BaronyDev\runtime-fmod"
    $target = "$runtime\data\gameplaymodifiers.json"
    $file = "$source\game\data\gameplaymodifiers.json"
    $manifest = "$source\content.json"
    New-Item -ItemType Directory -Path $scripts,"$runtime\mods\Other","$runtime\data","$source\game\data" -Force | Out-Null
    New-Item -ItemType File -Path "$runtime\barony.exe","$runtime\mods\Other\keep","$runtime\data\original.json" | Out-Null
    Copy-Item -LiteralPath "$PSScriptRoot\Deploy-Content.ps1","$PSScriptRoot\Validate-Content.ps1" -Destination $scripts
    Copy-Item -LiteralPath "$PSScriptRoot\..\..\Barony-Content\content.json" -Destination $manifest
    Copy-Item -LiteralPath $valid.File -Destination $file
    $settings = Get-Content -LiteralPath $manifest -Raw | ConvertFrom-Json
    $settings.enabled = $true
    $settings | ConvertTo-Json -Compress | Set-Content -LiteralPath $manifest -Encoding ASCII
    $deploy = "$scripts\Deploy-Content.ps1"
    & $deploy
    & $deploy
    if ((Get-FileHash $target).Hash -cne $valid.SHA256 -or (Test-Path "$runtime\mods\Overhaul")) {
        throw 'Expected only a native game deployment.'
    }
    $nextXP = if ($valid.XPPercent -eq 150) { 200 } else { 150 }
    @{version=1;global_xp_award_percent=$nextXP} | ConvertTo-Json -Compress | Set-Content $file -Encoding ASCII
    & $deploy
    if ((Get-Content $target -Raw | ConvertFrom-Json).global_xp_award_percent -ne $nextXP) {
        throw 'Content edit was not installed.'
    }
    $base = 'scroll_magic_mapping_base_radius'
    $bonus = 'scroll_magic_mapping_radius_per_beatitude'
    foreach ($pair in @(@(16,8), @(0,0), @(32,16), @(0,8), @(46340,$null), @($null,8))) {
        $sample = @{version=1;global_xp_award_percent=100}
        if ($null -ne $pair[0]) { $sample[$base] = $pair[0] }
        if ($null -ne $pair[1]) { $sample[$bonus] = $pair[1] }
        $sample | ConvertTo-Json -Compress | Set-Content $file -Encoding ASCII
        & $deploy
        if ((Get-FileHash $target).Hash -cne (Get-FileHash $file).Hash) { throw 'Mapping settings changed on deployment.' }
    }
    $lastGood = (Get-FileHash $target).Hash
    foreach ($field in $base,$bonus) {
        foreach ($badValue in '-1','1.5','"8"','true','46341',('1,"' + $field + '":2')) {
            '{"version":1,"global_xp_award_percent":100,"' + $field + '":' + $badValue + '}' |
                Set-Content $file -Encoding ASCII
            Assert-Rejected { & $deploy } 'flat JSON|duplicate property|integer from 0'
        }
    }
    $bad = @(
        '{"version":2,"global_xp_award_percent":100}'
        '{"version":1,"global_xp_award_percent":2147483648}'
        '{"version":1,"global_xp_award_percent":-1}'
        '{"version":1,"global_xp_award_percent":"200"}'
        '{"version":1,"version":1,"global_xp_award_percent":200}'
        '{"version":1,"global_xp_award_percent":200,}'
        '{"version":1,"global_xp_award_percent":200,"player_speed_max":50}'
        (' ' * 65536)
    )
    foreach ($json in $bad) {
        Set-Content -LiteralPath $file -Value $json -Encoding ASCII
        Assert-Rejected { & $deploy } 'modifier version|JSON integers|duplicate property|flat JSON|64 KiB'
    }
    if ((Get-FileHash -LiteralPath $target).Hash -ne $lastGood) { throw 'Invalid inputs changed the deployment' }
    Copy-Item -LiteralPath $valid.File -Destination $file -Force
    & $deploy
    Set-Content $target 'local edit'
    Assert-Rejected { & $deploy -Remove } 'Local edits'
    Assert-Rejected { & $deploy } 'Local edits'
    Copy-Item -LiteralPath $valid.File -Destination $target -Force
    $settings.enabled = $false
    $settings | ConvertTo-Json -Compress | Set-Content -LiteralPath $manifest -Encoding ASCII
    & $deploy
    if (Test-Path $target) { throw 'Disabled profile left native content installed.' }
    $settings.enabled = $true
    $settings | ConvertTo-Json -Compress | Set-Content -LiteralPath $manifest -Encoding ASCII
    & $deploy
    New-Item -ItemType File -Path "$source\game\unlisted.txt" | Out-Null
    Assert-Rejected { & $deploy } 'Undeclared'
    & $deploy -Remove
    & $deploy -Remove
    if ((Test-Path $target) -or !(Test-Path "$runtime\mods\Other\keep") -or
        !(Test-Path "$runtime\data\original.json") -or (Test-Path "$runtime\mods\Overhaul")) {
        throw 'Removal scope failed'
    }
    Set-Content -LiteralPath $target -Value 'unmanaged'
    Assert-Rejected { & $deploy -Remove } 'Unmanaged'
    Write-Host 'PASS: native install, update, validation, disable, removal and unrelated file preservation.'
} finally {
    $resolved = (Resolve-Path -LiteralPath $root).ProviderPath
    if ($resolved -eq (Join-Path $temp $leaf) -and $leaf -match '^Barony-Test-[a-f0-9]{32}$') {
        Remove-Item -LiteralPath $resolved -Recurse -Force
    }
}

if ($Log) {
    if (!$valid.Enabled) { throw 'Enable game content before checking a content run.' }
    $logPath = (Get-Item -LiteralPath $Log).FullName
    $live = Join-Path (Split-Path $logPath) $valid.RelativePath
    if ((Get-FileHash -LiteralPath $live).Hash -ne $valid.SHA256) { throw 'Live modifier differs from source' }
    $lines = Get-Content -LiteralPath $logPath
    $reads = @($lines -match 'Successfully read json file .*[/\\]data[/\\]gameplaymodifiers\.json')
    if (!($lines -match 'Barony version: v5\.0\.2\b') -or !$reads.Count -or
        $reads[-1] -cnotmatch 'Successfully read json file \.[/\\]+data[/\\]gameplaymodifiers\.json\s*$') {
        throw 'No matching base-data read in this v5.0.2 log. Start a fresh run with Play Game.'
    }
    Write-Host "PASS: $($reads[-1])"
    Write-Host "Payload is $($valid.XPPercent) percent. Actual XP received requires a gameplay check."
}
