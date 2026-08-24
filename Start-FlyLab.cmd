@echo off
chcp 65001 >nul
setlocal
title FlyLab Launcher
pushd "%~dp0"
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0Start-FlyLab.ps1" %*
if errorlevel 1 (
  echo.
  echo FlyLab не удалось запустить. Проверьте сообщение выше.
  pause
)
popd
endlocal
