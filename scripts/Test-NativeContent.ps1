[CmdletBinding()]
param([string]$Probe, [switch]$FixturesOnly, [string]$ContentRoot)
$ErrorActionPreference = 'Stop'
. "$PSScriptRoot/windows/Common.ps1"
$fixtures = "$BaronyRoot/tests/content"
if (!$Probe) {
    $tools = Get-BaronyTools
    $out = "$BaronyDev\build-probe"
    Assert-BaronyDirectory $out
    & $tools.CMake -S $fixtures -B $out -G 'Visual Studio 18 2026' -A x64 "-DCMAKE_PREFIX_PATH:PATH=$BaronyDev\deps"
    if ($LASTEXITCODE) { throw 'Configure failed. Prepare the Windows dependencies first.' }
    & $tools.CMake --build $out --config Release
    if ($LASTEXITCODE) { throw 'Content probe compilation failed.' }
    $Probe = "$out\Release\content-probe.exe"
    Copy-Item -LiteralPath "$BaronyDev\runtime-fmod\physfs.dll" -Destination "$out\Release" -Force
}
$Probe = (Resolve-Path -LiteralPath $Probe).Path
function Assert-Probe([string]$Root, [int]$Code, [string]$Pattern, [string]$Class) {
    $result = if ($Class) { & $Probe $Root $Class } else { & $Probe $Root }
    if ($LASTEXITCODE -ne $Code -or "$result" -notmatch $Pattern) {
        throw "Native check expected exit $Code and $Pattern, got $LASTEXITCODE and $result"
    }
}
function Assert-Paths([string]$Directory, [string[]]$Files) {
    $opened = @(& $Probe $Directory --files)
    if ($LASTEXITCODE -or $opened.Count -ne $Files.Count -or (Compare-Object $Files $opened -CaseSensitive)) {
        throw "PhysFS could not open the exact launch inventory. Native files: $opened"
    }
}
function New-SyntheticSkins([string]$Directory, [int]$Last = 67) {
    [void][IO.Directory]::CreateDirectory($Directory)
    # One occupied voxel plus the 256-entry RGB palette.
    $bytes = New-Object byte[] 781
    $bytes[0] = $bytes[4] = $bytes[8] = 1
    foreach ($slot in 0..$Last) { [IO.File]::WriteAllBytes("$Directory/$slot.vox",$bytes) }
}
function Test-ContentFolders([string]$Source, [string]$Layout) {
    # Mirror the directory names in a disposable package, including empty authoring folders.
    # Each file has a known path independent of the validator and the engine.
    $expected = @('content.json','game/data/gameplaymodifiers.json','definitions/classes/captain.json','definitions/classes/cook.json')
    [void][IO.Directory]::CreateDirectory("$Layout/definitions/classes")
    [void][IO.Directory]::CreateDirectory("$Layout/game/data")
    Set-Content "$Layout/content.json" $manifest -Encoding ascii
    Set-Content "$Layout/game/data/gameplaymodifiers.json" $globals -Encoding ascii
    Copy-Item "$fixtures/definitions/classes/captain.json","$fixtures/definitions/classes/cook.json" -Destination "$Layout/definitions/classes"
    Copy-Item "$fixtures/ids.lock.json" -Destination $Layout
    $expected += 'ids.lock.json'
    $index = 0
    foreach ($tree in 'definitions','lua','patches','game') {
        if (!(Test-Path -LiteralPath "$Source/$tree")) { continue }
        foreach ($dir in Get-ChildItem -LiteralPath "$Source/$tree" -Recurse -Directory -Force) {
            $relative = $dir.FullName.Substring($Source.Length + 1).Replace('\','/')
            $id = 'folder_' + (++$index)
            [void][IO.Directory]::CreateDirectory("$Layout/$relative")
            if ($relative -ceq 'game/models/monster_skins') {
                New-SyntheticSkins "$Layout/$relative"
                foreach ($slot in 0..67) { $expected += "$relative/$slot.vox" }
                continue
            }
            if ($relative -ceq 'game/models/scenery') {
                New-SyntheticSkins "$Layout/$relative" 1
                foreach ($slot in 0..1) { $expected += "$relative/$slot.vox" }
                continue
            }
            if ($relative -ceq 'game/models/held') {
                New-SyntheticSkins "$Layout/$relative" 0
                Set-Content "$Layout/$relative/0.json" '{"version":1}' -Encoding ascii
                $expected += "$relative/0.vox","$relative/0.json"
                continue
            }
            if ($relative -cin 'game/models/abilities','game/models/skins') {
                New-SyntheticSkins "$Layout/$relative" 0
                $expected += "$relative/0.vox"
                continue
            }
            if ($relative -cmatch '^game/models/player_races/') {
                New-SyntheticSkins "$Layout/$relative" 0
                $expected += "$relative/0.vox"
                continue
            }
            if ($relative -ceq 'game/models/player_races') { continue }
            # Settings, classes and items have fixed fields, so they take no sample data.
            if ($relative -cmatch '^definitions/(abilities|classes|enemies|equipment|sets|animations|bodies|loot|species|spells|effects)(/|$)') { continue }
            $ext = 'json'
            $record = [ordered]@{id=$id;version=1}
            $text = switch ($tree) {
                'game' { $ext='txt'; 'asset path test' }
                'lua' { $ext='lua'; 'return {}' }
                default { $record | ConvertTo-Json -Compress }
            }
            $file = "$relative/$id.$ext"
            Set-Content "$Layout/$file" $text -Encoding ascii
            $expected += $file
        }
    }
    $listing = & "$PSScriptRoot/Validate-Content.ps1" -ContentRoot $Layout -WarningAction SilentlyContinue
    if (Compare-Object $expected $listing.Files -CaseSensitive) { throw 'Launcher missed a runtime directory.' }
    Assert-Paths $Layout $expected
    Write-Host "PASS: launcher and PhysFS read samples in all $index runtime subdirectories."
}
$tempRoot = [IO.Path]::GetTempPath()
$root = Join-Path $tempRoot ("Barony-Native-" + [guid]::NewGuid().ToString('N'))
$classes = "$root/definitions/classes"
$globalPath = "$root/game/data/gameplaymodifiers.json"
New-Item -ItemType Directory -Path $classes,"$root/game/data" -Force | Out-Null
try {
    $manifest = '{"enabled":true,"id":"barony-overhaul","version":"0.0.1","base_game":"5.0.2","content_schema":17,"requires_engine_api":17}'
    $globals = '{"version":1}'
    Set-Content "$root/content.json" $manifest -Encoding ascii
    Set-Content $globalPath $globals -Encoding ascii
    Copy-Item "$fixtures/definitions/classes/captain.json","$fixtures/definitions/classes/cook.json" -Destination $classes
    Copy-Item "$fixtures/ids.lock.json" -Destination $root
    Assert-Probe $root 0 'floor kits ok' '--floor-kits'
    Assert-Probe $root 0 '20 10 3 2 8 5' '--native-abilities'
    Copy-Item "$fixtures/definitions/abilities" -Destination "$root/definitions/abilities" -Recurse
    Assert-Probe $root 0 '34 34 34 34 34 51' '--native-abilities'
    $rally = "$root/definitions/abilities/captain/rally.json"
    $baseRally = Get-Content $rally -Raw
    Set-Content $rally ($baseRally.Replace('"captain_rally_cost": 34','"captain_rally_cost": 0')) -Encoding ascii
    Assert-Probe $root 1 'captain_rally_cost'
    Set-Content $rally $baseRally -Encoding ascii
    Assert-Probe $root 0 '^51 34 iron_spear 16 8$'
    Assert-Probe $root 0 'start 0 0 rally 0 0 ration 1 strength 1 ac 0 0 0' cook
    $cook = Get-Content "$classes/cook.json" -Raw
    foreach ($bad in @(
        @('"hp": 51', '"hp": 0', 'hp must be'), @('"hp": 51', '"hp": false', 'hp must be'),
        @('"hp": 51', '"hp": 32, "hp": 22', 'duplicate key'), @('"hp": 51', '"gold": 5', 'unexpected property gold'),
        @('"hp": 51,', '', 'a class needs'), @('"con": 2', '"wis": 2', 'unknown attribute wis'),
        @('"alchemy": 45', '"alchemy": 101', 'alchemy must be'), @('tool_frying_pan', 'frying_pan', 'unknown item frying_pan'),
        @('tool_frying_pan', 'spell_item', 'unknown item spell_item'), @('"status": "excellent", "equip"', '"status": "fine", "equip"', 'invalid status'),
        @('"count": 2', '"count": 0', 'invalid count'), @('"hotbar": 1', '"hotbar": 10', 'invalid hotbar'),
        @('"equip": true', '"wear": true', 'unexpected item property wear'), @('"rations": 3', '"rations": 5', 'rations must be'))) {
        Set-Content "$classes/cook.json" ($cook.Replace($bad[0], $bad[1])) -Encoding ascii
        Assert-Probe $root 1 $bad[2]
    }
    Set-Content "$classes/cook.json" $cook -Encoding ascii
    Set-Content $globalPath '{"version":1,"global_xp_award_percent":175}' -Encoding ascii
    Assert-Probe $root 1 'unexpected property'
    Set-Content $globalPath $globals -Encoding ascii
    # Each floor kit piece needs its maps before the package is accepted.
    $kits = "$root/definitions/dungeons"
    $kitMaps = "$root/game/maps/cave"
    [void][IO.Directory]::CreateDirectory($kits)
    [void][IO.Directory]::CreateDirectory($kitMaps)
    $kit = '{"version":1,"id":"cave","kit":{"columns":3,"rows":3,"cell":5,"route_min":3,"route_max":6,"pieces":[{"id":"straight","role":"path","open":"ew"},{"id":"bend","role":"path","open":"es"},{"id":"fork","role":"path","open":"esw","lit":true},{"id":"way_in","role":"start","open":"e"},{"id":"way_out","role":"exit","open":"e"}]}}'
    # Only the header matters here: the format, a name and author, then the size.
    function New-MapHeader([int]$Width, [int]$Height) { ,[byte[]](@([Text.Encoding]::ASCII.GetBytes('BARONY LMPV3.2')) + @(0) * 64 + @([BitConverter]::GetBytes($Width)) + @([BitConverter]::GetBytes($Height))) }
    $piece5 = New-MapHeader 5 5
    Set-Content "$kits/cave.json" $kit -Encoding ascii
    Assert-Probe $root 1 'Missing floor kit map game/maps/cave.lmp'
    [IO.File]::WriteAllBytes("$root/game/maps/cave.lmp",(New-MapHeader 18 17))
    foreach ($piece in 'straight','bend','fork','way_in','way_out') {
        foreach ($turn in 0..3) { [IO.File]::WriteAllBytes("$kitMaps/${piece}_$turn.lmp",$piece5) }
    }
    Assert-Probe $root 1 'cave/fork_0_lit.lmp'
    foreach ($turn in 0..3) { [IO.File]::WriteAllBytes("$kitMaps/fork_${turn}_lit.lmp",$piece5) }
    Assert-Probe $root 0 'cave/fork_3_lit.lmp' '--files'
    [IO.File]::WriteAllBytes("$root/game/maps/cave.lmp",(New-MapHeader 17 17))
    Assert-Probe $root 1 'cave.lmp must be at least 18 by 17'
    [IO.File]::WriteAllBytes("$root/game/maps/cave.lmp",(New-MapHeader 18 17))
    [IO.File]::WriteAllBytes("$kitMaps/bend_2.lmp",(New-MapHeader 7 5))
    Assert-Probe $root 1 'bend_2.lmp must be 5 by 5'
    [IO.File]::WriteAllBytes("$kitMaps/bend_2.lmp",[byte[]]@())
    Assert-Probe $root 1 'bend_2.lmp is not a current Barony map'
    [IO.File]::WriteAllBytes("$kitMaps/bend_2.lmp",$piece5)
    Set-Content "$kits/cave.json" ($kit.Replace('"rows":3','"rows":3,"row":3')) -Encoding ascii
    Assert-Probe $root 1 'cave.json kit has an unexpected property'
    Remove-Item "$kits/cave.json","$root/game/maps" -Recurse
    # Enemy variants: a base species with its own numbers, gear and models.
    $enemies = "$root/definitions/enemies"
    $art = "$root/game/models/enemies"
    New-Item -ItemType Directory -Path $enemies,$art -Force | Out-Null
    New-SyntheticSkins $art 1
    $enemy = '{"version":1,"id":"test_brute","base":"goblin","name":"test brute","radius":5,"spawn":{"percent":10,"min_floor":2},"stats":{"hp":90,"str":8},"equipment":{"weapon":"iron_axe"},"inventory":["potion_booze"],"models":{"180":"game/models/enemies/0.vox","181":"game/models/enemies/1.vox"}}'
    Set-Content "$enemies/test_brute.json" $enemy -Encoding ascii
    Assert-Probe $root 0 '^51 34 iron_spear 16 8$'
    foreach ($bad in @(@('"base":"goblin"','"base":"gobbo"','base needs'), @('iron_axe','iron_axxe','invalid equipment'),
        @('potion_booze','potion_bozo','invalid inventory'), @('"hp":90','"hp":"90"','invalid stats'),
        @('enemies/1.vox','enemies/9.vox','missing or invalid model'), @('"radius":5','"radius":50','invalid radius'),
        @('"percent":10','"percent":101','invalid spawn'), @('"radius":5','"size":5','invalid size'),
        @('"radius":5','"parts":{}','invalid parts'),
        @('"radius":5','"remove":["tail"]','invalid remove'), @('"radius":5','"attach":[{"to":"torso"}]','invalid attach'),
        @('"radius":5','"attach":[{"to":"torso","model":"game/models/enemies/0.vox","spin":1}]','invalid attach'))) {
        Set-Content "$enemies/test_brute.json" $enemy.Replace($bad[0],$bad[1]) -Encoding ascii
        Assert-Probe $root 1 $bad[2]
    }
    $dressed = $enemy.Replace('"radius":5','"remove":["left_arm",9],"attach":[{"to":"body","model":"game/models/enemies/0.vox"},{"to":"torso","model":"game/models/enemies/1.vox","offset":[0,0,-3],"scale":[1,1,1.5]}]')
    Set-Content "$enemies/test_brute.json" $dressed -Encoding ascii
    Assert-Probe $root 0 '^51 34 iron_spear 16 8$'
    # A variant's own immunities, damage, sight and sounds in place of its species'.
    $voices = "$root/game/sound/enemies"
    New-Item -ItemType Directory -Path $voices -Force | Out-Null
    Set-Content "$voices/a.wav" 'RIFFsynthetic' -Encoding ascii -NoNewline
    Set-Content "$voices/b.ogg" 'OggSsynthetic' -Encoding ascii -NoNewline
    $tough = $enemy.Replace('"str":8','"str":8,"skill_sword":60').Replace('"radius":5','"immune":["poisoned","bleeding"],"smite_weak":true,"boss":false,"damage_taken":{"sword":0.5,"magic":2},"sight":320,"spell_immune":["polymorph"],"charm_difficulty":3,"xp":{"kill":40,"no_follower_xp":true},"loot":[{"items":["gem_ruby","potion_booze"],"percent":12.5}],"sounds":{"spot":["game/sound/enemies/a.wav","game/sound/enemies/b.ogg"],"idle":"game/sound/enemies/b.ogg","death":["game/sound/enemies/a.wav"],"63":"game/sound/enemies/a.wav"}')
    Set-Content "$enemies/test_brute.json" $tough -Encoding ascii
    Assert-Probe $root 0 '^51 34 iron_spear 16 8$'
    foreach ($bad in @(@('"poisoned"','"poisonned"','invalid immune'), @('"sword":0.5','"sword":-1','invalid damage_taken'),
        @('"sight":320','"sight":99999','invalid sight'), @('"polymorph"','"polly"','invalid spell_immune'),
        @('"kill":40','"kills":40','invalid xp'), @('"skill_sword":60','"skill_swords":60','invalid stats'),
        @('"smite_weak":true','"smite_weak":1','invalid smite_weak'), @('"63":','"sixty":','invalid sounds'),
        @('"gem_ruby"','"gem_rubby"','invalid loot'), @('"percent":12.5','"percent":101','invalid loot'),
        @('"idle":"game/sound/enemies/b.ogg"','"idle":[]','invalid sounds'),
        @('enemies/b.ogg"]','enemies/c.ogg"]','missing or invalid sound'))) {
        Set-Content "$enemies/test_brute.json" $tough.Replace($bad[0],$bad[1]) -Encoding ascii
        Assert-Probe $root 1 $bad[2]
    }
    Set-Content "$voices/b.ogg" 'not a sound' -Encoding ascii
    Set-Content "$enemies/test_brute.json" $tough -Encoding ascii
    Assert-Probe $root 1 'missing or invalid sound'
    Remove-Item $voices -Recurse -Force
    Remove-Item "$enemies/test_brute.json","$art/0.vox","$art/1.vox"
    # Poses, walking and part fitting, on an enemy and as replacements for the stock ones.
    $animDir = "$root/definitions/animations"
    [void][IO.Directory]::CreateDirectory($animDir)
    Copy-Item "$PSScriptRoot/../definitions/animations/humanoid.json" $animDir
    $fitted = '{"version":1,"id":"test_fitted","base":"goblin","walk":{"speed":1.5,"swing":0.5},"adjust":{"183":{"offset":[0,0,-1],"scale":[1,1,1.25]}},"poses":{"melee1":{"phases":[{"moves":[{"channel":"pitch","rate":0.2,"to":0.5}],"then":"finish"}]}}}'
    $speciesEnemies = "$root/definitions/enemies"
    [void][IO.Directory]::CreateDirectory($speciesEnemies)
    Set-Content "$speciesEnemies/test_fitted.json" $fitted -Encoding ascii
    Assert-Probe $root 0 '^51 34 iron_spear 16 8$'
    foreach ($bad in @(@('"speed":1.5','"speed":99','invalid walk'), @('"183"','"tail"','invalid adjust'),
        @('[1,1,1.25]','[1,1]','invalid adjust'), @('"melee1"','"melee9"','invalid pose melee9'),
        @('"channel":"pitch"','"channel":"tilt"','invalid pose melee1'), @('"then":"finish"','"then":"explode"','invalid pose melee1'))) {
        Set-Content "$speciesEnemies/test_fitted.json" $fitted.Replace($bad[0],$bad[1]) -Encoding ascii
        Assert-Probe $root 1 $bad[2]
    }
    Remove-Item "$speciesEnemies/test_fitted.json","$animDir/humanoid.json"
    # Replacements for where a species' limbs attach.
    $bodyDir = "$root/definitions/bodies"
    [void][IO.Directory]::CreateDirectory($bodyDir)
    Copy-Item "$PSScriptRoot/../definitions/bodies/goblin.json","$PSScriptRoot/../definitions/bodies/dryad.json" $bodyDir
    Assert-Probe $root 0 '^51 34 iron_spear 16 8$'
    $goblin = Get-Content "$bodyDir/goblin.json" -Raw
    foreach ($bad in @(@('"right_leg"','"tail"','invalid mount tail'), @('"fit_torso": true','"fit_torso": 1','invalid mount torso'),
        @('"move": [','"shove": [','invalid mount'), @('"body_z"','"body_q"','invalid mount'),
        @('"pivot": 1','"pivot": 99','invalid limbs'), @('"model": 183','"mesh": 183','invalid limbs'),
        @('"walk"','"stroll"','motion needs walk'), @('"speed"','"pace"','invalid motion walk'), @('"bend"','"band"','invalid motion part right_arm'),
        @('"monocle": [','"monocle": [1, ','invalid motion monocle'))) {
        Set-Content "$bodyDir/goblin.json" $goblin.Replace($bad[0],$bad[1]) -Encoding ascii
        Assert-Probe $root 1 $bad[2]
    }
    Remove-Item "$bodyDir/goblin.json","$bodyDir/dryad.json"
    # A replacement for a stock species' numbers.
    $speciesDir = "$root/definitions/species"
    [void][IO.Directory]::CreateDirectory($speciesDir)
    $rat = '{"version":1,"id":"rat","sex":"random","hp":40,"random_hp":"random_maxhp","skill_sword":20,"slot_weapon_chance":50,"roll":{"sides":3,"under":1,"then":{"gold":10},"else":{"gold":0}}}'
    Set-Content "$speciesDir/rat.json" $rat -Encoding ascii
    Assert-Probe $root 0 '^51 34 iron_spear 16 8$'
    foreach ($bad in @(@('"hp":40','"hp":"forty"','invalid hp'), @('skill_sword','skill_swords','invalid skill_swords'),
        @('slot_weapon_chance','slot_tail_chance','invalid slot_tail_chance'), @('"sides":3','"sides":0','invalid roll'),
        @('{"gold":10}','{"sex":"male"}','invalid sex'), @('"sex":"random"','"size":1','invalid size'))) {
        Set-Content "$speciesDir/rat.json" $rat.Replace($bad[0],$bad[1]) -Encoding ascii
        Assert-Probe $root 1 $bad[2]
    }
    Remove-Item "$speciesDir/rat.json"
    $scenery = "$root/game/models/scenery"
    [void][IO.Directory]::CreateDirectory($scenery)
    New-SyntheticSkins $scenery 2
    $abilityArt = "$root/game/models/abilities"
    New-SyntheticSkins $abilityArt 0
    Assert-Probe $root 0 'abilities/0.vox' '--files'
    [IO.File]::WriteAllBytes("$abilityArt/0.vox",[byte[]](0))
    Assert-Probe $root 1 'Invalid package model'
    New-SyntheticSkins $abilityArt 0
    $raceArt = "$root/game/models/player_races/test"
    New-SyntheticSkins $raceArt 0
    Assert-Probe $root 0 'player_races/test/0.vox' '--files'
    [IO.File]::WriteAllBytes("$raceArt/0.vox",[byte[]](0))
    Assert-Probe $root 1 'Invalid package model'
    New-SyntheticSkins $raceArt 0
    Assert-Probe $root 0 'scenery/2.vox' '--files'
    Remove-Item "$scenery/1.vox"
    Assert-Probe $root 1 'scenery/1.vox'
    [IO.File]::WriteAllBytes("$scenery/1.vox",[byte[]](0))
    Assert-Probe $root 1 'scenery/1.vox'
    New-SyntheticSkins $scenery 2
    $items = "$root/definitions/items/scrolls"
    New-Item -ItemType Directory -Path $items -Force | Out-Null
    $scroll = "$items/scroll_magicmapping.json"
    Set-Content $scroll '{"version":1,"id":"scroll_magicmapping","scroll_magic_mapping_base_radius":0,"scroll_magic_mapping_radius_per_beatitude":4}' -Encoding ascii
    Assert-Probe $root 0 '^51 34 iron_spear 0 4$'
    Set-Content $scroll '{"version":1,"id":"scroll_magicmapping"}' -Encoding ascii
    New-Item -ItemType Directory -Path "$root/definitions/dungeons" -Force | Out-Null
    $rules = "$root/definitions/dungeons/floor_rules.json"
    Assert-Probe $root 0 '^100$' '--floor-rules'
    Set-Content $rules '{"version":1,"id":"floor_rules","no_minotaur_floors":[],"baron_ends_classic_run":true,"monster_spawn_percent":120}' -Encoding ascii
    Assert-Probe $root 0 '^120$' '--floor-rules'
    foreach ($bad in '99','201','"120"') {
        Set-Content $rules ('{"version":1,"id":"floor_rules","no_minotaur_floors":[],"baron_ends_classic_run":true,"monster_spawn_percent":' + $bad + '}') -Encoding ascii
        Assert-Probe $root 1 'monster_spawn_percent'
    }
    Remove-Item $rules
    Set-Content "$root/content.json" ($manifest.Replace('api":17','api":18')) -Encoding ascii
    Assert-Probe $root 1 'Incompatible'
    Set-Content "$root/content.json" $manifest -Encoding ascii
    # An ability setting must name a defined class; its number stays reserved without one.
    Move-Item "$classes/captain.json" "$root/absent.json"
    Assert-Probe $root 1 'names no defined class captain'
    Move-Item "$root/absent.json" "$classes/captain.json"
    Assert-Probe $root 0 '^26 cook 27 captain$' '--classes'
    # A third class needs only its definition and a locked number.
    $third = (Get-Content "$classes/cook.json" -Raw).Replace('"id": "cook"', '"id": "tinker"')
    Set-Content "$classes/tinker.json" $third -Encoding ascii
    Assert-Probe $root 1 'classes/tinker has no number'
    $lock = "$root/ids.lock.json"
    $baseLock = Get-Content $lock -Raw
    foreach ($number in 25,27,40) {
        Set-Content $lock ($baseLock.Replace('"captain": 27', "`"captain`": 27, `"tinker`": $number")) -Encoding ascii
        Assert-Probe $root 1 'classes/tinker needs its own number'
    }
    Set-Content $lock ($baseLock.Replace('"captain": 27', '"captain": 27, "gone": 28, "tinker": 29')) -Encoding ascii
    Assert-Probe $root 0 '^26 cook 27 captain 29 tinker$' '--classes'
    # Hiding the base classes from new characters keeps them known to the game.
    Assert-Probe $root 0 '^0 1 1 0$' '--class-choice'
    $choice = "$root/definitions/progression/class_choice.json"
    New-Item -ItemType Directory -Path "$root/definitions/progression" -Force | Out-Null
    foreach ($case in @(@('true','^0 1 1 0$',0), @('false','^26 0 1 0$',0), @('1','base_classes must be true or false',1))) {
        Set-Content $choice ('{"version":1,"id":"class_choice","base_classes":' + $case[0] + '}') -Encoding ascii
        Assert-Probe $root $case[2] $case[1] '--class-choice'
    }
    Remove-Item $choice
    Assert-Probe $root 0 'start 0 0' tinker
    Remove-Item "$classes/tinker.json"
    Set-Content $lock $baseLock -Encoding ascii
    foreach ($bad in @(
        @('"spell_rally"', '"rally"', 'spell name'), @('"hotbar": 2', '"hotbar": 10', 'invalid hotbar'),
        @('"str": 7', '"str": 0', 'str must be'), @('"mp_regen": 1', '"mp_regen": 9', 'mp_regen must be'),
        @('"name": "Captain",', '', 'a class needs name'), @('items/images/', '../', 'icon must be'))) {
        $captain = Get-Content "$classes/captain.json" -Raw
        Set-Content "$classes/captain.json" ($captain.Replace($bad[0], $bad[1])) -Encoding ascii
        Assert-Probe $root 1 $bad[2]
        Set-Content "$classes/captain.json" $captain -Encoding ascii
    }
    Assert-Probe $root 0 '^51 34 iron_spear 16 8$'
    # Added items, sets and loot tables are definitions with locked numbers.
    $gear = "$root/definitions/equipment/accessories"
    $sets = "$root/definitions/sets"
    $loot = "$root/definitions/loot/tables"
    New-Item -ItemType Directory -Path $gear,$sets,$loot -Force | Out-Null
    $ring = '{"version":1,"id":"test_ring","base":"ring_adornment","name":"test ring","tooltip":"one\ntwo","bonuses":{"ac":2,"magic_resist":15}}'
    $charm = $ring.Replace('test_ring','test_charm').Replace('test ring','test charm')
    $set = '{"version":1,"id":"pair","name":"Pair","pieces":["test_ring","test_charm"],"bonuses":{"2":{"mp_regen":50}}}'
    $table = '{"version":1,"id":"finds","chest_percent":4,"min_floor":5,"items":["test_ring"]}'
    Set-Content "$gear/test_ring.json" $ring -Encoding ascii
    Set-Content "$gear/test_charm.json" $charm -Encoding ascii
    Set-Content "$sets/pair.json" $set -Encoding ascii
    Set-Content "$loot/finds.json" $table -Encoding ascii
    Assert-Probe $root 1 'equipment/test_charm has no number'
    Set-Content $lock ($baseLock.TrimEnd().TrimEnd('}') + ',"equipment":{"test_ring":600,"test_charm":601}}') -Encoding ascii
    Assert-Probe $root 0 '600 test_ring ring_adornment 2 15' '--items'
    Assert-Probe $root 0 'pair 2 50' '--items'
    Assert-Probe $root 0 'finds 4 5 1 0 0 0 0' '--items'
    Assert-Probe $root 0 'floors baron 1' '--items'
    $pieces = '{"version":1,"id":"finds","chest_percent":10,"min_floor":0,"set_pieces":true,"monster_percent":0.5,"boss_percent":50,"bosses":["lich","potato king"],"shop_price":10000}'
    Set-Content "$loot/finds.json" $pieces -Encoding ascii
    Assert-Probe $root 0 'finds 10 0 2 5 500 2 10000' '--items'
    foreach ($bad in @(
        @('"monster_percent":0.5', '"monster_percent":0.55', 'steps of 0.1'),
        @('"boss_percent":50', '"boss_percent":101', 'boss_percent'),
        @('"potato king"', '"lich"', 'repeated name'),
        @('"shop_price":10000', '"shop_price":0', 'shop_price'),
        @('"set_pieces":true', '"set_pieces":true,"items":["test_ring"]', 'replaces items'),
        @('"set_pieces":true,', '', 'needs items or set_pieces'))) {
        Set-Content "$loot/finds.json" ($pieces.Replace($bad[0], $bad[1])) -Encoding ascii
        Assert-Probe $root 1 $bad[2]
    }
    Set-Content "$loot/finds.json" $table -Encoding ascii
    New-Item -ItemType Directory -Path "$root/definitions/dungeons" -Force | Out-Null
    $rules = '{"version":1,"id":"floor_rules","no_minotaur_floors":[2,7],"baron_ends_classic_run":false}'
    Set-Content "$root/definitions/dungeons/floor_rules.json" $rules -Encoding ascii
    Assert-Probe $root 0 'floors 2 7 baron 0' '--items'
    foreach ($bad in @(@('[2,7]', '[101]', 'from 0 to 100'), @('false', '0', 'true or false'))) {
        Set-Content "$root/definitions/dungeons/floor_rules.json" ($rules.Replace($bad[0], $bad[1])) -Encoding ascii
        Assert-Probe $root 1 $bad[2]
    }
    Remove-Item "$root/definitions/dungeons/floor_rules.json"
    foreach ($bad in @(
        @("$gear/test_ring.json", $ring, '"ring_adornment"', '"ring_nothing"', 'base must name a stock item'),
        @("$gear/test_ring.json", $ring, '"ac":2', '"wis":2', 'invalid bonus wis'),
        @("$gear/test_ring.json", $ring, '"bonuses"', '"effects"', 'unexpected property effects'),
        @("$sets/pair.json", $set, '"test_charm"]', '"test_crown"]', 'unknown or repeated item'),
        @("$sets/pair.json", $set, '"2":', '"3":', 'keyed by a number of pieces'),
        @("$loot/finds.json", $table, '"chest_percent":4', '"chest_percent":101', 'from 0 to 100'))) {
        Set-Content $bad[0] ($bad[1].Replace($bad[2], $bad[3])) -Encoding ascii
        Assert-Probe $root 1 $bad[4]
        Set-Content $bad[0] $bad[1] -Encoding ascii
    }
    # Spells, teaching books, casting scrolls and the pace settings.
    New-Item -ItemType Directory -Path "$root/definitions/spells","$root/definitions/progression" -Force | Out-Null
    $spell = '{"version":1,"id":"test_curse","base":"spell_shadow_tag","name":"Curse","tooltip":"a\nb","mana":9}'
    $book = '{"version":1,"id":"test_book","base":"spellbook_shadow_tag","name":"book","tooltip":"t","teaches":"spell_test_curse","bonuses":{"phys_resist":10}}'
    $pace = '{"version":1,"id":"tinkering","learn_rate_percent":200,"novice_chance_percent":10}'
    Set-Content "$root/definitions/spells/test_curse.json" $spell -Encoding ascii
    Set-Content "$gear/test_book.json" $book -Encoding ascii
    Set-Content "$root/definitions/progression/tinkering.json" $pace -Encoding ascii
    $current = Get-Content $lock -Raw
    Assert-Probe $root 1 'spells/test_curse has no number'
    Set-Content $lock ($current.Replace('"test_charm":601}', '"test_charm":601,"test_book":602},"spells":{"test_curse":226}')) -Encoding ascii
    Assert-Probe $root 0 '602 test_book spellbook_shadow_tag 0 0' '--items'
    foreach ($bad in @(
        @("$root/definitions/spells/test_curse.json", $spell, '"mana":9', '"mana":0', 'mana'),
        @("$root/definitions/spells/test_curse.json", $spell, '"mana":9', '"mana":9,"skill":101', 'skill must be from 0 to 100'),
        @("$root/definitions/spells/test_curse.json", $spell, '"mana":9', '"mana":9,"script_only":true', 'needs the base spell_trolls_blood'),
        @("$gear/test_book.json", $book, 'spell_test_curse', 'spell_nothing', 'teaches'),
        @("$gear/test_book.json", $book, '"teaches":"spell_test_curse"', '"casts":"spell_fireball"', 'casts'),
        @("$root/definitions/progression/tinkering.json", $pace, '200', '50', 'learn_rate_percent'))) {
        Set-Content $bad[0] ($bad[1].Replace($bad[2], $bad[3])) -Encoding ascii
        Assert-Probe $root 1 $bad[4]
        Set-Content $bad[0] $bad[1] -Encoding ascii
    }
    # A script-only area spell and a status effect that scripts set.
    Set-Content "$root/definitions/spells/test_curse.json" ($spell.Replace('spell_shadow_tag', 'spell_trolls_blood').Replace('"mana":9', '"mana":9,"skill":65,"script_only":true')) -Encoding ascii
    New-Item -ItemType Directory -Path "$root/definitions/effects" -Force | Out-Null
    $status = '{"version":1,"id":"test_glow","name":"Glow","tooltip":"t","icon":"items/images/a.png"}'
    Set-Content "$root/definitions/effects/test_glow.json" $status -Encoding ascii
    Assert-Probe $root 1 'effects/test_glow has no number'
    $numberedLock = Get-Content $lock -Raw
    Set-Content $lock ($numberedLock.Replace('"spells":{', '"effects":{"test_glow":136},"spells":{')) -Encoding ascii
    Assert-Probe $root 0 '602 test_book spellbook_shadow_tag 0 0' '--items'
    Set-Content "$root/definitions/effects/test_glow.json" ($status.Replace('a.png', 'a.gif')) -Encoding ascii
    Assert-Probe $root 1 'icon must be a game image path'
    Remove-Item "$root/definitions/effects" -Recurse
    Remove-Item "$root/definitions/spells/test_curse.json","$gear/test_book.json","$root/definitions/progression/tinkering.json"
    Set-Content $lock $current -Encoding ascii
    New-Item -ItemType Directory -Path "$root/lua/abilities/shared" -Force | Out-Null
    $worn = "$root/lua/abilities/shared/worn.lua"
    Set-Content $worn 'on("equipment_changed", function(e) assert(e.unit:set_count("pair") == 2) end)' -Encoding ascii
    Assert-Probe $root 0 '^51 34 iron_spear 16 8$'
    Set-Content $worn 'on("before_durability_loss", { set = "pair" }, function(e) e.cancel = e.unit:worn("test_ring") == 1 end)' -Encoding ascii
    $result = & $Probe $root '--gear' test_ring 1 -99 2 0
    if ("$result" -notmatch 'cancel 1$') { throw "Durability event did not cancel: $result" }
    foreach ($bad in 'e.cancel = 1', 'e.unit:worn("test_nothing")') {
        Set-Content $worn "on(`"before_durability_loss`", function(e) $bad end)" -Encoding ascii
        $result = @(& $Probe $root '--gear' test_ring 1 -99 2 0)
        if ("$result" -notmatch 'worn\.lua.*disabled.*cancel 0') { throw "Bad durability handler was not isolated: $result" }
    }
    Set-Content $worn @'
on("before_damage", function(e) if e.blocked and e.type == "melee" then e.amount = e.amount // 10 end end)
on("spell_hit", { spell = "spell_test" }, function(e) assert(e.target.exists); e.target:damage(e.power // 20, e.unit) end)
on("meal_buff", { item = "food_tin" }, function(e) e.unit:heal(1000) end)
on("meal_buff", function(e) assert(e.effect == "hp_regen" and e.strength == 1); e.unit:restore_mp(e.ticks // 10) end)
on("update", function(e) e.unit:set_modifier("guard", { phys_resist = 20 }, 100); e.unit:spend_mp(1) end)
'@ -Encoding ascii
    $result = & $Probe $root '--events' - spell_test 200 3
    if ("$result" -cne 'amount 10 hp 0 mp 2 harm 5 resist 20') { throw "New events: $result" }
    # The healing bonus reaches scripts, and a status can be set, read and ended.
    Set-Content $worn @'
on("update", function(e)
  assert(e.unit:healing_received() == 100)
  e.unit:set_modifier("mend", { healing = 24 }, 10)
  assert(e.unit:healing_received() == 124)
  e.unit:set_status("glow", 2, 50)
  assert(e.unit:has_effect("glow") == 2)
  e.unit:set_status("glow", 0)
  assert(e.unit:has_effect("glow") == nil)
  e.unit:heal(8)
  e.unit:clear_modifier("mend")
end)
'@ -Encoding ascii
    $result = & $Probe $root '--events' - - 1 1
    if ("$result" -notmatch 'hp 8 ') { throw "Healing bonus or statuses: $result" }
    # Timers: a timeout runs once, an interval repeats until it clears itself, a cleared
    # timeout never runs and a failing callback is stopped without affecting the others.
    Set-Content $worn @'
on("update", function(e)
  local unit, count, repeating = e.unit, 0, nil
  set_timeout(3, function() unit:heal(100) end)
  repeating = set_interval(2, function()
    count = count + 1
    unit:restore_mp(1)
    if count == 3 then clear_interval(repeating) end
  end)
  clear_timeout(set_timeout(1, function() unit:heal(7) end))
  set_interval(1, function() error("boom") end)
  clear_timeout(nil)
end)
'@ -Encoding ascii
    foreach ($case in @(@(2,'hp 0 mp 1'), @(3,'hp 100 mp 1'), @(20,'hp 100 mp 3'))) {
        $result = @(& $Probe $root '--timers' $case[0])
        if ($result[-1] -cne $case[1] -or @($result -match 'timer stopped.*boom').Count -ne 1) { throw "Timers after $($case[0]) ticks: $result" }
    }
    Set-Content $worn 'set_timeout(1, function() end)' -Encoding ascii
    Assert-Probe $root 1 'timers can only be started from a handler'
    # Targeting: a script hears who hurt a monster and turns the monster on someone else.
    Set-Content $worn @'
local hurt = {}
on("monster_damaged", { monster = "goblin" }, function(e)
  if e.type == "melee" and e.attacker then hurt[e.unit.id] = e.amount end
end)
on("monster_target", function(e)
  if hurt[e.unit.id] ~= 10 or e.distance ~= 2 or e.unit:target().id ~= e.target.id then return end
  for _, other in ipairs(e.unit:enemies(8)) do
    if other.id ~= e.target.id then e.unit:set_target(other, 150) end
  end
end)
'@ -Encoding ascii
    $result = & $Probe $root '--targeting'
    if ("$result" -cne 'target 101 hold 150') { throw "Script targeting: $result" }
    Set-Content $worn 'on("monster_target", function(e) e.unit:set_target(e.target, -1) end)' -Encoding ascii
    $result = @(& $Probe $root '--targeting')
    if ($result[0] -notmatch 'worn\.lua.*disabled' -or $result[-1] -cne 'target 1 hold 0') { throw "Bad hold was not isolated: $result" }
    # The team's threat rules run against the same world: two to choose from, one picked and held.
    Copy-Item -LiteralPath "$PSScriptRoot/../../Barony-Content/lua/events/threat.lua" -Destination $worn -Force
    $result = @(& $Probe $root '--targeting')
    if ($result -match 'disabled' -or $result[-1] -cnotmatch '^target (1|101) hold 75$') { throw "Threat rules: $result" }
    Set-Content $worn '' -Encoding ascii
    # The built-in kobold special: it borrows a spellbook and puts it back after the next
    # attack, or when it cannot act, waits too long or the engine cancels.
    Set-Content $worn '' -Encoding ascii
    foreach ($case in @(@('-','held 1 released 0 acting 1 cooldown 250'), @('a','held 1 released 1 acting 0 cooldown 250'),
        @('x','held 1 released 1 acting 0 cooldown 250'), @('t','held 1 released 1 acting 0 cooldown 250'),
        @('saa','held 1 released 1 acting 0 cooldown 250'))) {
        $result = & $Probe $root '--monster' kobold $case[0]
        if ("$result" -cne $case[1]) { throw "Kobold special, step $($case[0]): $result" }
    }
    Set-Content $worn 'on("monster_attack", { variant = "test_brute" }, function(e) e.unit:set_cooldown(7) end)' -Encoding ascii
    $result = & $Probe $root '--monster' 'goblin:test_brute' '-'
    if ("$result" -cne 'held 0 released 0 acting 0 cooldown 7') { throw "Variant filter: $result" }
    $result = & $Probe $root '--monster' goblin '-'
    if ("$result" -cne 'held 0 released 0 acting 0 cooldown 0') { throw "Variant filter matched a stock goblin: $result" }
    $result = & $Probe $root '--monster' 'kobold:test_shaman' '-'
    if ("$result" -cne 'held 1 released 0 acting 1 cooldown 250') { throw "A variant lost its base special: $result" }
    Set-Content $worn '' -Encoding ascii
    $result = & $Probe $root '--monster' goblin '-'
    if ("$result" -cne 'held 0 released 0 acting 0 cooldown 0') { throw "Kobold special ran for a goblin: $result" }
    # Content runs before the built-in script. A failed action releases its item and the built-in takes over.
    Set-Content $worn 'on("monster_attack", { monster = "kobold" }, function(e) e.unit:act(function(act) act:hold("spellbook"); error("boom") end) end)' -Encoding ascii
    $result = @(& $Probe $root '--monster' kobold '-')
    if ($result[0] -notmatch 'action stopped.*boom' -or $result[1] -cne 'held 2 released 1 acting 1 cooldown 250') { throw "Failing action: $result" }
    # The built-in golem slam, and content deciding the attack before it.
    Set-Content $worn '' -Encoding ascii
    $result = & $Probe $root '--monster' crystalgolem '-'
    if ("$result" -cne 'held 0 released 0 acting 0 cooldown 150 attack slam') { throw "Golem slam: $result" }
    Set-Content $worn 'on("monster_attack", { monster = "crystalgolem" }, function(e) e.attack = "swing" end)' -Encoding ascii
    $result = & $Probe $root '--monster' crystalgolem '-'
    if ("$result" -cne 'held 0 released 0 acting 0 cooldown 0 attack swing') { throw "Golem override: $result" }
    Set-Content $worn 'on("monster_attack", function(e) e.attack = "bite" end)' -Encoding ascii
    $result = @(& $Probe $root '--monster' crystalgolem '-')
    if ($result[0] -notmatch 'worn\.lua.*disabled' -or $result[-1] -notmatch 'attack slam$') { throw "Bad attack value: $result" }
    # monster_sound: a script picks by variant and moment, may silence, and is dropped if it picks badly.
    Set-Content $worn 'on("monster_sound", { variant = "test_brute" }, function(e) local list = ({ spot = { 7, 8 }, idle = { false } })[e.moment]; if list then e.sound = list[math.random(#list)] end end)' -Encoding ascii
    foreach ($case in @(@('test_brute','spot','7 8 7 8 7 '), @('test_brute','idle','-1 -1 -1 -1 -1 '), @('test_brute','death','999 999 999 999 999 '),
        @('test_other','spot','999 999 999 999 999 '))) {
        $result = & $Probe $root '--sound' $case[0] $case[1]
        if ("$result" -cne $case[2]) { throw "Monster sound $($case[0]) $($case[1]): $result" }
    }
    Set-Content $worn 'on("monster_sound", function(e) e.sound = 20000 end)' -Encoding ascii
    $result = @(& $Probe $root '--sound' test_brute spot)
    if ($result[0] -notmatch 'worn\.lua.*disabled' -or $result[-1] -cne '999 999 999 999 999 ') { throw "Bad sound number: $result" }
    # The built-in goatman special: hold, throw on the next attack, then skip one to re-arm.
    Set-Content $worn '' -Encoding ascii
    foreach ($case in @(@('-','held 1 released 0 acting 1 cooldown 0'), @('t','held 1 released 0 acting 1 cooldown 0'),
        @('a','held 1 released 0 acting 1 cooldown 350'), @('aa','held 1 released 1 acting 0 cooldown 350 skipped'),
        @('x','held 1 released 1 acting 0 cooldown 0'), @('at','held 1 released 1 acting 0 cooldown 350'))) {
        $result = & $Probe $root '--monster' goatman $case[0]
        if ("$result" -cne $case[1]) { throw "Goatman special, step $($case[0]): $result" }
    }
    Remove-Item $worn,"$gear/test_ring.json","$gear/test_charm.json","$sets/pair.json","$loot/finds.json"
    Set-Content $lock $baseLock -Encoding ascii
    # Scripts: events, filters, data, the sandbox, limits and failure isolation.
    $scripts = "$root/lua/abilities/shared/examples"
    $data = "$root/definitions/training/bonus"
    New-Item -ItemType Directory -Path $scripts,$data -Force | Out-Null
    $lua = "$scripts/focus.lua"
    $good = @'
local extra = content.get("training/extra")
on("run_start", { class = "wizard" }, function(e)
  e.unit:add_max_hp(3)
  e.unit:add_max_mp(extra.tiers[1].bonus)
end)
'@
    Set-Content $lua $good -Encoding ascii
    Assert-Probe $root 1 'focus.lua.*missing data reference training/extra'
    Set-Content "$data/extra.json" '{"version":1,"id":"extra","tiers":[{"bonus":7}]}' -Encoding ascii
    Assert-Probe $root 0 'start 3 7 rally 0 0 ration 1' wizard
    Assert-Probe $root 0 'start 0 0' warrior
    Set-Content $lua ($good.Replace('training/extra','definitions/training/bonus/extra.json')) -Encoding ascii
    Assert-Probe $root 0 'start 3 7' wizard
    foreach ($invalidPath in 'definitions/training/bonus/Extra.json','../extra.json','definitions/training/../training/bonus/extra.json') {
        Set-Content $lua ($good.Replace('training/extra',$invalidPath)) -Encoding ascii
        Assert-Probe $root 1 'missing data reference'
    }
    New-Item -ItemType Directory -Path "$root/patches/balance/traits","$root/game/images/Spell Icons" -Force | Out-Null
    Set-Content "$root/patches/balance/traits/extra.json" '{"tiers":[{"bonus":11}]}' -Encoding ascii
    Set-Content $lua ($good.Replace('training/extra','patches/balance/traits/extra.json')) -Encoding ascii
    Assert-Probe $root 0 'start 3 11' wizard
    Set-Content $lua $good -Encoding ascii
    [IO.File]::WriteAllBytes("$root/game/images/Spell Icons/demo-icon.png",[byte[]](0,255,13,10))
    Assert-Probe $root 0 'game/images/Spell Icons/demo-icon.png' '--files'
    Assert-Probe $root 0 'definitions/items/scrolls/scroll_magicmapping.json' '--files'
    Set-Content "$scripts/restore.lua" 'on("spell_cast", { spell = "rally" }, function(e) e.unit:restore_mp(8.9); e.unit:heal(e.unit.max_hp * 0.1) end)' -Encoding ascii
    Set-Content "$scripts/lunch.lua" 'on("before_consume", { class = "cook", category = "ration" }, function(e) e.minutes = 6 end)' -Encoding ascii
    # A later priority sees the earlier change, whatever the file names say.
    Set-Content "$scripts/after.lua" 'on("before_consume", { item = "food_ration_spicy" }, function(e) e.minutes = e.minutes + 1 end, 1)' -Encoding ascii
    Assert-Probe $root 0 'start 3 7 rally 3 8 ration 7' wizard

    # Modifiers, auras and the strength of a buff.
    Set-Content "$scripts/aura.lua" @'
on("update", { class = "captain" }, function(e)
  local captain = e.unit
  captain:set_modifier("rally/" .. captain.id, { ac = 3 }, e.ticks * 2)
  for _, ally in ipairs(captain:allies()) do
    if captain:distance_to(ally) <= 8 then
      ally:set_modifier("presence/" .. captain.id, { ac = (captain.ac - captain:modifier_total("ac", "rally/")) // 4 })
    else
      ally:set_modifier("presence/" .. captain.id, { ac = 1 })
      ally:clear_modifier("presence/" .. captain.id)
    end
  end
  local banner = captain:banner()
  assert(banner and captain:distance_to(banner) == 5)
end)
on("before_consume", function(e) e.strength = 2 end)
'@ -Encoding ascii
    Assert-Probe $root 0 'ration 7 strength 2 ac 3 4 0' wizard
    foreach ($bad in 'e.unit:set_modifier("", { ac = 1 })', 'e.unit:set_modifier("a", { wis = 1 })',
            'e.unit:set_modifier("a", { ac = 1.5 })', 'e.unit:set_modifier("a", { ac = 1000 })',
            'e.unit:set_modifier("a", { ac = 1 }, -1)', 'e.unit:modifier_total("wis")', 'e.unit:distance_to({})') {
        Set-Content "$scripts/aura.lua" "on(`"update`", function(e) $bad end)" -Encoding ascii
        Assert-Probe $root 0 'aura\.lua.*update disabled' wizard
    }
    Remove-Item "$scripts/aura.lua"

    # Broken files and unknown subscriptions reject the package.
    foreach ($bad in 'on(', 'os.time()', 'io.open("x")', 'require("x")', 'pcall(function() end)',
            'setmetatable({}, {})', 'load("return 1")', 'while true do end', 'local x = "abc"; for i=1,30 do x=x..x end',
            'on("unknown", function() end)', 'on("run_start", { class = "wizrad" }, function() end)',
            'on("run_start", { spell = "rally" }, function() end)', 'on("run_start", 5)') {
        Set-Content $lua $bad -Encoding ascii
        Assert-Probe $root 1 'focus.lua'
    }
    # A broken handler logs once, is disabled and leaves the others and its event fields alone.
    foreach ($bad in 'e.minutes = 0', 'e.minutes = 101', 'e.strength = 3', 'e.minutes = 50; e.strength = 0', 'e.minutes = 1.5', 'e.minutes = "8"', 'e.minutes = 50; error("boom")',
            'e.minutes = 50; while true do end', 'local x = "abc"; for i=1,30 do x=x..x end', 'e.unit:heal(-1)',
            'e.unit:heal(1000)', 'e.unit.missing()', 'on("run_start", function() end)', 'leaked()') {
        Set-Content $lua "on(`"before_consume`", function(e) $bad end)" -Encoding ascii
        $output = @(& $Probe $root wizard)
        if ($LASTEXITCODE -or @($output -match '^log .*focus\.lua.*disabled').Count -ne 1 -or
            @($output -match '^start 0 0 rally 3 8 ration 7 strength 1 ac 0 0 0$').Count -ne 2) {
            throw "Broken handler was not isolated: $bad gave $output"
        }
    }
    # Globals stay within one script, and a unit handle stops working once its unit is gone.
    Set-Content $lua 'kept = 1; on("run_start", function(e) who = e.unit end); on("spell_cast", function() who:heal(1) end)' -Encoding ascii
    Set-Content "$scripts/other.lua" 'on("run_start", function() assert(kept == nil) end)' -Encoding ascii
    Assert-Probe $root 0 'focus\.lua.*spell_cast disabled.*unit no longer exists' wizard
    Remove-Item "$scripts/other.lua"
    Set-Content $lua $good -Encoding ascii

    New-Item -ItemType Directory -Path "$root/definitions/abilities/passives" -Force | Out-Null
    $stale = "$root/definitions/abilities/passives/focus.json"
    Set-Content $stale '{"version":1,"id":"focus"}' -Encoding ascii
    Assert-Probe $root 1 'behavior belongs in lua'
    Remove-Item $stale
    Copy-Item $rally "$root/definitions/abilities/rally.json"
    Assert-Probe $root 1 'Duplicate definition'
    # Exercise recovery and leave the last native process status successful for GitHub's pwsh runner.
    Remove-Item "$root/definitions/abilities/rally.json"
    Assert-Probe $root 0 'start 3 7 rally 3 8 ration 7' wizard
    if (!$FixturesOnly) {
        $package = & "$PSScriptRoot/Validate-Content.ps1" -ContentRoot $ContentRoot
        $candidate = $package.Root
        if (!$package.Enabled) {
            # Enable only a disposable copy for the same preflight as an active package.
            $candidate = "$root/disabled"
            foreach ($file in $package.Files) {
                $dest = Join-Path $candidate $file
                [void][IO.Directory]::CreateDirectory((Split-Path $dest))
                Copy-Item -LiteralPath (Join-Path $package.Root $file) -Destination $dest
            }
            $meta = Get-Content "$candidate/content.json" -Raw | ConvertFrom-Json
            $meta.enabled = $true
            $meta | ConvertTo-Json -Compress | Set-Content "$candidate/content.json" -Encoding ascii
        }
        Assert-Probe $candidate 0 '^\d+ \d+ [a-z0-9_]+ \d+ \d+$'
        Assert-Paths $candidate $package.Files
        Write-Host "PASS: PhysFS opened all $($package.Files.Count) runtime files in the launch inventory."
        # The package may list its own gear script cases: item, blessing, ally's blessing (-99 wears
        # none), set pieces, random roll and the expected probe output.
        $casePath = Join-Path $package.Root 'tests/gear_cases.json'
        if (Test-Path -LiteralPath $casePath) {
            foreach ($case in (Get-Content -LiteralPath $casePath -Raw | ConvertFrom-Json).cases) {
                $result = & $Probe $candidate '--gear' $case.item $case.blessing $case.ally $case.pieces $case.roll
                if ($LASTEXITCODE -or "$result" -cne $case.expect) { throw "Gear scripts: $($case.item) $($case.blessing) gave $result" }
            }
        }
        # Its event cases run the scripts against the stand-in world in probe.cpp.
        $casePath = Join-Path $package.Root 'tests/hand_cases.json'
        if (Test-Path -LiteralPath $casePath) {
            foreach ($case in (Get-Content -LiteralPath $casePath -Raw | ConvertFrom-Json).cases) {
                $result = & $Probe $candidate '--hands' $case.weapon $case.offhand $case.cursed $case.changed
                if ($LASTEXITCODE -or "$result" -cne $case.expect) { throw "Hand scripts: $($case.weapon) $($case.offhand) gave $result" }
            }
        }
        $casePath = Join-Path $package.Root 'tests/event_cases.json'
        if (Test-Path -LiteralPath $casePath) {
            foreach ($case in (Get-Content -LiteralPath $casePath -Raw | ConvertFrom-Json).cases) {
                $result = & $Probe $candidate '--events' $case.item $case.spell $case.target $case.updates
                if ($LASTEXITCODE -or "$result" -cne $case.expect) { throw "Event scripts: $($case.item) $($case.spell) gave $result" }
            }
        }
        Test-ContentFolders $package.Root "$root/layout"
    }
    Write-Host 'PASS: native mounts, nested data, all script events, limits, lobby compatibility and invalid packages.'
} finally {
    $path = Get-Item -LiteralPath $root
    if ($path.Parent.FullName -eq (Get-Item $tempRoot).FullName -and $path.Name -match '^Barony-Native-[a-f0-9]{32}$') {
        Remove-Item -LiteralPath $path.FullName -Recurse -Force
    }
}
