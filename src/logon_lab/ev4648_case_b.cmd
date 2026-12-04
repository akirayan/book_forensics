@echo off
rem ============================================================================
rem  OUTBOUND ev4648 TEST CASE B - remote service (LocalSystem) -> 3rd host
rem  Source : win11en121          (run this script here)
rem  Target : win11ja114  172.16.28.114
rem  3rd host: kali081    172.16.28.81  (SMB share "kalishare")
rem
rem  PREREQUISITES on target ja114:
rem    1. "endoaki" is a local Administrator on ja114.
rem    2. LocalAccountTokenFilterPolicy = 1 under
rem       HKLM\SOFTWARE\Microsoft\Windows\CurrentVersion\Policies\System
rem       AND ja114 was REBOOTED after setting it. LSASS caches this policy; with-
rem       out the reboot the remote SCM call fails "OpenSCManager FAILED 5: Access
rem       is denied". The policy lifts UAC remote token filtering, so the local
rem       admin's NTLM network logon receives a full (elevated) token = may create
rem       a service. Default value 0 blocks this (and 0 is the hardened default).
rem         Set (run once on ja114, or remotely if Remote Registry is on, then REBOOT ja114):
rem           reg add "HKLM\SOFTWARE\Microsoft\Windows\CurrentVersion\Policies\System" /v LocalAccountTokenFilterPolicy /t REG_DWORD /d 1 /f
rem         Verify:
rem           reg query "HKLM\SOFTWARE\Microsoft\Windows\CurrentVersion\Policies\System" /v LocalAccountTokenFilterPolicy
rem         Revert after capture:
rem           reg delete "HKLM\SOFTWARE\Microsoft\Windows\CurrentVersion\Policies\System" /v LocalAccountTokenFilterPolicy /f
rem    3. SMB/445 reachable - sc uses the \pipe\svcctl named pipe over IPC$.
rem    4. kali081 has SMB share "kalishare" and a local user "endoaki" whose
rem       password is the SAME as ja114's endoaki (credential reuse succeeds =>
rem       the LocalSystem net use to kali081 authenticates: NT_STATUS_OK).
rem
rem  NOTES:
rem    - "start= demand" MUST keep the space after "=". "start=demand" misparses
rem      and also surfaces a misleading "OpenSCManager FAILED 5".
rem    - "sc start" returns FAILED 1053 (binPath is cmd, not a true service) but
rem      the LocalSystem process still launches and runs the net use => this is
rem      the KEY artifact: ja114 Security 4648 with TargetServer = kali081.
rem    - The created service's binPath (7045 "service file name") stores the
rem      password in CLEARTEXT on ja114 - an intrinsic forensic leak, by design.
rem    - Set MYPASSWORD in the SAME console before running (no double-click).
rem    - LATFP=1 is itself an IOC (see prereq #2 for set/verify/revert commands).
rem ============================================================================
echo OUTBOUND ev4648 TEST CASE B
echo %date% %time%

net use * /delete /y

echo [%time%] B1 net use IPC$ BADPASS (wrong pw = en121 4648 / ja114 4625)
net use \\172.16.28.114\IPC$ /user:win11ja114\endoaki BADPASS

echo [%time%] B2 net use IPC$ MYPASSWORD (ok = en121 4648 / ja114 4624)
net use \\172.16.28.114\IPC$ /user:win11ja114\endoaki %MYPASSWORD%

echo [%time%] B2b pre-clean any stale casebsvc ("FAILED 1060 does not exist" here is OK)
sc \\172.16.28.114 delete casebsvc

echo [%time%] B3 sc create casebsvc (LocalSystem; binPath = net use to kali081)
sc \\172.16.28.114 create casebsvc binPath= "cmd /c net use \\172.16.28.81\kalishare /user:kali081\endoaki %MYPASSWORD%" start= demand

echo [%time%] B4 sc query
sc \\172.16.28.114 query casebsvc

echo [%time%] B5 sc start (expect FAILED 1053; LocalSystem net use runs = star 4648 + kali auth)
sc \\172.16.28.114 start casebsvc

echo [%time%] B6 sc query
sc \\172.16.28.114 query casebsvc

echo [%time%] B7 cleanup
sc \\172.16.28.114 delete casebsvc
net use \\172.16.28.114\IPC$ /delete
