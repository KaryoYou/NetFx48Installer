@echo off
setlocal EnableExtensions EnableDelayedExpansion
rem ================================================================
rem  NetFx48Installer.bat  v4   .NET Framework 4.8 检测与离线部署
rem  用法 : NetFx48Installer.bat      详细报告，结束自动暂停
rem         NetFx48Installer.bat /q   单行机读结果
rem         NetFx48Installer.bat /install  检测后自动装缺失补丁和 .NET 4.8
rem         NetFx48Installer.bat /install /silent  无确认、无暂停的静默安装
rem  安装 : 本地 packages 目录优先，缺包时从微软官方下载；Win7 RTM 先自动装 SP1，装完提示手动重启
rem  日志 : %TEMP%\NetFx48Installer.log（该目录不可写时存到脚本所在目录）
rem  编码 : 默认 GBK(936)；若另存为 UTF-8，请把下一行的 936 改为 65001
rem  退出码: 0=已安装或可直接安装  1=需先升级系统/装前置补丁
rem          2=系统不支持 4.8      3=检测未完成
rem  说明 : 只检测，不安装、不修改系统
rem ================================================================

set "QUIET=0"
set "INSTALL=0"
set "SILENT=0"
:ParseArgs
if "%~1"=="" goto :ArgsDone
if /i "%~1"=="/q" set "QUIET=1"
if /i "%~1"=="/install" set "INSTALL=1"
if /i "%~1"=="/silent" set "SILENT=1"
shift
goto :ParseArgs
:ArgsDone
if "!SILENT!"=="1" set "INSTALL=1"
if "!SILENT!"=="1" set "QUIET=1"
if "!INSTALL!"=="1" if "!SILENT!"=="0" set "QUIET=0"

rem 保存原控制台码页，退出时恢复，避免影响同一窗口的后续命令
set "OLDCP="
for /f "tokens=2 delims=:" %%A in ('chcp 2^>nul') do set "OLDCP=%%A"
set "OLDCP=%OLDCP: =%"
chcp 936 >nul 2>&1
if errorlevel 1 if "!QUIET!"=="0" echo 提示：当前控制台不支持中文码页，中文可能显示为乱码。

title .NET Framework 4.8 Compatibility Check

rem 已安装时不请求提权，直接输出报告
if "!INSTALL!"=="1" (
  call :GetNetInfo
  if "!NET48!"=="1" set "INSTALL=0"
)

rem /install 需要管理员权限，非管理员时自动请求系统确认后重启自身
set "ISADMIN=0"
fltmc >nul 2>&1 && set "ISADMIN=1"
if "!INSTALL!"=="1" if "!ISADMIN!"=="0" (
  set "RUNARGS=/install"
  if "!SILENT!"=="1" set "RUNARGS=/install /silent"
  echo 需要管理员权限，正在请求系统确认 ...
  powershell -NoProfile -Command "Start-Process -FilePath '%~f0' -ArgumentList '!RUNARGS!' -Verb RunAs" 2>nul
  if errorlevel 1 (
    echo 未能自动获取管理员权限，请右键选择“以管理员身份运行”后重试。
    if "!SILENT!"=="0" pause >nul
    exit /b 1
  )
  exit /b 0
)

set "RC=3"
set "RESULT=UNKNOWN"
set "ADVICE=检测未完成"
set "MISS="
set "BLOCK="
set "PATCHABLE="
set "FREEGB="
set "PENDING=0"
set "PENDINGFILE=0"
set "LASTERR="
set "NEEDSP1=0"

set "LOG=%TEMP%\NetFx48Installer.log"
if not defined TEMP set "LOG=%~dp0NetFx48Installer.log"
>"%LOG%" echo. 2>nul
if not exist "%LOG%" set "LOG=%~dp0NetFx48Installer.log"
>"%LOG%" echo. 2>nul
if not exist "%LOG%" set "LOG=NUL"
>"%LOG%" echo [%DATE% %TIME%] NetFx48Installer v4 start

call :Step "脚本已启动，日志写入 %LOG%"
call :Step "[1/4] 读取系统版本 ..."
call :GetOSInfo
if "!BUILD!"=="0" (
  set "RESULT=ERROR"
  set "ADVICE=无法读取系统版本，请右键以管理员身份运行后重试。"
  goto :Finish
)

call :Step "[2/4] 读取 .NET Framework 版本 ..."
call :GetNetInfo
call :Step "[3/4] 检查权限、磁盘与重启状态 ..."
call :CheckEnv
call :Step "[4/4] 判断兼容性 ..."

if "!NET48!"=="1" (
  set "RESULT=INSTALLED"
  set "RC=0"
  set "ADVICE=已安装 .NET Framework !NETNAME!，无需处理。"
  goto :Finish
)

if !BUILD! GEQ 22000 goto :Chk_OK
if !BUILD! GEQ 14393 goto :Chk_OK
if !BUILD! EQU 9600  goto :Chk_OK
if !BUILD! EQU 9200  goto :Chk_9200
if !BUILD! EQU 7601  goto :Chk_Win7SP1
if !BUILD! EQU 7600  goto :Chk_Win7RTM
if !BUILD! GEQ 10240 goto :Chk_Win10Old
goto :Chk_Unsupported

:Chk_OK
set "RESULT=READY"
set "RC=0"
set "ADVICE=系统支持 .NET Framework 4.8，可直接安装，无需额外补丁。"
if "!BUILD!"=="9600" if not exist "%SystemRoot%\System32\d3dcompiler_47.dll" set "ADVICE=系统支持 4.8，但缺少 d3dcompiler_47.dll，建议先装 KB4019990 再安装。"
goto :Finish

