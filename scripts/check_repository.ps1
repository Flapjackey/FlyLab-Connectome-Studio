[CmdletBinding()]
param()

$ErrorActionPreference = 'Stop'
$projectRoot = [System.IO.Path]::GetFullPath((Split-Path -Parent $PSScriptRoot))
$projectPrefix = $projectRoot.TrimEnd([System.IO.Path]::DirectorySeparatorChar) +
    [System.IO.Path]::DirectorySeparatorChar
$excluded = @(
    '.git', '.vs', '.cache', 'build', 'out', 'runs', 'logs', 'CMakeFiles',
    'datasets', 'data\raw', 'data\imported', 'data\local', 'experiments\local'
)
$candidateFiles = Get-ChildItem -LiteralPath $projectRoot -Recurse -Force -File | Where-Object {
    $relative = $_.FullName.Substring($projectPrefix.Length)
    -not ($excluded | Where-Object {
        $relative.Equals($_, [System.StringComparison]::OrdinalIgnoreCase) -or
        $relative.StartsWith($_ + [System.IO.Path]::DirectorySeparatorChar,
            [System.StringComparison]::OrdinalIgnoreCase)
    })
}

$problems = [System.Collections.Generic.List[string]]::new()
foreach ($file in $candidateFiles) {
    $relative = $file.FullName.Substring($projectPrefix.Length)
    if ($file.Length -gt 50MB) {
        $problems.Add("Large repository file: $relative ($([math]::Round($file.Length / 1MB, 1)) MiB)")
    }
    if ($file.Name -match '^(\.env($|\.)|id_(rsa|dsa|ecdsa|ed25519)$)' -or
        $file.Extension -match '^\.(key|pem|pfx|p12)$') {
        $problems.Add("Secret-like filename: $relative")
    }
    if ($file.Length -le 2MB -and
        ($file.Extension -match '^\.(cpp|cu|hpp|h|json|md|txt|ps1|cmd|sh|yml|yaml|csv|proto|ts|cmake)$' -or
         $file.Name -eq 'CMakeLists.txt')) {
        $content = Get-Content -LiteralPath $file.FullName -Raw -Encoding UTF8 -ErrorAction SilentlyContinue
        if ($content -match 'gh[pousr]_[A-Za-z0-9_]{20,}' -or
            $content -match '-----BEGIN [A-Z ]*PRIVATE KEY-----' -or
            $content -match 'AKIA[0-9A-Z]{16}') {
            $problems.Add("Possible embedded secret: $relative")
        }
        if ($content -match '[A-Za-z]:\\Users\\[^<%\\]+' -or
            $content -match '/mnt/[a-z]/Users/[^/<]+') {
            $problems.Add("Machine-specific user path: $relative")
        }
    }
}

if ($problems.Count -ne 0) {
    $problems | ForEach-Object { Write-Error $_ }
    throw "Repository preflight failed with $($problems.Count) problem(s)."
}

$bytes = ($candidateFiles | Measure-Object Length -Sum).Sum
Write-Host "Repository preflight passed: $($candidateFiles.Count) files, $([math]::Round($bytes / 1MB, 2)) MiB."
Write-Host 'Generated builds, runs, logs and local connectome datasets are excluded.'
& (Join-Path $PSScriptRoot 'check_docs.ps1')
