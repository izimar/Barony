[CmdletBinding()]
param([string]$Log, [switch]$StartupOnly)
$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
$valid = & "$PSScriptRoot\Validate-Content.ps1" -CheckSchemas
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
    # The validator reads item names from the engine source beside it.
    New-Item -ItemType Directory -Path "$root\Barony\src" | Out-Null
    Copy-Item -LiteralPath "$PSScriptRoot\..\src\entity_shared.cpp" -Destination "$root\Barony\src"
    Copy-Item -LiteralPath "$PSScriptRoot\..\..\Barony-Content\content.json" -Destination $manifest
    Copy-Item -LiteralPath $valid.File -Destination $file
    Copy-Item -LiteralPath "$PSScriptRoot\..\..\Barony-Content\ids.lock.json" -Destination $source
    New-Item -ItemType Directory -Path "$source\definitions" | Out-Null
    Copy-Item -LiteralPath "$PSScriptRoot\..\..\Barony-Content\definitions\classes" -Destination "$source\definitions\classes" -Recurse
    # A class may start with an added item, so those come too, with the spells their books teach.
    New-Item -ItemType Directory -Path "$source\definitions\equipment","$source\game\items\images","$source\game\models\items" -Force | Out-Null
    $content = "$PSScriptRoot\..\..\Barony-Content"
    $starting = @(Get-ChildItem -LiteralPath "$content\definitions\classes" -Filter '*.json' | ForEach-Object {
        (Get-Content -LiteralPath $_.FullName -Raw -Encoding UTF8 | ConvertFrom-Json).items | ForEach-Object { $_.item } } | Sort-Object -Unique)
    Get-ChildItem -LiteralPath "$content\definitions\equipment" -Recurse -File -Filter '*.json' |
        Where-Object { $starting -ccontains $_.BaseName } | Copy-Item -Destination "$source\definitions\equipment"
    Copy-Item -LiteralPath "$content\definitions\spells" -Destination "$source\definitions\spells" -Recurse
    Copy-Item -LiteralPath "$PSScriptRoot\..\..\Barony-Content\game\items\images\runes" -Destination "$source\game\items\images\runes" -Recurse
    Copy-Item -LiteralPath "$PSScriptRoot\..\..\Barony-Content\game\models\items\runes" -Destination "$source\game\models\items\runes" -Recurse
    $settings = Get-Content -LiteralPath $manifest -Raw | ConvertFrom-Json
    $settings.enabled = $true
    $settings | ConvertTo-Json -Compress | Set-Content -LiteralPath $manifest -Encoding ASCII
    Copy-Item -LiteralPath "$PSScriptRoot/../tests/content/definitions/abilities" -Destination "$source/definitions/abilities" -Recurse
    Copy-Item -LiteralPath "$PSScriptRoot/New-Ability.ps1" -Destination $scripts
    & "$scripts/New-Ability.ps1" -Id preview_focus -Event run_start -Class wizard -Power 7 6>$null
    $made = Get-Content "$source/lua/abilities/wizard/preview_focus.lua" -Raw
    if ($made -cnotmatch 'on\("run_start", \{ class = "wizard" \}' -or $made -cnotmatch 'add_max_hp\(7\)') {
        throw 'Class ability script does not match.'
    }
    & "$scripts/New-Ability.ps1" -Id preview_shared -Event run_start 6>$null
    if (!(Test-Path "$source/lua/abilities/shared/preview_shared.lua")) { throw 'Shared ability path does not match.' }
    Assert-Rejected { & "$scripts/New-Ability.ps1" -Id rally -Event run_start } 'already exists'
    Assert-Rejected { & "$scripts/New-Ability.ps1" -Id test -Event run_start -Class '../other' } 'Invalid ability class'
    Assert-Rejected { & "$scripts/New-Ability.ps1" -Id preview_focus -Event run_start } 'already exists'
    Assert-Rejected { & "$scripts/New-Ability.ps1" -Id wrong -Event spell_cast -Class wizard } 'Invalid ability'
    if (Test-Path "$source/lua/abilities/wizard/wrong.lua") { throw 'Unexpected script after failed creation.' }
    $release = "$root\BaronyDev\build-fmod\Release"
    New-Item -ItemType Directory -Path "$scripts\windows","$runtime\sound",$release -Force | Out-Null
    New-Item -ItemType File -Path "$runtime\SDL2_ttf.dll","$release\barony.exe","$release\fmod.dll" | Out-Null
    Copy-Item -LiteralPath "$PSScriptRoot\windows\Common.ps1" -Destination "$scripts\windows"
    Copy-Item -LiteralPath "$PSScriptRoot\Launch-Content.ps1" -Destination $scripts
    $launch = "$scripts\Launch-Content.ps1"
    $deploy = "$scripts\Deploy-Content.ps1"
    & $launch -PrepareOnly
    if (Test-Path $target) { throw 'Preparing a direct mount installed an override.' }
    & $deploy 6>$null
    & $launch -Vanilla -PrepareOnly 6>$null
    if (Test-Path $target) { throw 'Vanilla failed to retire a legacy deployment.' }
    & $deploy 6>$null
    & $deploy 6>$null
    if ((Get-FileHash $target).Hash -cne $valid.SHA256 -or (Test-Path "$runtime\mods\Overhaul")) {
        throw 'Expected only a native game deployment.'
    }
    $scroll = "$source/definitions/items/scrolls/scroll_magicmapping.json"
    New-Item -ItemType Directory -Path (Split-Path $scroll) -Force | Out-Null
    $check = "$scripts/Validate-Content.ps1"
    $previousDigest = (& $check).PackageSHA256
    $base = 'scroll_magic_mapping_base_radius'
    $bonus = 'scroll_magic_mapping_radius_per_beatitude'
    foreach ($pair in @(@(16,8), @(0,0), @(32,16), @(0,8), @(46340,$null), @($null,8))) {
        $sample = @{version=1;id="scroll_magicmapping"}
        if ($null -ne $pair[0]) { $sample[$base] = $pair[0] }
        if ($null -ne $pair[1]) { $sample[$bonus] = $pair[1] }
        $sample | ConvertTo-Json -Compress | Set-Content $scroll -Encoding ASCII
        & $deploy 6>$null
        $newDigest = (& $check).PackageSHA256
        if ($previousDigest -eq $newDigest) { throw 'Item change was not detected.' }
        $previousDigest = $newDigest
    }
    function Test-SettingEdit($Id, $Changes, [switch]$Invalid) {
        $path = Join-Path "$source/definitions" "$Id.json"
        $original = Get-Content $path -Raw
        $data = $original | ConvertFrom-Json
        foreach ($key in $Changes.Keys) { $data | Add-Member -NotePropertyName $key -NotePropertyValue $Changes[$key] -Force }
        try {
            $data | ConvertTo-Json -Compress -Depth 5 | Set-Content $path -Encoding ASCII
            if ($Invalid) { Assert-Rejected { & $deploy 6>$null } 'flat JSON|integer from|Invalid class|Invalid ability class|Unknown item|Unexpected property' }
            else { & $deploy 6>$null }
        } finally { Set-Content $path $original -Encoding ASCII }
    }
    foreach ($chance in 0,100) { Test-SettingEdit abilities/cook/double_strength @{cook_double_percent=$chance} }
    Test-SettingEdit abilities/captain/rally @{captain_rally_cost=20}
    $kit = @([pscustomobject]@{item='iron_spear';equip=$true;hotbar=0}, [pscustomobject]@{item='steel_shield'})
    Test-SettingEdit classes/cook @{attributes=[pscustomobject]@{str=-1};items=@()}
    Test-SettingEdit classes/captain @{hp=45;items=$kit}
    Test-SettingEdit classes/captain @{items=@([pscustomobject]@{item='steel_halberdd'})} -Invalid
    Test-SettingEdit classes/captain @{skills=[pscustomobject]@{leadership=101}} -Invalid
    Test-SettingEdit classes/captain @{mp=-1} -Invalid
    $check = "$scripts\Validate-Content.ps1"
    $beforeEdit = (& $check).PackageSHA256
    $sampleClass = "$source\definitions\classes\captain.json"
    $originalClass = Get-Content $sampleClass -Raw
    $editedClass = $originalClass | ConvertFrom-Json
    $editedClass.hp = 1 + ($editedClass.hp % 100)
    $editedClass | ConvertTo-Json -Compress -Depth 5 | Set-Content $sampleClass -Encoding ASCII
    if ((& $check).PackageSHA256 -eq $beforeEdit) { throw 'Class edit left the package digest unchanged.' }
    [IO.File]::WriteAllText($sampleClass,$originalClass.Replace([Environment]::NewLine,[string][char]10))
    if ((& $check).PackageSHA256 -ne $beforeEdit) { throw 'Line endings changed the package digest.' }
    # A new class definition gets the next number; packaging refuses one that was not committed.
    $newClass = "$source\definitions\classes\tinker.json"
    $lock = "$source\ids.lock.json"
    $baseLock = Get-Content $lock -Raw
    $existingNumbers = @((($baseLock | ConvertFrom-Json).classes.PSObject.Properties | ForEach-Object { [int]$_.Value }))
    $nextClass = ($existingNumbers | Measure-Object -Maximum).Maximum + 1
    Set-Content $newClass ($originalClass.Replace('"id": "captain"','"id": "tinker"')) -Encoding ASCII
    Assert-Rejected { & $check -CheckSchemas } 'No number in ids.lock.json'
    $listing = & $check -WarningAction SilentlyContinue
    if ((Get-Content $lock -Raw | ConvertFrom-Json).classes.tinker -ne $nextClass -or $listing.Files -cnotcontains 'ids.lock.json' -or
        $listing.RallyClasses -cnotcontains 'tinker') { throw 'The new class was not numbered.' }
    Remove-Item -LiteralPath $newClass
    if ((& $check).Files -cnotcontains 'ids.lock.json') { throw 'A retired number broke the package.' }
    [IO.File]::WriteAllText($lock,$baseLock)
    $extra = "$source\definitions\traits\other.json"
    New-Item -ItemType Directory -Path (Split-Path $extra) -Force | Out-Null
    Set-Content $extra '{}' -Encoding ASCII
    Assert-Rejected { & $check } 'Invalid definition'
    $stale = "$source/definitions/abilities/passives/bonus.json"
    $lua = "$source/lua/abilities/bonus.lua"
    $data = "$source/definitions/traits/test.json"
    $asset = "$source/game/images/sprite.png"
    foreach ($path in $stale,$lua,$data,$asset) {
        New-Item -ItemType Directory -Path (Split-Path $path) -Force | Out-Null
    }
    Set-Content $extra '{"version":1,"id":"other"}' -Encoding ASCII
    Set-Content $stale '{"version":1,"id":"bonus","event":"class_start","class":"wizard","power":2}' -Encoding ASCII
    Assert-Rejected { & $check } 'Behavior belongs in lua'
    Remove-Item -LiteralPath $stale
    Set-Content $lua 'on("run_start", function(e) e.unit:add_max_hp(content.get("traits/test").value) end)' -Encoding ASCII
    Set-Content $data '{"version":1,"id":"test","value":5}' -Encoding ASCII
    [IO.File]::WriteAllBytes($asset,[byte[]](0,255,13,10))
    $inventory = & $check -WarningAction SilentlyContinue
    foreach ($relative in 'definitions/traits/test.json','lua/abilities/bonus.lua','game/images/sprite.png') {
        if ($inventory.Files -cnotcontains $relative) { throw "Missing runtime file $relative" }
    }
    $null = & $check -WarningVariable unused -WarningAction SilentlyContinue
    if ("$unused" -match 'traits/test') { throw 'Data read by a script was reported unused.' }
    New-Item -ItemType Directory -Path "$source/patches/balance/test" -Force | Out-Null
    Set-Content "$source/patches/balance/test/demo.json" '{"value":8}' -Encoding ASCII
    $inventory = & $check -WarningAction SilentlyContinue
    if ($inventory.Files -cnotcontains 'patches/balance/test/demo.json') { throw 'Nested patch was missed.' }
    Move-Item "$source/patches/balance/test/demo.json" "$source/demo.json"
    $inventory = & $check -WarningAction SilentlyContinue
    Add-Content $lua '-- revised' -Encoding ASCII
    $luaHash = (& $check -WarningAction SilentlyContinue).PackageSHA256
    if ($inventory.PackageSHA256 -eq $luaHash) { throw 'Changed Lua did not change the digest.' }
    [IO.File]::WriteAllBytes($asset,[byte[]](0,255,10))
    if ((& $check -WarningAction SilentlyContinue).PackageSHA256 -eq $luaHash) { throw 'Binary asset was normalized as text.' }
    Set-Content "$source/definitions/abilities/rally.json" (Get-Content "$source/definitions/abilities/captain/rally.json" -Raw) -Encoding ascii
    Assert-Rejected { & $check } 'Duplicate definition'
    Remove-Item -LiteralPath "$source/definitions/abilities/rally.json"
    Move-Item -LiteralPath $extra -Destination "$source\other.json"
    $classPath = "$source\definitions\classes\cook.json"
    Move-Item -LiteralPath $classPath -Destination "$source\cook.json"
    Assert-Rejected { & $check } 'Invalid ability class'
    Copy-Item -LiteralPath "$source\cook.json" -Destination $classPath
    $badClass = (Get-Content $classPath -Raw).Replace('"mp": 20,', '')
    Set-Content $classPath $badClass -Encoding ASCII
    Assert-Rejected { & $check } 'Missing mp'
    Copy-Item -LiteralPath "$source\cook.json" -Destination $classPath -Force
    $settings.requires_engine_api = 18
    $settings | ConvertTo-Json -Compress | Set-Content $manifest -Encoding ASCII
    Assert-Rejected { & $check } 'Incompatible'
    Assert-Rejected { & $launch -PrepareOnly } 'Incompatible'
    & $launch -Vanilla -PrepareOnly 6>$null
    $settings.requires_engine_api = 17
    $settings | ConvertTo-Json -Compress | Set-Content $manifest -Encoding ASCII
    & $deploy 6>$null
    Test-SettingEdit classes/cook @{id='captain'} -Invalid
    $lastGood = (Get-FileHash $target).Hash
    foreach ($badCaptain in @(@{captain_rally_cost=0}, @{captain_rally_seconds=121}, @{captain_rally_ac=-1},
        @{captain_rally_mp_interval=0}, @{class='missing'})) {
        Test-SettingEdit abilities/captain/rally $badCaptain -Invalid
    }
    Test-SettingEdit abilities/captain/commanding_presence @{captain_presence_divisor=0} -Invalid
    Test-SettingEdit abilities/cook/double_strength @{cook_double_percent=101} -Invalid
    foreach ($badCook in @(@{hp=0}, @{cooking=[pscustomobject]@{rations=0}}, @{cooking=[pscustomobject]@{torches=5}},
        @{attributes=[pscustomobject]@{con=-11}}, @{skills=[pscustomobject]@{appraisal=1.5}}, @{gold=1})) {
        Test-SettingEdit classes/cook $badCook -Invalid
    }
    foreach ($field in $base,$bonus) {
        foreach ($badValue in '-1','1.5','"8"','true','46341',('1,"' + $field + '":2')) {
            '{"version":1,"id":"scroll_magicmapping","' + $field + '":' + $badValue + '}' |
                Set-Content $scroll -Encoding ASCII
            Assert-Rejected { & $deploy 6>$null } 'flat JSON|duplicate property|integer from 0'
        }
    }
    Set-Content $scroll '{"version":1,"id":"scroll_magicmapping"}' -Encoding ASCII
    $bad = @(
        '{"version":2}'
        '{"version":"1"}'
        '{"version":1,"global_xp_award_percent":100}'
        '{"version":1,"version":1}'
        '{"version":1,}'
        '{"version":1,"player_speed_max":50}'
        (' ' * 65536)
    )
    foreach ($json in $bad) {
        Set-Content -LiteralPath $file -Value $json -Encoding ASCII
        Assert-Rejected { & $deploy 6>$null } 'modifier version|JSON integers|duplicate property|flat JSON|64 KiB'
    }
    if ((Get-FileHash -LiteralPath $target).Hash -ne $lastGood) { throw 'Invalid inputs changed the deployment' }
    Copy-Item -LiteralPath $valid.File -Destination $file -Force
    & $deploy 6>$null
    Set-Content $target 'local edit'
    Assert-Rejected { & $deploy -Remove 6>$null } 'Local edits'
    Assert-Rejected { & $deploy 6>$null } 'Local edits'
    Copy-Item -LiteralPath $valid.File -Destination $target -Force
    $settings.enabled = $false
    $settings | ConvertTo-Json -Compress | Set-Content -LiteralPath $manifest -Encoding ASCII
    & $deploy 6>$null
    if (Test-Path $target) { throw 'Disabled profile left native content installed.' }
    $settings.enabled = $true
    $settings | ConvertTo-Json -Compress | Set-Content -LiteralPath $manifest -Encoding ASCII
    & $deploy 6>$null
    New-Item -ItemType File -Path "$source\game\unlisted.txt" | Out-Null
    Assert-Rejected { & $deploy 6>$null } 'Undeclared'
    & $deploy -Remove 6>$null
    & $deploy -Remove 6>$null
    if ((Test-Path $target) -or !(Test-Path "$runtime\mods\Other\keep") -or
        !(Test-Path "$runtime\data\original.json") -or (Test-Path "$runtime\mods\Overhaul")) {
        throw 'Removal scope failed'
    }
    Set-Content -LiteralPath $target -Value 'unmanaged'
    Assert-Rejected { & $deploy -Remove 6>$null } 'Unmanaged'
    Write-Host 'PASS: dynamic packages, classes, items, ability references, Lua and binary digests, launch and legacy recovery.'
} finally {
    $resolved = (Resolve-Path -LiteralPath $root).ProviderPath
    if ($resolved -eq (Join-Path $temp $leaf) -and $leaf -match '^Barony-Test-[a-f0-9]{32}$') {
        Remove-Item -LiteralPath $resolved -Recurse -Force
    }
}

