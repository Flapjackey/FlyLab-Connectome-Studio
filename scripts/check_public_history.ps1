[CmdletBinding()]
param()

$ErrorActionPreference = 'Stop'
$projectRoot = [System.IO.Path]::GetFullPath((Split-Path -Parent $PSScriptRoot))
$problems = [System.Collections.Generic.HashSet[string]]::new(
    [System.StringComparer]::OrdinalIgnoreCase)

Push-Location $projectRoot
try {
    $inside = git rev-parse --is-inside-work-tree 2>$null
    if ($LASTEXITCODE -ne 0 -or $inside -ne 'true') {
        throw 'Public-history check requires a Git worktree.'
    }

    $configuredName = git config --get user.name
    $configuredEmail = git config --get user.email
    if ([string]::IsNullOrWhiteSpace($configuredName)) {
        [void]$problems.Add('Git user.name is not configured.')
    }
    if ([string]::IsNullOrWhiteSpace($configuredEmail) -or
        $configuredEmail -notmatch '@[^@]+\.[^@]+$' -or
        $configuredEmail -match '@(DESKTOP-|localhost(?:\.|$))') {
        [void]$problems.Add('Git user.email is missing or looks like a local machine address.')
    }

    $authors = git log --all --format='%H%x09%an%x09%ae'
    foreach ($record in $authors) {
        $parts = $record -split "`t", 3
        if ($parts.Count -ne 3) {
            continue
        }
        $commit, $name, $email = $parts
        if ($name -match 'DESKTOP-' -or $email -notmatch '@[^@]+\.[^@]+$' -or
            $email -match '@(DESKTOP-|localhost(?:\.|$))') {
            [void]$problems.Add("Unsafe author metadata in commit $commit")
        }
    }

    $commits = @(git rev-list --all)
    $windowsUserRoot = 'C:' + [char]92 + 'Users' + [char]92
    $desktopHostPrefix = '@' + 'DESKTOP-'
    foreach ($commit in $commits) {
        $windowsMatches = @(git grep -I -n -F $windowsUserRoot $commit -- . 2>$null)
        $wslMatches = @(git grep -I -n -E '/mnt/[a-z]/Users/' $commit -- . 2>$null)
        $hostMatches = @(git grep -I -n -F $desktopHostPrefix $commit -- . 2>$null)
        foreach ($match in @($windowsMatches + $wslMatches + $hostMatches)) {
            [void]$problems.Add("Private-machine trace in history: $match")
        }
    }
} finally {
    Pop-Location
}

if ($problems.Count -ne 0) {
    $problems | Sort-Object | ForEach-Object { Write-Error $_ -ErrorAction Continue }
    throw "Public-history check failed with $($problems.Count) problem(s)."
}

Write-Host 'Public Git history and author metadata passed the privacy check.'
