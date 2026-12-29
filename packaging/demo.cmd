@echo off
setlocal
pushd "%~dp0"
if not exist "%LOCALAPPDATA%\BUPT Talk" mkdir "%LOCALAPPDATA%\BUPT Talk"
start "" "%~dp0BUPT-Talk.exe" --demo-a
start "" "%~dp0BUPT-Talk.exe" --demo-b
popd
endlocal