if ($Log) {
    if (!$valid.Enabled) { throw 'Enable game content before checking a content run.' }
    $logPath = (Get-Item -LiteralPath $Log).FullName
    $lines = Get-Content -LiteralPath $logPath -Encoding UTF8
    $marker = "[Content] Mounted $($valid.Root) (schema $($valid.Schema), API $($valid.EngineAPI),"
    if (!($lines | Where-Object { $_.Contains($marker) })) { throw "Missing package marker $marker" }
    $counts = "files=$($valid.Files.Count), definitions=$($valid.Definitions.Count), Lua scripts=$(@($valid.Files -clike 'lua/*').Count), native abilities=$($valid.NativeAbilities.Count)"
    if (!($lines | Where-Object { $_.Contains($marker) -and $_.Contains($counts) })) {
        throw "Runtime discovery differs from the verified inventory. Expected $counts"
    }
    # The smoke test exits at the main menu. Gameplay modifiers are applied when a
    # run starts, so their later read cannot be observed during startup alone.
    if ($StartupOnly) {
        if (!($lines -match 'Barony version: v5\.0\.2\b')) { throw 'Unexpected game version in startup log.' }
        Write-Host 'PASS: package mounted at startup; gameplay modifiers require a run to verify.'
        return
    }
    $reads = @($lines -match 'Successfully read json file ')
    $expected = $valid.File.Replace('\','/')
    if (!($lines -match 'Barony version: v5\.0\.2\b') -or
        !($reads | Where-Object { $_.Replace('\','/').EndsWith($expected) })) {
        throw "No successful content read from $expected in this v5.0.2 log."
    }
    Write-Host "PASS: mounted package read from $expected"
}
