[CmdletBinding()]
param([string]$ContentRoot, [switch]$CheckSchemas)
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
    # Typed documents are flat. Restrict the token set before ConvertFrom-Json
    # can silently accept comments, trailing commas or duplicate properties.
    $key = '"[a-z_][a-z0-9_]*"'
    $value = '(?:"[a-zA-Z0-9_./-]+"|0|-?[1-9][0-9]*|true|false)'
    $pair = "$key\s*:\s*$value"
    if ($raw -cmatch '[^\x20-\x7e\r\n\t]' -or $raw -cnotmatch "^\s*\{\s*$pair(?:\s*,\s*$pair)*\s*\}\s*$") {
        throw "Expected a flat JSON object in UTF-8 without BOM: $Path"
    }
    $names = @([regex]::Matches($raw, '"([a-z_][a-z0-9_]*)"\s*:') | ForEach-Object { $_.Groups[1].Value })
    $expected = $Fields + @($Optional | Where-Object { $names -ccontains $_ })
    if ($names.Count -ne $expected.Count -or (Compare-Object $expected $names -CaseSensitive)) {
        throw "Unexpected, missing or duplicate property in $Path"
    }
    $raw | ConvertFrom-Json
}

# Class definitions, mirroring readClass in content/ContentManager.cpp.
$skillNames = @('lockpicking','stealth','trading','appraisal','thaumaturgy','leadership','mysticism','sorcery','ranged','sword','mace','axe','polearm','shield','unarmed','alchemy')
$attributeNames = @('str','dex','con','int','per','chr')
$statusNames = @('broken','decrepit','worn','serviceable','excellent')

function Get-ItemNames {
    # A packaged copy of these scripts has no engine source; the game checks names itself.
    $source = Join-Path $PSScriptRoot '..\src\entity_shared.cpp'
    if (!(Test-Path -LiteralPath $source)) { return }
    $table = [regex]::Match((Get-Content -LiteralPath $source -Raw), '(?s)itemNameStrings\[NUM_ITEM_STRINGS\]\[32\]\s*=\s*\{(.*?)\};')
    if (!$table.Success) { throw 'Could not read the engine item table.' }
    [regex]::Matches($table.Groups[1].Value, '"([^"]*)"') | ForEach-Object { $_.Groups[1].Value } |
        Where-Object { $_ -cnotin 'NULL','spell_item' }
}

function Assert-Keys($Object, [string[]]$Allowed, [string]$Where) {
    if ($Object -isnot [pscustomobject]) { throw "$Where must be an object" }
    foreach ($name in @($Object.PSObject.Properties | ForEach-Object { $_.Name })) {
        if ($Allowed -cnotcontains $name) { throw "Unexpected property $name in $Where" }
    }
}

function Assert-Whole($Value, [int]$Low, [int]$High, [string]$Where) {
    if (($Value -isnot [int] -and $Value -isnot [long]) -or $Value -lt $Low -or $Value -gt $High) {
        throw "$Where must be an integer from $Low through $High."
    }
}

function Assert-Text($Value, [int]$Max, [string]$Pattern, [string]$Where) {
    if ($Value -isnot [string] -or !$Value.Length -or $Value.Length -gt $Max -or $Value -cnotmatch $Pattern) {
        throw "Invalid $Where"
    }
}

# Engine spell names, read from the source like the item names.
function Get-SpellNames {
    $source = Join-Path $PSScriptRoot '..\src\magic\setupSpells.cpp'
    if (!(Test-Path -LiteralPath $source)) { return }
    [regex]::Matches((Get-Content -LiteralPath $source -Raw), '"(spell_[a-z0-9_]+)"') | ForEach-Object { $_.Groups[1].Value }
}

