# Exercise the current scripts against disposable local clones. Never write to the source repositories.
[CmdletBinding()]
param()
$ErrorActionPreference = 'Stop'
$source = (Resolve-Path "$PSScriptRoot\..\..").Path
$tempRoot = [IO.Path]::GetTempPath()
$root = Join-Path $tempRoot ("Barony Team " + [guid]::NewGuid().ToString('N'))
$work = "$root\BaronyDev\source"
$start = "$root\tools\scripts\Start-Team.ps1"
function Assert-TeamBranch($Path, $Name) {
    $current = git -C $Path branch --show-current
    if ($LASTEXITCODE -or $current -cne $Name) { throw "Expected $Name in $Path, got $current" }
}
New-Item -ItemType Directory -Path "$root\tools\scripts" | Out-Null
try {
    Copy-Item -LiteralPath "$PSScriptRoot\Start-Team.ps1" -Destination $start
    foreach ($repo in 'Barony','Barony-Content') {
        $branch = if ($repo -eq 'Barony') { 'master' } else { 'main' }
        $common = git -C "$source\$repo" rev-parse --path-format=absolute --git-common-dir
        if ($LASTEXITCODE) { throw "Missing local checkout for $repo." }
        git clone --quiet --no-local --depth 1 --single-branch --branch $branch $common "$root\$repo"
        if ($LASTEXITCODE) { throw "Cannot clone local $repo $branch for test." }
    }
    & $start
    & $start
    foreach ($repo in 'Barony','Barony-Content') { Assert-TeamBranch "$work\$repo" 'tooling/onboarding' }
    # Run the unmerged helper from a separate scripts folder to keep the fixture worktrees clean.
    $null = New-Item -ItemType Directory "$work\tools\scripts"
    $team = "$work\tools\scripts\Team.ps1"
    Copy-Item -LiteralPath "$PSScriptRoot\Team.ps1" -Destination $team
    & $team Update
    & $team Feature -Name 'feature/fixture'
    $dirty = "$work\Barony-Content\README.md"
    Add-Content -LiteralPath $dirty -Value 'local edit'
    $hash = (Get-FileHash $dirty).Hash
    try {
        & $team Feature -Name 'fix/blocked'
        throw 'A dirty pair must block switching.'
    } catch {
        if ($_.Exception.Message -notmatch 'clean feature worktree') { throw }
    }
    if ((Get-FileHash $dirty).Hash -ne $hash) { throw 'Local edits changed.' }
    foreach ($repo in 'Barony','Barony-Content') { Assert-TeamBranch "$work\$repo" 'feature/fixture' }
    & $team Feature -Name 'fix/engine-only' -Project Barony
    Assert-TeamBranch "$work\Barony" 'fix/engine-only'
    Assert-TeamBranch "$work\Barony-Content" 'feature/fixture'
    Assert-TeamBranch "$root\Barony" 'master'
    Assert-TeamBranch "$root\Barony-Content" 'main'
    # Exercise instruction drift in the disposable pair, including a private-only policy change.
    $check = "$work\Barony\scripts\Test-AgentGuidance.ps1"
    Copy-Item -LiteralPath "$PSScriptRoot\Test-AgentGuidance.ps1" -Destination $check -Force
    foreach ($repo in 'Barony','Barony-Content') {
        [void][IO.Directory]::CreateDirectory("$work\$repo\.github")
        Copy-Item -LiteralPath "$source\$repo\AGENTS.md","$source\$repo\TEAM.md" -Destination "$work\$repo" -Force
    }
    & $check -Refresh 6>$null
    & $check 6>$null
    Add-Content -LiteralPath "$work\Barony-Content\GEMINI.md" -Value 'outdated override'
    try {
        & $check
        throw 'A stale assistant file must be rejected.'
    } catch {
        if ($_.Exception.Message -notmatch 'Missing or stale') { throw }
    }
    & $check -Refresh 6>$null
    $publicPolicy = (Get-FileHash "$work\Barony\AGENTS.md").Hash
    Add-Content -LiteralPath "$work\Barony-Content\AGENTS.md" -Value 'private-only change'
    try {
        & $check -Refresh
        throw 'A mismatched policy must block refresh.'
    } catch {
        if ($_.Exception.Message -notmatch 'differs across repositories') { throw }
    }
    if ((Get-FileHash "$work\Barony\AGENTS.md").Hash -ne $publicPolicy) { throw 'Public policy changed.' }
    Write-Host 'PASS: assistant drift detected, generated files restored and divergent private guidance blocked.'
    Write-Host 'PASS: repeat setup, update, paired and single branches, dirty worktree protection and stable branches.'
} finally {
    $folder = Get-Item -LiteralPath $root
    if ($folder.Parent.FullName -eq (Get-Item $tempRoot).FullName -and $folder.Name -match '^Barony Team [a-f0-9]{32}$') {
        Remove-Item -LiteralPath $folder.FullName -Recurse -Force
    }
}
