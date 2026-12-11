@echo off
setlocal EnableExtensions
rem ============================================================================
rem  copy_from_vss.cmd - copy a locked file out of a fresh VSS snapshot.
rem
rem  Windows client (10/11) compatible. diskshadow.exe and "vssadmin create
rem  shadow" are Server-only, so the snapshot is created/deleted with a short
rem  PowerShell call (Win32_ShadowCopy), and the file is copied with PowerShell
rem  Copy-Item (registry hives are Hidden+System; plain "copy" fails on them).
rem  The symlink and orchestration are plain cmd. Run from an elevated prompt.
rem  Lab use only.
rem
rem  Usage  : copy_from_vss.cmd <SourceFile> <DestFile>
rem  Example: copy_from_vss.cmd C:\Users\endoaki\NTUSER.DAT D:\Evidence\NTUSER.DAT
rem ============================================================================

if "%~1"=="" goto usage
if "%~2"=="" goto usage
set "SRC=%~f1"
set "DST=%~2"

if "%SRC:~0,2%"=="\\" ( echo ERROR: UNC path is not supported: %SRC% & exit /b 1 )
if not exist "%SRC%" ( echo ERROR: Source file not found: %SRC% & exit /b 1 )

net session >nul 2>&1
if errorlevel 1 ( echo ERROR: Administrator privileges are required. & exit /b 1 )

set "VOL=%SRC:~0,3%"
set "REL=%SRC:~3%"

set "WORK=%TEMP%\VSS_%RANDOM%%RANDOM%"
mkdir "%WORK%" >nul 2>&1 || ( echo ERROR: Failed to create work directory. & exit /b 1 )

net start VSS >nul 2>&1

rem --- 1) create a shadow copy of the volume (PowerShell) ---
rem     Paths are passed via environment variables (not embedded in single-quoted
rem     PS strings) so a quote in a path cannot break or inject the command.
rem     writes "<ShadowID> <DeviceObject>" to vss.txt
set "VSS_VOL=%VOL%"
set "VSS_OUT=%WORK%\vss.txt"
powershell -NoProfile -Command "$ErrorActionPreference='Stop'; try { $r=(Get-WmiObject -List Win32_ShadowCopy).Create($env:VSS_VOL,'ClientAccessible'); if($r.ReturnValue -ne 0){ Write-Error ('Create ReturnValue=' + $r.ReturnValue); exit 1 }; $s=Get-WmiObject Win32_ShadowCopy | Where-Object {$_.ID -eq $r.ShadowID}; if($null -eq $s){ Write-Error 'shadow instance not found after Create'; exit 1 }; ('{0} {1}' -f $s.ID,$s.DeviceObject) | Set-Content -Encoding ASCII -Path $env:VSS_OUT } catch { Write-Error $_; exit 1 }"
if errorlevel 1 ( echo ERROR: Failed to create shadow copy. & rd /s /q "%WORK%" & exit /b 1 )

set "SHADOWID="
set "DEV="
for /f "usebackq tokens=1,2" %%a in ("%WORK%\vss.txt") do ( set "SHADOWID=%%a" & set "DEV=%%b" )
if not defined DEV ( echo ERROR: No shadow device returned. & rd /s /q "%WORK%" & exit /b 1 )
echo [*] shadow: %DEV%

set "LINK=%WORK%\mnt"
set "RC=1"

rem --- 2) symlink to the snapshot device (trailing backslash is required) ---
mklink /d "%LINK%" "%DEV%\" >nul
if errorlevel 1 ( echo ERROR: mklink failed. & goto cleanup )

rem --- 3) copy the file out of the snapshot (PowerShell: copies Hidden+System) ---
rem     -ErrorAction Stop + try/catch so a non-terminating error still returns 1.
set "VSS_SRC=%LINK%\%REL%"
set "VSS_DST=%DST%"
powershell -NoProfile -Command "$ErrorActionPreference='Stop'; try { Copy-Item -LiteralPath $env:VSS_SRC -Destination $env:VSS_DST -Force } catch { Write-Error $_; exit 1 }"
if errorlevel 1 ( echo ERROR: copy failed. & goto cleanup )
if not exist "%DST%" ( echo ERROR: Destination file was not created. & goto cleanup )
set "DSIZE=0"
for %%F in ("%DST%") do set "DSIZE=%%~zF"
if "%DSIZE%"=="0" ( echo ERROR: Destination file is empty. & goto cleanup )
echo OK: %DST% ^(%DSIZE% bytes^)
set "RC=0"

:cleanup
rem --- remove the symlink (the link only), delete the shadow we created, clean up ---
if exist "%LINK%" rmdir "%LINK%" >nul 2>&1
if defined SHADOWID set "VSS_ID=%SHADOWID%"
if defined SHADOWID powershell -NoProfile -Command "Get-WmiObject Win32_ShadowCopy | Where-Object {$_.ID -eq $env:VSS_ID} | ForEach-Object {[void]$_.Delete()}" >nul 2>&1
rd /s /q "%WORK%" >nul 2>&1
exit /b %RC%

:usage
echo.
echo Usage:   copy_from_vss.cmd ^<SourceFile^> ^<DestFile^>
echo Example: copy_from_vss.cmd C:\Users\endoaki\NTUSER.DAT D:\Evidence\NTUSER.DAT
echo.
exit /b 1

rem ============================================================================
rem  Reference only: diskshadow.exe (Windows Server)
rem  ---------------------------------------------------------------------------
rem  On Windows Server the same job can be done with the built-in diskshadow.exe
rem  driven by a script file. diskshadow is NOT present on Windows 10/11 client,
rem  so this project does not use it; the sketch below is UNVERIFIED on this
rem  book's client lab and is kept as a reference for Server environments only.
rem
rem      diskshadow /s make_shadow.txt
rem
rem  where make_shadow.txt contains:
rem      set context clientaccessible
rem      set metadata %TEMP%\vss.cab
rem      begin backup
rem      add volume C: alias src
rem      create
rem      expose %src% Z:
rem      end backup
rem
rem  Then copy the target file out of Z:\... and release the shadow afterwards:
rem      diskshadow /s delete_shadow.txt   (delete shadows exposed Z:)
rem ============================================================================