# One schema describes every class.
function Assert-ClassDefinition([string]$Path, [string]$Id, [string[]]$ItemNames, [string[]]$SpellNames) {
    Assert-PlainEntry $Path
    $record = Get-Content -LiteralPath $Path -Raw -Encoding UTF8 | ConvertFrom-Json
    $required = @('version','id','name','description','icon','hp','mp','attributes','skills','items','growth','vitals')
    Assert-Keys $record ($required + 'cooking','ratings','spells','rune_cost') $Path
    foreach ($name in $required) {
        if (!$record.PSObject.Properties[$name]) { throw "Missing $name in $Path" }
    }
    if ($record.id -isnot [string] -or $record.id -cne $Id -or ($record.version -isnot [int] -and $record.version -isnot [long]) -or $record.version -ne 1) {
        throw "Invalid class id or version in $Path"
    }
    Assert-Text $record.name 24 '^[ -$&-~]+$' "$Path name"
    Assert-Text $record.description 512 '^[ -~\n]+$' "$Path description"
    Assert-Text $record.icon 128 '^(?!/)(?!.*\.\.)[ -~]+\.png$' "$Path icon"
    Assert-Whole $record.hp 1 999 "$Path hp"
    Assert-Whole $record.mp 0 999 "$Path mp"
    Assert-Keys $record.attributes $attributeNames "$Path attributes"
    foreach ($entry in $record.attributes.PSObject.Properties) { Assert-Whole $entry.Value -10 10 "$Path $($entry.Name)" }
    Assert-Keys $record.skills $skillNames "$Path skills"
    foreach ($entry in $record.skills.PSObject.Properties) { Assert-Whole $entry.Value 0 100 "$Path $($entry.Name)" }
    foreach ($group in @(@('growth', $attributeNames, 20), @('vitals', @('hp','mp','hp_regen','mp_regen'), 5))) {
        $value = $record.($group[0])
        Assert-Keys $value $group[1] "$Path $($group[0])"
        foreach ($name in $group[1]) {
            if (!$value.PSObject.Properties[$name]) { throw "Missing $($group[0]) $name in $Path" }
            Assert-Whole $value.$name 1 $group[2] "$Path $($group[0]) $name"
        }
    }
    if ($record.items -isnot [array] -or $record.items.Count -gt 32) { throw "$Path items must be a list of at most 32" }
    foreach ($item in $record.items) {
        Assert-Keys $item @('item','status','count','appearance','hotbar','equip') "$Path items"
        if (!$item.PSObject.Properties['item'] -or $item.item -isnot [string]) { throw "Each entry of items needs an item name in $Path" }
        if ($ItemNames -and $ItemNames -cnotcontains $item.item) { throw "Unknown item $($item.item) in $Path" }
        foreach ($entry in $item.PSObject.Properties) {
            $where = "$Path $($item.item) $($entry.Name)"
            switch -CaseSensitive ($entry.Name) {
                'status' { if ($statusNames -cnotcontains $entry.Value) { throw "Invalid $where" } }
                'count' { Assert-Whole $entry.Value 1 100 $where }
                'appearance' { Assert-Whole $entry.Value 0 999 $where }
                'hotbar' { Assert-Whole $entry.Value 0 9 $where }
                'equip' { if ($entry.Value -isnot [bool]) { throw "Invalid $where" } }
            }
        }
    }
    if ($record.PSObject.Properties['spells']) {
        if ($record.spells -isnot [array] -or $record.spells.Count -gt 16) { throw "$Path spells must be a list of at most 16" }
        foreach ($spell in $record.spells) {
            Assert-Keys $spell @('spell','hotbar') "$Path spells"
            Assert-Text $spell.spell 63 '^spell_[a-z0-9_]+$' "$Path spell"
            if ($SpellNames -and $SpellNames -cnotcontains $spell.spell) { throw "Unknown spell $($spell.spell) in $Path" }
            if ($spell.PSObject.Properties['hotbar']) { Assert-Whole $spell.hotbar 0 9 "$Path $($spell.spell) hotbar" }
        }
    }
    if ($record.PSObject.Properties['rune_cost']) { Assert-Whole $record.rune_cost 1 9999 $Path }
    if ($record.PSObject.Properties['cooking']) {
        Assert-Keys $record.cooking @('rations','torches') "$Path cooking"
        foreach ($entry in $record.cooking.PSObject.Properties) { Assert-Whole $entry.Value 1 4 "$Path $($entry.Name)" }
    }
    if ($record.PSObject.Properties['ratings']) {
        Assert-Keys $record.ratings ($attributeNames + 'survival','complexity') "$Path ratings"
        foreach ($entry in $record.ratings.PSObject.Properties) {
            if ($entry.Name -cin 'survival','complexity') { Assert-Whole $entry.Value 1 5 "$Path $($entry.Name)" }
            elseif (@('bad','poor','average','decent','good') -cnotcontains $entry.Value) { throw "Invalid $Path rating $($entry.Name)" }
        }
    }
}

