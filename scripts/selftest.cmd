@echo off
setlocal
pushd "%~dp0"
if exist "bupt-call.exe" (
    python.exe loopback.py --exe ".\bupt-call.exe" --output ".\captures"
) else (
    python.exe "..\tests\core\loopback.py"
)
if errorlevel 1 (echo Check Python 3.7+, the executable and the logs.) else (echo All scenarios passed.)
pause
popd
endlocal