:Chk_9200
if /i "!INSTTYPE!"=="Server" goto :Chk_OK
set "RESULT=UNSUPPORTED"
set "RC=2"
set "ADVICE=Windows 8（非 8.1）不支持 .NET Framework 4.8，需先升级到 Windows 8.1。"
goto :Finish

:Chk_Win10Old
set "RESULT=UNSUPPORTED"
set "RC=2"
set "ADVICE=Windows 10 版本过旧（build !BUILD!），4.8 需要 1607/build 14393 及以上，请先升级系统。"
goto :Finish

:Chk_Unsupported
set "RESULT=UNSUPPORTED"
set "RC=2"
set "ADVICE=!OSNAME! 不支持 .NET Framework 4.8，最低要求 Win7 SP1 / Server 2008 R2 SP1。"
goto :Finish

:Chk_Win7RTM
set "RESULT=NEED_SP1"
set "RC=1"
set "NEEDSP1=1"
set "HAS_2533552=0"
call :CheckKbFallback KB2533552 HAS_2533552
set "MISS=KB976932（Windows 7 SP1）"
if "!HAS_2533552!"=="0" set "MISS=KB2533552（SP1 前置更新）、!MISS!"
call :CheckPatchable
set "ADVICE=Windows 7 未装 SP1，4.8 无法直接安装。用 /install 可自动安装 SP1 前置更新和 SP1（共约 900MB，装完必须重启），重启后再装 KB4490628、KB4474419、KB4019990 和 .NET 4.8（!ARCH! 版）；也可以手动升级 SP1。"
goto :Finish

:Chk_Win7SP1
call :CheckKBs
set "MISS="
if "!HAS_SSU!"=="0"  set "MISS=!MISS!KB4490628 "
if "!HAS_SHA2!"=="0" set "MISS=!MISS!KB4474419 "
if "!HAS_D3D!"=="0"  set "MISS=!MISS!KB4019990 "
if not defined MISS (
  set "RESULT=READY"
  set "RC=0"
  set "ADVICE=前置补丁齐全，可直接安装 .NET Framework 4.8（!ARCH! 版）。"
  goto :Finish
)
set "RESULT=NEED_PATCH"
set "RC=1"
call :CheckPatchable
set "ADVICE=缺少前置补丁：!MISS!安装顺序：KB4490628 → KB4474419 → KB4019990 → .NET 4.8（!ARCH! 版）。"
echo !PRODUCT! | findstr /i "Embedded POSReady" >nul && set "ADVICE=!ADVICE! 注意：疑似 Embedded/POSReady 系统，补丁适用性需单独确认。"
goto :Finish

rem ================================================================
:Finish
if "!PENDING!"=="1" if not "!RESULT!"=="INSTALLED" set "ADVICE=!ADVICE! 注意：系统有待重启的更新，建议先重启再安装。"
if "!INSTALL!"=="1" call :DoInstall

if "!QUIET!"=="1" (
  >>"%LOG%" echo ADVICE=!ADVICE!
  echo RESULT=!RESULT!;BUILD=!BUILD!;ARCH=!ARCH!;NETREL=!NETREL!;RC=!RC!;PENDING=!PENDING!;PENDINGFILE=!PENDINGFILE!;FREEGB=!FREEGB!;MISS=!MISS!;OSNAME=!OSNAME!
  >>"%LOG%" echo RESULT=!RESULT!;BUILD=!BUILD!;ARCH=!ARCH!;NETREL=!NETREL!;RC=!RC!;PENDING=!PENDING!;PENDINGFILE=!PENDINGFILE!;FREEGB=!FREEGB!;MISS=!MISS!;OSNAME=!OSNAME!
  if defined OLDCP chcp !OLDCP! >nul 2>&1
  endlocal & exit /b !RC!
)

>>"%LOG%" echo OS=!OSNAME! BUILD=!BUILD! ARCH=!ARCH! NET=!NETNAME! RESULT=!RESULT! RC=!RC! PENDING=!PENDING! PENDINGFILE=!PENDINGFILE!
>>"%LOG%" echo ADVICE=!ADVICE!
echo.
echo ============================================================
echo    检测结果
echo ============================================================
echo    操作系统   : !OSNAME!
echo    系统架构   : !ARCH!
echo    当前 .NET  : !NETNAME!
if "!NET48!"=="1" (echo    4.8 状态   : 已安装) else (echo    4.8 状态   : 未安装)
if "!ADMIN!"=="1" (echo    管理员权限 : 是) else (echo    管理员权限 : 否)
if "!PENDING!"=="1" (echo    待重启     : 是) else (echo    待重启     : 否)
if "!PENDINGFILE!"=="1" echo    挂起文件操作 : 是（第三方软件安排，不影响结论）
if defined FREEGB echo    系统盘剩余 : !FREEGB! GB
if defined MISS      echo    缺少补丁   : !MISS!
if defined PATCHABLE echo    补丁可行性 : !PATCHABLE!
if defined BLOCK     echo    阻塞项     : !BLOCK!
echo ------------------------------------------------------------
echo    结论：!ADVICE!
echo ============================================================
echo    日志文件：%LOG%
echo.
echo 按任意键关闭 ...
pause >nul
if defined OLDCP chcp !OLDCP! >nul 2>&1
endlocal & exit /b %RC%

rem ================================================================
rem  子过程
rem ================================================================
:Step
if "!QUIET!"=="0" echo %~1
>>"%LOG%" echo %~1
exit /b

