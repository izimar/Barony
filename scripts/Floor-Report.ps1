<#
Generates floors many times in the game and prints what is on them.

  scripts\Floor-Report.ps1 -Floors 1,2,3                      our floors, from the content package
  scripts\Floor-Report.ps1 -Floors 6 -Stock                   the original floor, no package
  scripts\Floor-Report.ps1 -Floors 1 -Baseline stock.json     ours beside saved original numbers

-Layouts also saves each floor for scripts\voxel\FloorCheck.cs. -Out saves the summary as JSON. The game runs in BaronyDev\runtime-report, which has its own saves
and reads the other files of BaronyDev\runtime through directory links. Do not delete that folder
recursively with a tool that follows links.
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory=$true)][int[]]$Floors,
    [int]$Count = 16,
    [switch]$Stock,
    [string]$ContentRoot,
    [string]$Exe,
    [string]$Baseline,
    [string]$Out,
    [switch]$Layouts,
    [int]$RectangleBudget = 2000000,
    [int]$TimeoutSeconds = 1800
)
$ErrorActionPreference = 'Stop'
. "$PSScriptRoot\windows\Common.ps1"
# A feature worktree sits in BaronyDev\source, so its runtime is one level further up.
if (!(Test-Path -LiteralPath "$BaronyDev\runtime") -and (Split-Path $BaronyRoot -Parent) -like '*\BaronyDev\source') {
    $BaronyDev = Split-Path (Split-Path $BaronyRoot)
}
if (!$Exe) { $Exe = "$BaronyDev\build\Release\barony.exe" }
if (!(Test-Path -LiteralPath $Exe -PathType Leaf)) { throw "Missing $Exe. Build the silent game first, or pass -Exe." }
$source = "$BaronyDev\runtime"
$runtime = "$BaronyDev\runtime-report"
Assert-BaronyDirectory $runtime
[void][IO.Directory]::CreateDirectory($runtime)
$own = 'savegames','scores','mods','logfiles','crashlogs','config'
foreach ($item in Get-ChildItem -LiteralPath $source -Force) {
    $target = "$runtime\$($item.Name)"
    if ($item.PSIsContainer) {
        if (Test-Path -LiteralPath $target) { continue }
        if ($own -contains $item.Name) {
            if ($item.Name -eq 'config') { Copy-Item -LiteralPath $item.FullName -Destination $target -Recurse }
            else { [void][IO.Directory]::CreateDirectory($target) }
        } else { [void](New-Item -ItemType Junction -Path $target -Target $item.FullName) }
    } elseif ($item.Name -ne 'barony.exe' -and $item.Name -notlike 'log*') {
        Copy-Item -LiteralPath $item.FullName -Destination $target -Force
    }
}
Copy-Item -LiteralPath $Exe -Destination "$runtime\barony.exe" -Force
$lines = "$runtime\floor-report.jsonl"
Remove-Item -LiteralPath $lines,"$runtime\log.txt" -ErrorAction SilentlyContinue

$previousRoot = $env:BARONY_CONTENT_ROOT
$previousDigest = $env:BARONY_CONTENT_SHA256
try {
    $env:BARONY_CONTENT_ROOT = $null
    $env:BARONY_CONTENT_SHA256 = $null
    if (!$Stock) {
        $package = & "$PSScriptRoot\Validate-Content.ps1" -ContentRoot $ContentRoot
        if (!$package.Enabled) { throw 'No content package found. Pass -ContentRoot, or -Stock for the original floors.' }
        $env:BARONY_CONTENT_ROOT = $package.Root
        $env:BARONY_CONTENT_SHA256 = $package.PackageSHA256
    }
    $arguments = '-windowed','-size=640x360','-nosound','-quickstart=warrior',
        "-floorreport=$($Floors -join ',')","-floorcount=$Count",'-floorout=floor-report.jsonl'
    if ($Layouts) {
        Remove-Item "$runtime\floor-report.jsonl.*.layout" -ErrorAction SilentlyContinue
        $arguments += '-floorlayout'
    }
    $process = Start-Process "$runtime\barony.exe" -WorkingDirectory $runtime -ArgumentList $arguments -PassThru
} finally {
    $env:BARONY_CONTENT_ROOT = $previousRoot
    $env:BARONY_CONTENT_SHA256 = $previousDigest
}
if (!$process.WaitForExit($TimeoutSeconds * 1000)) {
    $process.Kill()
    throw "The report did not finish in $TimeoutSeconds seconds. Check $runtime\log.txt"
}
if (!(Test-Path -LiteralPath $lines)) { throw "No floors were recorded. Check $runtime\log.txt" }
$runs = @(Get-Content -LiteralPath $lines -Encoding UTF8 | ForEach-Object { $_ | ConvertFrom-Json })
if ($runs.Count -ne $Floors.Count * $Count) { throw "Expected $($Floors.Count * $Count) floors, got $($runs.Count). Check $runtime\log.txt" }

