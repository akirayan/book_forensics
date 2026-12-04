@echo off
rem ============================================================================
rem  OUTBOUND ev4648 TEST CASE C - remote scheduled task (LocalSystem)
rem  Source : win11en121          (run this script here)
rem  Target : win11ja114  172.16.28.114
rem
rem  PREREQUISITES on target ja114:
rem    1. "endoaki" is a local Administrator on ja114.
rem    2. Windows Firewall inbound group "Remote Scheduled Tasks Management"
rem       (Group id @FirewallAPI.dll,-33252) is ENABLED on ja114.
rem       It is DISABLED by default. While disabled, the remote schtasks RPC
rem       (TCP epmapper 135 + a dynamic high port) is blocked: /create hangs
rem       with a correct password, or returns "ERROR: The request is not
rem       supported" / fails. Enabling it opens exactly the ports schtasks needs.
rem         Enable : powershell Enable-NetFirewallRule  -Group "@FirewallAPI.dll,-33252"
rem    3. RPC reachable (epmapper 135 + dynamic high ports) from en121 to ja114.
rem       NOTE: sc (CASE B) rides SMB/445 and is unaffected by this firewall group;
rem       schtasks uses RPC, which is why CASE C needs a separate gate.
rem
rem  NOTES:
rem    - "/ru SYSTEM" registers the task to run as LocalSystem on ja114.
rem    - With the firewall open, a BADPASS create returns "Access is denied"
rem      (a genuine auth failure). Before opening it, the same line showed
rem      "The request is not supported" (RPC transport blocked) - different cause.
rem    - The registered task definition stores the credential context on ja114
rem      (TaskScheduler/Operational + C:\Windows\System32\Tasks\caseC) - a trace.
rem    - Set MYPASSWORD in the SAME console before running (no double-click).
rem    - The firewall change is itself an IOC. Revert after capture:
rem        powershell Disable-NetFirewallRule -Group "@FirewallAPI.dll,-33252"
rem ============================================================================
echo OUTBOUND ev4648 TEST CASE C
echo %date% %time%

net use * /delete /y

echo [%time%] C1 schtasks create BADPASS (wrong pw = Access denied / ja114 4625)
schtasks /create /s 172.16.28.114 /u win11ja114\endoaki /p BADPASS /ru SYSTEM /tn caseC /sc once /st 00:00 /tr "cmd /c echo caseC > C:\share\c.txt"

echo [%time%] C2 schtasks create MYPASSWORD (ok = en121 4648 / ja114 TaskScheduler 106)
schtasks /create /s 172.16.28.114 /u win11ja114\endoaki /p %MYPASSWORD% /ru SYSTEM /tn caseC /sc once /st 00:00 /tr "cmd /c echo caseC > C:\share\c.txt"

echo [%time%] C3 schtasks query
schtasks /query /s 172.16.28.114 /u win11ja114\endoaki /p %MYPASSWORD% /tn caseC

echo [%time%] C4 schtasks run (SYSTEM writes c.txt = TaskScheduler 200/201)
schtasks /run /s 172.16.28.114 /u win11ja114\endoaki /p %MYPASSWORD% /tn caseC

echo [%time%] C5 schtasks query
schtasks /query /s 172.16.28.114 /u win11ja114\endoaki /p %MYPASSWORD% /tn caseC

echo [%time%] C6 schtasks delete (TaskScheduler 141)
schtasks /delete /s 172.16.28.114 /u win11ja114\endoaki /p %MYPASSWORD% /tn caseC /f
