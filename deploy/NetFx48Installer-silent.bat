@echo off
rem Silent entry: detect and install without prompts
call "%~dp0NetFx48Installer.bat" /install /silent
exit /b %errorlevel%
