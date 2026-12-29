@echo off
setlocal
rem Use Windows PowerShell's modules even when launched by PowerShell 7.
set "PSModulePath=%SystemRoot%\System32\WindowsPowerShell\v1.0\Modules"
pushd "%~dp0"
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0scripts\build.ps1" -Package %*
set "result=%errorlevel%"
if "%result%"=="0" (
  echo Ready. See build-win\gui\BUPT-Talk.exe and out\BUPT-Talk-1.0.0-Windows-x64.zip
) else (
  echo Build failed. See docs\build.md and the messages above.
)
popd
if "%~1"=="" pause
exit /b %result%
