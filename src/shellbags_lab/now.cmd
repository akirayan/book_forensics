@echo off
rem ============================================================================
rem  now.cmd  --  Print the current UTC time with a label, one line.
rem
rem  Bracket an action with now "before ..." / now "after ..." to get the time
rem  window a ShellBags mru_time (or any artifact timestamp) must fall into.
rem  Lab use only.
rem
rem  Usage : now "before click on left pane"
rem  Output: 2026-12-10 08:25:13Z  before click on left pane
rem  Tip   : append to a file with  now "..." >> now.log
rem ============================================================================

for /f "usebackq delims=" %%t in (`powershell -NoProfile -Command "(Get-Date).ToUniversalTime().ToString('u')"`) do set "NOW=%%t"
echo %NOW%  %~1
