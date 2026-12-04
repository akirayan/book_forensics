@echo off
rem ============================================================================
rem  CAPTURE en121 (source side) - run this ON en121 after A/B/C.
rem  Exports the source-side Security log, which holds the OUTBOUND 4648 events:
rem    CASE A: 4648  net use   -> win11ja114 (labshare)
rem    CASE B: 4648  net use   -> win11ja114 (IPC$, the sc session)
rem    CASE C: 4648  schtasks  -> win11ja114 (/s /u explicit credentials)
rem  (Local noise 4648 to localhost - winlogon/sshd/svchost - is dropped later by
rem   dfir_outbound_logon.sh.)
rem
rem  epl writes a saved .evtx: its SystemTime is UTC (read with evtx_decode).
rem  Copy the file to the analysis host afterwards.
rem ============================================================================
echo CAPTURE en121 %date% %time%
if not exist C:\cases md C:\cases

wevtutil epl Security C:\cases\Security_en121_outbound.evtx /ow:true

echo done. copy C:\cases\Security_en121_outbound.evtx to the analysis host.
