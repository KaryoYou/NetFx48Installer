@echo off
rem One-click entry: detect and install .NET Framework 4.8
call "%~dp0NetFx48Installer.bat" /install
exit /b %errorlevel%