# Each row is "average (floors that had any)".
function Measure-Floor($rows) {
    $result = [ordered]@{
        floors_sampled = $rows.Count
        maps = ($rows.map | Sort-Object -Unique) -join ', '
        size = ($rows | ForEach-Object { "$($_.width)x$($_.height)" } | Sort-Object -Unique) -join ', '
        exit_reachable = @($rows | Where-Object exit_reachable).Count
        dark_floors = @($rows | Where-Object dark).Count
        minotaur_floors = @($rows | Where-Object minotaur).Count
        in_walls = ($rows | Measure-Object in_walls -Sum).Sum
        most_scenery_rectangles = ($rows | Measure-Object scenery_rectangles -Maximum).Maximum
        counts = [ordered]@{}
        monsters = [ordered]@{}
    }
    foreach ($group in 'counts','monsters') {
        $names = $rows | ForEach-Object { $_.$group.PSObject.Properties.Name } | Sort-Object -Unique
        foreach ($name in $names) {
            $values = @($rows | ForEach-Object { [int]$_.$group.$name })
            $result[$group][$name] = [ordered]@{
                average = [math]::Round(($values | Measure-Object -Average).Average, 1)
                floors = @($values | Where-Object { $_ -gt 0 }).Count
            }
        }
    }
    return $result
}

$summary = [ordered]@{}
foreach ($floor in $Floors) { $summary["$floor"] = Measure-Floor @($runs | Where-Object floor -eq $floor) }
if ($Out) {
    [IO.File]::WriteAllText($ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($Out),
        ($summary | ConvertTo-Json -Depth 6), (New-Object Text.UTF8Encoding $false))
}
$before = if ($Baseline) { Get-Content -LiteralPath $Baseline -Raw -Encoding UTF8 | ConvertFrom-Json }
function Format-Cell($cell) { if ($cell) { "$($cell.average) ($($cell.floors))" } else { '0' } }
$failed = @()
foreach ($floor in $Floors) {
    $data = $summary["$floor"]
    $base = if ($before) { $before."$floor" }
    "Floor $floor, $($data.maps), $($data.size), $Count generated. Cells are average (floors with any)."
    "  exit reachable $($data.exit_reachable)/$Count, dark $($data.dark_floors), minotaur $($data.minotaur_floors), objects in walls $($data.in_walls), most scenery rectangles $($data.most_scenery_rectangles)"
    foreach ($group in 'counts','monsters') {
        $names = @($data[$group].Keys)
        if ($base) { $names += @($base.$group.PSObject.Properties.Name) }
        foreach ($name in $names | Sort-Object -Unique) {
            $row = '  {0,-22} {1,12}' -f $name, (Format-Cell $data[$group][$name])
            if ($base) { $row += '   baseline {0}' -f (Format-Cell $base.$group.$name) }
            $row
        }
    }
    if ($data.exit_reachable -lt $Count) { $failed += "floor ${floor}: exit not reachable on $($Count - $data.exit_reachable) floors" }
    if ($data.most_scenery_rectangles -gt $RectangleBudget) { $failed += "floor ${floor}: more than $RectangleBudget scenery rectangles" }
}
if ($failed) { throw ($failed -join '; ') }
'PASS: every exit is reachable and the scenery is within budget.'