:Download
rem %1=地址 %2=保存路径 %3=最小字节数（可选，防止半截文件）
set "DLURL=%~1"
set "DLOUT=%~2"
set "DLMIN=%~3"
if not defined DLMIN set "DLMIN=1"
if not defined DLURL exit /b 1
if not defined DLOUT exit /b 1
set "DLHTTP=!DLURL:https://=http://!"
call :Step "下载：!DLURL!"
>>"%LOG%" echo [DOWNLOAD] !DLURL!
powershell -NoProfile -Command "try { [Net.ServicePointManager]::SecurityProtocol=[Net.SecurityProtocolType]::Tls12 } catch { }; $c=New-Object Net.WebClient; $c.Headers.Add('User-Agent','Mozilla/5.0'); $c.DownloadFile('!DLURL!','!DLOUT!')" >nul 2>&1
chcp 936 >nul 2>&1
call :FileOk "!DLOUT!" !DLMIN!
if not errorlevel 1 exit /b 0
if /i "!DLHTTP!"=="!DLURL!" goto :DlFail
call :Step "HTTPS 下载失败，改用 HTTP 直连重试 ..."
>>"%LOG%" echo [DOWNLOAD] fallback !DLHTTP!
powershell -NoProfile -Command "$c=New-Object Net.WebClient; $c.Headers.Add('User-Agent','Mozilla/5.0'); $c.DownloadFile('!DLHTTP!','!DLOUT!')" >nul 2>&1
chcp 936 >nul 2>&1
call :FileOk "!DLOUT!" !DLMIN!
if not errorlevel 1 exit /b 0
:DlFail
if exist "!DLOUT!" for %%F in ("!DLOUT!") do if %%~zF LEQ 0 del /f /q "!DLOUT!" >nul 2>&1
exit /b 1

:FileOk
if not exist "%~1" exit /b 1
set "FOKMIN=%~2"
if not defined FOKMIN set "FOKMIN=1"
for %%F in ("%~1") do if %%~zF LSS !FOKMIN! exit /b 1
exit /b 0

rem 各补丁的微软官方直连地址（HTTPS 由 :Download 先试，失败自动改 HTTP）
:GetKbUrl
set "KBURL="
if /i "%~1"=="KB2533552" (
  if /i "%~2"=="x86" set "KBURL=https://catalog.s.download.windowsupdate.com/msdownload/update/software/crup/2011/05/windows6.1-kb2533552-x86_f2061d1c40b34f88efbe55adf6803d278aa67064.msu"
  if /i "%~2"=="x64" set "KBURL=https://catalog.s.download.windowsupdate.com/msdownload/update/software/crup/2011/05/windows6.1-kb2533552-x64_0ba5ac38d4e1c9588a1e53ad390d23c1e4ecd04d.msu"
)
if /i "%~1"=="KB976932" (
  if /i "%~2"=="x86" set "KBURL=https://catalog.s.download.windowsupdate.com/msdownload/update/software/svpk/2011/02/windows6.1-kb976932-x86_c3516bc5c9e69fee6d9ac4f981f5b95977a8a2fa.exe"
  if /i "%~2"=="x64" set "KBURL=https://catalog.s.download.windowsupdate.com/msdownload/update/software/svpk/2011/02/windows6.1-kb976932-x64_74865ef2562006e51d7f9333b4a8d45b7a749dab.exe"
)
if /i "%~1"=="KB4490628" (
  if /i "%~2"=="x86" set "KBURL=https://catalog.s.download.windowsupdate.com/c/msdownload/update/software/secu/2019/03/windows6.1-kb4490628-x86_3cdb3df55b9cd7ef7fcb24fc4e237ea287ad0992.msu"
  if /i "%~2"=="x64" set "KBURL=https://catalog.s.download.windowsupdate.com/c/msdownload/update/software/secu/2019/03/windows6.1-kb4490628-x64_d3de52d6987f7c8bdc2c015dca69eac96047c76e.msu"
)
if /i "%~1"=="KB4474419" (
  if /i "%~2"=="x86" set "KBURL=https://catalog.s.download.windowsupdate.com/c/msdownload/update/software/secu/2019/09/windows6.1-kb4474419-v3-x86_0f687d50402790f340087c576886501b3223bec6.msu"
  if /i "%~2"=="x64" set "KBURL=https://catalog.s.download.windowsupdate.com/c/msdownload/update/software/secu/2019/09/windows6.1-kb4474419-v3-x64_b5614c6cea5cb4e198717789633dca16308ef79c.msu"
)
if /i "%~1"=="KB4019990" (
  if /i "%~2"=="x86" set "KBURL=https://catalog.s.download.windowsupdate.com/c/msdownload/update/software/updt/2017/05/windows6.1-kb4019990-x86_1365fb557d5e5917cbf59b507eac066ad89ea3f7.msu"
  if /i "%~2"=="x64" set "KBURL=https://catalog.s.download.windowsupdate.com/c/msdownload/update/software/updt/2017/05/windows6.1-kb4019990-x64_35cc310e81ef23439ba0ec1f11d7b71dd34adfe5.msu"
)
exit /b 0

:GetReg
set "%~3="
for /f "tokens=1,2,*" %%A in ('reg query "%~1" /v "%~2" 2^>nul') do (
  if /i "%%A"=="%~2" if not defined %~3 set "%~3=%%C"
)
exit /b

:GetOSInfo
call :GetReg "HKLM\SOFTWARE\Microsoft\Windows NT\CurrentVersion" CurrentBuildNumber BUILD
if not defined BUILD call :GetReg "HKLM\SOFTWARE\Microsoft\Windows NT\CurrentVersion" CurrentBuild BUILD
call :GetReg "HKLM\SOFTWARE\Microsoft\Windows NT\CurrentVersion" ProductName PRODUCT
call :GetReg "HKLM\SOFTWARE\Microsoft\Windows NT\CurrentVersion" InstallationType INSTTYPE
call :GetReg "HKLM\SOFTWARE\Microsoft\Windows NT\CurrentVersion" CSDVersion CSD

