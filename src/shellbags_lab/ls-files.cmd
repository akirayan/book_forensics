@echo off
rem ============================================================================
rem  ls-files.cmd  --  List a folder tree with each item's creation time (UTC).
rem
rem  Records the CreatedUTC "ground truth" to compare against the ShellBags
rem  `created` column. Pass the folder to walk; defaults to the current dir.
rem  Lab use only.
rem
rem  Usage : ls-files.cmd x:\lab
rem  Output: FullName                      CreatedUTC
rem          x:\lab\alpha                  2026-12-10 08:17:12Z
rem          ...
rem ============================================================================

set "TARGET=%~1"
if "%TARGET%"=="" set "TARGET=."

powershell -NoProfile -Command "Get-ChildItem -Recurse '%TARGET%' | Select-Object FullName, @{n='CreatedUTC';e={$_.CreationTimeUtc.ToString('u')}}"
