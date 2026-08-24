[CmdletBinding()]
param(
    [switch]$HandshakeOnly
)

$ErrorActionPreference = 'Stop'
$projectRoot = Split-Path -Parent $MyInvocation.MyCommand.Path
$desktop = Join-Path $projectRoot 'out\build\windows-desktop-debug\flylab-desktop.exe'
$submit = Join-Path $projectRoot 'out\build\windows-desktop-debug\flylab-submit.exe'
$distribution = $env:FLYLAB_WSL_DISTRIBUTION
if ([string]::IsNullOrWhiteSpace($distribution)) {
    $availableDistributions = @(& wsl.exe --list --quiet) |
        ForEach-Object { ($_ -replace "`0", '').Trim() } |
        Where-Object { $_ -and $_ -notmatch '^docker-desktop' }
    $distribution = $availableDistributions |
        Where-Object { $_ -match 'Ubuntu' } |
        Select-Object -First 1
    if ([string]::IsNullOrWhiteSpace($distribution)) {
        $distribution = $availableDistributions | Select-Object -First 1
    }
}
if ([string]::IsNullOrWhiteSpace($distribution)) {
    throw 'Не найден Linux-дистрибутив WSL. Установите Ubuntu командой: wsl --install -d Ubuntu'
}

if (-not (Test-Path -LiteralPath $desktop) -or -not (Test-Path -LiteralPath $submit)) {
    throw 'Windows-клиент не собран. Откройте preset windows-desktop-debug в Visual Studio и выберите Build All.'
}

$stackProcess = $null
try {
    $stackProcess = Start-Process -FilePath 'wsl.exe' -ArgumentList @(
        '--distribution', $distribution,
        '--cd', $projectRoot,
        '--', 'bash', 'scripts/start_server_stack.sh'
    ) -WindowStyle Hidden -PassThru

    $wslAddressLine = & wsl.exe --distribution $distribution -- hostname -I
    $wslAddress = ($wslAddressLine.Trim() -split '\s+')[0]
    if ([string]::IsNullOrWhiteSpace($wslAddress)) {
        throw 'Не удалось определить IP-адрес Ubuntu.'
    }
    $endpoint = "${wslAddress}:50051"

    $ready = $false
    for ($attempt = 0; $attempt -lt 30; $attempt++) {
        & $submit --handshake $endpoint 2>$null | Out-Null
        if ($LASTEXITCODE -eq 0) {
            $ready = $true
            break
        }
        Start-Sleep -Milliseconds 500
    }
    if (-not $ready) {
        throw 'Linux-сервер не запустился. Проверьте logs\runtime\server.log и worker.log.'
    }
    if ($HandshakeOnly) {
        Write-Host "FlyLab: подключение к серверу $endpoint проверено"
        return
    }

    $env:FLYLAB_ENDPOINT = $endpoint
    $env:FLYLAB_DESKTOP_LOG_ROOT = Join-Path $projectRoot 'logs\desktop'
    $desktopProcess = Start-Process -FilePath $desktop -WorkingDirectory $projectRoot -Wait -PassThru
    if ($desktopProcess.ExitCode -ne 0) {
        throw "FlyLab Desktop завершился с кодом $($desktopProcess.ExitCode)."
    }
}
finally {
    & wsl.exe --distribution $distribution --cd $projectRoot -- bash scripts/stop_server_stack.sh
    if ($null -ne $stackProcess -and -not $stackProcess.HasExited) {
        $stackProcess.WaitForExit(3000) | Out-Null
    }
}