if not defined BUILD set "BUILD=0"
for /f "delims=0123456789" %%A in ("!BUILD!") do set "BUILD=0"
if not defined PRODUCT set "PRODUCT=Unknown"
if not defined INSTTYPE set "INSTTYPE=Client"
if /i not "!INSTTYPE!"=="Server" (
  echo !PRODUCT! | findstr /i "Server" >nul && set "INSTTYPE=Server"
)

set "ARCH=x86"
if /i "%PROCESSOR_ARCHITECTURE%"=="AMD64" set "ARCH=x64"
if /i "%PROCESSOR_ARCHITECTURE%"=="ARM64" set "ARCH=ARM64"
if /i "%PROCESSOR_ARCHITEW6432%"=="AMD64" set "ARCH=x64"
if /i "%PROCESSOR_ARCHITEW6432%"=="ARM64" set "ARCH=ARM64"

set "OSNAME=!PRODUCT!"
if "!BUILD!"=="6002" set "OSNAME=Windows Vista SP2 (6002) [!PRODUCT!]"
if "!BUILD!"=="6002" if /i "!INSTTYPE!"=="Server" set "OSNAME=Windows Server 2008 SP2 (6002) [!PRODUCT!]"
if "!BUILD!"=="7600" set "OSNAME=Windows 7 RTM (7600) [!PRODUCT!]"
if "!BUILD!"=="7600" if /i "!INSTTYPE!"=="Server" set "OSNAME=Windows Server 2008 R2 RTM (7600) [!PRODUCT!]"
if "!BUILD!"=="7601" set "OSNAME=Windows 7 SP1 (7601) [!PRODUCT!]"
if "!BUILD!"=="7601" if /i "!INSTTYPE!"=="Server" set "OSNAME=Windows Server 2008 R2 SP1 (7601) [!PRODUCT!]"
if "!BUILD!"=="9200" set "OSNAME=Windows 8 (9200) [!PRODUCT!]"
if "!BUILD!"=="9200" if /i "!INSTTYPE!"=="Server" set "OSNAME=Windows Server 2012 (9200) [!PRODUCT!]"
if "!BUILD!"=="9600" set "OSNAME=Windows 8.1 (9600) [!PRODUCT!]"
if "!BUILD!"=="9600" if /i "!INSTTYPE!"=="Server" set "OSNAME=Windows Server 2012 R2 (9600) [!PRODUCT!]"
if "!BUILD!"=="10240" set "OSNAME=Windows 10 1507 (10240) [!PRODUCT!]"
if "!BUILD!"=="10586" set "OSNAME=Windows 10 1511 (10586) [!PRODUCT!]"
if "!BUILD!"=="14393" set "OSNAME=Windows 10 1607 (14393) [!PRODUCT!]"
if "!BUILD!"=="14393" if /i "!INSTTYPE!"=="Server" set "OSNAME=Windows Server 2016 (14393) [!PRODUCT!]"
if "!BUILD!"=="15063" set "OSNAME=Windows 10 1703 (15063) [!PRODUCT!]"
if "!BUILD!"=="16299" set "OSNAME=Windows 10 1709 (16299) [!PRODUCT!]"
if "!BUILD!"=="17134" set "OSNAME=Windows 10 1803 (17134) [!PRODUCT!]"
if "!BUILD!"=="17763" set "OSNAME=Windows 10 1809 (17763) [!PRODUCT!]"
if "!BUILD!"=="17763" if /i "!INSTTYPE!"=="Server" set "OSNAME=Windows Server 2019 (17763) [!PRODUCT!]"
if "!BUILD!"=="18362" set "OSNAME=Windows 10 1903 (18362) [!PRODUCT!]"
if "!BUILD!"=="18363" set "OSNAME=Windows 10 1909 (18363) [!PRODUCT!]"
if "!BUILD!"=="19041" set "OSNAME=Windows 10 2004 (19041) [!PRODUCT!]"
if "!BUILD!"=="19042" set "OSNAME=Windows 10 20H2 (19042) [!PRODUCT!]"
if "!BUILD!"=="19043" set "OSNAME=Windows 10 21H1 (19043) [!PRODUCT!]"
if "!BUILD!"=="19044" set "OSNAME=Windows 10 21H2 (19044) [!PRODUCT!]"
if "!BUILD!"=="19045" set "OSNAME=Windows 10 22H2 (19045) [!PRODUCT!]"
if "!BUILD!"=="20348" set "OSNAME=Windows Server 2022 (20348) [!PRODUCT!]"
if "!BUILD!"=="22000" set "OSNAME=Windows 11 21H2 (22000) [!PRODUCT!]"
if "!BUILD!"=="22621" set "OSNAME=Windows 11 22H2 (22621) [!PRODUCT!]"
if "!BUILD!"=="22631" set "OSNAME=Windows 11 23H2 (22631) [!PRODUCT!]"
if "!BUILD!"=="26100" set "OSNAME=Windows 11 24H2 (26100) [!PRODUCT!]"
if "!BUILD!"=="26100" if /i "!INSTTYPE!"=="Server" set "OSNAME=Windows Server 2025 (26100) [!PRODUCT!]"
if "!BUILD!"=="26200" set "OSNAME=Windows 11 25H2 (26200) [!PRODUCT!]"
if !BUILD! GEQ 22000 if /i "!INSTTYPE!"=="Server" if "!OSNAME!"=="!PRODUCT!" set "OSNAME=Windows Server (build !BUILD!) [!PRODUCT!]"
if !BUILD! GEQ 22000 if "!OSNAME!"=="!PRODUCT!" set "OSNAME=Windows 11 (build !BUILD!) [!PRODUCT!]"
chcp 936 >nul 2>&1
exit /b

