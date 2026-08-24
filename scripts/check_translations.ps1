[CmdletBinding()]
param()

$ErrorActionPreference = 'Stop'
$projectRoot = Split-Path -Parent $PSScriptRoot
$catalogPaths = @(
    (Join-Path $projectRoot 'languages\flylab_ru.ts'),
    (Join-Path $projectRoot 'languages\flylab_en.ts')
)

$catalogs = foreach ($path in $catalogPaths) {
    [xml]$document = Get-Content -LiteralPath $path -Raw -Encoding UTF8
    $messages = @($document.TS.context.message)
    $sources = @($messages | ForEach-Object { [string]$_.source })
    $duplicates = @($sources | Group-Object | Where-Object Count -gt 1)
    $emptyTranslations = @($messages | Where-Object {
        [string]::IsNullOrWhiteSpace([string]$_.translation)
    })
    if ($duplicates.Count -ne 0) {
        throw "Duplicate sources in ${path}: $($duplicates.Name -join ', ')"
    }
    if ($emptyTranslations.Count -ne 0) {
        throw "Empty translations in ${path}: $($emptyTranslations.Count)"
    }
    [PSCustomObject]@{ Path = $path; Sources = $sources }
}

$missingInEnglish = @($catalogs[0].Sources | Where-Object { $_ -notin $catalogs[1].Sources })
$missingInRussian = @($catalogs[1].Sources | Where-Object { $_ -notin $catalogs[0].Sources })
if ($missingInEnglish.Count -ne 0 -or $missingInRussian.Count -ne 0) {
    throw "Catalog source sets differ. Missing EN=$($missingInEnglish.Count), RU=$($missingInRussian.Count)"
}

$desktopSources = Get-ChildItem (Join-Path $projectRoot 'apps\desktop') -Recurse -File |
    Where-Object Extension -in '.cpp', '.hpp'
$sourceText = ($desktopSources | ForEach-Object {
        Get-Content -LiteralPath $_.FullName -Raw -Encoding UTF8
    }) -join "`n"
$usedMessages = @([regex]::Matches(
        $sourceText,
        '(?<![A-Za-z0-9_])tr\(\s*((?:"(?:\\.|[^"\\])*"\s*)+)\)'
    ) | ForEach-Object {
        $parts = [regex]::Matches($_.Groups[1].Value, '"((?:\\.|[^"\\])*)"')
        ($parts | ForEach-Object { [regex]::Unescape($_.Groups[1].Value) }) -join ''
    } | Sort-Object -Unique)
$uncatalogued = @($usedMessages | Where-Object { $_ -notin $catalogs[0].Sources })
if ($uncatalogued.Count -ne 0) {
    throw "Desktop tr() messages missing from catalogs: $($uncatalogued -join ', ')"
}

Write-Host "Translation catalogs are aligned and cover desktop tr(): $($catalogs[0].Sources.Count) messages in RU and EN."
