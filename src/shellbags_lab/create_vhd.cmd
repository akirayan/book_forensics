@echo off
rem ============================================================================
rem  create_vhd.cmd  --  Create a clean NTFS second disk as a VHD, in one shot.
rem
rem  Creates a fixed-size VHD, attaches it, converts to MBR, formats NTFS and
rem  assigns a drive letter. A reproducible way to get a pristine second disk
rem  without the GUI Disk Management. Reusable in any chapter that needs a clean
rem  NTFS volume (ShellBags, USB / external media, NTFS, acquisition, ...).
rem  Run from an Administrator command prompt. Lab use only.
rem
rem  Defaults : C:\test_disk.vhd / 32 MB / X: / label TEST_DISK
rem  Override : set VHD=... & set SIZE=... & set LETTER=... & set LABEL=...
rem             before running. SIZE is in MB.
rem ============================================================================

if "%VHD%"==""    set "VHD=C:\test_disk.vhd"
if "%SIZE%"==""   set "SIZE=32"
if "%LETTER%"=="" set "LETTER=X"
if "%LABEL%"==""  set "LABEL=TEST_DISK"

rem --- Require Administrator (diskpart attach/format needs it) ---
net session >nul 2>&1
if %errorlevel% neq 0 (
    echo [!] Administrator privileges required. Run from an elevated CMD.
    exit /b 1
)

rem --- Delete any existing VHD so we start clean (ignore if absent) ---
if exist "%VHD%" del "%VHD%"

rem --- Write a diskpart script to a temp file ---
rem   type=fixed : pre-allocated fixed size. In forensics this is more
rem                predictable than a dynamic VHD (offsets do not shift).
> "%TEMP%\mkvhd.txt" (
  echo create vdisk file="%VHD%" maximum=%SIZE% type=fixed
  echo select vdisk file="%VHD%"
  echo attach vdisk
  echo convert mbr
  echo create partition primary
  echo format fs=ntfs quick label=%LABEL%
  echo assign letter=%LETTER%
)

rem --- Feed it to diskpart ---
diskpart /s "%TEMP%\mkvhd.txt"
del "%TEMP%\mkvhd.txt" 2>nul

echo.
echo [*] done: %VHD% (%SIZE%MB) -^> %LETTER%: [%LABEL%]
