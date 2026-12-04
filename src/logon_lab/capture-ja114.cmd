@echo off
rem ============================================================================
rem  CAPTURE ja114 (target side) - run this ON ja114 (172.16.28.114) after A/B/C.
rem  Exports the 3 target-side event logs needed for the OUTBOUND ev4648 cases:
rem    1. Security  - CASE A: 4624 / 4625 (logon result)
rem                   CASE B: 4648 (SYSTEM service -> kali081, the KEY artifact)
rem    2. System    - CASE B: 7045 (service casebsvc installed, LocalSystem)
rem    3. TaskScheduler/Operational - CASE C: 106 (register) / 200,201 (run) / 141 (delete)
rem
rem  epl writes a saved .evtx: its SystemTime is UTC (read with evtx_decode),
rem  unlike "wevtutil qe /f:text" which prints local time. Copy the 3 files to the
rem  analysis host afterwards.
rem  NOTE: TaskScheduler/Operational is DISABLED by default on Win11 - with it off
rem        CASE C leaves almost nothing on the target (only 4624/4625 from the
rem        remote auth; no 106/200, and 4698 needs "Other Object Access Events"
rem        audit which is also off by default). That gap is itself a finding.
rem        To capture task register/run/delete, enable it BEFORE running CASE C:
rem          wevtutil sl Microsoft-Windows-TaskScheduler/Operational /e:true
rem        (Enabling it is a defender-side config change; note the before/after.)
rem ============================================================================
echo CAPTURE ja114 %date% %time%
if not exist C:\cases md C:\cases

wevtutil epl Security C:\cases\Security_ja114_outbound.evtx /ow:true
wevtutil epl System C:\cases\System_ja114_outbound.evtx /ow:true
wevtutil epl "Microsoft-Windows-TaskScheduler/Operational" C:\cases\TaskSched_ja114_outbound.evtx /ow:true

echo done. copy C:\cases\*.evtx to the analysis host.
