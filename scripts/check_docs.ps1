[CmdletBinding()]
param()

$ErrorActionPreference = 'Stop'
$projectRoot = [System.IO.Path]::GetFullPath((Split-Path -Parent $PSScriptRoot))
$projectPrefix = $projectRoot.TrimEnd([System.IO.Path]::DirectorySeparatorChar) +
    [System.IO.Path]::DirectorySeparatorChar
$markdownFiles = @(
    Get-Item -LiteralPath (Join-Path $projectRoot 'README.md')
    Get-ChildItem -LiteralPath (Join-Path $projectRoot 'docs') -Recurse -File -Filter '*.md'
)
$problems = [System.Collections.Generic.List[string]]::new()
$linkPattern = '\[[^\]]+\]\(([^)]+)\)'

foreach ($file in $markdownFiles) {
    $content = Get-Content -LiteralPath $file.FullName -Raw -Encoding UTF8
    foreach ($match in [regex]::Matches($content, $linkPattern)) {
        $target = $match.Groups[1].Value.Trim()
        if ($target.StartsWith('<') -and $target.EndsWith('>')) {
            $target = $target.Substring(1, $target.Length - 2)
        }
        if ($target.StartsWith('#') -or $target -match '^[a-zA-Z][a-zA-Z0-9+.-]*:') {
            continue
        }
        $pathPart = ($target -split '#', 2)[0]
        if ([string]::IsNullOrWhiteSpace($pathPart)) {
            continue
        }
        $decoded = [System.Uri]::UnescapeDataString($pathPart)
        $resolved = [System.IO.Path]::GetFullPath((Join-Path $file.DirectoryName $decoded))
        if (-not (Test-Path -LiteralPath $resolved)) {
            $relativeFile = $file.FullName.Substring($projectPrefix.Length)
            $problems.Add("Broken documentation link in ${relativeFile}: $target")
        }
    }
}

if ($problems.Count -ne 0) {
    $problems | ForEach-Object { Write-Error $_ }
    throw "Documentation check failed with $($problems.Count) broken link(s)."
}

Write-Host "Documentation links passed: $($markdownFiles.Count) Markdown files checked."