:GetNetInfo
set "NETREL=0"
set "RAW="
set "NETREAD=0"
for /f "tokens=3" %%A in ('reg query "HKLM\SOFTWARE\Microsoft\NET Framework Setup\NDP\v4\Full" /v Release /reg:64 2^>nul ^| findstr /i /c:"Release"') do if not defined RAW set "RAW=%%A"
if not defined RAW for /f "tokens=3" %%A in ('reg query "HKLM\SOFTWARE\Microsoft\NET Framework Setup\NDP\v4\Full" /v Release 2^>nul ^| findstr /i /c:"Release"') do if not defined RAW set "RAW=%%A"
if defined RAW (
  set "NETREAD=1"
  set /a NETREL=RAW 2>nul
  if not defined NETREL set "NETREL=0"
)
if "!NETREAD!"=="0" set "NETNAME=未检测到 4.x（未安装或读取失败）"
if "!NETREAD!"=="1" set "NETNAME=4.x"
if !NETREL! GEQ 378389 set "NETNAME=4.5"
if !NETREL! GEQ 378675 set "NETNAME=4.5.1"
if !NETREL! GEQ 379893 set "NETNAME=4.5.2"
if !NETREL! GEQ 393295 set "NETNAME=4.6"
if !NETREL! GEQ 394254 set "NETNAME=4.6.1"
if !NETREL! GEQ 394802 set "NETNAME=4.6.2"
if !NETREL! GEQ 460798 set "NETNAME=4.7"
if !NETREL! GEQ 461308 set "NETNAME=4.7.1"
if !NETREL! GEQ 461808 set "NETNAME=4.7.2"
if !NETREL! GEQ 528040 set "NETNAME=4.8"
if !NETREL! GEQ 533320 set "NETNAME=4.8.1"
if "!NETREAD!"=="1" set "NETNAME=!NETNAME! (Release !NETREL!)"
set "NET48=0"
if !NETREL! GEQ 528040 set "NET48=1"
chcp 936 >nul 2>&1
exit /b

:CheckEnv
set "ADMIN=0"
fltmc >nul 2>&1 && set "ADMIN=1"
if "!ADMIN!"=="0" net session >nul 2>&1 && set "ADMIN=1"

set "FREEGB="
for /f "usebackq delims=" %%A in (`powershell -NoProfile -Command "[math]::Floor((Get-PSDrive %SystemDrive:~0,1%).Free/1GB)" 2^>nul`) do if not defined FREEGB set "FREEGB=%%A"
if not defined FREEGB if exist "%SystemRoot%\System32\wbem\wmic.exe" (
  for /f "tokens=2 delims==" %%A in ('wmic logicaldisk where "DeviceID='%SystemDrive%'" get FreeSpace /value 2^>nul ^| find "="') do set "FREEB=%%A"
  if defined FREEB set "FREEGB=!FREEB:~0,-9!"
)
if defined FREEGB for /f "delims=0123456789" %%A in ("!FREEGB!") do set "FREEGB="

set "PENDING=0"
set "PENDINGFILE=0"
reg query "HKLM\SOFTWARE\Microsoft\Windows\CurrentVersion\Component Based Servicing\RebootPending" >nul 2>&1 && set "PENDING=1"
reg query "HKLM\SOFTWARE\Microsoft\Windows\CurrentVersion\WindowsUpdate\Auto Update\RebootRequired" >nul 2>&1 && set "PENDING=1"
reg query "HKLM\SYSTEM\CurrentControlSet\Control\Session Manager" /v PendingFileRenameOperations >nul 2>&1 && set "PENDINGFILE=1"
chcp 936 >nul 2>&1
exit /b

:CheckKBs
set "QFE="
if exist "%SystemRoot%\System32\wbem\wmic.exe" (
  for /f "delims=" %%A in ('wmic qfe get HotFixID 2^>nul ^| findstr /i "KB"') do set "QFE=!QFE! %%A"
)
if not defined QFE (
  for /f "delims=" %%A in ('powershell -NoProfile -Command "Get-HotFix ^| Select-Object -ExpandProperty HotFixID" 2^>nul') do set "QFE=!QFE! %%A"
)

set "HAS_SSU=0"
set "HAS_SHA2=0"
set "HAS_D3D=0"
if defined QFE (
  echo !QFE! | findstr /i /c:"KB4490628" >nul && set "HAS_SSU=1"
  echo !QFE! | findstr /i /c:"KB4474419" >nul && set "HAS_SHA2=1"
  echo !QFE! | findstr /i /c:"KB4019990" >nul && set "HAS_D3D=1"
)
if "!HAS_SSU!"=="0"  call :CheckKbFallback KB4490628 HAS_SSU
if "!HAS_SHA2!"=="0" call :CheckKbFallback KB4474419 HAS_SHA2
if "!HAS_D3D!"=="0"  call :CheckKbFallback KB4019990 HAS_D3D
if "!HAS_D3D!"=="0"  if exist "%SystemRoot%\System32\d3dcompiler_47.dll" set "HAS_D3D=1"
chcp 936 >nul 2>&1
exit /b

:CheckKbFallback
reg query "HKLM\SOFTWARE\Microsoft\Windows\CurrentVersion\Component Based Servicing\Packages" /f "%~1" /k /s >nul 2>&1 && set "%~2=1"
if "!%~2!"=="1" exit /b
dir /b "%SystemRoot%\servicing\Packages\*%~1*" >nul 2>&1 && set "%~2=1"
exit /b

:CheckPatchable
set "BLOCK="
set "MINGB=2"
if "!NEEDSP1!"=="1" set "MINGB=6"
if "!ADMIN!"=="0" set "BLOCK=!BLOCK!缺少管理员权限；"
if "!PENDING!"=="1" set "BLOCK=!BLOCK!系统有待重启的更新；"
set "FREENUM=!FREEGB!"
if not defined FREENUM set "FREENUM=999"
if !FREENUM! LSS !MINGB! set "BLOCK=!BLOCK!系统盘剩余空间不足 !MINGB!GB；"
if not defined BLOCK (
  if "!NEEDSP1!"=="1" (
    set "PATCHABLE=可以安装，需联网下载 SP1（约 900MB），装完必须重启"
  ) else (
    set "PATCHABLE=可以安装，需联网下载补丁"
  )
) else (
  set "PATCHABLE=暂不可直接安装，请先处理阻塞项"
)
exit /b

