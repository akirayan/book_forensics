@echo off
rem ===========================================================================
rem dfir_service_list.cmd : LIVE Windows service inventory, dependency-free.
rem   The live counterpart of the offline dfir_service_list.sh (regf_decode).
rem   Reads the SAME registry values the offline tool reads from the hives, so
rem   the columns match 1:1.
rem
rem   Default: service inventory from HKLM\SYSTEM\CurrentControlSet\Services:
rem     service,start,type,account,svchost_group,image,servicedll,
rem     displayname,description
rem   With -p: INSTEAD of the inventory, only the runtime "svchost.exe PID ->
rem   services" map (tasklist /svc), which cracks the "dozens of svchost
rem   processes" problem that only exists on a running box (no PIDs in the
rem   registry). It needs no inventory scan, so -p is fast.
rem
rem   Everything goes to STDOUT (redirect yourself: ... > out.txt). No files are
rem   written. No Sysinternals / no PowerShell -- only reg.exe and tasklist.exe.
rem   Run in an elevated prompt so every service key is readable.
rem
rem   version 1.3  2026-12-03   stdout only; default = text service inventory;
rem                             -c/--csv = CSV; -p/--pid = the svchost PID ->
rem                             services map ONLY (fast; no inventory scan).
rem                             -p -c = fixed "pid,service" CSV (one row/pair).
rem                             (1.0 wrote files; 1.1 appended the PID map.)
rem
rem USAGE:  dfir_service_list.cmd [-c|--csv] [-p|--pid]
rem           default      human-readable service inventory (text) to stdout
rem           -c, --csv    CSV instead of text
rem           -p, --pid    only the svchost PID -> services map (tasklist /svc);
rem                        with -c, as "pid,service" CSV (one row per pair)
rem ===========================================================================
setlocal enabledelayedexpansion

set "MODE=text"
set "WANTPID=0"

:parse
if "%~1"=="" goto parsed
if /i "%~1"=="-c"     set "MODE=csv"& shift & goto parse
if /i "%~1"=="--csv"  set "MODE=csv"& shift & goto parse
if /i "%~1"=="-p"     set "WANTPID=1"& shift & goto parse
if /i "%~1"=="--pid"  set "WANTPID=1"& shift & goto parse
if /i "%~1"=="-h"     goto help
if /i "%~1"=="--help" goto help
echo %~n0: unknown option: %~1 1>&2
goto usage
:parsed

set "KEY=HKLM\SYSTEM\CurrentControlSet\Services"

rem --- -p : only the live svchost PID -> services map (no inventory scan) ------
if "%WANTPID%"=="1" (
    if "%MODE%"=="csv" ( call :pidcsv ) else ( call :pidtext )
    endlocal
    goto :eof
)

rem --- inventory ---------------------------------------------------------------
if "%MODE%"=="csv" echo service,start,type,account,svchost_group,image,servicedll,displayname,description

rem Service names are the depth-5 element of the key path
rem (HKLM\SYSTEM\CurrentControlSet\Services\<name>).
for /f "tokens=5 delims=\" %%N in ('reg query "%KEY%" 2^>nul') do call :one "%%N"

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

if "%MODE%"=="csv" (
    echo "!svc!","!STL!","!TYL!","!OBJ!","!GRP!","!IMG!","!DLL!","!DISP!","!DESC!"
) else (
    echo !svc!
    echo   start         : !STL!
    echo   type          : !TYL!
    echo   account       : !OBJ!
    echo   svchost_group : !GRP!
    echo   image         : !IMG!
    echo   servicedll    : !DLL!
    echo   displayname   : !DISP!
    echo   description   : !DESC!
    echo(
)
goto :eof

rem ---------------------------------------------------------------------------
rem -p text: the raw svchost PID -> services table (human-readable).
:pidtext
echo === running svchost.exe : PID -^> hosted services ^(tasklist /svc^) ===
tasklist /svc /fi "IMAGENAME eq svchost.exe" 2>nul
goto :eof

rem -p -c: fixed "pid,service" CSV, one row per (PID, service) pair, so it joins
rem with the inventory CSV on the service column. tasklist /fo csv gives one line
rem per svchost PID with the services comma-joined in the 3rd field; explode it.
:pidcsv
echo pid,service
for /f "usebackq tokens=2,* delims=," %%a in (`tasklist /svc /fi "IMAGENAME eq svchost.exe" /fo csv /nh 2^>nul`) do call :pidrow "%%~a" "%%~b"
goto :eof

:pidrow
rem %1 = PID ; %2 = comma-separated service list (may be empty)
if "%~2"=="" goto :eof
for %%s in (%~2) do echo %~1,%%s
goto :eof

rem ---------------------------------------------------------------------------
:help
set "RC=0"
goto showusage
:usage
set "RC=1"
:showusage
echo usage: %~n0 [-c^|--csv] [-p^|--pid] 1>&2
echo   default      human-readable text to stdout 1>&2
echo   -c, --csv    CSV instead of text 1>&2
echo   -p, --pid    only the svchost PID -^> services map ^(with -c: pid,service CSV^) 1>&2
endlocal
exit /b %RC%
