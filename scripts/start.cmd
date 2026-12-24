@echo off
setlocal
pushd "%~dp0"
if exist "bupt-call.exe" goto run
if not exist "..\build-win\bin\bupt-call.exe" (
    echo Build first with scripts\build.ps1
    pause
    popd
    exit /b 1
)
cd /d "..\build-win\bin"
:run
powershell.exe -NoProfile -Command "Get-NetIPAddress -AddressFamily IPv4 -ErrorAction SilentlyContinue | Where-Object { $_.IPAddress -notlike '127.*' } | Format-Table InterfaceAlias,IPAddress; $ip = Read-Host 'Enter YOUR local LAN IPv4'; if ($ip -notmatch '^[0-9.]+$') { exit 1 }; & .\bupt-call.exe --bind $ip --panel"
pause
popd
endlocal