rem ================================================================
rem  自动安装
rem ================================================================
:DoInstall
if "!RESULT!"=="INSTALLED" exit /b 0
if "!RESULT!"=="UNSUPPORTED" exit /b 0
if "!RESULT!"=="ERROR" exit /b 0
if "!PENDING!"=="1" (
  set "ADVICE=系统有待重启的更新，请先重启电脑，然后再次运行 NetFx48Installer.bat /install。"
  set "RC=1"
  exit /b 0
)
if "!RESULT!"=="NEED_SP1" (
  set "SP1FREE=!FREEGB!"
  if not defined SP1FREE set "SP1FREE=999"
  if !SP1FREE! LSS 6 (
    set "ADVICE=系统盘剩余空间不足 6GB，无法安装 Windows 7 SP1，请清理磁盘后重试。"
    set "RC=1"
    exit /b 0
  )
  if "!SILENT!"=="0" (
    echo.
    echo 即将安装 Windows 7 SP1：
    echo    1. 安装 SP1 前置更新 KB2533552 和 SP1（KB976932，约 900MB，需联网下载）
    echo    2. 重启电脑
    echo    3. 重启后再次运行 NetFx48Installer.bat /install，继续装 KB4490628、KB4474419、KB4019990 和 .NET 4.8
    echo SP1 安装通常需要 30-60 分钟，完成后必须重启才能继续。
    choice /c YN /n /m "继续？[Y/N] "
    if errorlevel 2 (
      set "ADVICE=已取消自动安装。"
      set "RC=1"
      exit /b 0
    )
  )
  set "PKGDIR=%~dp0packages"
  if not exist "!PKGDIR!" mkdir "!PKGDIR!" >nul 2>&1
  >>"%LOG%" echo [INSTALL] start RESULT=NEED_SP1
  call :InstallSp1
  set "IRC=!errorlevel!"
  if "!IRC!"=="2" (
    set "RESULT=NEED_REBOOT"
    set "RC=1"
    set "PATCHABLE="
    set "BLOCK="
    exit /b 0
  )
  set "RESULT=INSTALL_FAILED"
  set "RC=1"
  set "ADVICE=自动安装未完成：!LASTERR! 详见日志 %LOG%。"
  exit /b 0
)

if "!SILENT!"=="0" (
  echo.
  echo 即将执行自动安装：
  if "!RESULT!"=="NEED_PATCH" echo    1. 安装缺失补丁：!MISS!
  if "!RESULT!"=="NEED_PATCH" echo    2. 安装 .NET Framework 4.8
  if "!RESULT!"=="READY" echo    安装 .NET Framework 4.8
  echo 安装过程可能持续 10-20 分钟；完成后只提示重启，不会自动重启。
  choice /c YN /n /m "继续？[Y/N] "
  if errorlevel 2 (
    set "ADVICE=已取消自动安装。"
    set "RC=1"
    exit /b 0
  )
)

set "PKGDIR=%~dp0packages"
if not exist "%PKGDIR%" mkdir "%PKGDIR%" >nul 2>&1
>>"%LOG%" echo [INSTALL] start RESULT=!RESULT! MISS=!MISS!

if "!RESULT!"=="NEED_PATCH" (
  call :InstallMissingPatches
  set "IRC=!errorlevel!"
  if "!IRC!"=="2" exit /b 0
  if "!IRC!"=="1" (
    set "RESULT=INSTALL_FAILED"
    set "RC=1"
    set "ADVICE=自动安装未完成：!LASTERR! 详见日志 %LOG%。"
    exit /b 0
  )
)

call :InstallNet48
set "IRC=!errorlevel!"
if "!IRC!"=="1" (
  set "RESULT=INSTALL_FAILED"
  set "RC=1"
  set "ADVICE=自动安装未完成：!LASTERR! 详见日志 %LOG%。"
  exit /b 0
)
call :InstallLangPack
set "LPRC=!errorlevel!"
if "!IRC!"=="2" (
  set "RESULT=INSTALLED"
  set "RC=0"
  set "PATCHABLE="
  set "BLOCK="
  call :GetNetInfo
  set "ADVICE=安装完成，需要重启电脑。请重启后再次运行本脚本确认。"
  if "!LPRC!"=="1" set "ADVICE=!ADVICE! 中文语言包未安装，可重启后手动运行 packages 中的语言包。"
  exit /b 0
)
set "RESULT=INSTALLED"
set "RC=0"
set "PATCHABLE="
set "BLOCK="
call :GetNetInfo
set "ADVICE=安装完成。请重启电脑，然后再次运行本脚本确认。"
if "!LPRC!"=="1" set "ADVICE=!ADVICE! 中文语言包未安装，可手动运行 packages 中的语言包。"
exit /b 0

