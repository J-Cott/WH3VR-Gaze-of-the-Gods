@echo off
title WH3VR update
powershell.exe -NoProfile -ExecutionPolicy RemoteSigned -File "%~dp0update.ps1"
echo.
pause
