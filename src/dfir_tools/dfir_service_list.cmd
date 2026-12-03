@echo off
rem ===========================================================================
rem dfir_service_list.cmd : LIVE Windows service inventory, dependency-free.
rem   The live counterpart of the offline dfir_service_list.sh (regf_decode).
rem   Reads the SAME registry values the offline tool reads from the hives, so
rem   the CSV columns match 1:1.
rem
rem   Part 1 : CSV inventory from HKLM\SYSTEM\CurrentControlSet\Services
rem            service,start,type,account,svchost_group,image,servicedll,
rem            displayname,description
rem   Part 2 : runtime "svchost.exe PID -> services" map (tasklist /svc),
rem            which cracks the "dozens of svchost processes" problem that
rem            only exists on a running box (the registry has no PIDs).
rem
rem   No Sysinternals / no PowerShell -- only reg.exe and tasklist.exe.
rem   Run in an elevated prompt so every service key is readable.
rem
rem   version 1.0  2026-12-03   (rewrite of list_all_services.cmd +
rem                              list_svchost_services.cmd, 2024)
rem
rem USAGE:  dfir_service_list.cmd [output.csv]
rem ===========================================================================
setlocal enabledelayedexpansion

set "OUT=%~1"
if "%OUT%"=="" set "OUT=dfir_service_list.csv"
set "KEY=HKLM\SYSTEM\CurrentControlSet\Services"

rem --- Part 1: static inventory -------------------------------------------------
> "%OUT%" echo service,start,type,account,svchost_group,image,servicedll,displayname,description

rem Service names are the depth-5 element of the key path
rem (HKLM\SYSTEM\CurrentControlSet\Services\<name>).
for /f "tokens=5 delims=\" %%N in ('reg query "%KEY%" 2^>nul') do call :one "%%N"
echo [*] inventory          -^> %OUT%

rem --- Part 2: runtime svchost PID -> services ---------------------------------
set "OUT2=%OUT%.svchost_pids.txt"
> "%OUT2%" echo === running svchost.exe : PID -^> hosted services (tasklist /svc) ===
tasklist /svc /fi "IMAGENAME eq svchost.exe" >> "%OUT2%" 2>nul
echo [*] svchost PID map     -^> %OUT2%

endlocal
goto :eof

rem ---------------------------------------------------------------------------
:one
set "svc=%~1"
if "%svc%"=="" goto :eof

set "S="
set "T="
set "IMG="
set "OBJ="
set "DISP="
set "DESC="
set "DLL="

for /f "tokens=2*" %%a in ('reg query "%KEY%\%svc%" /v Start       2^>nul ^| find "Start"')       do set "S=%%b"
for /f "tokens=2*" %%a in ('reg query "%KEY%\%svc%" /v Type        2^>nul ^| find "Type"')        do set "T=%%b"
for /f "tokens=2*" %%a in ('reg query "%KEY%\%svc%" /v ImagePath   2^>nul ^| find "ImagePath"')   do set "IMG=%%b"
for /f "tokens=2*" %%a in ('reg query "%KEY%\%svc%" /v ObjectName  2^>nul ^| find "ObjectName"')  do set "OBJ=%%b"
for /f "tokens=2*" %%a in ('reg query "%KEY%\%svc%" /v DisplayName 2^>nul ^| find "DisplayName"') do set "DISP=%%b"
for /f "tokens=2*" %%a in ('reg query "%KEY%\%svc%" /v Description 2^>nul ^| find "Description"') do set "DESC=%%b"
for /f "tokens=2*" %%a in ('reg query "%KEY%\%svc%\Parameters" /v ServiceDll 2^>nul ^| find "ServiceDll"') do set "DLL=%%b"

rem --- decode Start (set /a normalizes 0x2 vs 0x00000002) ---
set "STL=!S!"
set "sn="
if not "!S!"=="" set /a sn=!S! >nul 2>nul
if "!sn!"=="0" set "STL=boot"
if "!sn!"=="1" set "STL=system"
if "!sn!"=="2" set "STL=auto"
if "!sn!"=="3" set "STL=demand"
if "!sn!"=="4" set "STL=disabled"
if "!S!"=="" set "STL=-"

rem --- decode Type ---
set "TYL=!T!"
set "tn="
if not "!T!"=="" set /a tn=!T! >nul 2>nul
if "!tn!"=="1"  set "TYL=kernel-driver"
if "!tn!"=="2"  set "TYL=fs-driver"
if "!tn!"=="16" set "TYL=own-process"
if "!tn!"=="32" set "TYL=shared-process"
if "!tn!"=="272" set "TYL=own-process+interactive"
if "!tn!"=="288" set "TYL=shared-process+interactive"
if "!T!"=="" set "TYL=-"

rem --- svchost_group = token after "-k" in ImagePath ---
set "GRP=-"
echo(!IMG! | find "-k " >nul
if not errorlevel 1 (
    set "after=!IMG:*-k =!"
    for /f "tokens=1" %%g in ("!after!") do set "GRP=%%g"
)

rem --- defaults for empty fields ---
if "!IMG!"=="" set "IMG=-"
if "!OBJ!"=="" set "OBJ=-"
if "!DLL!"=="" set "DLL=-"
if "!DISP!"=="" set "DISP=-"
if "!DESC!"=="" set "DESC=-"

rem --- strip embedded double-quotes so the CSV stays valid ---
set "IMG=!IMG:"=!"
set "DISP=!DISP:"=!"
set "DESC=!DESC:"=!"

>> "%OUT%" echo "!svc!","!STL!","!TYL!","!OBJ!","!GRP!","!IMG!","!DLL!","!DISP!","!DESC!"
goto :eof
