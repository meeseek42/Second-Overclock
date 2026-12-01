@echo off
setlocal
"%SystemRoot%\System32\WindowsPowerShell\v1.0\powershell.exe" -NoLogo -NoProfile -ExecutionPolicy Bypass -File "%~dp0Clean-SecondOverclockSave.ps1" -Interactive
set "cleanupExit=%errorlevel%"
pause
exit /b %cleanupExit%