:InstallMissingPatches
if "!HAS_SSU!"=="0" (
  call :InstallOne KB4490628 HAS_SSU
  set "IRC=!errorlevel!"
  if "!IRC!"=="2" (
    set "RESULT=NEED_REBOOT"
    set "RC=1"
    set "ADVICE=补丁 KB4490628 已安装，需要重启电脑后再次运行 NetFx48Installer.bat /install 继续。"
    exit /b 2
  )
  if "!IRC!"=="1" exit /b 1
)
if "!HAS_SHA2!"=="0" (
  call :InstallOne KB4474419 HAS_SHA2
  set "IRC=!errorlevel!"
  if "!IRC!"=="2" (
    set "RESULT=NEED_REBOOT"
    set "RC=1"
    set "ADVICE=补丁 KB4474419 已安装，需要重启电脑后再次运行 NetFx48Installer.bat /install 继续。"
    exit /b 2
  )
  if "!IRC!"=="1" exit /b 1
)
if "!HAS_D3D!"=="0" (
  call :InstallOne KB4019990 HAS_D3D
  set "IRC=!errorlevel!"
  if "!IRC!"=="2" (
    set "RESULT=NEED_REBOOT"
    set "RC=1"
    set "ADVICE=补丁 KB4019990 已安装，需要重启电脑后再次运行 NetFx48Installer.bat /install 继续。"
    exit /b 2
  )
  if "!IRC!"=="1" exit /b 1
)
set "MISS="
exit /b 0

:InstallOne
call :EnsurePatchPkg %1 PKGFILE
if errorlevel 1 exit /b 1
>>"%LOG%" echo [STEP] %1 安装补丁 %1
call :RunMsu "!PKGFILE!" %1
set "IRC=!errorlevel!"
if "!IRC!"=="2" exit /b 2
if "!IRC!"=="1" exit /b 1
set "%~2=1"
exit /b 0

:EnsurePatchPkg
call :FindLocalPkg %1 PKGFILE
if defined PKGFILE exit /b 0
set "DLFILE=%PKGDIR%\windows6.1-%~1-!ARCH!.msu"
call :GetKbUrl %1 !ARCH!
if defined KBURL (
  call :Step "正在从微软官方下载补丁 %~1 ..."
  call :Download "!KBURL!" "!DLFILE!" 500000
)
if not exist "!DLFILE!" if exist "%~dp0tools\fetch-patch.ps1" (
  call :Step "改用更新目录下载补丁 %~1 ..."
  set "PATCHPROD=Windows 7"
  if /i "!INSTTYPE!"=="Server" set "PATCHPROD=Windows Server 2008 R2"
  powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0tools\fetch-patch.ps1" -Kb "%~1" -Arch "!ARCH!" -Product "!PATCHPROD!" -OutFile "!DLFILE!" >nul 2>&1
  chcp 936 >nul 2>&1
)
if not exist "!DLFILE!" (
  set "LASTERR=补丁 %~1 下载失败，请在一台能上网的电脑下载后放到 %PKGDIR%，或在 https://www.catalog.update.microsoft.com 搜索 %~1。"
  exit /b 1
)
set "PKGFILE=!DLFILE!"
exit /b 0

:FindLocalPkg
set "PKGFILE="
for %%F in ("%PKGDIR%\*%~1*-%ARCH%*.msu") do if exist "%%~fF" if not defined PKGFILE set "PKGFILE=%%~fF"
if not defined PKGFILE for %%F in ("%PKGDIR%\*%~1*.msu") do if exist "%%~fF" if not defined PKGFILE set "PKGFILE=%%~fF"
exit /b 0

:RunMsu
call :Step "正在安装 %~2 ..."
>>"%LOG%" echo [INSTALL] %~2 start
start "" /wait "%SystemRoot%\System32\wusa.exe" "%~1" /quiet /norestart
set "IRC=!errorlevel!"
>>"%LOG%" echo [INSTALL] %~2 exit=!IRC!
if "!IRC!"=="0" exit /b 0
if "!IRC!"=="3010" exit /b 2
if "!IRC!"=="2359302" exit /b 0
if "!IRC!"=="2149842967" exit /b 0
echo 安装 %~2 失败（退出码 !IRC!），详见日志。
set "LASTERR=补丁 %~2 安装失败（退出码 !IRC!）。"
exit /b 1

:InstallSp1
if "!HAS_2533552!"=="0" (
  call :EnsurePreSp1Pkg
  if errorlevel 1 exit /b 1
  >>"%LOG%" echo [STEP] KB2533552 安装 SP1 前置更新
  call :RunMsu "!PKGFILE!" KB2533552
  set "IRC=!errorlevel!"
  if "!IRC!"=="1" exit /b 1
  if "!IRC!"=="2" (
    set "MISS="
    set "ADVICE=SP1 前置更新 KB2533552 已安装，需要重启电脑。重启后再次运行 NetFx48Installer.bat /install，继续安装 Windows 7 SP1 和 .NET 4.8。"
    exit /b 2
  )
  set "HAS_2533552=1"
)
call :FindSp1Pkg
if not defined PKGFILE (
  set "DLFILE=%PKGDIR%\windows6.1-KB976932-!ARCH!.exe"
  call :GetKbUrl KB976932 !ARCH!
  if defined KBURL (
    call :Step "正在从微软官方下载 Windows 7 SP1（约 900MB）..."
    call :Download "!KBURL!" "!DLFILE!" 300000000
  )
  if not exist "!DLFILE!" if exist "%~dp0tools\fetch-patch.ps1" (
    call :Step "改用更新目录下载 Windows 7 SP1 ..."
    set "PATCHPROD=Windows 7"
    if /i "!INSTTYPE!"=="Server" set "PATCHPROD=Windows Server 2008 R2"
    powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0tools\fetch-patch.ps1" -Kb "KB976932" -Arch "!ARCH!" -Product "!PATCHPROD!" -OutFile "!DLFILE!" -Extension "exe" >nul 2>&1
    chcp 936 >nul 2>&1
  )
  if not exist "!DLFILE!" (
    set "LASTERR=Windows 7 SP1 下载失败，请在一台能上网的电脑下载 windows6.1-KB976932-!ARCH!.exe 后放到 %PKGDIR%。"
    exit /b 1
  )
  set "PKGFILE=!DLFILE!"
)
>>"%LOG%" echo [STEP] SP1 安装 Windows 7 SP1
call :Step "正在安装 Windows 7 SP1，可能需要 30-60 分钟 ..."
>>"%LOG%" echo [INSTALL] sp1 start !PKGFILE!
start "" /wait "!PKGFILE!" /quiet /norestart
set "IRC=!errorlevel!"
>>"%LOG%" echo [INSTALL] sp1 exit=!IRC!
if "!IRC!"=="0" goto :Sp1Reboot
if "!IRC!"=="3010" goto :Sp1Reboot
if "!IRC!"=="2359302" goto :Sp1Reboot
echo Windows 7 SP1 安装失败（退出码 !IRC!），详见日志。
set "LASTERR=Windows 7 SP1 安装失败（退出码 !IRC!）。若系统为精简版或存在更新冲突，请手动安装 SP1 后重试。"
exit /b 1

