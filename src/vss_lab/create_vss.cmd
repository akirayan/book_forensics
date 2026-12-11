@echo off
setlocal EnableExtensions
rem ============================================================================
rem  create_vss.cmd - create ONE persistent VSS shadow copy of a volume and keep it.
rem
rem  Windows client (10/11): diskshadow.exe and "vssadmin create shadow" are
rem  Server-only, so the shadow is created with PowerShell (Win32_ShadowCopy.Create).
rem  Unlike copy_from_vss.cmd, this does NOT delete the shadow -- it is KEPT so it
rem  persists on the volume and lands in a later disk image (for shadow analysis).
rem  Prints the ShadowID, creation time and DeviceObject. Run from an elevated prompt.
rem  Lab use only.
rem
rem  Usage  : create_vss.cmd [Volume]          (Volume defaults to C:\)
rem  Example: create_vss.cmd
rem           create_vss.cmd D:\
rem  Delete a kept shadow later (by ID):  vssadmin delete shadows /shadow=<ShadowID>
rem ============================================================================

set "VOL=%~1"
if "%VOL%"=="" set "VOL=C:\"

net session >nul 2>&1
if errorlevel 1 ( echo ERROR: Administrator privileges are required. & exit /b 1 )

net start VSS >nul 2>&1

powershell -NoProfile -Command "$r=(Get-WmiObject -List Win32_ShadowCopy).Create('%VOL%','ClientAccessible'); if($r.ReturnValue -ne 0){ Write-Host ('ERROR: Create returned ' + $r.ReturnValue); exit 1 }; $s=Get-WmiObject Win32_ShadowCopy | Where-Object {$_.ID -eq $r.ShadowID}; Write-Host ('OK  ShadowID   : ' + $s.ID); Write-Host ('    Created(UTC): ' + $s.ConvertToDateTime($s.InstallDate).ToUniversalTime().ToString('u')); Write-Host ('    Device     : ' + $s.DeviceObject)"
exit /b %errorlevel%