# ids.lock.json pins each added class and item to a number; the engine refuses one without.
# New definitions get the next free number here. Numbers are never reused.
function Update-Ids {
    $path = Join-Path $root 'ids.lock.json'
    $lock = $null
    if (Test-Path -LiteralPath $path) {
        Assert-PlainEntry $path
        $lock = Get-Content -LiteralPath $path -Raw -Encoding UTF8 | ConvertFrom-Json
        Assert-Keys $lock (@('version') + @($numbered.Keys)) $path
        if ($lock.version -ne 1) { throw "Invalid version in $path" }
    }
    $sections = @()
    $changed = $false
    foreach ($category in $numbered.Keys) {
        $first, $last = $numbered[$category]
        $taken = [ordered]@{}
        if ($lock -and $lock.PSObject.Properties[$category]) {
            foreach ($entry in $lock.$category.PSObject.Properties | Sort-Object Value) {
                Assert-Whole $entry.Value $first $last "$path $($entry.Name)"
                if (@($taken.Values) -contains $entry.Value) { throw "Two $category share number $($entry.Value) in $path" }
                $taken[$entry.Name] = $entry.Value
            }
        }
        $folder = Join-Path $root "definitions/$category"
        $new = @(if (Test-Path -LiteralPath $folder) {
            Get-ChildItem -LiteralPath $folder -Recurse -File -Filter '*.json' |
                # A spell definition without a base only changes a stock spell, which has a number.
                Where-Object { $category -cne 'spells' -or (Get-Content -LiteralPath $_.FullName -Raw -Encoding UTF8 | ConvertFrom-Json).PSObject.Properties['base'] } |
                ForEach-Object { $_.BaseName } | Sort-Object |
                Where-Object { @($taken.Keys) -cnotcontains $_ -and $_ -cmatch '^[a-z][a-z0-9_]*$' }
        })
        if ($new) {
            if ($CheckSchemas) { throw "No number in ids.lock.json for: $new. Run Validate-Content.ps1 and commit the file." }
            $next = $first
            foreach ($value in @($taken.Values)) { $next = [Math]::Max($next, $value + 1) }
            foreach ($id in $new) {
                if ($next -gt $last) { throw "No free $category number for $id" }
                $taken[$id] = $next++
                Write-Warning "ids.lock.json: $category/$id is number $($taken[$id]). Commit the file."
            }
            $changed = $true
        }
        if ($taken.Count) {
            $lines = @($taken.Keys | ForEach-Object { "    `"$_`": $($taken[$_])" }) -join ",`n"
            $sections += "  `"$category`": {`n$lines`n  }"
        }
    }
    if ($changed) {
        $body = (@('  "version": 1') + $sections) -join ",`n"
        [IO.File]::WriteAllText($path, "{`n$body`n}`n", [Text.UTF8Encoding]::new($false))
    }
}

# Items, sets and loot tables, mirroring loadItems in content/ContentManager.cpp.
$bonusNames = @('ac') + $attributeNames + @('magic_resist','mp_regen','max_hp','max_mp','phys_resist','move_speed','hp_regen','ranged_damage','healing')

function Assert-Bonuses($Value, [string]$Where) {
    Assert-Keys $Value $bonusNames "$Where bonuses"
    foreach ($entry in $Value.PSObject.Properties) { Assert-Whole $entry.Value -999 999 "$Where $($entry.Name)" }
}

function Assert-ItemList($Value, [string[]]$Known, [string]$Where) {
    if ($Value -isnot [array] -or $Value.Count -lt 1 -or $Value.Count -gt 32) { throw "$Where needs a list of 1 to 32 items" }
    if (@($Value | Sort-Object -Unique).Count -ne $Value.Count -or @($Value | Where-Object { $Known -cnotcontains $_ }).Count) {
        throw "$Where names an unknown or repeated item"
    }
}

function Assert-ItemContent([string]$Category, [string]$Path, [string]$Id, [string[]]$ItemNames, [string[]]$Added) {
    Assert-PlainEntry $Path
    $record = Get-Content -LiteralPath $Path -Raw -Encoding UTF8 | ConvertFrom-Json
    $required = @('version','id') + @{ equipment = @('base','name','tooltip','bonuses'); sets = @('name','pieces','bonuses'); loot = @('chest_percent','min_floor') }[$Category]
    $optional = @(if ($Category -ceq 'equipment') { 'icon','value','weight','attack','teaches','casts','rune' }
        elseif ($Category -ceq 'loot') { 'items','set_pieces','monster_percent','boss_percent','bosses','shop_price' })
    Assert-Keys $record ($required + $optional) $Path
    foreach ($name in $required) {
        if (!$record.PSObject.Properties[$name]) { throw "Missing $name in $Path" }
    }
    if ($record.id -isnot [string] -or $record.id -cne $Id -or $record.version -ne 1) { throw "Invalid definition id or version in $Path" }
    switch ($Category) {
        'equipment' {
            if ($Id.Length -gt 31 -or ($ItemNames -and $ItemNames -ccontains $Id)) { throw "Reserved or too long item id in $Path" }
            if ($ItemNames -and $ItemNames -cnotcontains $record.base) { throw "base must name a stock item in $Path" }
            Assert-Text $record.name 48 '^[ -$&-~]+$' "$Path name"
            Assert-Text $record.tooltip 256 '^[ -~\n]+$' "$Path tooltip"
            if ($record.PSObject.Properties['icon']) { Assert-Text $record.icon 63 '^(?!/)(?!.*\.\.)[ -~]+\.png$' "$Path icon" }
            foreach ($field in 'value','weight') {
                if ($record.PSObject.Properties[$field]) { Assert-Whole $record.$field 0 100000 "$Path $field" }
            }
            if ($record.PSObject.Properties['attack']) { Assert-Whole $record.attack 0 999 "$Path attack" }
            if ($record.PSObject.Properties['teaches']) {
                if ($record.base -cnotlike 'spellbook_*' -or $record.teaches -isnot [string] -or $addedSpellNames -cnotcontains $record.teaches) {
                    throw "teaches needs a spellbook base and an added spell in $Path"
                }
            }
            if ($record.PSObject.Properties['casts'] -and ($record.casts -cne 'spell_void_chest' -or $record.base -cnotlike 'scroll_*')) {
                throw "casts needs a scroll base and spell_void_chest in $Path"
            }
            if ($record.PSObject.Properties['rune']) {
                Assert-Keys $record.rune @('gem','effect','max_tier') $Path
                Assert-Whole $record.rune.max_tier -1 9999 $Path
                if ($record.rune.gem -cnotmatch '^gem_[a-z]+$' -or $record.base -cnotmatch '^ring_' -or $record.rune.effect -cnotin 'bonus','health','mana','discount','scroll','digestion','warning','teleport') { throw "Invalid rune recipe in $Path" }
            }
            Assert-Bonuses $record.bonuses $Path
        }
        'sets' {
            if ($Id.Length -gt 48) { throw "Too long set id in $Path" }
            Assert-ItemList $record.pieces $Added $Path
            foreach ($step in $record.bonuses.PSObject.Properties) {
                if ($step.Name -cnotmatch '^[1-9][0-9]?$' -or [int]$step.Name -gt $record.pieces.Count) {
                    throw "bonuses are keyed by a number of pieces in $Path"
                }
                Assert-Bonuses $step.Value $Path
            }
        }
        'loot' {
            if ($record.PSObject.Properties['set_pieces']) {
                if ($record.set_pieces -isnot [bool] -or !$record.set_pieces -or $record.PSObject.Properties['items']) {
                    throw "set_pieces must be true and replaces items in $Path"
                }
                if (!$addedSetCount) { throw "set_pieces needs at least one set in $Path" }
            } elseif ($record.PSObject.Properties['items']) {
                Assert-ItemList $record.items $Added $Path
            } else { throw "$Path needs items or set_pieces" }
            foreach ($field in 'monster_percent','boss_percent') {
                if (!$record.PSObject.Properties[$field]) { continue }
                $value = $record.$field
                if ($value -isnot [int] -and $value -isnot [long] -and $value -isnot [double] -and $value -isnot [decimal]) { throw "$Path $field must be a number" }
                if ($value -lt 0 -or $value -gt 100 -or [math]::Abs($value * 10 - [math]::Round($value * 10)) -gt 1e-9) {
                    throw "$Path $field must be from 0 to 100 in steps of 0.1"
                }
            }
            if ($record.PSObject.Properties['bosses']) {
                $bosses = $record.bosses
                if ($bosses -isnot [array] -or $bosses.Count -lt 1 -or $bosses.Count -gt 64 -or
                    @($bosses | Sort-Object -Unique -CaseSensitive).Count -ne $bosses.Count) { throw "$Path bosses needs 1 to 64 different names" }
                foreach ($name in $bosses) { Assert-Text $name 48 '^[ -~]+$' "$Path bosses" }
            }
            if ($record.PSObject.Properties['shop_price']) { Assert-Whole $record.shop_price 1 100000 "$Path shop_price" }
            Assert-Whole $record.chest_percent 0 100 "$Path chest_percent"
            Assert-Whole $record.min_floor 0 100 "$Path min_floor"
        }
    }
}

# Spell definitions and the pace settings, mirroring the readers in content/ContentManager.cpp.
function Assert-RuleContent([string]$Key, [string]$Path, [string]$Id, [string[]]$SpellNames) {
    Assert-PlainEntry $Path
    $record = Get-Content -LiteralPath $Path -Raw -Encoding UTF8 | ConvertFrom-Json
    if ($Key -ceq 'items/potion_duplication') {
        $required = @('version','id','potency_percent','potency_percent_per_skill'); $optional = @()
    } elseif ($Key -ceq 'dungeons/floor_rules') {
        $required = @('version','id','no_minotaur_floors','baron_ends_classic_run'); $optional = @('monster_spawn_percent')
    } elseif ($Key -ceq 'dungeons/prop_skins') {
        $required = @('version','id','floors','camp_radius','camp_pieces','camp_anchors','keep_pieces','skins'); $optional = @()
    } elseif ($Key -clike 'effects/*') {
        $required = @('version','id','name','tooltip','icon'); $optional = @()
    } elseif ($Key -ceq 'progression/class_choice') {
        $required = @('version','id','base_classes'); $optional = @()
    } elseif ($Key -ceq 'progression/tinkering') {
        $required = @('version','id','learn_rate_percent','novice_chance_percent'); $optional = @()
    } else {
        $required = @('version','id','name','tooltip','mana'); $optional = @('base','seconds','icon','skill','script_only')
    }
    Assert-Keys $record ($required + $optional) $Path
    foreach ($name in $required) {
        if (!$record.PSObject.Properties[$name]) { throw "Missing $name in $Path" }
    }
    if ($record.id -isnot [string] -or $record.id -cne $Id -or $record.version -ne 1) { throw "Invalid definition id or version in $Path" }
    if ($Key -ceq 'items/potion_duplication') {
        Assert-Whole $record.potency_percent 1 100 "$Path potency_percent"
        Assert-Whole $record.potency_percent_per_skill 0 100 "$Path potency_percent_per_skill"
    } elseif ($Key -ceq 'dungeons/floor_rules') {
        $floors = $record.no_minotaur_floors
        if ($floors -isnot [array] -or $floors.Count -gt 100 -or $record.baron_ends_classic_run -isnot [bool]) {
            throw "$Path needs a list of floors and a true or false baron_ends_classic_run"
        }
        foreach ($floor in $floors) { Assert-Whole $floor 0 100 "$Path floor" }
        if ($record.PSObject.Properties['monster_spawn_percent']) { Assert-Whole $record.monster_spawn_percent 100 200 "$Path monster_spawn_percent" }
    } elseif ($Key -ceq 'dungeons/prop_skins') {
        foreach ($floor in $record.floors) { Assert-Whole $floor 0 100 "$Path floor" }
        Assert-Whole $record.camp_radius 0 32 "$Path camp_radius"
        foreach ($skin in $record.skins) {
            Assert-Keys $skin @('prop','where','variants') $Path
            if ($skin.where -cnotin 'camp','floor' -or $skin.prop -isnot [string] -or $skin.variants -isnot [array] -or !$skin.variants.Count) {
                throw "$Path each skin needs prop, where (camp or floor) and variants"
            }
            foreach ($variant in $skin.variants) {
                Assert-Keys $variant @('model','weight') $Path
                Assert-Whole $variant.weight 1 1000 "$Path weight"
                if ($variant.PSObject.Properties['model'] -and ($variant.model -cnotlike 'game/models/skins/*.vox' -or
                    !(Test-Path -LiteralPath (Join-Path $root $variant.model)))) { throw "$Path names no skin model: $($variant.model)" }
            }
        }
    } elseif ($Key -ceq 'progression/class_choice') {
        if ($record.base_classes -isnot [bool]) { throw "$Path base_classes must be true or false" }
        if (!$record.base_classes -and !(Get-ChildItem -LiteralPath (Join-Path $root 'definitions/classes') -Recurse -File -Filter '*.json' -ErrorAction SilentlyContinue)) {
            throw "$Path leaves no class to play"
        }
    } elseif ($Key -ceq 'progression/tinkering') {
        Assert-Whole $record.learn_rate_percent 100 1000 "$Path learn_rate_percent"
        Assert-Whole $record.novice_chance_percent 0 100 "$Path novice_chance_percent"
    } elseif ($Key -clike 'effects/*') {
        Assert-Text $record.name 48 '^[ -$&-~]+$' "$Path name"
        Assert-Text $record.tooltip 256 '^[ -$&-~\n]+$' "$Path tooltip"
        Assert-Text $record.icon 63 '^(?!/)(?!.*\.\.)[ -~]+\.png$' "$Path icon"
    } else {
        Assert-Text $record.name 48 '^[ -$&-~]+$' "$Path name"
        Assert-Text $record.tooltip 256 '^[ -~\n]+$' "$Path tooltip"
        $minMana = if ($record.PSObject.Properties['base'] -and $record.base -ceq 'spell_rally') { 0 } else { 1 }
        Assert-Whole $record.mana $minMana 200 "$Path mana"
        if ($record.PSObject.Properties['seconds']) { Assert-Whole $record.seconds 1 600 "$Path seconds" }
        if ($record.PSObject.Properties['icon']) { Assert-Text $record.icon 63 '^(?!/)(?!.*\.\.)[ -~]+\.png$' "$Path icon" }
        if ($record.PSObject.Properties['skill']) { Assert-Whole $record.skill 0 100 "$Path skill" }
        if ($record.PSObject.Properties['script_only'] -and ($record.script_only -isnot [bool] -or
            !$record.PSObject.Properties['base'] -or $record.base -cne 'spell_trolls_blood')) {
            throw "script_only is true or false and needs the base spell_trolls_blood in $Path"
        }
        $target = if ($record.PSObject.Properties['base']) { $record.base } else { "spell_$Id" }
        if ($target -isnot [string] -or ($SpellNames -and $target -cne 'spell_rally' -and $SpellNames -cnotcontains $target)) { throw "$Path names no stock spell" }
    }
}

function Get-RuntimeFiles([string]$Relative, [int]$Depth = 0) {
    $path = Join-Path $root $Relative
    if (!(Test-Path -LiteralPath $path) -and $Relative -cin 'lua','patches') { return }
    Assert-PlainEntry $path
    if ($Depth -gt 12) { throw "Too many directory levels in $Relative" }
    foreach ($entry in Get-ChildItem -LiteralPath $path -Force) {
        Assert-PlainEntry $entry.FullName
        $file = "$Relative/$($entry.Name)"
        if ($entry.PSIsContainer) {
            if ($Relative -cnotmatch '^game(/|$)' -and $entry.Name -cnotmatch '^[a-z][a-z0-9_]*$') {
                throw "Invalid content folder $file"
            }
            Get-RuntimeFiles $file ($Depth + 1)
        } elseif ($entry.Name -ceq '.gitkeep' -and !$entry.Length) { continue }
        elseif ($file -cmatch '^game/') {
            if ($file -cnotmatch '^game/(books|data|images|items|lang|maps|models|music|sound)/([a-zA-Z0-9_][a-zA-Z0-9_. -]*/)*[a-zA-Z0-9_][a-zA-Z0-9_. -]*\.(json|txt|png|bmp|jpg|tga|vox|lmp|ogg|wav|mp3|ttf)$') {
                throw "Undeclared game asset type or directory: $file"
            }
            $file
        } elseif ($file -cmatch '^(definitions|patches)/([a-z][a-z0-9_]*/)+[a-z][a-z0-9_]*\.json$' -or
                  $file -cmatch '^lua/([a-z][a-z0-9_]*/)+[a-z][a-z0-9_]*\.lua$') {
            if ($entry.Length -ge 65536 -or !$entry.Length) { throw "Expected 1 byte to under 64 KiB: $file" }
            $file
        } else { throw "Invalid content path: $file" }
    }
}

function Get-Inventory {
    [string[]]$paths = @('content.json'; if (Test-Path -LiteralPath "$root/ids.lock.json") { 'ids.lock.json' }; Get-RuntimeFiles 'definitions'; Get-RuntimeFiles 'game'; Get-RuntimeFiles 'lua'; Get-RuntimeFiles 'patches')
    [Array]::Sort($paths,[StringComparer]::Ordinal)
    $seen = @{}
    foreach ($file in $paths) {
        if ($seen.ContainsKey($file)) { throw "Case collision: $file" }
        $seen[$file] = $true
    }
    $paths
}

# Hash the complete launch inventory twice. Normalize only text, preserving binary assets byte for byte.
function Get-PackageDigest([string[]]$Files) {
    $algorithm = [Security.Cryptography.SHA256]::Create()
    try {
        $listing = foreach ($relative in $Files) {
            $path = Join-Path $root $relative
            Assert-PlainEntry $path
            if ($relative -cmatch '\.(json|lua|txt)$') {
                $text = [Text.UTF8Encoding]::new($false,$true).GetString([IO.File]::ReadAllBytes($path))
                if ($text.Contains([char]0) -or $text.StartsWith([string][char]0xFEFF,[StringComparison]::Ordinal)) {
                    throw "Expected UTF-8 without BOM or NUL: $relative"
                }
                $bytes = [Text.Encoding]::UTF8.GetBytes($text.Replace("`r`n",[string][char]10))
                $hex = [BitConverter]::ToString($algorithm.ComputeHash($bytes)).Replace('-','')
            } else { $hex = (Get-FileHash -LiteralPath $path).Hash }
            "$relative $hex"
        }
        $inputBytes = [Text.Encoding]::UTF8.GetBytes(($listing -join [char]10))
        [BitConverter]::ToString($algorithm.ComputeHash($inputBytes)).Replace('-','')
    } finally { $algorithm.Dispose() }
}

$root = (Get-Item -LiteralPath $ContentRoot).FullName
Assert-PlainEntry $root
# Class and item numbers, matching content/ClassNames.hpp.
$numbered = [ordered]@{ classes = @(26, 39); equipment = @(600, 663); spells = @(226, 241); effects = @(136, 159) }
Update-Ids
# Keep non-runtime project files out of both the package and multiplayer signature.
$files = @(Get-Inventory)
if ($files -cmatch '^game/models/monster_skins/') {
    foreach ($slot in 0..67) {
        $path = "game/models/monster_skins/$slot.vox"
        if ($files -cnotcontains $path) { throw "Missing monster skin $path" }
        $reader = [IO.BinaryReader]::new([IO.File]::OpenRead("$root/$path"))
        try {
            $size = 1
            foreach ($axis in 1..3) {
                $n = $reader.ReadInt32()
                if ($n -lt 1 -or $n -gt 64) { throw "Invalid dimensions in $path" }
                $size *= $n
            }
            if ($reader.BaseStream.Length -ne (780 + $size)) { throw "Invalid size in $path" }
        } finally { $reader.Dispose() }
    }
}
# Scenery slots are numbered from zero without gaps. Limits match content/Scenery.hpp.
$scenery = @($files -cmatch '^game/models/scenery/')
if ($scenery.Count -gt 1000) { throw 'At most 1000 scenery models.' }
for ($slot = 0; $slot -lt $scenery.Count; ++$slot) {
    $path = "game/models/scenery/$slot.vox"
    if ($files -cnotcontains $path) { throw "Missing scenery $path" }
    $reader = [IO.BinaryReader]::new([IO.File]::OpenRead("$root/$path"))
    try {
        if ($reader.BaseStream.Length -lt 781) { throw "Invalid size in $path" }
        $size = 1
        foreach ($axis in 1..3) {
            $n = $reader.ReadInt32()
            if ($n -lt 1 -or $n -gt 256) { throw "Invalid dimensions in $path" }
            $size *= $n
        }
        if ($reader.BaseStream.Length -ne (780 + $size)) { throw "Invalid size in $path" }
    } finally { $reader.Dispose() }
}
$extraModels = @($files -cmatch '^game/models/(abilities|player_races|held|skins)/.+(?<!\.json)$')
if ($extraModels.Count -gt 256) { throw 'At most 256 additional models.' }
foreach ($path in $extraModels) {
    if ($path -cnotmatch '^game/models/(abilities|player_races|held|skins)/.+\.vox$') { throw "Invalid model path $path" }
    $reader = [IO.BinaryReader]::new([IO.File]::OpenRead("$root/$path"))
    try {
        if ($reader.BaseStream.Length -lt 781) { throw "Invalid size in $path" }
        $size = 1
        foreach ($axis in 1..3) {
            $n = $reader.ReadInt32()
            if ($n -lt 1 -or $n -gt 128) { throw "Invalid dimensions in $path" }
            $size *= $n
        }
        if ($reader.BaseStream.Length -ne (780 + $size)) { throw "Invalid size in $path" }
    } finally { $reader.Dispose() }
}
$digest = Get-PackageDigest $files
$manifest = Read-ContentObject "$root/content.json" @('id','version','base_game','content_schema','requires_engine_api','enabled')
if ($manifest.id -isnot [string] -or $manifest.id -cne 'barony-overhaul' -or
    $manifest.base_game -isnot [string] -or $manifest.base_game -cne '5.0.2' -or
    $manifest.version -isnot [string] -or $manifest.version -cnotmatch '^\d+\.\d+\.\d+(-poc\.\d+)?$' -or
    ($manifest.content_schema -isnot [int] -and $manifest.content_schema -isnot [long]) -or $manifest.content_schema -ne 17 -or
    ($manifest.requires_engine_api -isnot [int] -and $manifest.requires_engine_api -isnot [long]) -or $manifest.requires_engine_api -ne 17 -or
    $manifest.enabled -isnot [bool]) { throw 'Incompatible game content manifest.' }
$payload = Join-Path $root 'game/data/gameplaymodifiers.json'
if ($files -cnotcontains 'game/data/gameplaymodifiers.json') { throw 'Missing gameplaymodifiers.json' }
$before = (Get-FileHash -LiteralPath $payload).Hash
$radiusFields = @('scroll_magic_mapping_base_radius','scroll_magic_mapping_radius_per_beatitude')
$ranges = @{
    captain_rally_cost = @(1, 100)
    captain_rally_seconds = @(1, 120)
    captain_rally_ac = @(0, 100)
    captain_rally_mp_interval = @(1, 60)
    captain_presence_divisor = @(1, 100)
    cook_double_percent = @(0, 100)
    horn_cooldown_seconds = @(1, 3600)
    horn_soldier_hp = @(1, 999)
    horn_soldier_hp_per_level = @(0, 100)
    horn_soldier_str = @(0, 100)
    horn_soldier_str_per_10_levels = @(0, 100)
    horn_soldier_dex = @(0, 100)
    horn_soldier_dex_per_20_levels = @(0, 100)
    horn_soldier_con = @(0, 100)
    horn_soldier_con_per_10_levels = @(0, 100)
    horn_soldier_skill = @(0, 100)
    horn_soldier_full_skill_level = @(2, 999)
    horn_iron_level = @(1, 999)
    horn_steel_level = @(1, 999)
}
$config = Read-ContentObject $payload @('version')
$definitions = @{}
$nativeAbilities = @{}
$abilitySettings = @{
    rally = @{ fields = @('captain_rally_cost','captain_rally_seconds','captain_rally_ac','captain_rally_mp_interval') }
    commanding_presence = @{ fields = @('captain_presence_divisor') }
    double_strength = @{ fields = @('cook_double_percent') }
    horn_of_gondor = @{ texts = @('horn_sound'); fields = @('horn_cooldown_seconds','horn_soldier_hp','horn_soldier_hp_per_level',
        'horn_soldier_str','horn_soldier_str_per_10_levels','horn_soldier_dex','horn_soldier_dex_per_20_levels',
        'horn_soldier_con','horn_soldier_con_per_10_levels','horn_soldier_skill','horn_soldier_full_skill_level',
        'horn_iron_level','horn_steel_level') }
}
$reserved = @($abilitySettings.Values | ForEach-Object { $_.fields })
$patches = @($files -clike 'patches/*')
foreach ($path in $patches) {
    $text = Get-Content -LiteralPath (Join-Path $root $path) -Raw -Encoding UTF8
    $object = $text | ConvertFrom-Json
    if ($object -isnot [pscustomobject] -or $text -cnotmatch '^\s*\{') {
        throw "Expected a JSON object in $path"
    }
}
$stockClasses = @('barbarian','warrior','healer','rogue','wanderer','cleric','merchant','wizard','arcanist','joker','sexton','ninja','monk','conjurer','accursed','mesmer','brewer','machinist','punisher','shaman','hunter','bard','sapper','scion','hermit','paladin')
$addedClasses = @($files -cmatch '^definitions/classes/' | ForEach-Object { [IO.Path]::GetFileNameWithoutExtension($_) })
foreach ($id in $addedClasses) {
    if ($stockClasses + 'mechanist','all','shared','random' -ccontains $id) { throw "classes/$id uses a reserved class id" }
}
$targets = @('all') + $stockClasses + $addedClasses
$spellClasses = @{}
if ($CheckSchemas) {
    $itemSchema = Get-Content "$root/schemas/items/scrolls/scroll_magicmapping.schema.json" -Raw -Encoding UTF8 | ConvertFrom-Json
    foreach ($field in $radiusFields) {
        $rule = $itemSchema.properties.$field
        if ($rule.type -cne 'integer' -or $rule.minimum -ne 0 -or $rule.maximum -ne 46340) {
            throw "Scroll schema and validator disagree about $field."
        }
    }
}
$itemNames = @(Get-ItemNames)
$spellNames = @(Get-SpellNames)
if ($CheckSchemas) {
    $schema = Get-Content -LiteralPath "$root/schemas/classes/class.schema.json" -Raw -Encoding UTF8 | ConvertFrom-Json
    if ($schema.additionalProperties -ne $false -or
        (Compare-Object $skillNames $schema.properties.skills.properties.PSObject.Properties.Name -CaseSensitive) -or
        (Compare-Object $attributeNames $schema.properties.attributes.properties.PSObject.Properties.Name -CaseSensitive)) {
        throw 'The class schema does not match the registered class fields.'
    }
}
$addedItems = @($files -cmatch '^definitions/equipment/' | ForEach-Object { [IO.Path]::GetFileNameWithoutExtension($_) })
$addedSetCount = @($files -cmatch '^definitions/sets/').Count
$addedSpellNames = @($files -cmatch '^definitions/spells/' | Where-Object {
    (Get-Content -LiteralPath (Join-Path $root $_) -Raw -Encoding UTF8 | ConvertFrom-Json).PSObject.Properties['base']
} | ForEach-Object { "spell_$([IO.Path]::GetFileNameWithoutExtension($_))" })
foreach ($file in $files) {
    if ($file -cnotmatch '^definitions/([^/]+)/(.*/)?([^/]+)\.json$') { continue }
    $category = $Matches[1]
    $id = $Matches[3]
    $key = "$category/$id"
    if ($definitions.ContainsKey($key)) { throw "Duplicate definition $key in $file" }
    $definitions[$key] = $file
    $entry = Get-Item -LiteralPath (Join-Path $root $file)
    $isSetting = $category -ceq 'abilities' -and $abilitySettings.ContainsKey($id)
    if ($category -ceq 'abilities' -and !$isSetting) {
        throw "Behavior belongs in lua/ as on(...); only rally, horn_of_gondor, commanding_presence and double_strength are settings: $file"
    } elseif ($key -ceq 'items/scroll_magicmapping') {
        $record = Read-ContentObject $entry.FullName @('version','id') $radiusFields
        foreach ($field in $radiusFields) {
            if ($record.PSObject.Properties.Name -ccontains $field) {
                $value = $record.$field
                if (($value -isnot [int] -and $value -isnot [long]) -or $value -lt 0 -or $value -gt 46340) {
                    throw "$field must be an integer from 0 through 46340."
                }
            }
        }
    } elseif ($category -cin 'spells','effects' -or $key -cin 'items/potion_duplication','progression/tinkering','progression/class_choice','dungeons/floor_rules') {
        Assert-RuleContent $key $entry.FullName $id $spellNames
        continue
    } elseif (!$isSetting -and $category -cnotin 'classes','equipment','sets','loot') {
        # Arbitrary nested data is also checked by the native parser for duplicates and depth.
        $record = Get-Content -LiteralPath $entry.FullName -Raw -Encoding UTF8 | ConvertFrom-Json
    } else {
        $record = $null
    }
    if ($category -cin 'equipment','sets','loot') {
        Assert-ItemContent $category $entry.FullName $id $itemNames $addedItems
        continue
    }
    if ($category -ceq 'classes') {
        # A class may start with a spell the package adds, as well as a stock one.
        $classSpells = @(if ($spellNames) { $spellNames + $addedSpellNames })
        Assert-ClassDefinition $entry.FullName $id ($itemNames + $addedItems) $classSpells
        $definition = Get-Content -LiteralPath $entry.FullName -Raw -Encoding UTF8 | ConvertFrom-Json
        $spellClasses[$id] = @(if ($definition.PSObject.Properties['spells']) { $definition.spells | ForEach-Object { $_.spell } })
        continue
    }
    if (!$isSetting) {
        if ($null -eq $record -or !$record.PSObject.Properties['id'] -or !$record.PSObject.Properties['version'] -or
            $record.id -isnot [string] -or $record.id -cne $id -or
            ($record.version -isnot [int] -and $record.version -isnot [long]) -or $record.version -ne 1) {
            throw "Invalid definition id or version in $file"
        }
        continue
    }
    $metadata = @('version','id','class')
    $fields = $abilitySettings[$id].fields
    $texts = @(if ($abilitySettings[$id].ContainsKey('texts')) { $abilitySettings[$id].texts })
    if ($CheckSchemas) {
        $schema = Get-Content -LiteralPath "$root/schemas/$category/$id.schema.json" -Raw -Encoding UTF8 | ConvertFrom-Json
        $required = $metadata + $fields + $texts
        if ($schema.additionalProperties -ne $false -or
            (Compare-Object $required $schema.required -CaseSensitive) -or
            (Compare-Object $required $schema.properties.PSObject.Properties.Name -CaseSensitive) -or
            $schema.properties.id.const -cne $id -or $schema.properties.version.const -ne 1 -or
            $schema.properties.class.type -cne 'string') {
            throw "Schema does not match the registered $key fields."
        }
        foreach ($field in $fields) {
            $rule = $schema.properties.$field
            if ($rule.type -cne 'integer' -or $rule.minimum -ne $ranges[$field][0] -or
                $rule.maximum -ne $ranges[$field][1]) { throw "Integer limits differ for $field." }
        }
        foreach ($text in $texts) {
            if ($schema.properties.$text.type -cne 'string') { throw "$text must be a string in the schema." }
        }
    }
    $record = Read-ContentObject $entry.FullName ($metadata + $fields + $texts)
    if ($record.id -isnot [string] -or $record.id -cne $id -or ($record.version -isnot [int] -and $record.version -isnot [long]) -or $record.version -ne 1) {
        throw "Invalid ability id or version in $entry"
    }
    if ($addedClasses -cnotcontains $record.class) { throw "Invalid ability class in $entry" }
    $nativeAbilities[$id] = $record
    foreach ($field in $fields) {
        Assert-Whole $record.$field $ranges[$field][0] $ranges[$field][1] "$entry $field"
    }
    foreach ($text in $texts) {
        if ($record.$text -isnot [string] -or $files -cnotcontains $record.$text) { throw "$entry $text names no package file" }
    }
}
# Scripts name the data they read with content.get("category/id") or a full path.
$lua = @($files -clike 'lua/*' | ForEach-Object { Get-Content -LiteralPath (Join-Path $root $_) -Raw -Encoding UTF8 }) -join "`n"
$usedData = @([regex]::Matches($lua, 'content\.get\s*\(?\s*["'']([^"'']+)["'']') | ForEach-Object {
    $reference = $_.Groups[1].Value
    if ($definitions.Keys -ccontains $reference) { $definitions[$reference] } else { $reference }
})
$kits = @($definitions.Keys | Where-Object { $_ -cmatch '^dungeons/' -and (Get-Content (Join-Path $root $definitions[$_]) -Raw -Encoding UTF8 | ConvertFrom-Json).PSObject.Properties.Name -cmatch '^(kit|node)$' })
$unbound = @($definitions.Keys | Where-Object { $_ -cnotin $kits -and $_ -cne 'items/scroll_magicmapping' -and $_ -cnotmatch '^(animations|bodies|classes|enemies|equipment|sets|loot|species|spells|effects)/' -and $_ -cnotin 'items/potion_duplication','progression/tinkering','progression/class_choice','dungeons/floor_rules','dungeons/prop_skins' -and $_ -cnotmatch '^abilities/' -and $definitions[$_] -cnotin $usedData })
$unbound += @($patches | Where-Object { $_ -cnotin $usedData })
if ($unbound.Count) { Write-Warning "Registered data with no gameplay consumer: $($unbound -join ', ')" }
if (($config.version -isnot [int] -and $config.version -isnot [long]) -or $config.version -ne 1) {
    throw 'Expected modifier version 1 as a JSON integer.'
}
if ((Get-PackageDigest @(Get-Inventory)) -cne $digest -or (Get-FileHash -LiteralPath $payload).Hash -cne $before) { throw 'Content changed during validation. Retry.' }
[pscustomobject]@{
    Id = $manifest.id
    Version = $manifest.version
    BaseGame = $manifest.base_game
    Enabled = $manifest.enabled
    RelativePath = 'data/gameplaymodifiers.json'
    Files = $files
    Definitions = $definitions
    ClassTargets = $targets
    RallyClasses = @($spellClasses.Keys | Where-Object { $spellClasses[$_] -ccontains 'spell_rally' })
    NativeAbilityIds = @($abilitySettings.Keys)
    NativeAbilities = $nativeAbilities
    Patches = $patches
    File = $payload
    PackageSHA256 = $digest
    SHA256 = $before
    Root = $root
    Schema = $manifest.content_schema
    EngineAPI = $manifest.requires_engine_api
}