:Sp1Reboot
set "MISS="
set "ADVICE=Windows 7 SP1 已安装，必须重启电脑。重启后再次运行 NetFx48Installer.bat /install，继续安装 KB4490628、KB4474419、KB4019990 和 .NET 4.8。"
exit /b 2

:EnsurePreSp1Pkg
call :FindLocalPkg KB2533552 PKGFILE
if defined PKGFILE exit /b 0
call :GetKbUrl KB2533552 !ARCH!
if not defined KBURL (
  set "LASTERR=当前架构 !ARCH! 无法自动下载 SP1 前置更新 KB2533552，请手动下载后放入 %PKGDIR%。"
  exit /b 1
)
set "DLFILE=%PKGDIR%\windows6.1-KB2533552-!ARCH!.msu"
call :Step "正在从微软官方下载 SP1 前置更新 KB2533552 ..."
call :Download "!KBURL!" "!DLFILE!" 1000000
if errorlevel 1 (
  set "LASTERR=SP1 前置更新 KB2533552 下载失败，请在一台能上网的电脑下载 windows6.1-KB2533552-!ARCH!.msu 后放到 %PKGDIR%。"
  exit /b 1
)
set "PKGFILE=!DLFILE!"
exit /b 0

:FindSp1Pkg
set "PKGFILE="
if /i "!ARCH!"=="x64" (
  for %%F in ("%PKGDIR%\*KB976932*-x64.exe") do if exist "%%~fF" if %%~zF GEQ 300000000 if not defined PKGFILE set "PKGFILE=%%~fF"
) else (
  for %%F in ("%PKGDIR%\*KB976932*.exe") do if exist "%%~fF" if %%~zF GEQ 300000000 if not defined PKGFILE (
    echo %%~nxF | findstr /i "x64 itanium" >nul || set "PKGFILE=%%~fF"
  )
)
exit /b 0

:InstallNet48
set "NDP48FILE="
for %%F in ("%PKGDIR%\NDP48-x86-x64-AllOS-*.exe") do if exist "%%~fF" if %%~zF GEQ 50000000 if not defined NDP48FILE set "NDP48FILE=%%~fF"
if not defined NDP48FILE (
  for %%F in ("%PKGDIR%\NDP48*.exe") do if exist "%%~fF" if %%~zF GEQ 50000000 if not defined NDP48FILE (
    echo %%~nxF | findstr /i "devpack" >nul || set "NDP48FILE=%%~fF"
  )
)
if defined NDP48FILE (
  call :Step "使用本地安装包：!NDP48FILE!"
) else (
  set "NDP48FILE=%PKGDIR%\NDP48-x86-x64-AllOS-ENU.exe"
  call :Step "正在从微软官方下载 .NET Framework 4.8（约 121MB）..."
  call :Download "https://go.microsoft.com/fwlink/?LinkId=2088631" "!NDP48FILE!" 50000000
  if errorlevel 1 call :Download "http://download.microsoft.com/download/f/3/a/f3a6af84-da23-40a5-8d1c-49cc10c8e76f/NDP48-x86-x64-AllOS-ENU.exe" "!NDP48FILE!" 50000000
)
chcp 936 >nul 2>&1
if not exist "!NDP48FILE!" (
  set "LASTERR=缺少完整的 .NET Framework 4.8 运行时离线包（约 121MB），请手动下载后放入 %PKGDIR%。"
  exit /b 1
)
>>"%LOG%" echo [STEP] NET48 安装 .NET Framework 4.8
call :Step "正在安装 .NET Framework 4.8，可能需要 10-20 分钟 ..."
>>"%LOG%" echo [INSTALL] net48 start
start "" /wait "!NDP48FILE!" /q /norestart
set "IRC=!errorlevel!"
>>"%LOG%" echo [INSTALL] net48 exit=!IRC!
if "!IRC!"=="0" exit /b 0
if "!IRC!"=="3010" exit /b 2
if "!IRC!"=="5100" exit /b 0
echo .NET Framework 4.8 安装失败（退出码 !IRC!），详见日志。
set "LASTERR=.NET Framework 4.8 安装失败（退出码 !IRC!）。"
exit /b 1

:FindLangPack
set "LANGFILE="
for %%F in ("%PKGDIR%\NDP48*CHS*.exe") do if exist "%%~fF" if %%~zF LSS 50000000 if not defined LANGFILE set "LANGFILE=%%~fF"
exit /b 0

:InstallLangPack
call :FindLangPack
if not defined LANGFILE exit /b 0
call :Step "正在安装 .NET Framework 4.8 中文语言包 ..."
>>"%LOG%" echo [INSTALL] langpack start !LANGFILE!
start "" /wait "!LANGFILE!" /q /norestart
set "IRC=!errorlevel!"
>>"%LOG%" echo [INSTALL] langpack exit=!IRC!
if "!IRC!"=="0" exit /b 0
if "!IRC!"=="3010" exit /b 0
if "!IRC!"=="5100" exit /b 0
echo 语言包安装未完成（退出码 !IRC!），不影响 .NET 4.8 运行时。
exit /b 1
