@echo off
rem ============================================================================
rem  detach_vhd.cmd  --  Detach (unmount) a VHD created by create_vhd.cmd.
rem
rem  Detaches the virtual disk so the .vhd file is released and can be read
rem  read-only on the analysis host (e.g. via NBD on Linux). The .vhd file
rem  itself is kept. Run from an Administrator command prompt. Lab use only.
rem
rem  Defaults : C:\test_disk.vhd
rem  Override : set VHD=... before running.
rem ============================================================================

if "%VHD%"==""  set "VHD=C:\test_disk.vhd"

rem --- Require Administrator (diskpart detach needs it) ---
net session >nul 2>&1
if %errorlevel% neq 0 (
    echo [!] Administrator privileges required. Run from an elevated CMD.
    exit /b 1
)

rem --- Write a diskpart script to a temp file ---
> "%TEMP%\rmvhd.txt" (
  echo select vdisk file="%VHD%"
  echo detach vdisk
)

rem --- Feed it to diskpart ---
diskpart /s "%TEMP%\rmvhd.txt"
del "%TEMP%\rmvhd.txt" 2>nul

echo.
echo [*] detached: %VHD%
