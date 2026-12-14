@echo off
cd /d "%~dp0"
if not exist "build\RanielVerticalDesktop-v0.13.1.exe" (
  echo Missing app. Run build.cmd first.
  pause
  exit /b 1
)
start "" "build\RanielVerticalDesktop-v0.13.1.exe" --repair-startup
