[CmdletBinding(SupportsShouldProcess)]
param(
    [switch]$Deep
)

$ErrorActionPreference = 'Stop'
$projectRoot = [System.IO.Path]::GetFullPath((Split-Path -Parent $PSScriptRoot))
$projectPrefix = $projectRoot.TrimEnd([System.IO.Path]::DirectorySeparatorChar) +
    [System.IO.Path]::DirectorySeparatorChar

$targets = @(
    (Join-Path $projectRoot '.vs'),
    (Join-Path $projectRoot 'CMakeFiles'),
    (Join-Path $projectRoot 'runs'),
    (Join-Path $projectRoot 'logs'),
    (Join-Path $projectRoot 'out\runtime'),
    (Join-Path $projectRoot 'out\handshake.out'),
    (Join-Path $projectRoot 'out\handshake.err')
)

foreach ($target in $targets) {
    $resolved = [System.IO.Path]::GetFullPath($target)
    if (-not $resolved.StartsWith($projectPrefix, [System.StringComparison]::OrdinalIgnoreCase)) {
        throw "Refusing to clean path outside project: $resolved"
    }
    if ((Test-Path -LiteralPath $resolved) -and $PSCmdlet.ShouldProcess($resolved, 'Remove generated data')) {
        Remove-Item -LiteralPath $resolved -Recurse -Force
    }
}

$importedDataRoot = Join-Path $projectRoot 'data\imported'
if (Test-Path -LiteralPath $importedDataRoot) {
    Get-ChildItem -LiteralPath $importedDataRoot -Directory | ForEach-Object {
        $resolved = [System.IO.Path]::GetFullPath($_.FullName)
        if (-not $resolved.StartsWith($projectPrefix, [System.StringComparison]::OrdinalIgnoreCase)) {
            throw "Refusing to clean path outside project: $resolved"
        }
        if (@(Get-ChildItem -LiteralPath $resolved -Force).Count -eq 0 -and
            $PSCmdlet.ShouldProcess($resolved, 'Remove empty imported-data directory')) {
            Remove-Item -LiteralPath $resolved -Force
        }
    }
}

$previewRoot = Join-Path $projectRoot 'out\build\windows-desktop-debug'
if (Test-Path -LiteralPath $previewRoot) {
    Get-ChildItem -LiteralPath $previewRoot -File -Filter '*.bmp' | ForEach-Object {
        if ($PSCmdlet.ShouldProcess($_.FullName, 'Remove generated UI preview')) {
            Remove-Item -LiteralPath $_.FullName -Force
        }
    }
}

if ($Deep) {
    $staleVcpkgRoot = Join-Path $previewRoot 'vcpkg_installed'
    $resolvedVcpkgRoot = [System.IO.Path]::GetFullPath($staleVcpkgRoot)
    if (-not $resolvedVcpkgRoot.StartsWith(
            $projectPrefix, [System.StringComparison]::OrdinalIgnoreCase)) {
        throw "Refusing to clean path outside project: $resolvedVcpkgRoot"
    }
    if ((Test-Path -LiteralPath $resolvedVcpkgRoot) -and
        $PSCmdlet.ShouldProcess($resolvedVcpkgRoot, 'Remove stale in-build vcpkg tree')) {
        $longVcpkgPath = '\\?\' + $resolvedVcpkgRoot
        [System.IO.Directory]::Delete($longVcpkgPath, $true)
    }
    if (Test-Path -LiteralPath $previewRoot) {
        Get-ChildItem -LiteralPath $previewRoot -File |
            Where-Object Extension -in '.pdb', '.ilk' |
            ForEach-Object {
                if ($PSCmdlet.ShouldProcess($_.FullName, 'Remove regenerable debug metadata')) {
                    Remove-Item -LiteralPath $_.FullName -Force
                }
            }
    }
    $buildRoot = Join-Path $projectRoot 'out\build'
    $obsoleteBuildArtifacts = @(
        'flylab-cli',
        'CMakeFiles\flylab-cli.dir',
        'CMakeFiles\flylab_core.dir\core\src\simulator.cpp.o'
    )
    if (Test-Path -LiteralPath $buildRoot) {
        foreach ($buildDirectory in Get-ChildItem -LiteralPath $buildRoot -Directory) {
            foreach ($relativeArtifact in $obsoleteBuildArtifacts) {
                $artifact = [System.IO.Path]::GetFullPath(
                    (Join-Path $buildDirectory.FullName $relativeArtifact))
                if (-not $artifact.StartsWith(
                        $projectPrefix, [System.StringComparison]::OrdinalIgnoreCase)) {
                    throw "Refusing to clean path outside project: $artifact"
                }
                if (-not (Test-Path -LiteralPath $artifact)) {
                    continue
                }
                if ($PSCmdlet.ShouldProcess($artifact, 'Remove obsolete legacy build artifact')) {
                    if ([System.IO.Directory]::Exists($artifact)) {
                        [System.IO.Directory]::Delete(('\\?\' + $artifact), $true)
                    } else {
                        Remove-Item -LiteralPath $artifact -Force
                    }
                }
            }
        }
    }
}

if ($WhatIfPreference) {
    Write-Host 'FlyLab cleanup preview completed; no files were removed.'
} else {
  Write-Host 'FlyLab generated runs, logs, runtime metadata and UI previews were cleaned.'
}
Write-Host 'Active builds under out/build were preserved.'
if ($Deep -and -not $WhatIfPreference) {
    Write-Host 'Deep cleanup removed stale in-build dependencies and regenerable PDB/ILK files.'
} elseif ($Deep) {
    Write-Host 'Deep cleanup would remove stale in-build dependencies and regenerable PDB/ILK files.'
}
